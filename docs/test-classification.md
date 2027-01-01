# Test classification and pytest migration batches

Ticket xmms-classic-tzkp.1.2. Every configured test name from
`tests/meson.build` (235 `test()` registrations, joined with
`tests/expected-inventory.json` by name) appears once below with a
classification and a reason. Machine-readable copy:
[test-classification.json](test-classification.json). No test behavior
changed in this ticket.

## Method and check

Classification is joined to the configuration: the target, suites,
policy, timeout and runner flags come from
`meson introspect --tests <builddir>` on a configured build, the suites
and policy from the expected inventory. Re-verify with plain python3,
no uv and no pytest:

```sh
meson introspect --tests build/<profile> > /tmp/tests.json
python3 - <<'EOF'
import json
a={t['name'] for t in json.load(open('/tmp/tests.json'))}
d=json.load(open('docs/test-classification.json'))
b={t['name'] for t in d['tests']}
assert a==b, (a-b, b-a)
print('join ok:', len(b), 'tests', d['summary'])
EOF
```

## Classification rules

- **pytest** — black-box behavior observable through the player CLI or
  process, files, the control socket, the X display, UI workflows or
  generated media.
- **native** — ownership and lifetime, ABI, callbacks, GTK threading,
  real-time clock and backpressure, low-level structures, byte-exact
  pixel or audio checks, sanitizer and Valgrind internals, and the
  build, lint, runner and packaging tooling contracts.
- **split** — black-box parts move to pytest while native assertions
  stay in C.

Native retention criteria:

- Ownership, lifetime and cleanup of core objects and processes.
- Plugin ABI, linkage, registry freezing and protocol framing.
- Callbacks, GTK main-context threading and widget internals.
- Real-time clock, pacing, backpressure and bounded-read workloads.
- Low-level structures, byte-exact pixel and audio expectations.
- Sanitizer and Valgrind internals.
- Build, lint, runner and packaging tooling contracts.

Summary: native 196, pytest 39, split 0, total 235.

## Known verification gaps

- prefs-save slow-apply-close abort: test-prefs-save-local and test-prefs-save-trace are in-process natives; the abort scenario has no passing evidence recorded yet.
- output-pacing required-skip: test-output-pacing carries --require but skips without its device pacing condition; its required result is unproven.
- archive testlog.json: nightly results_path results/testlog.json is not retained by the archive worker, so nightly-only failures cannot be diffed.

## Migration batches (in order)

No migration quota; each batch lands only with its verification steps
green and the replaced native scenarios removed or narrowed in the
same change. Batches 1-4 are pytest moves; batch 5 splits two tests.

### B1: CLI launch and remote enqueue

Rationale: Black-box launch and CLI scenario observable from the spawned player process, its files and the control socket.

Starting files: `tests/pytest/test_cli.py`, `tests/pytest/test_bare_launch.py`, `tests/pytest/test_profile_launch.py`, `tests/pytest/test_remote_enqueue.py`, `tests/pytest/test_profile_coexistence.py`, `tests/pytest/test_two_core_launch.py`, `tests/pytest/test_prefs_launch.py`, `tests/pytest/test_hidpi_startup.py`, `tests/pytest/test_wmxmms_dock.py`. `tests/test-wmxmms-playback` stays native (in-process playback client protocol).

Verify: run the new pytest files directly with
`python3 -m pytest tests/pytest` (no uv), then
`meson test -C build/<profile>` for the retained native selection of
the touched areas, and `sh tools/ci-steps.sh meson-test build/ci full`
before closing the batch.

### B2: Shell-driven window scenarios

Rationale: XTest-driven shell scenario against real spawned windows over Xvfb; user-observable UI workflow; moves to pytest.

Starting files: `tests/test-dock-resnap.*`, `tests/test-window-drag.*`, `tests/test-window-cover-drag.*`, `tests/test-window-positions.*`, `tests/test-window-startup-e2e.*`, `tests/test-window-startup-e2e-representative.*`, `tests/test-window-startup-scale-e2e.*`, `tests/test-window-recovery-e2e.*`, `tests/test-window-recovery-behavior-e2e.*`, `tests/test-window-monitor-recovery-e2e.*`, `tests/test-first-drag-e2e.*`, `tests/test-first-drag-e2e-representative.*`, `tests/test-placement-cancel-e2e.*`, `tests/test-placement-cancel-e2e-representative.*`, `tests/test-coverviewerxp-resize.*`, `tests/test-coverviewerxp-resize-representative.*`, `tests/test-coverviewerxp-snap.*`, `tests/test-coverviewerxp-snap-representative.*`, `tests/test-cvr-default-e2e.*`, `tests/test-cvr-default-layout-e2e.*`, `tests/test-cvr-default-layout-e2e-representative.*`, `tests/test-cvr-upgrade-e2e.*`, `tests/test-enlarge-wm-layout.*`, `tests/test-playlist-snap.*`, `tests/test-scale-layout-restart.*`, `tests/test-scale-manual-match.*`, `tests/test-scale-seams.*`.

Verify: run the new pytest files directly with
`python3 -m pytest tests/pytest` (no uv), then
`meson test -C build/<profile>` for the retained native selection of
the touched areas, and `sh tools/ci-steps.sh meson-test build/ci full`
before closing the batch.

### B3: Menus, dialogs, popups and preferences UI

Rationale: XTest-driven shell scenario against real spawned windows over Xvfb; user-observable UI workflow; moves to pytest.

Starting files: `tests/test-save-dialog.*`, `tests/test-popup-interaction.*`, `tests/test-eq-presets-popup.*`, `tests/test-jtf-search-ui.*`, `tests/test-jtf-search-ui-representative.*`, `tests/test-menu-flyout.*`, `tests/test-menu-flyout-edge.*`, `tests/test-menu-popup.*`, `tests/test-popup-position.*`, `tests/test-keyboard-shortcuts.*`, `tests/test-filebrowser.*`, `tests/test-prefs-preset-live.*` (migrated to `tests/pytest/test_prefs_preset_live.py`), `tests/test-vis-window-keep-awake.*`; `tests/test-prefplugin*`, `tests/test-prefs-general-reload.*` and `tests/test-plugin-config-saves*` reclassified native after source review (in-process widget, callbacks, plugin ABI and byte-exact audio).

Verify: run the new pytest files directly with
`python3 -m pytest tests/pytest` (no uv), then
`meson test -C build/<profile>` for the retained native selection of
the touched areas, and `sh tools/ci-steps.sh meson-test build/ci full`
before closing the batch.

### B4: Media and file-info black-box scenarios

Rationale: Black-box media and file-info scenario through the player process and generated media files; moves to pytest.

Starting files: `tests/test-ffaudio-configure.*`, `tests/test-ffaudio-file-info.*`, `tests/test-ffaudio-ownership.*`, `tests/test-ffaudio-variations.*`, `tests/test-file-info-async.*`, `tests/test-vorbis-fileinfo-async.*` (reclassified native after source review: in-process plugin/GTK/work APIs and byte-exact PCM; no pytest migration).

Verify: run the new pytest files directly with
`python3 -m pytest tests/pytest` (no uv), then
`meson test -C build/<profile>` for the retained native selection of
the touched areas, and `sh tools/ci-steps.sh meson-test build/ci full`
before closing the batch.

### B5: Split follow-ups: keep pixel parity native

Rationale: Split: the spawn-and-interact part moves to pytest; the byte-exact pixel or frame parity assertions stay native in C.

Starting files: `tests/pytest/test_playlist_wheel.py`, `tests/pytest/test_vis_launch.py`; native parity stays in `tests/test-playlist-wheel-parity` (driver `tests/test-playlist-wheel.c`) and `tests/test-vis-launch-parity` (narrowed driver `tests/test-vis-launch.c`).

Verify: run the new pytest files directly with
`python3 -m pytest tests/pytest` (no uv), then
`meson test -C build/<profile>` for the retained native selection of
the touched areas, and `sh tools/ci-steps.sh meson-test build/ci full`
before closing the batch.

## Per-test classification

| Test | Target | Suites | Policy | Flags | Class | Reason | Batch |
|---|---|---|---|---|---|---|---|
| `test-abi-compat` | tests/test-abi-compat.sh | audio audio-fast audio-full audio-standard plugins portability | required | - | native | tooling contract | - |
| `test-alsa-mixer-probe` | sh | audio audio-full audio-standard unit | optional | - | native | real-device probe | - |
| `test-alsa-volume` | tests/test-alsa-volume | audio audio-full audio-standard unit | optional | - | native | real-device probe | - |
| `test-app-icon` | tests/test-app-icon | integration pixel ui | required | - | native | byte-exact pixel | - |
| `test-architecture-guard` | python3 | portability unit | required | - | native | in-process core unit | - |
| `test-audio-artwork` | tests/test-audio-artwork | audio audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-audio-fixtures` | tests/test-audio-fixtures | audio audio-corrupt audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-audio-hardware` | tests/test-audio-hardware.sh | packaging unit | required | --timeout 290 | native | tooling contract | - |
| `test-audio-library` | tests/test-audio-library | audio audio-full audio-standard unit | required | - | native | byte-exact audio | - |
| `test-audio-output` | tests/test-audio-output | audio audio-fast audio-full audio-output audio-standard integration | optional | - | native | byte-exact audio | - |
| `test-audio-sanitizer` | tests/test-audio-sanitizer | audio-stress | optional | - | native | byte-exact audio | - |
| `test-audio-stress` | tests/test-audio-stress | audio-stress | optional | - | native | byte-exact audio | - |
| `test-audio-tags` | tests/test-audio-tags | audio audio-corrupt audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-bare-launch` | tests/pytest/test_bare_launch.py | integration ui | optional | --xvfb --keep-wayland | pytest | black-box launch/CLI | B1 |
| `test-bitmap-font` | tests/test-bitmap-font | ui unit | optional | --xvfb | native | in-process GTK widget | - |
| `test-blur-scope-render` | plugins/Visualization/libbscope.so | pixel plugins ui | optional | --require | native | byte-exact pixel | - |
| `test-build-parity` | tests/test-build-parity.sh | integration packaging portability | required | --timeout 290 | native | tooling contract | - |
| `test-build-target-audit` | tools/check-test-targets.py | portability unit | required | - | native | pytest tooling contract | - |
| `test-c-lint` | tests/test-c-lint.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-charset-repair` | tests/test-charset-repair | smoke unit | required | - | native | byte-exact audio | - |
| `test-christmas-tree-audio` | tests/test-christmas-tree-audio | unit | required | - | native | in-process core unit | - |
| `test-christmas-tree-effects` | tests/test-christmas-tree-effects | unit | required | - | native | in-process core unit | - |
| `test-christmas-tree-fallback` | plugins/VisClient/libchristmas_santa_dj_vis.so | pixel plugins | optional | --require | native | byte-exact pixel | - |
| `test-christmas-tree-gltf` | tests/test-christmas-tree-gltf | unit | required | - | native | in-process core unit | - |
| `test-ci-wait` | tests/test-ci-wait.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-cleanup-legacy-autotools` | tests/test-cleanup-legacy-autotools.sh | integration | required | --timeout 290 | native | tooling contract | - |
| `test-cleanup-merged` | tests/test-cleanup-merged.sh | integration | required | --timeout 290 | native | tooling contract | - |
| `test-cmdline-launch` | tests/test-cmdline-launch | integration ui | required | - | native | reduced native cases: deny-self-socket playback check and playqueue assertions | - |
| `test-cmdline-local` | tests/test-cmdline-local | unit | required | - | native | in-process core unit | - |
| `test-comment-guard` | tests/test-comment-guard.sh | portability unit | required | - | native | tooling contract | - |
| `test-config-eq` | tests/test-config-eq | unit | required | - | native | in-process core unit | - |
| `test-config-persist` | tests/test-config-persist | unit | required | - | native | in-process core unit | - |
| `test-config-persist-recovery` | tests/test-config-persist-recovery | unit | required | - | native | in-process core unit | - |
| `test-config-sync` | tests/test-config-sync | unit | required | - | native | in-process core unit | - |
| `test-controlsocket-eq` | tests/test-controlsocket-eq | integration | required | - | native | in-process protocol dispatch | - |
| `test-coverviewerxp` | tests/test-coverviewerxp | unit | required | - | native | in-process core unit | - |
| `test-coverviewerxp-resize` | tests/pytest/test_coverviewerxp_resize.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-coverviewerxp-resize-representative` | tests/pytest/test_coverviewerxp_resize_representative.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-coverviewerxp-snap` | tests/pytest/test_coverviewerxp_snap.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-coverviewerxp-snap-representative` | tests/pytest/test_coverviewerxp_snap_representative.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-ctrlproto` | tests/test-ctrlproto | smoke unit | required | - | native | in-process protocol dispatch | - |
| `test-ctrlserver` | tests/test-ctrlserver | integration | required | - | native | in-process protocol dispatch | - |
| `test-ctrlserver-registry` | tests/test-ctrlserver-registry | integration | required | - | native | in-process protocol dispatch | - |
| `test-ctrlserver-vis` | tests/test-ctrlserver-vis | integration | required | - | native | in-process protocol dispatch | - |
| `test-ctrlsocket` | tests/test-ctrlsocket | integration | required | - | native | in-process protocol dispatch | - |
| `test-ctrlsocket-address` | tests/test-ctrlsocket-address | integration smoke | required | - | native | in-process protocol dispatch | - |
| `test-cvr-close-lifecycle` | tests/test-cvr-close-lifecycle | unit | required | --xvfb | native | in-process GTK widget | - |
| `test-cvr-default` | tests/test-cvr-default | unit | required | - | native | in-process core unit | - |
| `test-cvr-default-e2e` | plugins/General/libcoverviewerxp.so | integration ui | optional | --xvfb --require | native | Reads and writes player configuration through internal libxmms xmms_cfg_* APIs and links cvr_default, ctrlproto and config objects; native. | - |
| `test-cvr-default-layout` | tests/test-cvr-default-layout | unit | required | - | native | in-process core unit | - |
| `test-cvr-default-layout-e2e` | plugins/General/libcoverviewerxp.so | integration ui | optional | --xvfb --require | native | Asserts configuration and plugin state through internal libxmms xmms_cfg_* and cvr_default APIs; native. | - |
| `test-cvr-default-layout-e2e-representative` | plugins/General/libcoverviewerxp.so | integration ui | optional | --xvfb --require | native | Asserts configuration and plugin state through internal libxmms xmms_cfg_* and cvr_default APIs; native. | - |
| `test-cvr-manager` | tests/test-cvr-manager | unit | optional | --xvfb | native | in-process GTK widget | - |
| `test-cvr-menu-popover` | tests/test-cvr-menu-popover | unit | required | --xvfb | native | in-process GTK widget | - |
| `test-cvr-settings-dialog` | tests/test-cvr-settings-dialog | unit | required | --xvfb | native | in-process GTK widget | - |
| `test-cvr-upgrade` | tests/test-cvr-upgrade | unit | required | - | native | in-process core unit | - |
| `test-cvr-upgrade-e2e` | plugins/General/libcoverviewerxp.so | integration ui | optional | --xvfb --require | native | Uses internal ctrlproto, xmmsctrl_internal, xmms_cfg_* and cvr_default C APIs to seed and inspect state; native. | - |
| `test-dev-just` | tests/test-dev-just.sh | integration | required | --timeout 290 | native | tooling contract | - |
| `test-dev-scheduler` | tests/test-dev-scheduler.sh | integration | required | --timeout 290 | native | tooling contract | - |
| `test-diagnostics` | tests/test-diagnostics.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-disk-writer-naming` | tests/test-disk-writer-naming | audio audio-full audio-standard unit | required | - | native | byte-exact audio | - |
| `test-dock-move` | tests/test-dock-move | ui unit | required | --xvfb | native | in-process GTK widget | - |
| `test-dock-resnap` | tests/pytest/test_dock_resnap.py | integration ui | required | - | pytest | black-box UI shell | B2 |
| `test-dual-ci` | tests/test-dual-ci.sh | integration portability | required | --timeout 290 | native | tooling contract | - |
| `test-enlarge-wm-layout` | tests/pytest/test_enlarge_wm_layout.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-eq-display` | tests/test-eq-display | unit | required | - | native | in-process core unit | - |
| `test-eq-preset-export` | tests/test-eq-preset-export | unit | required | - | native | in-process core unit | - |
| `test-eq-preset-groups` | tests/test-eq-preset-groups | unit | required | - | native | in-process core unit | - |
| `test-eq-preset-helpers` | tests/test-eq-preset-helpers | unit | required | - | native | in-process core unit | - |
| `test-eq-preset-incomplete` | tests/test-eq-preset-incomplete | unit | required | - | native | in-process core unit | - |
| `test-eq-presets-isolation` | sh | portability unit | required | - | native | in-process core unit | - |
| `test-eq-presets-popup` | tests/pytest/test_eq_presets_popup.py | integration ui | required | --xvfb | pytest | black-box UI shell | B3 |
| `test-eq-state` | tests/test-eq-state | smoke unit | required | - | native | in-process core unit | - |
| `test-eq-store-migration` | tests/test-eq-store-migration | unit | required | - | native | in-process core unit | - |
| `test-eq-winamp-codec` | tests/test-eq-winamp-codec | unit | required | - | native | in-process core unit | - |
| `test-eq-winamp-defaults` | tests/test-eq-winamp-defaults | unit | required | - | native | in-process core unit | - |
| `test-equalizer-presets` | tests/test-equalizer-presets | unit | required | - | native | in-process core unit | - |
| `test-equalizer-window` | tests/test-equalizer-window | ui unit | required | - | native | in-process GTK widget | - |
| `test-ffaudio` | tests/test-ffaudio | audio audio-corrupt audio-fast audio-full audio-output audio-standard integration | optional | - | native | byte-exact audio | - |
| `test-ffaudio-bounded` | tests/test-ffaudio-bounded | audio audio-full integration | optional | - | native | byte-exact audio | - |
| `test-ffaudio-configure` | tests/test-ffaudio-configure | audio audio-fast audio-full audio-standard integration ui | optional | --xvfb | native | in-process GTK configure dialog | - |
| `test-ffaudio-file-info` | tests/test-ffaudio-file-info | audio audio-fast audio-full audio-standard integration ui | optional | --xvfb | native | in-process ffaudio File Info dialog | - |
| `test-ffaudio-format-policy` | tests/test-ffaudio-format-policy | audio-stress | optional | - | native | byte-exact audio | - |
| `test-ffaudio-network` | tests/test-ffaudio-network | audio audio-fast audio-full audio-standard integration | optional | - | native | byte-exact audio | - |
| `test-ffaudio-ownership` | tests/test-ffaudio-ownership | audio audio-fast audio-full audio-standard integration ui | optional | --xvfb | native | ownership and registry internals | - |
| `test-ffaudio-playlist` | tests/test-ffaudio-playlist | audio audio-corrupt audio-fast audio-full audio-output audio-standard integration | optional | - | native | byte-exact audio | - |
| `test-ffaudio-variations` | tests/test-ffaudio-variations | audio audio-corrupt audio-fast audio-full audio-standard integration ui | optional | --xvfb | native | byte-exact audio | - |
| `test-ffmpeg-builds` | tests/test-ffmpeg-builds.sh | audio audio-full portability unit | required | - | native | tooling contract | - |
| `test-ffmpeg-decoder` | tests/test-ffmpeg-decoder | audio audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-ffmpeg-probe` | tests/test-ffmpeg-probe | audio audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-file-info-async` | tests/test-file-info-async | integration ui | optional | --xvfb | native | callbacks and GTK threading | - |
| `test-file-length-guard` | tests/test-file-length-guard.sh | portability unit | required | - | native | tooling contract | - |
| `test-filebrowser` | tests/test-filebrowser | ui | optional | --xvfb | native | In-process GTK widget geometry or state assertions; widget internals and GTK threading stay native. | - |
| `test-first-drag-e2e` | tests/pytest/test_first_drag_e2e.py | integration pr-deferred ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-first-drag-e2e-representative` | tests/pytest/test_first_drag_e2e.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-fresh-artifacts` | tests/test-fresh-artifacts.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-fresh-callers` | tests/test-fresh-callers.sh | integration | required | --timeout 290 | native | tooling contract | - |
| `test-font-load` | tests/test-font-load | unit | required | - | native | in-process core unit | - |
| `test-general-config` | tests/test-general-config | unit | required | - | native | in-process core unit | - |
| `test-golden-parity` | tests/test-golden-parity | integration pixel ui | required | --timeout 290 | native | byte-exact pixel | - |
| `test-hidpi-scale` | tests/test-hidpi-scale | ui unit | required | - | native | in-process GTK widget | - |
| `test-hidpi-startup` | tests/pytest/test_hidpi_startup.py | integration ui | required | --xvfb | pytest | black-box launch/CLI | B1 |
| `test-hook-no-build` | tests/test-hook-no-build.sh | integration portability | required | - | native | tooling contract | - |
| `test-id3-edit` | tests/test-id3-edit | audio audio-full audio-standard unit | required | - | native | byte-exact audio | - |
| `test-input-eq-db` | tests/test-input-eq-db | integration unit | required | - | native | byte-exact audio | - |
| `test-input-plugin` | tests/test-input-plugin | audio audio-fast audio-full audio-standard integration | required | - | native | byte-exact audio | - |
| `test-installed-headers` | tests/test-installed-headers.sh | integration portability | required | - | native | tooling contract | - |
| `test-intl-generated-sources` | tests/test-intl-generated-sources.sh | packaging portability | required | - | native | tooling contract | - |
| `test-inventory` | tests/test-inventory.sh | portability unit | required | - | native | tooling contract | - |
| `test-jtf-search` | tests/test-jtf-search | smoke unit | required | - | native | in-process core unit | - |
| `test-jtf-search-ui` | tests/pytest/test_jtf_search_ui.py | integration ui | required | --xvfb | pytest | black-box UI shell | B3 |
| `test-jtf-search-ui-representative` | tests/pytest/test_jtf_search_ui_representative.py | integration ui | required | --xvfb | pytest | black-box UI shell | B3 |
| `test-keyboard-shortcuts` | tests/pytest/test_keyboard_shortcuts.py | integration ui | optional | --xvfb | pytest | black-box UI shell | B3 |
| `test-menu-declaration` | tests/test-menu-declaration | ui unit | required | - | native | in-process GTK widget | - |
| `test-menu-flyout` | tests/test-menu-flyout | ui | optional | --xvfb | native | In-process GTK widget geometry or state assertions; widget internals and GTK threading stay native. | - |
| `test-menu-flyout-edge` | tests/test-menu-flyout-edge | ui | optional | --xvfb | native | In-process GTK widget geometry or state assertions; widget internals and GTK threading stay native. | - |
| `test-menu-popup` | tests/test-menu-popup | ui | optional | --xvfb | native | In-process GTK widget geometry or state assertions; widget internals and GTK threading stay native. | - |
| `test-opengl-quit` | plugins/Visualization/libogl_spectrum.so | integration plugins ui | optional | --xvfb --require | pytest | black-box quit contract | - |
| `test-opengl-resize` | plugins/Visualization/libogl_spectrum.so | pixel plugins ui | optional | --require | native | byte-exact pixel | - |
| `test-output-coherence` | tests/test-output-coherence | audio audio-full audio-output audio-standard unit | required | - | native | byte-exact audio | - |
| `test-output-convert` | tests/test-output-convert | audio audio-full audio-standard unit | required | - | native | byte-exact audio | - |
| `test-output-core` | tests/test-output-core | audio audio-full audio-output audio-standard unit | required | - | native | byte-exact audio | - |
| `test-output-drain` | tests/test-output-drain | audio audio-full audio-output audio-standard unit | required | - | native | byte-exact audio | - |
| `test-output-pacing` | plugins/Output/libALSA.so | audio plugins | optional | --require | native | byte-exact audio | - |
| `test-outputplugin` | tests/test-outputplugin | plugins unit | required | - | native | byte-exact audio | - |
| `test-package-commands` | tests/test-package-commands.sh | packaging | required | --timeout 290 | native | tooling contract | - |
| `test-package-ffaudio` | tests/test-package-ffaudio.sh | packaging | required | --timeout 290 | native | tooling contract | - |
| `test-package-gate` | tests/test-package-gate.sh | packaging | required | - | native | tooling contract | - |
| `test-package-prereqs` | tests/test-package-prereqs.sh | packaging | required | - | native | tooling contract | - |
| `test-package-recipes` | tests/test-package-recipes.sh | packaging | required | - | native | tooling contract | - |
| `test-pixel-baselines` | tests/test-pixel-baselines.sh | pixel portability | required | - | native | tooling contract | - |
| `test-placement-cancel-e2e` | tests/pytest/test_placement_cancel_e2e.py | integration ui | optional | --xvfb --require | pytest | black-box UI shell | B2 |
| `test-placement-cancel-e2e-representative` | tests/pytest/test_placement_cancel_e2e.py | integration ui | optional | --xvfb --require | pytest | black-box UI shell | B2 |
| `test-playlist-font-scale` | tests/test-playlist-font-scale | ui unit | required | - | native | in-process GTK widget | - |
| `test-playlist-identity` | tests/test-playlist-identity | unit | required | - | native | in-process core unit | - |
| `test-playlist-model` | tests/test-playlist-model | audio audio-fast audio-full audio-standard unit | required | - | native | byte-exact audio | - |
| `test-playlist-snap` | tests/pytest/test_playlist_snap.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-playlist-wheel` | tests/pytest/test_playlist_wheel.py | integration ui | required | --xvfb | pytest | black-box UI interaction | B5 |
| `test-playlist-wheel-parity` | tests/test-playlist-wheel | integration pixel ui | required | - | native | byte-exact pixel | B5 |
| `test-plugin-config-saves` | tests/test-plugin-config-saves | plugins ui | optional | --xvfb | native | In-process plugin ABI test dlopens Output, Effect and Visualization plugins, calls configure/init/write callbacks and asserts byte-exact WAV output and saved config contents; plugin ABI and byte-exact audio stay native. | - |
| `test-plugin-config-saves-alsa` | plugins/Output/libALSA.so | plugins ui | optional | --xvfb --require | native | In-process plugin ABI test dlopens the ALSA output plugin, drives its configure dialog and asserts saved config contents with GTK widget state; plugin ABI and widget internals stay native. | - |
| `test-plugin-config-saves-opengl` | plugins/Visualization/libogl_spectrum.so | plugins ui | optional | --xvfb --require | native | In-process plugin ABI test dlopens the OpenGL visualization plugin, drives its configure dialog and asserts saved config contents with GTK widget state; plugin ABI and widget internals stay native. | - |
| `test-plugin-config-writer-guard` | python3 | portability unit | required | - | native | in-process core unit | - |
| `test-pytest-cli-cases` | tests/pytest/test_cli.py | smoke unit | required | -k help or version | native | pytest tooling contract | - |
| `test-pytest-enqueue-cases` | tests/pytest/test_remote_enqueue.py | integration ui | optional | --xvfb | native | pytest tooling contract | - |
| `test-pytest-env-guard` | tests/test-pytest-env-guard.py | portability unit | required | - | native | pytest tooling contract | - |
| `test-pytest-sample-cases` | tests/pytest/test-sample-cases.py | portability unit | optional | -k passes or writes_wav or parametrized | native | pytest tooling contract | - |
| `test-pytest-tap-mapping` | tests/test-pytest-tap-mapping.py | portability unit | required | --timeout 170 | native | pytest tooling contract | - |
| `test-pytest-wiring` | tests/test-pytest-wiring.py | portability unit | required | --timeout 170 | native | pytest tooling contract | - |
| `test-plugin-dialog` | tests/test-plugin-dialog | integration ui | optional | --xvfb | native | in-process GTK widget | - |
| `test-plugin-linkage` | tests/test-plugin-linkage.sh | audio audio-fast audio-full audio-standard plugins | required | - | native | tooling contract | - |
| `test-pluginenum` | tests/test-pluginenum | integration plugins unit | required | - | native | lifecycle/ABI internals | - |
| `test-popup-interaction` | tests/pytest/test_popup_interaction.py | integration pixel ui | required | --xvfb | pytest | black-box UI shell | B3 |
| `test-popup-position` | tests/test-popup-position | ui | optional | --xvfb | native | In-process GTK widget geometry or state assertions; widget internals and GTK threading stay native. | - |
| `test-prefplugin` | tests/test-prefplugin | ui | optional | --xvfb | native | In-process GTK preferences page test builds PrefPluginOps with fake callbacks and inspects widget state, selection and commit dispatch; widget internals and callbacks stay native. | - |
| `test-prefplugin-buttons` | tests/test-prefplugin-buttons | ui | optional | --xvfb | native | In-process GTK preferences page test builds PrefPluginOps callbacks and asserts Configure and About button rendering; widget internals and callbacks stay native. | - |
| `test-prefplugin-poll` | tests/test-prefplugin-poll | ui | optional | --xvfb | native | In-process GTK preferences page test drives async poll timers and fake callbacks against prefplugin_page internals; GTK main-context and callback behavior stays native. | - |
| `test-prefplugin-vis-client` | tests/test-prefplugin-vis-client | plugins ui | optional | --xvfb | native | In-process GTK preferences page test builds PrefPluginOps fakes and asserts widget tree, checkbox and shared action dispatch for the visualization section; callbacks and widget internals stay native. | - |
| `test-prefs-config` | tests/test-prefs-config | unit | required | - | native | in-process core unit | - |
| `test-prefs-config-sync` | tests/test-prefs-config-sync | unit | required | - | native | in-process core unit | - |
| `test-prefs-general-reload` | tests/test-prefs-general-reload | plugins ui | optional | --xvfb | native | In-process GTK preferences page test stubs prefs client with fakes and drives internal reload, poll and state-apply hooks; callbacks and GTK threading stay native. | - |
| `test-prefs-isolation` | sh | portability unit | required | - | native | in-process core unit | - |
| `test-prefs-launch` | tests/pytest/test_prefs_launch.py | integration ui | required | --xvfb | pytest | black-box launch/CLI | B1 |
| `test-prefs-plugin-watch` | tests/test-prefs-plugin-watch | integration unit | required | - | native | in-process core unit | - |
| `test-prefs-preset-live` | tests/pytest/test_prefs_preset_live.py | integration ui | optional | --xvfb | pytest | black-box config persistence and equalizer auto-load | B3 |
| `test-prefs-save-local` | tests/test-prefs-save-local | integration ui | required | --xvfb | native | in-process GTK widget | - |
| `test-prefs-save-trace` | tests/test-prefs-save-trace | integration ui | required | --xvfb | native | in-process GTK widget | - |
| `test-prefs-trace` | tests/test-prefs-trace | integration ui | required | - | native | in-process GTK widget | - |
| `test-prefsclient` | tests/test-prefsclient | integration unit | required | - | native | in-process protocol dispatch | - |
| `test-prefsclient-baseline` | tests/test-prefsclient-baseline | integration unit | required | - | native | in-process protocol dispatch | - |
| `test-profile-coexistence` | tests/pytest/test_profile_coexistence.py | integration ui | optional | --timeout 230 --xvfb | pytest | black-box launch/CLI | B1 |
| `test-quality-tools` | tests/test-quality-tools.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-quarantine-gates` | tests/test-quarantine.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-release-tools` | tests/test-release-tools.sh | packaging | required | - | native | tooling contract | - |
| `test-resize-snap` | tests/test-resize-snap | unit | required | - | native | in-process core unit | - |
| `test-runner-env` | tests/test-runner-env.sh | portability unit | required | - | native | tooling contract | - |
| `test-runner-temp` | tests/test-runner-temp.sh | portability unit | required | - | native | tooling contract | - |
| `test-runner-timeout` | tests/test-runner-timeout.sh | integration ui | optional | - | native | tooling contract | - |
| `test-runner-xvfb` | tests/test-runner-xvfb.sh | integration ui | optional | - | native | tooling contract | - |
| `test-save-dialog` | tests/pytest/test_save_dialog.py | integration ui | required | --xvfb | pytest | black-box UI shell | B3 |
| `test-scale-layout-restart` | tests/pytest/test_scale_layout_restart.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-scale-manual-match` | tests/pytest/test_scale_manual_match.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-scale-seams` | tests/pytest/test_scale_seams.py | integration pr-deferred ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-skin-paint` | tests/test-skin-paint | integration pixel ui | optional | - | native | byte-exact pixel | - |
| `test-skinnedwin-chrome` | tests/test-skinnedwin-chrome | ui unit | required | - | native | in-process GTK widget | - |
| `test-skinnedwin-layout` | tests/test-skinnedwin-layout | integration ui | required | - | native | in-process GTK widget | - |
| `test-source-archive` | tests/test-source-archive.sh | packaging | required | - | native | tooling contract | - |
| `test-text-filter` | tests/test-text-filter | smoke unit | required | - | native | in-process core unit | - |
| `test-trace` | tests/test-trace | unit | required | - | native | in-process core unit | - |
| `test-two-core-launch` | tests/pytest/test_two_core_launch.py | integration ui | required | --xvfb | pytest | black-box launch/CLI | B1 |
| `test-ui-schedule` | tests/test-ui-schedule.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-util-header` | tests/test-util-header | smoke unit | required | - | native | in-process core unit | - |
| `test-verification-gates` | tests/test-verification-gates.sh | portability unit | required | --timeout 290 | native | tooling contract | - |
| `test-vis-app-icon` | plugins/VisClient/libchristmas_santa_dj_vis.so | pixel plugins ui | optional | --require | native | byte-exact pixel | - |
| `test-vis-christmas-dialogs` | plugins/VisClient/libchristmas_santa_dj_vis.so | plugins ui | optional | --xvfb --require | native | in-process GTK widget | - |
| `test-vis-christmas-tree` | plugins/VisClient/libchristmas_santa_dj_vis.so | integration pixel plugins ui | optional | --timeout 290 --require | native | byte-exact pixel | - |
| `test-vis-christmas-tree-fallback` | plugins/VisClient/libchristmas_santa_dj_vis.so | pixel plugins ui | optional | --require | native | byte-exact pixel | - |
| `test-vis-christmas-tree-isolation` | sh | plugins portability | required | - | native | in-process core unit | - |
| `test-vis-frame` | tests/test-vis-frame | smoke unit | required | - | native | in-process core unit | - |
| `test-vis-host-early-exit` | tests/test-vis-host-early-exit | integration plugins | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-lifecycle` | tests/test-vis-host-lifecycle | integration plugins | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-plugin` | tests/test-vis-host-plugin | plugins unit | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-plugins` | tests/test-vis-host-plugins | plugins unit | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-plugins-empty` | tests/test-vis-host-plugins-empty | plugins unit | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-restore` | tests/test-vis-host-restore | integration plugins | required | - | native | lifecycle/ABI internals | - |
| `test-vis-host-toggle` | tests/test-vis-host-toggle | integration plugins ui | required | - | native | lifecycle/ABI internals | - |
| `test-vis-keep-awake` | tests/test-vis-keep-awake | integration | required | - | native | lifecycle/ABI internals | - |
| `test-vis-launch` | tests/pytest/test_vis_launch.py | integration plugins ui | required | --xvfb | pytest | black-box UI lifecycle | B5 |
| `test-vis-launch-parity` | tests/test-vis-launch | integration pixel plugins ui | required | - | native | byte-exact pixel | B5 |
| `test-vis-opengl` | plugins/VisClient/libopengl_spectrum_vis.so | pixel plugins ui | optional | --require | native | byte-exact pixel | - |
| `test-vis-opengl-isolation` | sh | plugins portability | required | - | native | in-process core unit | - |
| `test-vis-redraw` | tests/test-vis-redraw | ui unit | required | - | native | in-process GTK widget | - |
| `test-vis-window-keep-awake` | tests/test-vis-window-keep-awake | integration ui | optional | --xvfb | native | In-process GTK window and mock portal state assertions; widget internals and GTK threading stay native. | - |
| `test-visclient` | tests/test-visclient | integration | required | - | native | in-process core unit | - |
| `test-vorbis-comments` | tests/test-vorbis-comments | audio audio-corrupt audio-fast audio-full audio-standard unit | optional | - | native | byte-exact audio | - |
| `test-vorbis-fileinfo-async` | tests/test-vorbis-fileinfo-async | audio audio-full audio-standard integration ui | optional | --xvfb | native | in-process GTK widget and plugin | - |
| `test-window-cover-drag` | tests/pytest/test_window_cover_drag.py | integration ui | optional | --require | pytest | black-box UI shell | B2 |
| `test-window-drag` | tests/pytest/test_window_drag.py | integration ui | optional | - | pytest | black-box UI shell | B2 |
| `test-window-geometry` | tests/test-window-geometry | unit | required | - | native | in-process core unit | - |
| `test-window-layout` | tests/test-window-layout | unit | required | - | native | in-process core unit | - |
| `test-window-monitor-recovery-e2e` | tests/pytest/test_window_monitor_recovery_e2e.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-window-positions` | tests/pytest/test_window_positions.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-window-recovery` | tests/test-window-recovery | unit | required | - | native | in-process core unit | - |
| `test-window-recovery-behavior-e2e` | tests/pytest/test_window_recovery_behavior_e2e.py | integration ui | optional | --xvfb --require | pytest | black-box UI shell | B2 |
| `test-window-recovery-e2e` | tests/pytest/test_window_recovery_e2e.py | integration ui | optional | --xvfb --require | pytest | black-box UI shell | B2 |
| `test-window-startup-e2e` | tests/pytest/test_window_startup_e2e.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-window-startup-e2e-representative` | tests/pytest/test_window_startup_e2e.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-window-startup-scale-e2e` | tests/pytest/test_window_startup_scale.py | integration ui | optional | --xvfb --geometry | pytest | black-box UI shell | B2 |
| `test-wmxmms-async` | tests/test-wmxmms-async | integration unit | required | - | native | in-process core unit | - |
| `test-wmxmms-dock` | tests/pytest/test_wmxmms_dock.py | integration ui | required | --xvfb | pytest | black-box launch/CLI | B1 |
| `test-wmxmms-playback` | build/classify/tests/test-wmxmms-playback | integration unit | required | - | native | in-process playback client protocol | - |
| `test-xentry` | tests/test-xentry | smoke unit | required | - | native | in-process core unit | - |
| `test-xmms-paths` | tests/test-xmms-paths | smoke unit | required | - | native | in-process core unit | - |
| `test-xmms-paths-portable` | tests/test-xmms-paths-portable | unit | required | - | native | in-process core unit | - |
| `test-xvfb-lifecycle` | tests/test-xvfb-lifecycle | integration ui | required | - | native | tooling contract | - |
