#!/usr/bin/env python3
"""Run the desktop input workload on a private X server."""
import ctypes as c
import json
import os
import re
import shutil
import socket
import subprocess as sp
import sys
import tempfile
import threading
import time
import wave
from pathlib import Path

reference = globals().get('private_mode')
if not reference and len(sys.argv) > 1:
    mode = sys.argv[1]
    if mode.removesuffix('-off') not in ('solo', 'play', 'art', 'vis', 'all', 'peer', 'half'):
        sys.exit('Expected solo, play, art, vis, all, peer or half, optionally suffixed with -off')
    run = 'import runpy, sys; runpy.run_path(sys.argv[1], {"private_mode": sys.argv[2]})'
    os.execve(
        'tests/meson/run-test.sh',
        [
            'run-test.sh',
            '--xvfb',
            '--geometry',
            '1600x1000x24',
            '--',
            sys.executable,
            '-c',
            run,
            __file__,
            mode,
        ],
        {
            'PATH': '/usr/bin:/bin',
            'XMMS_MEASURE_BUILD': os.getenv('XMMS_MEASURE_BUILD', 'build/debug'),
            'XMMS_MEASURE_OUT': os.getenv('XMMS_MEASURE_OUT', 'docs/measurements/data/' + mode),
        },
    )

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
    for _ in range(3000 if reference else 100):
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
        print(
            json.dumps(
                {
                    'ts': time.monotonic_ns() // 1000,
                    'stage': 'scenario',
                    'detail': label,
                    'proc': 'driver',
                    'pid': os.getpid(),
                    'corr': 'desktop',
                }
            ),
            file=f,
        )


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
    private = os.environ.get('DISPLAY')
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
    if reference:
        os.environ['DISPLAY'] = private
        reference_run(reference)
        return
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


def reference_run(mode):
    global display, cover
    from PIL import Image, ImageGrab

    os.environ.update(
        LIBGL_ALWAYS_SOFTWARE='1', GSETTINGS_BACKEND='memory', XDG_STATE_HOME=str(home)
    )
    if mode.endswith('-off'):
        os.environ.pop('XMMS_TRACE')
        mode = mode[:-4]
    user = home / '.xmms'
    for name in ('Plugins', 'Lyrics'):
        (user / name).mkdir()
    sink = user / 'Plugins/libvis_sink.so'
    shutil.copy(build / 'tools/libvis_sink.so', sink)
    cfg = user / 'config'
    text = cfg.read_text().replace(str(build / 'plugins/Output/libALSA.so'), str(sink))
    if mode not in ('all', 'art', 'peer'):
        text = text.replace('libcoverviewerxp.so', '')
        text += 'coverviewerxp_default_applied=TRUE\n'
    cfg.write_text(text)
    song = home / 'Artist - Track.wav'
    sp.run(
        [
            'ffmpeg',
            '-loglevel',
            'error',
            '-f',
            'lavfi',
            '-i',
            'sine=frequency=440:duration=120',
            '-metadata',
            'artist=Artist',
            '-metadata',
            'title=Track',
            song,
        ],
        check=True,
    )
    Image.new('RGB', (640, 640), 'orange').save(home / 'cover.jpg')
    (user / 'Lyrics/Artist - Track.lrc').write_text(
        ''.join(f'[00:{i:02}.00]Line {i}\n' for i in range(60))
    )
    count = 50000 if mode == 'half' else 100000
    with (user / 'xmms.m3u').open('w') as f:
        print('#EXTM3U', file=f)
        for _ in range(count):
            print(f'#EXTINF:120,Artist - Track\n{song}', file=f)
    xlib.XOpenDisplay.restype = c.c_void_p
    display = c.c_void_p(xlib.XOpenDisplay(None))
    if not display:
        raise RuntimeError('private display unavailable')
    mark('start')
    core = start(build / 'xmms/xmms-classic')
    main = window('XMMS')
    window('XMMS Playlist')
    mark('mapped')
    if remote.xmms_remote_get_playlist_length(0) != count:
        raise RuntimeError('incomplete playlist')
    if mode not in ('all', 'art', 'peer') and '"CoverViewerXP"' in windows():
        raise RuntimeError('unexpected cover window')
    if mode == 'half':
        mark('done')
        return

    def ticks():
        return sum(map(int, Path(f'/proc/{core.pid}/stat').read_text().split()[13:15]))

    if mode == 'solo':
        time.sleep(1)
        for _ in range(3):
            before = ticks()
            time.sleep(3)
            mark(f'idle-{ticks() - before}')
    if mode != 'solo':
        mark('play')
        remote.xmms_remote_play(0)
        time.sleep(1)
        if not remote.xmms_remote_is_playing(0):
            raise RuntimeError('no playback')
    if mode in ('art', 'all', 'peer'):
        cover = window('CoverViewerXP')
        key(cover, 'l')
        time.sleep(1)
        ImageGrab.grab(xdisplay=os.environ['DISPLAY']).crop((570, 300, 845, 530)).save(
            out / 'art.png'
        )
    if mode in ('vis', 'all', 'peer'):
        mark('santa')
        start(
            build / 'vis/xmms-vis', '-p', build / 'plugins/VisClient/libchristmas_santa_dj_vis.so'
        )
        santa = window('Santa DJ Visualization')
        xlib.XMoveWindow(display, int(santa, 16), 910, 30)
        xlib.XSync(display, 0)
        observer = start(build / 'tools/vis-observe', santa)
        time.sleep(2)

    def stall(seconds):
        peer = socket.socket(socket.AF_UNIX)
        mark('peer')
        peer.connect(str(next(home.glob('xmms_*.0'))))
        peer.sendall(b'\x01')
        threading.Timer(seconds, peer.close).start()

    if mode == 'peer':
        observer.terminate()
        stall(4)
        remote.xmms_remote_is_playing(0)
        mark('reply')
    if mode in ('solo', 'all'):
        if mode == 'all':
            stall(0.45)
        mark('scroll')
        motion(120, 350)
        for i in range(40):
            for down in (1, 0):
                xt.XTestFakeButtonEvent(display, 5, down, 0)
            xlib.XSync(display, 0)
            time.sleep(0.018)
        mark('jump')
        key(main, 'j')
        jump = window('Jump to file')
        mark('search')
        for k in ('period', 'period', 'period', 'BackSpace', 'BackSpace', 'Escape'):
            key(jump, k)
        for _ in range(3000):
            if '"Jump to file"' not in windows():
                break
            time.sleep(0.02)
        else:
            raise RuntimeError('jump still open')
        mark('searched')
    if mode in ('art', 'all'):
        drag('drag')
        mark('resize')
        x, y = position(cover)
        motion(x + 270, y + 226)
        button(1, True)
        for n in range(1, 13):
            motion(x + 270 + n * 6, y + 226 + n * 5)
        button(1, False)
        mark('resized')
        geometry = next(line for line in windows().splitlines() if cover in line)
        if '275x230' in geometry:
            raise RuntimeError('cover did not resize')
        print(geometry, flush=True)
    if mode in ('solo', 'all'):
        if mode == 'solo':
            stall(0.45)
            time.sleep(0.45)
        for phase in ('cold', 'warm'):
            mark(phase)
            start(build / 'tools/xmms-prefs-trigger', '-s', '0')
            prefs = window('Preferences')
            mark('prefs-map')
            time.sleep(0.45)
            click(prefs, 762, 69, 1)
            mark('apply')
            click(prefs, 750, 611, 1)
            time.sleep(0.6)
            mark('ok')
            click(prefs, 820, 611, 1)
            for _ in range(200):
                if '"Preferences"' not in windows():
                    break
                time.sleep(0.02)
            else:
                raise RuntimeError('prefs still open')
            mark('closed')
            time.sleep(0.2)
    time.sleep(2)
    if mode != 'solo':
        mark('stop')
        remote.xmms_remote_stop(0)
        time.sleep(0.4)
        if 'sink writes=' not in (out / 'run.log').read_text():
            raise RuntimeError('no discard sink report')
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
