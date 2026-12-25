#!/usr/bin/env python3
"""Run the desktop input workload on a private X server."""
import ctypes as c
import json
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile
import time
import wave

build = Path(os.getenv('XMMS_MEASURE_BUILD', 'build/debug')).resolve()
out = Path(os.getenv('XMMS_MEASURE_OUT', 'docs/measurements/data/input')).resolve()
out.mkdir(parents=True, exist_ok=True)
trace = out / 'input.jsonl'
trace.write_text('')
children = []


def start(*args):
    child = sp.Popen(args, stdout=log, stderr=log)
    children.append(child)
    return child


def windows():
    return sp.check_output(['xwininfo', '-root', '-tree'], text=True)


def window(title):
    for _ in range(100):
        tree = windows()
        for wid in re.findall(r'(0x[\da-f]+) "' + title + '"', tree):
            info = sp.check_output(['xwininfo', '-id', wid], text=True)
            if 'IsViewable' in info:
                return wid
        time.sleep(.03)
    raise RuntimeError(tree)


def position(wid):
    info = sp.check_output(['xwininfo', '-id', wid], text=True)
    return tuple(map(int, re.findall(r'Absolute upper-left [XY]:\s+(-?\d+)', info)))


def key(wid, *keys):
    sp.run([build / 'tools/xmms-xtest-key', '--focus', wid, os.environ['DISPLAY'], *keys], check=True)
    time.sleep(.08)


def motion(x, y):
    xt.XTestFakeMotionEvent(display, -1, x, y, 0)
    xlib.XSync(display, 0)
    time.sleep(.025)


def button(number, down):
    xt.XTestFakeButtonEvent(display, number, down, 0)
    xlib.XSync(display, 0)
    time.sleep(.09)


def click(wid, x, y, number):
    left, top = position(wid)
    motion(left + x, top + y)
    button(number, True)
    button(number, False)


def mark(label):
    with trace.open('a') as f:
        print(json.dumps(dict(ts=time.monotonic_ns() // 1000, stage='scenario', detail=label,
                              proc='driver', pid=os.getpid(), corr='desktop')), file=f)


def drag(label, obstacle=None):
    if not remote.xmms_remote_is_playing(0):
        raise RuntimeError('playback stopped')
    mark(label)
    x, y = position(cover)
    motion(x + 95, y + 6)
    button(1, True)
    if obstacle:
        xlib.XRaiseWindow(display, int(obstacle, 16))
        xlib.XSync(display, 0)
    for step in range(1, 9):
        motion(x + 95 + step * 10, y + 6)
    if obstacle:
        tree = windows()
        if tree.index(obstacle) > tree.index(cover):
            raise RuntimeError('panel raised above obstacle')
    button(1, False)
    if position(cover) != (x + 80, y):
        raise RuntimeError((label, position(cover), x, y))
    mark('moved')


def run():
    global display, cover
    os.environ.clear()
    os.environ.update(PATH='/usr/bin:/bin', HOME=str(home), TMPDIR=str(home),
                      XDG_RUNTIME_DIR=str(home), XDG_CONFIG_HOME=str(home / 'config'),
                      XDG_CACHE_HOME=str(home / 'cache'), XDG_DATA_HOME=str(home / 'share'),
                      XMMS_USER_DIR=str(home / '.xmms'), GTK_A11Y='none', GDK_BACKEND='x11',
                      GSK_RENDERER='cairo', ALSA_CONFIG_PATH=str(home / 'alsa'),
                      XMMS_TRACE='1', XMMS_TRACE_FILE=str(trace), XMMS_TRACE_CORRELATION='desktop')
    (home / 'alsa').write_text('pcm.null { type null }\npcm.default { type null }\n')
    (home / '.xmms').mkdir()
    (home / '.xmms/config').write_text(f'''[xmms]
output_plugin={build}/plugins/Output/libALSA.so
enabled_gplugins=libcoverviewerxp.so
playlist_visible=TRUE
equalizer_visible=TRUE
player_x=30
player_y=30
playlist_x=30
playlist_y=262
equalizer_x=30
equalizer_y=146
skin_autoscale=FALSE
skin_scale=1.0
window_scale=1
repeat=TRUE
[ALSA]
pcm_device=null
soft_volume=TRUE
[coverviewerxp]
window_x=570
window_y=300
window_width=275
window_height=230
skinned=TRUE
''')
    with wave.open(str(home / 'local.wav'), 'wb') as wav:
        wav.setparams((2, 2, 44100, 0, 'NONE', ''))
        wav.writeframes(bytes(44100 * 4 * 60))
    server = sp.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '1440x900x24', '-nolisten', 'tcp'], stdout=sp.PIPE, stderr=log)
    children.append(server)
    os.environ['DISPLAY'] = ':' + str(int(server.stdout.readline()))
    xlib.XOpenDisplay.restype = c.c_void_p
    display = c.c_void_p(xlib.XOpenDisplay(None))
    if not display:
        raise RuntimeError('private display unavailable')
    start(build / 'xmms/xmms-classic')
    main = window('XMMS')
    playlist = window('XMMS Playlist')
    cover = window('CoverViewerXP')
    for _ in range(8):
        remote.xmms_remote_playlist_add_url_string(0, bytes(home / 'local.wav'))
    remote.xmms_remote_play(0)
    start(build / 'wmxmms/wmxmms', '-i', 'wmxmms/wmxmms.xpm', '-g', '+1100+100')
    dock = window('wmxmms')
    time.sleep(.5)
    if not remote.xmms_remote_is_playing(0):
        raise RuntimeError('playback did not start')
    mark('keyboard')
    key(main, 's')
    mark('playlist')
    key(playlist, 'Down')
    mark('menu')
    click(main, 100, 8, 3)
    key(main, 'Escape')
    mark('dock')
    click(dock, 13, 32, 1)
    drag('visible')
    blocker = start('xmessage', '-title', 'Obstacle', '-geometry', '130x140+835+370', 'cover')
    time.sleep(.2)
    drag('partial', window('Obstacle'))
    blocker.terminate()
    key(playlist, 'w', 'Alt_L')
    if 'IsUnMapped' not in sp.check_output(['xwininfo', '-id', main], text=True):
        raise RuntimeError('main panel still mapped')
    drag('hidden')
    mark('dialog')
    click(cover, 100, 75, 3)
    for name in ('Down', 'Down', 'Down', 'Return'):
        sp.run([build / 'tools/xmms-xtest-key', os.environ['DISPLAY'], name], check=True)
        time.sleep(.15)
    window('CoverViewerXP Settings')
    time.sleep(.2)
    mark('done')


with tempfile.TemporaryDirectory(prefix='desktop-', dir='/tmp') as tmp, (out / 'run.log').open('w') as log:
    home = Path(tmp)
    xlib = c.CDLL('libX11.so.6')
    xt = c.CDLL('libXtst.so.6')
    os.environ['TMPDIR'] = str(home)
    remote = c.CDLL(str(build / 'libxmms/libxmms.so'))
    try:
        run()
    finally:
        for child in reversed(children):
            child.terminate()
            try:
                child.wait(2)
            except sp.TimeoutExpired:
                child.kill()
                child.wait()
