"""Compare two pinned Meson builds on one private X display."""

import ctypes as c
import os
from pathlib import Path
import re
import shutil
import signal
import statistics
import subprocess as sp
import sys
import tempfile
import time


root = Path('build/disabled').resolve()
revisions = ('46a2552841e0ca30ed677394e8cf8fe40e1d54d6',
             '77ac76598da7fadfe71e112f8113f0075740e759')


def build():
    root.mkdir(parents=True, exist_ok=True)
    for rev in revisions:
        src = root / (rev + '-src')
        src.mkdir()
        with tempfile.TemporaryFile(dir=root) as archive:
            sp.run(['git', 'archive', rev], stdout=archive, check=True)
            archive.seek(0)
            sp.run(['tar', '-xC', src], stdin=archive, check=True)
        sp.run(['meson', 'setup', root / rev, src, '--buildtype=release',
                '-Dgtk-mcp=disabled', '-Dalsa=disabled'], check=True)
        targets = ['xmms-classic', 'xmms-prefs']
        if rev == revisions[1]:
            targets.extend(['vis_sink', 'xmms-xtest-key'])
        sp.run(['meson', 'compile', '-C', root / rev, '-j2', *targets], check=True)


def window(title, visible=True):
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        tree = sp.check_output(['xwininfo', '-root', '-tree'], text=True)
        for wid in re.findall(r'(0x[\da-f]+) "' + title + '"', tree):
            info = sp.check_output(['xwininfo', '-id', wid], text=True)
            if 'IsViewable' in info:
                if visible:
                    return int(wid, 16)
                break
        else:
            if not visible:
                return
        time.sleep(.001)
    raise RuntimeError((title, visible, tree))


def measure(binary, home):
    user = home / '.xmms'
    (user / 'Plugins').mkdir(parents=True)
    sink = user / 'Plugins/libvis_sink.so'
    shutil.copy(root / revisions[1] / 'tools/libvis_sink.so', sink)
    (user / 'config').write_text(f'[xmms]\noutput_plugin={sink}\n'
                                 'playlist_visible=TRUE\ncoverviewerxp_default_applied=TRUE\n')
    x = c.CDLL('libX11.so.6')
    xt = c.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = c.c_void_p
    display = c.c_void_p(x.XOpenDisplay(None))
    if not display:
        raise RuntimeError('missing private display')

    def shortcut(mod, key):
        for sym, down in [(mod, 1), (key, 1), (key, 0), (mod, 0)]:
            code = x.XKeysymToKeycode(display, sym)
            xt.XTestFakeKeyEvent(display, code, down, 0)
        x.XSync(display, 0)

    player = sp.Popen([binary / 'xmms/xmms-classic'], start_new_session=True)
    try:
        main = window('XMMS')
        playlist = window('XMMS Playlist')
        x.XSetInputFocus(display, playlist, 2, 0)
        x.XSync(display, 0)
        time.sleep(.3)
        start = time.perf_counter_ns()
        for i in range(20):
            shortcut(0xffe9, ord('w'))  # Alt+W
            window('XMMS', bool(i % 2))
        desktop = time.perf_counter_ns() - start
        x.XSetInputFocus(display, main, 2, 0)
        x.XSync(display, 0)
        time.sleep(.1)
        start = time.perf_counter_ns()
        shortcut(0xffe3, ord('p'))  # Ctrl+P
        window('Preferences')
        return (time.perf_counter_ns() - start) / 1e6, desktop / 1e6
    finally:
        os.killpg(player.pid, signal.SIGTERM)
        player.wait(timeout=5)
        x.XCloseDisplay(display)


def isolated(home):
    return dict(PATH='/usr/bin:/bin', HOME=str(home), TMPDIR=str(home),
                XDG_RUNTIME_DIR=str(home), XDG_CONFIG_HOME=str(home / 'config'),
                XDG_CACHE_HOME=str(home / 'cache'), XDG_DATA_HOME=str(home / 'data'),
                XDG_STATE_HOME=str(home / 'state'), XMMS_USER_DIR=str(home / '.xmms'),
                GSETTINGS_BACKEND='memory', GTK_A11Y='none', GDK_BACKEND='x11',
                GSK_RENDERER='cairo', LIBGL_ALWAYS_SOFTWARE='1', LC_ALL='C.UTF-8')


def run_one(rev, env):
    note = ''
    text = ''
    for attempt in (1, 2):
        try:
            proc = sp.run([sys.executable, __file__, 'one', rev], env=env,
                          text=True, capture_output=True, timeout=40)
        except sp.TimeoutExpired as err:
            note, text = 'timeout', err.stderr or ''
        else:
            if proc.returncode == 0 and proc.stdout.strip():
                return proc.stdout
            note, text = f'exit {proc.returncode}', proc.stderr
        if attempt == 2:
            tail = '\n'.join(text.strip().splitlines()[-3:])
            raise RuntimeError(f'run failed twice ({note}):\n{tail}')
        print(f'retrying {rev[:7]} after {note}', file=sys.stderr, flush=True)


def pairs():
    deltas = [[], []]
    for i in range(11):
        values = {}
        for rev in revisions[::-1] if i % 2 == 0 else revisions:
            with tempfile.TemporaryDirectory() as tmp:
                env = isolated(Path(tmp))
                env['DISPLAY'] = os.environ['DISPLAY']
                data = run_one(rev, env)
                values[rev] = list(map(float, data.splitlines()[-1].split()))
        a, b = map(values.get, revisions)
        print(i, *a, *b, flush=True)
        if i:
            for samples, left, right in zip(deltas, a, b):
                samples.append(right - left)
    for samples in deltas:
        print('mean, median, sample SD, variance:', statistics.mean(samples),
              statistics.median(samples), statistics.stdev(samples), statistics.variance(samples))


if __name__ == '__main__':
    if sys.argv[1:] == ['build']:
        build()
    elif len(sys.argv) == 1:
        with tempfile.TemporaryDirectory(dir='/tmp/opencode') as tmp:
            sp.run(['sh', 'tests/meson/run-test.sh', '--xvfb', '--', sys.executable,
                    __file__, 'pairs'], env=isolated(Path(tmp)), check=True)
    elif sys.argv[1:] == ['pairs']:
        pairs()
    elif sys.argv[1] == 'one':
        print(*(round(v, 3) for v in measure(root / sys.argv[2], Path.home())))
    else:
        sys.exit('usage: python3 tools/measure-disabled.py [build]')
