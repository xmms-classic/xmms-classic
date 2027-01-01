"""Direct-launch worktree profile contract cases (xmms-classic-tzkp.3.4).

Replaces the retired shell worktree-profile phase: a direct
uninstalled launch resolves the same worktree profile as `just run`
before reading settings or opening the control socket, a simulated
installation keeps the default profile, and a broken profile stops before
touching a sentinel profile or its player socket.

TAP paths: /profile/launch/direct, /profile/launch/symlink,
/profile/launch/config/override, /profile/launch/user/dir/override,
/profile/launch/installed and /profile/launch/broken/isolation.
"""
import os
import pwd
import shutil
import subprocess
from pathlib import Path

import pytest


def classic_binary():
    path = os.environ.get("XMMS_CLASSIC_BIN")
    if not path:
        pytest.fail("XMMS_CLASSIC_BIN is not set; registration must pass it")
    return path


@pytest.fixture
def profile_world(tmp_path):
    source = os.environ.get("XMMS_SOURCE_ROOT")
    helper = Path(source) / "tools" / "worktree-profile.sh" if source else None
    if not helper or not helper.is_file():
        pytest.skip("worktree profile helper unavailable outside a worktree")
    base = tmp_path / "profile-contract"
    sentinel_home = base / "sentinel-home"
    sentinel_tmp = base / "sentinel-tmp"
    (sentinel_home / ".xmms").mkdir(parents=True)
    sentinel_tmp.mkdir(parents=True)
    config = sentinel_home / ".xmms" / "config"
    playlist = sentinel_home / ".xmms" / "xmms.m3u"
    config.write_text("sentinel config\n")
    playlist.write_text("sentinel playlist\n")
    world = {
        "source": Path(source),
        "base": base,
        "sentinel_home": sentinel_home,
        "sentinel_tmp": sentinel_tmp,
        "config": config,
        "playlist": playlist,
        "cache": base / "cache",
        "sentinel": _snapshot(config, playlist),
    }
    yield world
    assert _snapshot(config, playlist) == world["sentinel"], (
        "sentinel profile files stay untouched"
    )


def _snapshot(*paths):
    return {str(path): Path(path).read_bytes() for path in paths if path.exists()}


def run_player(args, data_home, cache_home, home, tmp_dir, binary=None,
               **changes):
    env = dict(os.environ)
    for name in ("XMMS_TEST_ISOLATION", "XMMS_USER_DIR", "XMMS_CONFIG",
                 "XMMS_SOCKET_ABSTRACT"):
        env.pop(name, None)
    env["HOME"] = str(home)
    env["TMPDIR"] = str(tmp_dir)
    env["XDG_DATA_HOME"] = str(data_home)
    env["XDG_CACHE_HOME"] = str(cache_home)
    for name, value in changes.items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = value
    return subprocess.run(
        [binary or classic_binary()] + args,
        capture_output=True, text=True, timeout=60, env=env, check=False,
    )


def require_git_worktree(source):
    if not (Path(source) / ".git").exists():
        pytest.skip("source is not a Git worktree")


def worktree_profile_id(source, data_home, cache_home):
    result = subprocess.run(
        ["sh", "tools/worktree-profile.sh", "ensure"],
        cwd=str(source),
        capture_output=True, text=True, timeout=60,
        env=dict(os.environ, XDG_DATA_HOME=str(data_home),
                 XDG_CACHE_HOME=str(cache_home)),
        check=False,
    )
    assert result.returncode == 0, result.stderr
    for line in result.stdout.splitlines():
        if line.startswith("id="):
            return line[3:].strip()
    pytest.fail("worktree-profile.sh ensure printed no id")


def assert_profile_resolved(data_home, expected_id):
    profile = Path(data_home) / "xmms-classic" / "worktree-profiles" / expected_id
    assert (profile / "user").is_dir(), "worktree profile user dir created"
    assert (profile / "tmp").is_dir(), "worktree profile tmp dir created"


def version_ok(result):
    assert result.returncode == 0, result.stderr
    assert result.stdout.startswith("xmms-classic "), "version banner on stdout"


def test_direct(tmp_path, profile_world):
    require_git_worktree(profile_world["source"])
    data = profile_world["base"] / "data"
    expected_id = worktree_profile_id(profile_world["source"], data,
                                      profile_world["cache"])
    shutil.rmtree(data)
    result = run_player(
        ["--version"], data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["sentinel_tmp"],
        XMMS_SOCKET_ABSTRACT="1",
    )
    version_ok(result)
    assert expected_id, "worktree profile id resolved"
    assert_profile_resolved(data, expected_id)


def test_symlink(tmp_path, profile_world):
    require_git_worktree(profile_world["source"])
    data = profile_world["base"] / "link-data"
    expected_id = worktree_profile_id(profile_world["source"], data,
                                      profile_world["cache"])
    link_dir = tmp_path / "link dir"
    link_dir.mkdir()
    link = link_dir / "xmms-classic"
    link.symlink_to(classic_binary())
    shutil.rmtree(data)
    result = run_player(
        ["--version"], data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["sentinel_tmp"],
        binary=str(link),
    )
    version_ok(result)
    assert_profile_resolved(data, expected_id)


def test_config_override(tmp_path, profile_world):
    require_git_worktree(profile_world["source"])
    data = profile_world["base"] / "config-data"
    sentinel_config = profile_world["base"] / "sentinel-config"
    sentinel_config.write_text("sentinel config override\n")
    before = _snapshot(sentinel_config, profile_world["config"],
                       profile_world["playlist"])
    expected_id = worktree_profile_id(profile_world["source"], data,
                                      profile_world["cache"])
    shutil.rmtree(data)
    result = run_player(
        ["--version"], data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["sentinel_tmp"],
        XMMS_SOCKET_ABSTRACT=None, XMMS_CONFIG=str(sentinel_config),
    )
    version_ok(result)
    assert_profile_resolved(data, expected_id)
    assert _snapshot(sentinel_config, profile_world["config"],
                     profile_world["playlist"]) == before, (
        "XMMS_CONFIG does not skip worktree settings or touch files"
    )


def test_user_dir_override(tmp_path, profile_world):
    require_git_worktree(profile_world["source"])
    data = profile_world["base"] / "override-data"
    expected_id = worktree_profile_id(profile_world["source"], data,
                                      profile_world["cache"])
    shutil.rmtree(data)
    result = run_player(
        ["--version"], data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["sentinel_tmp"],
        XMMS_TEST_ISOLATION=None, XMMS_CONFIG=None, XMMS_SOCKET_ABSTRACT=None,
        XMMS_USER_DIR=str(profile_world["sentinel_home"] / ".xmms"),
    )
    version_ok(result)
    assert_profile_resolved(data, expected_id)


def test_installed(tmp_path, profile_world):
    stage = profile_world["base"] / "stage" / "bin"
    stage.mkdir(parents=True)
    shutil.copy(classic_binary(), stage / "xmms-classic")
    data = profile_world["base"] / "install-data"
    build_root = os.environ.get("XMMS_BUILD_ROOT")
    result = run_player(
        ["--version"], data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["base"] / "install-tmp",
        binary=str(stage / "xmms-classic"),
        XMMS_CONFIG=None, XMMS_SOCKET_ABSTRACT=None,
        LD_LIBRARY_PATH=os.pathsep.join(
            [str(Path(build_root) / "libxmms")] if build_root else []),
    )
    version_ok(result)
    assert not (Path(data) / "xmms-classic" / "worktree-profiles").exists(), (
        "simulated installation retains the default profile"
    )


def test_broken_isolation(tmp_path, profile_world):
    require_git_worktree(profile_world["source"])
    broken_data = profile_world["base"] / "broken-data"
    broken_data.write_text("")
    user = pwd.getpwuid(os.getuid()).pw_name
    sentinel_socket = profile_world["sentinel_tmp"] / ("xmms_%s.0" % user)
    sentinel_socket.write_text("sentinel socket\n")
    result = run_player(
        ["--quit"], broken_data, profile_world["cache"],
        profile_world["sentinel_home"], profile_world["sentinel_tmp"],
    )
    assert result.returncode != 0, "broken profile refuses to continue"
    assert "worktree profile" in result.stderr, "failure names the profile"
    assert sentinel_socket.read_text() == "sentinel socket\n", (
        "sentinel player socket stays untouched"
    )
