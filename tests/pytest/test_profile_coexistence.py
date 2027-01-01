"""Worktree, MCP and installed profile coexistence cases (xmms-classic-tzkp.3.7).

Covers the former shell coexistence scenario: seven players (a simulated
installation, two disposable worktree profiles, two MCP profiles, the
automated test profile and a direct dev launch) run concurrently on the
runner display with generated silent audio, checking per-profile
preferences, playlists and control sockets, restart retention, MCP reset
refusals, isolation failure while another player is active, sentinel
profile safety and disposable profile cleanup. The scenario is built once
in the ``coexistence`` fixture; each shell phase maps to one test so a
failure names the phase.

TAP paths: /profile/coexistence/launch, /profile/coexistence/isolation,
/profile/coexistence/socket/isolation, /profile/coexistence/restart,
/profile/coexistence/mcp/reset, /profile/coexistence/isolation/failure,
/profile/coexistence/direct/vs/wrapper and /profile/coexistence/cleanup.
"""
import hashlib
import os
import pwd
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import pytest

POLL_INTERVAL = 0.1
READY_POLLS = 400
STATE_POLLS = 200

CONFIG_TEXT = """\
[xmms]
allow_multiple_instances=TRUE
save_window_positions=FALSE
player_visible=TRUE
playlist_visible=FALSE
equalizer_visible=FALSE
skin_autoscale=FALSE
snap_windows=FALSE
snap_distance=10
get_info_on_demand=FALSE
no_playlist_advance=TRUE
repeat=TRUE
[coverviewerxp]
coverviewerxp_default_applied=TRUE
"""

ALSA_TEXT = "pcm.!default {\n\ttype null\n}\nctl.!default {\n\ttype null\n}\n"

WAV_HEADER = (b"RIFF" + (80036).to_bytes(4, "little") + b"WAVEfmt "
              + (16).to_bytes(4, "little") + (1).to_bytes(2, "little")
              + (1).to_bytes(2, "little") + (8000).to_bytes(4, "little")
              + (8000).to_bytes(4, "little") + (1).to_bytes(2, "little")
              + (8).to_bytes(2, "little") + b"data"
              + (80000).to_bytes(4, "little"))

PROFILE_VALUES = {
    "installed": 11, "wt_a": 22, "wt_b": 33, "mcp": 44,
    "mcp_b": 46, "test": 55, "direct": 66,
}

LAUNCH_PROFILES = ("installed", "wt_a", "wt_b", "mcp", "mcp_b", "test")


def silent_wav(path):
    with open(path, "wb") as handle:
        handle.write(WAV_HEADER)
        handle.write(b"\0" * 80000)


def env_without(*names):
    env = dict(os.environ)
    for name in names:
        env.pop(name, None)
    return env


def snapshot_tree(root):
    entries = []
    for base, dirs, files in os.walk(root):
        dirs.sort()
        for name in sorted(files + dirs):
            path = Path(base) / name
            rel = str(path.relative_to(root))
            if path.is_file():
                entries.append("%s %s" % (rel, hashlib.sha256(
                    path.read_bytes()).hexdigest()))
            else:
                entries.append(rel)
    return "\n".join(sorted(entries))


def read_exe(pid):
    try:
        return os.readlink("/proc/%d/exe" % pid)
    except OSError:
        return ""


def loads_agent(pid):
    try:
        with open("/proc/%d/maps" % pid, "rb") as handle:
            return b"libgtk_mcp_agent_capi" in handle.read()
    except OSError:
        return False


class Scenario:
    """The coexistence scenario: one shared setup, phased verdicts."""

    def __init__(self, base, source_root):
        self.base = Path(base)
        self.source_root = Path(source_root)
        self.pids = {}
        self.log_files = {}
        self.temp_build_link = None
        self.temp_build_dir = None
        self.mcp_enabled = False
        self.mcp_prefix = ""
        self.mcp_bin = ""
        self.mcp_ld = ""
        self.logs = self.base / "logs"
        self.fixtures = self.base / "f"
        self.xdg_data = self.base / "d"
        self.xdg_cache = self.base / "h"
        self.fakebin = self.base / "bin"
        self.runner_home = Path(os.environ["HOME"])
        self.runner_tmp = Path(os.environ.get("TMPDIR", "/tmp"))
        self.display = os.environ["DISPLAY"]
        self.user_name = pwd.getpwuid(os.getuid()).pw_name

    def fail(self, message, log=None):
        pytest.fail("%s\n%s" % (message, self.log_tails(log)))

    def expect(self, condition, message, log=None):
        if not condition:
            self.fail(message, log)

    def log_tails(self, log=None):
        blocks = []
        for name in ([log] if log else sorted(self.log_files)):
            path = self.log_files.get(name)
            if not path or not path.exists():
                continue
            lines = path.read_text(errors="replace").splitlines()[-30:]
            blocks.append("--- %s\n%s" % (path, "\n".join(lines)))
        return "\n".join(blocks)

    def makedirs(self, *paths):
        for path in paths:
            path.mkdir(parents=True, exist_ok=True)

    def write_profile_files(self, user_dir):
        user_dir.mkdir(parents=True, exist_ok=True)
        (user_dir / "config").write_text(CONFIG_TEXT)
        (user_dir / "xmms.m3u").write_text("%s\n" % (self.fixtures / "seed.wav"))

    def spawn(self, name, argv, cwd, env):
        log = self.logs / ("%s.log" % name)
        with open(log, "wb") as handle:
            proc = subprocess.Popen(
                argv, cwd=str(cwd), env=env, stdout=handle, stderr=handle,
                stdin=subprocess.DEVNULL, start_new_session=True,
            )
        self.log_files[name] = log
        self.pids[name] = proc
        return proc

    def run_tool(self, argv, cwd, env, timeout=300):
        return subprocess.run(argv, cwd=str(cwd), capture_output=True,
                              text=True, timeout=timeout, env=env, check=False)

    def tool_env(self, home, tmp, extra=None):
        env = env_without("XMMS_TEST_ISOLATION", "XMMS_USER_DIR",
                          "XMMS_CONFIG", "XMMS_SOCKET_ABSTRACT")
        env.update({"HOME": str(home), "TMPDIR": str(tmp),
                    "XDG_DATA_HOME": str(self.xdg_data),
                    "XDG_CACHE_HOME": str(self.xdg_cache)})
        env.update(extra or {})
        return env

    def ctl(self, profile, *args, tmp=None, user=None, home=None):
        env = env_without("XMMS_SOCKET_ABSTRACT", "SNAP_INSTANCE_NAME")
        env["HOME"] = str(home if home is not None else self.homes[profile])
        env["TMPDIR"] = str(tmp if tmp is not None else self.tmps[profile])
        env["XMMS_USER_DIR"] = str(
            user if user is not None else self.users[profile])
        return self.run_tool([self.client] + list(args), self.base, env, 30)

    def rc(self, profile, *args, **keywords):
        return self.ctl(profile, *args, **keywords).returncode == 0

    def ctl_out(self, profile, *args):
        result = self.ctl(profile, *args)
        self.expect(result.returncode == 0,
                    "%s: %s failed: %s" % (profile, " ".join(args),
                                           result.stderr.strip()), profile)
        return result.stdout.strip()

    def alive(self, profile):
        proc = self.pids.get(profile)
        return proc is not None and proc.poll() is None

    def poll(self, action, polls):
        for _ in range(polls):
            if action():
                return True
            time.sleep(POLL_INTERVAL)
        return False

    def wait_running(self, profile):
        ready = self.poll(lambda: self.rc(profile, "is-running"), READY_POLLS)
        if not ready:
            self.expect(self.alive(profile),
                        "%s exited before becoming ready" % profile, profile)
            self.fail("%s did not become ready" % profile, profile)

    def wait_state(self, profile, *args, want=True):
        self.expect(self.poll(lambda: self.rc(profile, *args) == want,
                              STATE_POLLS),
                    "%s did not reach %s=%s" % (profile, " ".join(args),
                                                want), profile)

    def wait_config_value(self, profile, want):
        def matches():
            result = self.ctl(profile, "config-get", "xmms", "snap_distance")
            return result.returncode == 0 and result.stdout.strip() == str(want)
        if self.poll(matches, STATE_POLLS):
            return
        got = self.ctl(profile, "config-get", "xmms", "snap_distance")
        self.fail("%s preference became '%s', expected '%s'"
                  % (profile, got.stdout.strip() if got.returncode == 0
                     else got.stderr.strip(), want), profile)

    def wait_file_contains(self, path, text, profile=None):
        def contains():
            try:
                return text in path.read_text()
            except OSError:
                return False
        self.expect(self.poll(contains, STATE_POLLS),
                    "%s did not contain '%s'" % (path, text), profile)

    def quit_player(self, profile):
        self.expect(self.rc(profile, "quit"),
                    "quit command failed for %s" % profile, profile)
        self.wait_state(profile, "is-running", want=False)
        rc = self.pids.pop(profile).wait(timeout=60)
        self.expect(rc == 0, "%s exited with status %s" % (profile, rc),
                    profile)

    def gui_env(self, home, tmp, runtime, unset=(), extra=None):
        env = env_without("XMMS_USER_DIR", "XMMS_CONFIG",
                          "XMMS_SOCKET_ABSTRACT", "SNAP_INSTANCE_NAME", *unset)
        env.update({
            "HOME": str(home), "TMPDIR": str(tmp),
            "XDG_RUNTIME_DIR": str(runtime),
            "XDG_DATA_HOME": str(self.xdg_data),
            "XDG_CACHE_HOME": str(self.xdg_cache),
            "DISPLAY": self.display, "GDK_BACKEND": "x11",
            "GSK_RENDERER": "cairo", "GTK_USE_PORTAL": "0",
            "GDK_DEBUG": "no-portals", "LIBGL_ALWAYS_SOFTWARE": "1",
            "ALSA_CONFIG_PATH": str(self.alsa),
            "LD_LIBRARY_PATH": str(self.lib_dir),
        })
        env.update(extra or {})
        return env

    def fake_path(self):
        return "%s:%s" % (self.fakebin, os.environ.get("PATH", ""))

    def launch_worktree(self, profile, wt, home, runtime):
        env = self.gui_env(home, self.runner_tmp, runtime)
        env["PATH"] = self.fake_path()
        self.spawn(profile, ["sh", "tools/dev-just.sh", "run"], wt, env)

    def launch_installed(self):
        env = self.gui_env(self.installed_home, self.installed_tmp,
                           self.base / "r" / "i",
                           unset=("XMMS_TEST_ISOLATION", "XDG_CONFIG_HOME",
                                  "XDG_STATE_HOME"))
        self.spawn("installed", [str(self.stage_bin)], self.base, env)

    def launch_mcp(self, profile, wt, user, tmp, home, runtime):
        if self.mcp_enabled:
            env = self.gui_env(home, self.runner_tmp, runtime, extra={
                "PATH": self.fake_path(),
                "XMMS_GTK_MCP_PREFIX": str(self.mcp_prefix),
            })
            self.spawn(profile, ["sh", "tools/dev-just.sh", "run-mcp"],
                       wt, env)
        else:
            env = self.gui_env(home, tmp, runtime,
                               unset=("XMMS_TEST_ISOLATION",
                                      "XDG_CONFIG_HOME", "XDG_STATE_HOME"),
                               extra={"XMMS_USER_DIR": str(user)})
            env["LD_LIBRARY_PATH"] = self.mcp_ld
            self.spawn(profile, [str(self.mcp_bin)], self.base, env)

    def launch_test_profile(self):
        env = self.gui_env(self.runner_home, self.runner_tmp,
                           self.base / "r" / "t",
                           extra={"XMMS_TEST_ISOLATION": "1"})
        self.spawn("test", [str(self.xmms_bin)], self.base, env)

    def check_exe(self, profile, want):
        want = os.path.realpath(want)
        got = read_exe(self.pids[profile].pid)
        self.expect(got and got == want,
                    "%s launched %s instead of %s" % (profile, got, want),
                    profile)

    def assert_socket(self, profile):
        sock = Path(self.tmps[profile]) / ("xmms_%s.0" % self.user_name)
        try:
            mode = os.stat(sock).st_mode
        except OSError:
            mode = 0
        self.expect(stat.S_ISSOCK(mode),
                    "missing private control socket for %s: %s"
                    % (profile, sock), profile)

    def worktree_profile(self, wt, home, tmp, command):
        result = self.run_tool(
            ["sh", "tools/worktree-profile.sh", command], wt,
            self.tool_env(home, tmp), 120)
        self.expect(result.returncode == 0,
                    "worktree-profile.sh %s failed: %s"
                    % (command, result.stderr.strip()))
        facts = {}
        for line in result.stdout.splitlines():
            if "=" in line:
                key, _, value = line.partition("=")
                facts[key] = value
        return facts

    def set_profile(self, profile):
        value = PROFILE_VALUES[profile]
        self.expect(self.rc(profile, "config-set", "xmms", "snap_distance",
                            str(value)),
                    "preference change failed for %s" % profile, profile)
        self.expect(self.rc(profile, "playlist-set",
                            str(self.fixtures / ("changed-%s.wav" % profile))),
                    "playlist change failed for %s" % profile, profile)
        self.wait_config_value(profile, value)
        expected = str(self.fixtures / ("changed-%s.wav" % profile))
        self.expect(self.ctl_out(profile, "playlist-length") == "1"
                    and self.ctl_out(profile, "playlist-file", "0") == expected,
                    "%s playlist is not 1/%s" % (profile, expected), profile)

    def assert_others_untouched(self, profile, others):
        for other in others:
            if other == profile:
                continue
            self.expect(self.rc(other, "is-running"),
                        "%s stopped during %s restart" % (other, profile),
                        other)
            self.expect(self.ctl_out(other, "config-get", "xmms",
                                     "snap_distance")
                        == str(PROFILE_VALUES[other]),
                        "%s preference changed during %s restart"
                        % (other, profile), other)

    def assert_playlist_state(self, profile):
        expected = str(self.fixtures / ("changed-%s.wav" % profile))
        self.expect(self.ctl_out(profile, "playlist-length") == "1"
                    and self.ctl_out(profile, "playlist-file", "0") == expected,
                    "%s playlist is not 1/%s" % (profile, expected), profile)

    def others_alive(self, profiles, during):
        for profile in profiles:
            self.expect(self.rc(profile, "is-running"),
                        "%s stopped during %s" % (profile, during), profile)

    def fresh_profile_state(self, profile):
        length = self.ctl_out(profile, "playlist-length")
        self.expect(length == "0",
                    "fresh %s profile loaded %s old playlist entries"
                    % (profile, length), profile)
        fresh = self.ctl(profile, "config-get", "xmms",
                         "snap_distance").stdout.strip()
        self.expect(fresh != str(PROFILE_VALUES[profile]),
                    "fresh %s profile retained the old preference" % profile,
                    profile)

    def reset_env(self, home):
        return dict(os.environ, HOME=str(home), TMPDIR=str(self.runner_tmp),
                    XDG_DATA_HOME=str(self.xdg_data),
                    XDG_CACHE_HOME=str(self.xdg_cache))

    def assert_reset_refusal(self, profile, wt, home):
        result = self.run_tool(["sh", "tools/dev-just.sh", "reset-mcp"], wt,
                               self.reset_env(home))
        self.expect(result.returncode != 0,
                    "MCP reset succeeded while %s inspection player was "
                    "active" % profile)
        self.expect("active" in result.stdout + result.stderr,
                    "active %s reset refusal lacked an active diagnostic"
                    % profile)
        self.wait_config_value(profile, PROFILE_VALUES[profile])
        self.assert_playlist_state(profile)

    def assert_reset_success(self, profile, wt, home, second=False):
        label = "second worktree MCP reset" if second else "MCP reset"
        result = self.run_tool(["sh", "tools/dev-just.sh", "reset-mcp"], wt,
                               self.reset_env(home))
        self.expect(result.returncode == 0, "%s failed" % label)
        self.expect("reset" in result.stdout + result.stderr,
                    "%s printed no confirmation" % label)
        user = self.users[profile]
        self.expect(not (user / "config").exists()
                    and not (user / "xmms.m3u").exists(),
                    "%s left old settings or playlist behind" % label)

    def cleanup_players(self):
        for proc in list(self.pids.values()):
            if proc.poll() is None:
                try:
                    proc.terminate()
                except OSError:
                    pass
        time.sleep(0.2)
        for proc in list(self.pids.values()):
            if proc.poll() is None:
                try:
                    proc.kill()
                except OSError:
                    pass

    def teardown(self):
        self.cleanup_players()
        if self.temp_build_link:
            try:
                os.unlink(self.temp_build_link)
            except OSError:
                pass
        if self.temp_build_dir:
            try:
                os.rmdir(self.temp_build_dir)
            except OSError:
                pass
        shutil.rmtree(self.base, ignore_errors=True)


def resolve_inputs():
    """Fail like the shell when a required registration input is missing."""
    values = {}
    for name in ("XMMS_SOURCE_ROOT", "XMMS_BUILD_ROOT", "XMMS_PROFILE_CLIENT",
                 "XMMS_CLASSIC_BIN"):
        values[name] = os.environ.get(name)
        if not values[name]:
            pytest.fail("%s is not set; the registration must pass it" % name)
    if not shutil.which("git"):
        pytest.skip("git is not available")
    if not os.environ.get("DISPLAY"):
        pytest.fail("DISPLAY is not set; run through the test runner with --xvfb")
    xmms_bin = Path(values["XMMS_CLASSIC_BIN"]).resolve()
    client = Path(values["XMMS_PROFILE_CLIENT"]).resolve()
    if not os.access(xmms_bin, os.X_OK):
        pytest.fail("missing built player %s" % xmms_bin)
    if not os.access(client, os.X_OK):
        pytest.fail("missing profile client %s" % client)
    return values, xmms_bin, client


def setup_scenario(base):
    """Build the scenario or fail fast, like the shell's setup phase."""
    values, xmms_bin, client = resolve_inputs()
    source_root = Path(values["XMMS_SOURCE_ROOT"]).resolve()
    build_root = Path(values["XMMS_BUILD_ROOT"]).resolve()
    if not source_root.exists():
        pytest.fail("XMMS_SOURCE_ROOT %s does not exist" % source_root)
    s = Scenario(base, source_root)
    s.xmms_bin = str(xmms_bin)
    s.lib_dir = build_root / "libxmms"
    s.client = str(client)
    s.makedirs(s.logs, s.fixtures, s.xdg_data, s.xdg_cache, s.fakebin,
               s.base / "r/i", s.base / "r/a", s.base / "r/b",
               s.base / "r/m", s.base / "r/m2", s.base / "r/t",
               s.base / "r/d", s.base / "ha", s.base / "hb", s.base / "hm",
               s.base / "hm2", s.base / "sentinel/home/.xmms",
               s.base / "sentinel/tmp")
    try:
        _build_scenario(s, source_root, build_root)
    except Exception:
        sys.stderr.write(s.log_tails())
        raise
    return s


def _build_scenario(s, source_root, build_root):
    sentinel = s.base / "sentinel"
    (sentinel / "home" / ".xmms" / "config").write_text("sentinel config\n")
    (sentinel / "home" / ".xmms" / "xmms.m3u").write_text("sentinel playlist\n")
    (sentinel / "tmp" / ("xmms_%s.0" % s.user_name)).write_text(
        "sentinel socket\n")
    s.sentinel_before = snapshot_tree(sentinel)
    s.alsa = s.base / "alsa-null.conf"
    s.alsa.write_text(ALSA_TEXT)
    silent_wav(s.fixtures / "seed.wav")
    for name in ("installed", "wt_a", "wt_b", "mcp", "mcp_b", "test", "direct"):
        silent_wav(s.fixtures / ("changed-%s.wav" % name))
    for tool, body in (("meson", "#!/bin/sh\nexit 0\n"),
                       ("ninja", "#!/bin/sh\nprintf '1.13.2\\n'\n")):
        (s.fakebin / tool).write_text(body)
        os.chmod(s.fakebin / tool, 0o755)

    repo = s.base / "repo"
    repo.mkdir()
    subprocess.run(["git", "init", "-q", "-b", "main", str(repo)], check=True)
    shutil.copy(str(source_root / "Justfile"), str(repo / "Justfile"))
    (repo / "tools").symlink_to(source_root / "tools")
    subprocess.run(["git", "-C", str(repo), "add", "Justfile", "tools"],
                   check=True)
    subprocess.run(["git", "-C", str(repo), "-c", "user.name=Test",
                    "-c", "user.email=test@example.com", "commit",
                    "-q", "-m", "initial"], check=True)
    wt_a = s.base / "wt a"
    wt_b = s.base / "wt b"
    for branch, wt in (("profile-a", wt_a), ("profile-b", wt_b)):
        subprocess.run(["git", "-C", str(repo), "worktree", "add", "-q",
                        "-b", branch, str(wt)], check=True)
        staged = wt / "build" / "debug" / "xmms"
        staged.mkdir(parents=True)
        shutil.copy(s.xmms_bin, str(staged / "xmms-classic"))
        os.chmod(staged / "xmms-classic", 0o755)
        (wt / "build" / "debug" / "config.h").write_text(
            "/* #undef HAVE_GTK_MCP */\n")
        (wt / "build" / "debug" / "build.ninja").write_text("")
    s.wt_a = wt_a
    s.wt_b = wt_b

    s.stage_bin = s.base / "install" / "bin" / "xmms-classic"
    s.stage_bin.parent.mkdir(parents=True)
    shutil.copy(s.xmms_bin, str(s.stage_bin))
    os.chmod(s.stage_bin, 0o755)
    s.installed_home = s.base / "i/home"
    s.installed_tmp = s.base / "i/t"
    s.test_user = s.runner_home / ".xmms"
    s.test_tmp = s.runner_tmp
    s.makedirs(s.installed_home / ".xmms", s.installed_tmp, s.test_user)

    facts_a = s.worktree_profile(wt_a, s.runner_home, s.runner_tmp, "ensure")
    facts_b = s.worktree_profile(wt_b, s.runner_home, s.runner_tmp, "ensure")
    mcp_a = s.worktree_profile(wt_a, s.runner_home, s.runner_tmp, "mcp-ensure")
    mcp_b = s.worktree_profile(wt_b, s.runner_home, s.runner_tmp, "mcp-ensure")
    s.wt_a_id = facts_a["id"]
    s.wt_b_id = facts_b["id"]
    s.users = {"installed": s.installed_home / ".xmms", "test": s.test_user,
               "wt_a": Path(facts_a["user_dir"]),
               "wt_b": Path(facts_b["user_dir"]),
               "mcp": Path(mcp_a["user_dir"]), "mcp_b": Path(mcp_b["user_dir"])}
    s.tmps = {"installed": s.installed_tmp, "test": s.test_tmp,
              "wt_a": Path(facts_a["tmp_dir"]),
              "wt_b": Path(facts_b["tmp_dir"]),
              "mcp": Path(mcp_a["tmp_dir"]), "mcp_b": Path(mcp_b["tmp_dir"])}
    s.homes = {"installed": s.installed_home, "wt_a": s.base / "ha",
               "wt_b": s.base / "hb", "mcp": s.base / "hm",
               "mcp_b": s.base / "hm2", "test": s.runner_home}
    s.mcp_profile_dir = Path(mcp_a["mcp_dir"])
    s.mcp_b_profile_dir = Path(mcp_b["mcp_dir"])
    s.expect(bool(s.wt_a_id) and s.wt_a_id != s.wt_b_id
             and s.users["mcp"] != s.users["mcp_b"]
             and s.tmps["mcp"] != s.tmps["mcp_b"]
             and s.mcp_profile_dir != s.mcp_b_profile_dir,
             "disposable worktrees received the same profile ID or MCP paths")
    for profile in ("wt_a", "wt_b", "mcp", "mcp_b", "installed", "test"):
        s.write_profile_files(s.users[profile])

    s.mcp_prefix = _detect_mcp_prefix()
    s.mcp_bin = s.xmms_bin
    s.mcp_ld = str(s.lib_dir)
    mcp_build = build_root.parent / "mcp"
    if s.mcp_prefix and os.access(mcp_build / "xmms" / "xmms-classic", os.X_OK):
        try:
            header = (mcp_build / "config.h").read_text(errors="replace")
        except OSError:
            header = ""
        if "#define HAVE_GTK_MCP 1" in header:
            s.mcp_enabled = True
            s.mcp_bin = str(mcp_build / "xmms" / "xmms-classic")
            s.mcp_ld = "%s/lib:%s" % (s.mcp_prefix, s.lib_dir)
            for wt in (wt_a, wt_b):
                staged = wt / "build" / "mcp" / "xmms"
                staged.mkdir(parents=True)
                shutil.copy(s.mcp_bin, str(staged / "xmms-classic"))
                os.chmod(staged / "xmms-classic", 0o755)
                (wt / "build" / "mcp" / "config.h").write_text(
                    "#define HAVE_GTK_MCP 1\n")
                (wt / "build" / "mcp" / "build.ninja").write_text("")


def _pkg_config(*args):
    return subprocess.run(["pkg-config"] + list(args), capture_output=True,
                          text=True, check=False)


def _detect_mcp_prefix():
    explicit = os.environ.get("XMMS_GTK_MCP_PREFIX")
    if (explicit
            and Path(explicit, "include", "gtk-mcp-agent.h").is_file()
            and Path(explicit, "lib", "libgtk_mcp_agent_capi.so").exists()):
        return explicit
    if shutil.which("pkg-config") and \
            _pkg_config("--exists", "gtk-mcp-agent >= 0.3.1").returncode == 0:
        prefix = _pkg_config("--variable=prefix", "gtk-mcp-agent").stdout.strip()
        libdir = _pkg_config("--variable=libdir", "gtk-mcp-agent").stdout.strip()
        if (prefix
                and Path(prefix, "include", "gtk-mcp-agent.h").is_file()
                and Path(libdir, "libgtk_mcp_agent_capi.so").exists()):
            return prefix
    return ""


@pytest.fixture(scope="module")
def coexistence():
    base = Path(tempfile.mkdtemp(
        prefix="p.", dir=os.environ.get("TMPDIR") or "/tmp"))
    scenario = setup_scenario(base)
    yield scenario
    scenario.teardown()


def test_launch(coexistence):
    s = coexistence
    s.launch_installed()
    s.launch_worktree("wt_a", s.wt_a, s.base / "ha", s.base / "r/a")
    s.launch_worktree("wt_b", s.wt_b, s.base / "hb", s.base / "r/b")
    s.launch_mcp("mcp", s.wt_a, s.users["mcp"], s.tmps["mcp"],
                 s.base / "hm", s.base / "r/m")
    s.launch_mcp("mcp_b", s.wt_b, s.users["mcp_b"], s.tmps["mcp_b"],
                 s.base / "hm2", s.base / "r/m2")
    s.launch_test_profile()
    for profile in LAUNCH_PROFILES:
        s.wait_running(profile)
    for profile in LAUNCH_PROFILES:
        s.expect(s.alive(profile), "%s player is not alive" % profile, profile)
    s.check_exe("installed", s.stage_bin)
    s.check_exe("wt_a", s.wt_a / "build/debug/xmms/xmms-classic")
    s.check_exe("wt_b", s.wt_b / "build/debug/xmms/xmms-classic")
    if s.mcp_enabled:
        s.check_exe("mcp", s.wt_a / "build/mcp/xmms/xmms-classic")
        s.check_exe("mcp_b", s.wt_b / "build/mcp/xmms/xmms-classic")
        for profile in ("mcp", "mcp_b"):
            s.expect(loads_agent(s.pids[profile].pid),
                     "MCP-enabled player %s did not load the gtk-mcp agent "
                     "library" % profile, profile)
    s.check_exe("test", s.xmms_bin)
    for profile in LAUNCH_PROFILES:
        s.assert_socket(profile)
    if not s.mcp_enabled:
        s.expect(s.alive("mcp") and s.alive("mcp_b"),
                 "MCP inspection players are not alive", "mcp")


def test_isolation(coexistence):
    s = coexistence
    for profile in LAUNCH_PROFILES:
        s.set_profile(profile)
    s.expect(s.tmps["installed"] != s.tmps["wt_a"]
             and s.tmps["wt_a"] != s.tmps["wt_b"]
             and s.tmps["wt_b"] != s.tmps["mcp"]
             and s.tmps["mcp"] != s.tmps["test"],
             "profiles shared a control socket directory")
    s.expect(s.ctl_out("installed", "playlist-file", "0")
             != s.ctl_out("wt_a", "playlist-file", "0"),
             "distinct profiles reported the same playlist file", "installed")
    s.expect(s.ctl_out("installed", "config-get", "xmms", "snap_distance")
             != s.ctl_out("wt_a", "config-get", "xmms", "snap_distance"),
             "distinct profiles reported the same preference", "installed")


def test_socket_isolation(coexistence):
    s = coexistence
    cross = s.ctl("installed", "config-get", "xmms", "snap_distance",
                  tmp=s.tmps["wt_a"]).stdout.strip()
    s.expect(cross == str(PROFILE_VALUES["wt_a"]),
             "socket routing did not follow TMPDIR independently of "
             "XMMS_USER_DIR (got '%s')" % cross)
    cross = s.ctl("wt_b", "config-get", "xmms", "snap_distance",
                  home=s.wt_b, tmp=s.tmps["installed"]).stdout.strip()
    s.expect(cross == str(PROFILE_VALUES["installed"]),
             "installed settings directory changed control-socket routing "
             "(got '%s')" % cross)
    wrong_tmp = s.base / "wrong-tmp"
    wrong_tmp.mkdir()
    s.expect(not s.rc("installed", "is-running", tmp=wrong_tmp,
                      home=s.runner_home, user=s.users["installed"]),
             "a control client with an unrelated TMPDIR reached a player")
    for profile in ("installed", "wt_b"):
        s.expect(s.rc(profile, "play"), "play command failed for %s" % profile,
                 profile)
        s.wait_state(profile, "is-playing")
        for other in LAUNCH_PROFILES:
            if other != profile:
                s.expect(not s.rc(other, "is-playing"),
                         "play command for %s affected %s" % (profile, other),
                         other)
        s.expect(s.rc(profile, "stop"), "stop command failed for %s" % profile,
                 profile)
        s.wait_state(profile, "is-playing", want=False)


def test_restart(coexistence):
    s = coexistence
    mcp_launch = {"mcp": (s.wt_a, s.base / "hm", s.base / "r/m"),
                  "mcp_b": (s.wt_b, s.base / "hm2", s.base / "r/m2")}
    s.quit_player("wt_a")
    s.wait_file_contains(s.users["wt_a"] / "config",
                         "snap_distance=%s" % PROFILE_VALUES["wt_a"], "wt_a")
    s.wait_file_contains(s.users["wt_a"] / "xmms.m3u", "changed-wt_a.wav",
                         "wt_a")
    s.assert_others_untouched("wt_a", LAUNCH_PROFILES)
    s.launch_worktree("wt_a", s.wt_a, s.base / "ha", s.base / "r/a")
    s.wait_running("wt_a")
    s.wait_config_value("wt_a", PROFILE_VALUES["wt_a"])
    s.assert_playlist_state("wt_a")
    s.assert_others_untouched("wt_a", LAUNCH_PROFILES)
    for profile in ("mcp", "mcp_b"):
        user = s.users[profile]
        wt, home, runtime = mcp_launch[profile]
        s.quit_player(profile)
        s.wait_file_contains(user / "config",
                             "snap_distance=%s" % PROFILE_VALUES[profile],
                             profile)
        s.wait_file_contains(user / "xmms.m3u", "changed-%s.wav" % profile,
                             profile)
        s.assert_others_untouched(profile, LAUNCH_PROFILES)
        s.launch_mcp(profile, wt, user, s.tmps[profile], home, runtime)
        s.wait_running(profile)
        s.wait_config_value(profile, PROFILE_VALUES[profile])
        s.assert_playlist_state(profile)
    s.others_alive(("installed", "wt_a", "wt_b", "test"), "MCP relaunch")


def test_mcp_reset(coexistence):
    s = coexistence
    reset_home = {"mcp": s.base / "ha", "mcp_b": s.base / "hb"}
    reset_wt = {"mcp": s.wt_a, "mcp_b": s.wt_b}
    for profile in ("mcp", "mcp_b"):
        s.assert_reset_refusal(profile, reset_wt[profile],
                               reset_home[profile])
    s.others_alive(("installed", "wt_a", "wt_b", "test"), "refused MCP reset")
    s.quit_player("mcp")
    s.assert_reset_success("mcp", s.wt_a, s.base / "ha")
    s.others_alive(("installed", "wt_a", "wt_b", "mcp_b", "test"), "MCP reset")
    s.wait_config_value("mcp_b", PROFILE_VALUES["mcp_b"])
    s.assert_playlist_state("mcp_b")
    s.launch_mcp("mcp", s.wt_a, s.users["mcp"], s.tmps["mcp"],
                 s.base / "hm", s.base / "r/m")
    s.wait_running("mcp")
    s.fresh_profile_state("mcp")
    for profile in ("installed", "wt_a", "wt_b", "mcp_b", "test"):
        s.expect(s.ctl_out(profile, "config-get", "xmms", "snap_distance")
                 == str(PROFILE_VALUES[profile]),
                 "%s preference changed during wt_a MCP reset" % profile,
                 profile)
    s.quit_player("mcp_b")
    s.assert_reset_success("mcp_b", s.wt_b, s.base / "hb", second=True)
    s.others_alive(("installed", "wt_a", "wt_b", "mcp", "test"),
                   "wt_b MCP reset")
    s.launch_mcp("mcp_b", s.wt_b, s.users["mcp_b"], s.tmps["mcp_b"],
                 s.base / "hm2", s.base / "r/m2")
    s.wait_running("mcp_b")
    s.fresh_profile_state("mcp_b")
    for profile in ("installed", "wt_a", "wt_b", "test"):
        s.expect(s.ctl_out(profile, "config-get", "xmms", "snap_distance")
                 == str(PROFILE_VALUES[profile]),
                 "%s preference changed during wt_b MCP reset" % profile,
                 profile)


def test_isolation_failure(coexistence):
    s = coexistence
    broken_data = s.base / "broken-data"
    broken_data.write_text("")
    env = s.tool_env(s.base / "sentinel/home", s.tmps["installed"], {
        "XDG_RUNTIME_DIR": str(s.base / "r/i"),
        "XDG_DATA_HOME": str(broken_data),
        "XDG_CACHE_HOME": str(s.xdg_cache),
        "PATH": s.fake_path(), "DISPLAY": s.display, "GDK_BACKEND": "x11",
        "GSK_RENDERER": "cairo", "GTK_USE_PORTAL": "0",
        "GDK_DEBUG": "no-portals", "LIBGL_ALWAYS_SOFTWARE": "1",
        "ALSA_CONFIG_PATH": str(s.alsa),
        "LD_LIBRARY_PATH": str(s.lib_dir),
    })
    result = s.run_tool(["sh", "tools/dev-just.sh", "run", "--quit"],
                        s.wt_b, env)
    s.expect(result.returncode != 0,
             "broken profile root did not stop the wrapper launch")
    output = result.stdout + result.stderr
    s.expect("cannot create profile directories" in output
             or "cannot establish" in output,
             "broken profile launch lacked an isolation diagnostic")
    s.expect(s.rc("installed", "is-running"),
             "failed isolation launch reached the active installed player")
    s.expect(s.ctl_out("installed", "config-get", "xmms", "snap_distance")
             == str(PROFILE_VALUES["installed"]),
             "failed isolation launch changed the active installed player")
    s.expect(snapshot_tree(s.base / "sentinel") == s.sentinel_before,
             "failed isolation launch modified the sentinel profile")


def test_direct_vs_wrapper(coexistence):
    s = coexistence
    if not (s.source_root / ".git").exists():
        pytest.skip("source is not a Git worktree")
    wrapper_profile = _select_wrapper_profile(s)
    s.expect(wrapper_profile,
             "cannot prepare a build profile symlink for the direct/launcher "
             "check")
    direct_home = s.base / "dh"
    s.direct_data = s.base / "dd"
    direct_inherited_tmp = s.base / "dt"
    s.makedirs(direct_home / ".xmms", s.direct_data, s.base / "dc",
               direct_inherited_tmp, s.base / "ds")
    (direct_home / ".xmms" / "config").write_text("sentinel config\n")
    (direct_home / ".xmms" / "xmms.m3u").write_text("sentinel playlist\n")
    socket_file = direct_inherited_tmp / ("xmms_%s.0" % s.user_name)
    socket_file.write_text("sentinel socket\n")
    direct_sentinel = snapshot_tree(direct_home)
    # Resolve the direct profile the way its launch will: XDG_DATA_HOME and
    # XDG_CACHE_HOME point at the direct profile's own directories, so the
    # client and the player agree on the worktree profile's tmp socket dir.
    result = s.run_tool(
        ["sh", "tools/worktree-profile.sh", "ensure"], s.source_root,
        s.tool_env(direct_home, direct_inherited_tmp, extra={
            "XDG_DATA_HOME": str(s.base / "dd"),
            "XDG_CACHE_HOME": str(s.base / "dc"),
        }), 120)
    s.expect(result.returncode == 0,
             "worktree-profile.sh ensure failed for direct: %s"
             % result.stderr.strip())
    facts = {}
    for line in result.stdout.splitlines():
        if "=" in line:
            key, _, value = line.partition("=")
            facts[key] = value
    direct_user = Path(facts["user_dir"])
    s.write_profile_files(direct_user)
    s.homes["direct"] = direct_home
    s.users["direct"] = direct_user
    s.tmps["direct"] = Path(facts["tmp_dir"])

    def launch_direct(wrapper=False):
        extra = {"PATH": s.fake_path(), "XDG_DATA_HOME": str(s.direct_data),
                 "XDG_CACHE_HOME": str(s.base / "dc")}
        if wrapper:
            extra["XMMS_CCACHE"] = "0"
            extra["XMMS_SCHED_DIR"] = str(s.base / "ds")
        env = s.gui_env(direct_home, direct_inherited_tmp, s.base / "r/d",
                        unset=("XMMS_TEST_ISOLATION", "XDG_CONFIG_HOME",
                               "XDG_STATE_HOME"), extra=extra)
        argv = (["sh", "tools/dev-just.sh", "run", wrapper_profile]
                if wrapper else [s.xmms_bin])
        s.spawn("direct", argv, s.source_root, env)

    launch_direct()
    s.wait_running("direct")
    s.check_exe("direct", s.xmms_bin)
    s.set_profile("direct")
    s.quit_player("direct")
    s.wait_file_contains(direct_user / "config",
                         "snap_distance=%s" % PROFILE_VALUES["direct"],
                         "direct")
    s.wait_file_contains(direct_user / "xmms.m3u", "changed-direct.wav",
                         "direct")
    launch_direct(wrapper=True)
    s.wait_running("direct")
    s.wait_config_value("direct", PROFILE_VALUES["direct"])
    s.assert_playlist_state("direct")
    s.expect(s.rc("direct", "config-set", "xmms", "snap_distance", "67"),
             "launcher preference change failed", "direct")
    s.wait_config_value("direct", 67)
    s.quit_player("direct")
    s.wait_file_contains(direct_user / "config", "snap_distance=67", "direct")
    launch_direct()
    s.wait_running("direct")
    s.wait_config_value("direct", 67)
    s.assert_playlist_state("direct")
    s.quit_player("direct")
    profiles_root = s.direct_data / "xmms-classic/worktree-profiles"
    count = len([d for d in profiles_root.iterdir() if d.is_dir()]) \
        if profiles_root.exists() else 0
    s.expect(count == 1,
             "direct and launcher starts used %s worktree profiles" % count,
             "direct")
    s.expect(snapshot_tree(direct_home) == direct_sentinel
             and socket_file.is_file()
             and socket_file.read_text() == "sentinel socket\n",
             "direct or launcher start modified the sentinel profile or "
             "socket", "direct")


def _select_wrapper_profile(s):
    build_root = Path(os.environ["XMMS_BUILD_ROOT"]).resolve()
    build_parent = s.source_root / "build"
    known = ("debug", "release", "debugoptimized", "asan", "ubsan", "tsan",
             "coverage", "ci")
    order = ("debug", "release", "ci", "coverage", "asan", "ubsan", "tsan",
             "debugoptimized")
    if build_root.name in known and build_root.parent == build_parent:
        return build_root.name
    for name in order:
        candidate = build_parent / name
        if candidate.exists():
            continue
        try:
            if not build_parent.is_dir():
                build_parent.mkdir(parents=True)
                s.temp_build_dir = build_parent
            os.symlink(build_root, candidate)
            s.temp_build_link = candidate
            return name
        except OSError:
            return None
    return None


def test_cleanup(coexistence):
    s = coexistence
    for profile in ("installed", "wt_b", "mcp", "mcp_b", "test", "wt_a"):
        s.quit_player(profile)
    for profile in LAUNCH_PROFILES:
        s.expect(not s.rc(profile, "is-running"),
                 "%s still responds after quit" % profile, profile)
    for profile in ("installed", "wt_a", "wt_b", "test"):
        user = s.users[profile]
        s.wait_file_contains(user / "config",
                             "snap_distance=%s" % PROFILE_VALUES[profile],
                             profile)
        s.wait_file_contains(user / "xmms.m3u", "changed-%s.wav" % profile,
                             profile)
        for other in LAUNCH_PROFILES:
            if other == profile:
                continue
            try:
                config = (user / "config").read_text()
                playlist = (user / "xmms.m3u").read_text()
            except OSError:
                continue
            s.expect("snap_distance=%s" % PROFILE_VALUES[other] not in config,
                     "%s config contained %s preference" % (profile, other),
                     profile)
            if other != "mcp":
                s.expect("changed-%s.wav" % other not in playlist,
                         "%s playlist contained %s entry" % (profile, other),
                         profile)
    for profile in ("mcp", "mcp_b"):
        user = s.users[profile]
        for name, text, verdict in (
                ("config", "snap_distance=%s" % PROFILE_VALUES[profile],
                 "reset %s profile regained its old preference" % profile),
                ("xmms.m3u", "changed-%s.wav" % profile,
                 "reset %s profile regained its old playlist" % profile)):
            try:
                content = (user / name).read_text()
            except OSError:
                content = ""
            s.expect(text not in content, verdict, profile)
    s.expect(snapshot_tree(s.base / "sentinel") == s.sentinel_before,
             "sentinel profile changed during the scenario")
    for name, wt, profile_id in (("wt_a", s.wt_a, s.wt_a_id),
                                 ("wt_b", s.wt_b, s.wt_b_id)):
        env = dict(os.environ, XDG_DATA_HOME=str(s.xdg_data),
                   XDG_CACHE_HOME=str(s.xdg_cache), HOME=str(s.runner_home))
        result = s.run_tool(
            ["sh", "tools/worktree-profile.sh", "delete", profile_id],
            wt, env, 120)
        s.expect(result.returncode == 0,
                 "could not delete %s profile: %s" % (name,
                                                      result.stderr.strip()))
        s.expect(not (s.xdg_data / "xmms-classic/worktree-profiles"
                      / profile_id).exists(),
                 "%s profile directory was not removed" % name)
        s.expect(not (s.xdg_cache / "xmms-classic/worktree-profiles"
                      / profile_id).exists(),
                 "%s profile cache was not removed" % name)
    for directory in (s.mcp_profile_dir, s.mcp_b_profile_dir):
        s.expect(not directory.exists(),
                 "MCP profile directory remained after worktree profile "
                 "deletion")
