#!/usr/bin/env python3
"""Drive the Preferences workload through the real menu path."""
import ctypes as c
import json
import os
import re
import subprocess as sp
import sys
import tempfile
import time
from pathlib import Path

if len(sys.argv) != 4 or not sys.argv[3].isdigit():
    sys.exit('usage: measure-prefs.py <build> <out> <iterations>')
build, out = map(Path, sys.argv[1:3])
out.mkdir(parents=True, exist_ok=True)
runs = out / 'runs.tsv'
runs.write_text('run\tboundary\twall_ns\n')

x = c.CDLL('libX11.so.6')
xt = c.CDLL('libXtst.so.6')
x.XOpenDisplay.restype = c.c_void_p
x.XQueryTree.argtypes = (c.c_void_p, c.c_ulong, c.POINTER(c.c_ulong),
                         c.POINTER(c.c_ulong), c.POINTER(c.POINTER(c.c_ulong)),
                         c.POINTER(c.c_uint))
x.XGetWindowAttributes.argtypes = (c.c_void_p, c.c_ulong, c.c_void_p)
display = c.c_void_p(x.XOpenDisplay(None))
if not display:
    raise RuntimeError('missing display')


class Attributes(c.Structure):
    _fields_ = [('x', c.c_int), ('y', c.c_int), ('width', c.c_int),
                ('height', c.c_int), ('border_width', c.c_int),
                ('depth', c.c_int), ('visual', c.c_void_p),
                ('root', c.c_ulong), ('class', c.c_int),
                ('bit_gravity', c.c_int), ('win_gravity', c.c_int),
                ('backing_store', c.c_int), ('backing_planes', c.c_ulong),
                ('backing_pixel', c.c_ulong), ('save_under', c.c_int),
                ('colormap', c.c_ulong), ('map_installed', c.c_int),
                ('map_state', c.c_int), ('all_event_masks', c.c_long),
                ('your_event_mask', c.c_long),
                ('do_not_propagate_mask', c.c_long),
                ('override_redirect', c.c_int), ('screen', c.c_void_p)]


def tree(wid):
    root, parent, kids, count = (c.c_ulong(), c.c_ulong(),
                                 c.POINTER(c.c_ulong)(), c.c_uint())
    if not x.XQueryTree(display, c.c_ulong(wid), c.byref(root), c.byref(parent),
                        c.byref(kids), c.byref(count)):
        raise RuntimeError('XQueryTree failed')
    return [kids[i] for i in range(count.value)]


def attributes(wid):
    info = Attributes()
    if not x.XGetWindowAttributes(display, c.c_ulong(wid), c.byref(info)):
        raise RuntimeError('XGetWindowAttributes failed')
    return info


def windows():
    return sp.check_output(['xwininfo', '-root', '-tree'], text=True)


def window(title):
    for _ in range(500):
        found = re.search(r'(0x[\da-f]+) "' + title
                          + r'".*? ([1-9]\d{2,})x(\d+)\+(-?\d+)\+(-?\d+)',
                          windows())
        if found:
            return found
        time.sleep(.02)
    raise RuntimeError(windows())


def wait_gone(title):
    for _ in range(500):
        if '"' + title + '"' not in windows():
            return
        time.sleep(.02)
    raise RuntimeError('still open: ' + title)


def root_id():
    found = re.search(r'xwininfo: Window id: (0x[\da-f]+) \(the root window\)',
                      windows())
    if not found:
        raise RuntimeError('no root window')
    return int(found.group(1), 16)


def wait_child(parents, before, size):
    for _ in range(500):
        kids = [kid for parent in parents for kid in tree(parent)]
        for kid in kids:
            if kid in before:
                continue
            try:
                info = attributes(kid)
            except RuntimeError:
                continue
            if (info.map_state == 2 and info.width >= size[0]
                    and info.height >= size[1]):
                return kid
        time.sleep(.02)
    raise RuntimeError(windows())


def mark(stage):
    with trace.open('a') as f:
        print(json.dumps(dict(ts=time.monotonic_ns() // 1000,
                              stage='driver.' + stage)), file=f)


def note(boundary):
    now = time.monotonic_ns()
    with runs.open('a') as f:
        print(f'{run}\t{boundary}\t{now}', file=f)
    mark(boundary.replace('.', '-', 1))


def motion(a, b):
    xt.XTestFakeMotionEvent(display, -1, a, b, 0)
    x.XSync(display, 0)
    time.sleep(.12)


def click(a, b, number=1):
    motion(a, b)
    for down in (1, 0):
        mark('click-' + ('press' if down else 'release'))
        xt.XTestFakeButtonEvent(display, number, down, 0)
        x.XSync(display, 0)
        time.sleep(.12)


def key(wid, *keys):
    for name in keys:
        sp.run([build / 'tools/xmms-xtest-key', '--focus', wid,
                os.environ['DISPLAY'], name], check=True)
        time.sleep(.08)


def menu_key(*keys):
    for name in keys:
        sp.run([build / 'tools/xmms-xtest-key', os.environ['DISPLAY'], name],
               check=True)
        time.sleep(.08)


def stage_seen(stage, minimum=1, detail=None):
    for _ in range(750):
        events = [json.loads(line) for line in
                  trace.read_text(errors='replace').splitlines()
                  if line.startswith('{')]
        hits = [event for event in events if event.get('stage') == stage
                and (detail is None or detail in (event.get('detail') or ''))]
        if len(hits) >= minimum:
            return hits
        time.sleep(.02)
    raise RuntimeError('no stage ' + stage)


def menu_request(activate=None):
    """Right-click the player menurow and activate Options -> Preferences."""
    main = window('XMMS')
    wid, _, _, mx, my = main.groups()
    xid = int(wid, 16)
    # Popup surfaces reparent to the root on X11; the submenu may nest
    # under the flyout or sit beside it at the root.
    root = root_id()
    before = set(tree(root)) | set(tree(xid))
    motion(int(mx) + 100, int(my) + 8)
    click(int(mx) + 100, int(my) + 8, 3)
    flyout = wait_child([root, xid], before, (100, 200))
    # Row order: About, Play File, Play Directory, Play Location, View File
    # Info, Main Window, Playlist Editor, Graphical EQ, Options. Home pins
    # the start; the grab routes the keys into the flyout. The submenu
    # snapshot must precede the keys: Right maps it synchronously.
    before = set(tree(root)) | set(tree(flyout))
    menu_key('Home', *(('Down',) * 8), 'Right')
    wait_child([root, flyout], before, (80, 80))
    if activate:
        note(activate + '.activate')
    menu_key('Return')


def menu_open(label, occurrence):
    note(label + '.trigger')
    menu_request(activate=label)
    prefs = window('Preferences')
    stage_seen('prefs.first-usable', occurrence)
    stage_seen('interaction.begin', occurrence, 'origin=menu')
    note(label + '.window-mapped')
    return prefs


def click_prefs(win, offset):
    _, _, _, mx, my = win.groups()
    click(int(mx) + offset[0], int(my) + offset[1], 1)


# Window-relative positions in the Preferences dialog: the Options
# sidebar row, the seconds entry of the "Pause between songs" row, and
# the OK action button. Clicking the entry moves keyboard focus from
# the sidebar into the page; the sidebar list itself cycles Tab within
# its rows, so page content has no keyboard-only entry point.
OPTIONS_ROW = (60, 254)
PAUSE_ENTRY = (429, 180)
OK_BUTTON = (821, 610)


CONFIG = ('[xmms]\nplaylist_visible=FALSE\nequalizer_visible=FALSE\n'
          'window_scale=1\nplayer_x=920\nplayer_y=50\nskin_autoscale=FALSE\n'
          'enabled_gplugins=\n[ALSA]\npcm_device=null\nsoft_volume=TRUE\n')

for i in range(1, int(sys.argv[3]) + 1):
    run = i
    folder = out / f'run-{i:03}'
    folder.mkdir(parents=True, exist_ok=True)
    trace = (folder / 'trace.jsonl').resolve()
    trace.write_text('')
    with tempfile.TemporaryDirectory() as home, (folder / 'core.log').open('w') as log:
        (Path(home) / 'config').write_text(CONFIG)
        env = dict(os.environ, ALSA_CONFIG_PATH='/dev/null', HOME=home,
                   TMPDIR=home, XMMS_USER_DIR=home, XDG_CONFIG_HOME=home,
                   XDG_CACHE_HOME=home, XDG_DATA_HOME=home,
                   XDG_RUNTIME_DIR=home, XDG_STATE_HOME=home,
                   GDK_BACKEND='x11', GTK_A11Y='none', GSK_RENDERER='cairo',
                   XMMS_TRACE='1', XMMS_TRACE_FILE=str(trace))
        with sp.Popen([build / 'xmms/xmms-classic'], env=env, stdout=log,
                      stderr=log) as core:
            try:
                prefs = menu_open('cold', 1)
                stage_seen('menu.show.begin')
                note('ok.key')
                key(prefs.group(1), 'Return')
                wait_gone('Preferences')
                note('ok.window-gone')
                prefs = menu_open('warm', 2)
                note('already.trigger')
                menu_request()
                stage_seen('core.prefs-already-open')
                note('already.recorded')
                note('escape.key')
                key(prefs.group(1), 'Escape')
                wait_gone('Preferences')
                note('escape.window-gone')
                prefs = menu_open('changed', 3)
                # Real pending edit: select the Options page, put the
                # keyboard focus inside the page, walk one Tab to the
                # "Smooth title scroll" checkbox and toggle it with
                # Space. The page stays open so OK must be pressed
                # explicitly: Return cannot reach the default OK once a
                # widget holds focus (Return is a button-activation key
                # and would toggle the check again, and GTK4 entries do
                # not activate the default widget), so the driver
                # presses the OK button with the pointer. OK then
                # carries the edit into the changed batch.
                click_prefs(prefs, OPTIONS_ROW)
                click_prefs(prefs, PAUSE_ENTRY)
                key(prefs.group(1), 'Tab', 'space')
                note('changed.ok-key')
                click_prefs(prefs, OK_BUTTON)
                wait_gone('Preferences')
                stage_seen('config.set', detail='changed=xmms '
                           'key=smooth_title_scroll')
                stage_seen('config.flush.end')
                stage_seen('config.disk-write.end')
                note('changed.window-gone')
                # Graceful shutdown through the in-band quit command
                # (the same path the menu Exit takes), so the core runs
                # its save-on-exit instead of dying on a signal. The
                # remote client resolves the control socket under
                # TMPDIR, and GLib caches that directory per process,
                # so the quit call runs in a throwaway subprocess with
                # this run's private directory.
                note('quit.command')
                sp.run([sys.executable, '-c',
                        'import ctypes, sys; '
                        'ctypes.CDLL(sys.argv[1]).xmms_remote_quit(0)',
                        str(build / 'libxmms/libxmms.so')],
                       env={**os.environ, 'TMPDIR': str(home)}, check=True)
                try:
                    core.wait(5)
                except sp.TimeoutExpired:
                    raise RuntimeError('core ignored the quit command')
                stage_seen('shutdown.begin')
                stage_seen('shutdown.teardown')
                note('quit.exited')
            finally:
                if core.poll() is None:
                    core.terminate()
                    try:
                        core.wait(2)
                    except sp.TimeoutExpired:
                        core.kill()
                        core.wait()
    print(f'run {i} done', file=sys.stderr)

sp.run([sys.executable, 'tools/summarize-prefs-trace.py', str(out)],
       check=True)
