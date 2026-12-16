# Handoff: strict-snap runtime fixes

Date: 2026-12-15
Baseline: `main` at `c1f59a9` (PRs #88 and #89 merged)

## Where the release stands

- The unpublished draft GitHub Release `XMMS Classic 0.1.0` (tag `v0.1.0`)
  points at `c1f59a9`. All assets were rebuilt and verified against
  `SHA256SUMS` in run
  <https://github.com/xmms-classic/xmms-classic/actions/runs/49557587373>.
- The sideloaded snap was tested by the maintainer:
  - audio playback works,
  - internet radio streaming works (the `network` plug is connected),
  - Preferences does **not** work: `xmms-prefs` prints
    `XMMS is not running in session 0.` and no window appears,
  - the Options menu sometimes renders fully black.
- The snap must stay `confinement: strict`. Do not switch to classic
  confinement and do not look for a `--no-sandbox` snap flag: neither exists
  for snaps. `--dangerous` only bypasses the Store signature check during
  local sideloading; it does not disable AppArmor.

## Root cause of the Preferences failure

The strict snap profile only permits **abstract** Unix sockets for the snap's
own processes:

```apparmor
unix (bind, listen) addr="@snap.@{SNAP_INSTANCE_NAME}.**"
unix peer=(label=snap.@{SNAP_INSTANCE_NAME}.*)
```

See `/var/lib/snapd/apparmor/profiles/snap.xmms-classic.xmms-classic`
(around line 343). The `/tmp/** mrwlkix` file rule does **not** grant
`listen()` on a filesystem socket.

Reproduced inside `snap run --shell xmms-classic`:

```text
listen("/tmp/xmms-unix-test.sock")  ->  Operation not permitted
connect("/tmp/xmms_tuunanet.0")     ->  Connection refused  (no listener)
```

XMMS uses a filesystem socket today:

- server: `xmms/controlsocket.c` `setup_ctrlsocket()` builds
  `g_get_tmp_dir()/xmms_<user>.<session>` and `bind()`/`listen()`s it;
- clients: `libxmms/xmmsctrl.c` `connect_session()` builds the same path;
- `xmms/prefs_launch.c` spawns `xmms-prefs --session N`, which calls
  `xmms_remote_is_running(N)` in `prefs/main.c`;
- `xmms/vis_host_lifecycle.c` spawns `xmms-vis --session N` the same way.

Because `listen()` is denied, the socket file exists but nobody accepts, so
every client sees “not running”.

## Required fix

### 1. Shared control-socket address helper

Add one helper used by both the server and every client (a good home is
`libxmms/xmmsctrl.c` plus a declaration in `libxmms/xmmsctrl.h`, or a new
`libxmms/xmmsctrl_socket.c/.h`):

- Default (non-snap): keep the existing filesystem path
  `$TMPDIR/xmms_<user>.<session>` exactly as today, including `unlink()`
  before bind. This preserves `wmxmms`, tests, and existing installs.
- Snap mode: when `XMMS_SOCKET_ABSTRACT=1` is set (exported by the snap
  launcher), use an abstract socket named

  ```text
  snap.<SNAP_INSTANCE_NAME>.xmms_<user>.<session>
  ```

  which matches the allowed `@snap.xmms-classic.**` pattern. In C that means
  `sun_path[0] = '\0'`, copy the name after the NUL, and pass
  `offsetof(struct sockaddr_un, sun_path) + 1 + strlen(name)` as the address
  length. Do **not** `unlink()` abstract sockets.

- Make sure the server, `xmms-prefs`, `xmms-vis`, and `wmxmms` all go through
  the helper. Spawned clients inherit the launcher environment by default
  (`g_spawn_async` with `envp == NULL`).

### 2. Snap launcher

In `snap/snapcraft.yaml`, add to `bin/xmms-launcher` next to the existing
ALSA/Pulse exports:

```sh
export XMMS_SOCKET_ABSTRACT=1
```

Optionally also set `GTK_A11Y=none` here: the snap profile blocks
`/run/user/*/at-spi/bus`, so GTK otherwise prints accessibility-bus warnings
on every launch (the tests already run with `GTK_A11Y=none`).

### 3. Tests and gates

- Add a unit/integration test for the address helper covering both modes
  (filesystem path unchanged; abstract name has the leading NUL and expected
  length). Existing tests that construct the path directly
  (`tests/test-prefsclient.c`, `tests/test-vis-server.c`) should use the
  helper or keep testing the filesystem mode explicitly.
- Update `tools/check-snap.sh` to require the launcher to export
  `XMMS_SOCKET_ABSTRACT=1`.
- Run the full gate: `./configure && make && xvfb-run --auto-servernum make
  check && make lint`, plus `xvfb-run --auto-servernum make distcheck`.
- Build and gate the snap: `make snap && make check-snap`.
- After rebuilding, sideload with
  `sudo snap install --dangerous xmms-classic_<version>_amd64.snap` and verify
  in the running player: Options → Preferences opens the preferences window
  with no “not running” message, and the visualizer client still connects.

## Other snap runtime notes

- **Options menu rendering and theme:** the launcher now exports
  `GSK_RENDERER=cairo` so GTK's default Vulkan renderer cannot flicker or
  paint the menu black under strict confinement. The recipe also requests the
  `gsettings` plug, stages `gsettings-desktop-schemas`,
  `dconf-gsettings-backend`, and `yaru-theme-gtk` (strict snaps cannot see
  host `/usr/share/themes`), compiles the schema and GIO module caches, and
  points the launcher at them. `tools/check-snap.sh` gates all of these.
  Reproduce through the real launcher (`snap run xmms-classic`), not by
  executing `$SNAP/usr/bin/xmms-classic` directly: direct execution skips
  `GDK_PIXBUF_MODULE_FILE` and produced the white-skin/XPM warnings in an
  earlier test.
- **Audio:** already fixed in PR #88. The snap stages the PulseAudio ALSA
  plugin modules, overrides the default PCM/control to `type pulse`, and
  exports `ALSA_PLUGIN_DIR` plus `PULSE_SERVER` for the host
  `/run/user/<uid>/pulse/native` socket allowed by `audio-playback`.
- **Networking:** the recipe already requests `network`, and it is
  auto-connected on classic desktops; keep the gate check that locks both
  `network` and `audio-playback` in `meta/snap.yaml`.

## Publishing flow (confirmed)

1. The release workflow (`.github/workflows/release-linux-packages.yml`)
   builds and gates the `.snap`, attaches it to a draft GitHub Release, and
   never touches the Snap Store.
2. Publishing is the separate manual workflow
   `.github/workflows/snap-publish.yml`: inputs are `tag` and `channel`,
   it verifies the release asset against `SHA256SUMS`, then uploads with
   `canonical/action-publish` and waits for the channel API to serve the
   version.
3. Default channel is `edge`; `beta`, `candidate`, and `stable` are
   deliberate manual choices, and promotion stays a manual store step
   (ADR 0008, not an ADR 0020).
4. The repository secret `SNAPCRAFT_STORE_CREDENTIALS` must be a
   `snapcraft export-login` scoped to **this** snap:

   ```sh
   snapcraft export-login --snaps xmms-classic \
     --acls package_access,package_push,package_update,package_release \
     snap-login.txt
   ```

   (The `exoshelf` credential is a different project and must not be reused.)
5. Strict snaps go through the Store’s automated review; classic confinement
   would require a manual review and is retired for this project.
6. After the socket fix lands: rebuild the draft Release on a new `main`
   commit (delete the unpublished draft/tag, retag, rerun the release
   workflow), sideload-test Preferences, the visualizer, and the Options menu
   (repeated opens plus a light/dark theme toggle), then publish manually.
   The Store listing for `xmms-classic` was still
   private/`resource-not-found` via the
   public API, so make sure the snap is visible in the Snapcraft dashboard
   before the first publish acceptance check.
