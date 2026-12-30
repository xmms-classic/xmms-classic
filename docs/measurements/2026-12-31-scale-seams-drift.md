# Scale-seams drift under the archive workload

Ticket: xmms-classic-9fbp.9. Related deferral: xmms-classic-9fbp.17.
Separate layout-restore failure: xmms-classic-9fbp.18.

## Failure signatures

Both archive jobs ran `/scale-seams/hundred-toggles-without-drift` after ten
short scale-seam cases. The failing assertion was identical:

```text
# box 0 got 40,40 275x116 view=1 want 730,256 550x232 view=1
not ok /scale-seams/hundred-toggles-without-drift -
ERROR:../tests/test-scale-seams-support.c:88:assert_boxes:
'same_box(&got[i], &want[i])' should be TRUE
```

The observed box is the configured 1x main window at `40,40`, `275x116`.
The wanted box is the 2x enlarged default at `730,256`, `550x232`. The test
sends Ctrl+D and waits up to five seconds for each state, so the failure is a
swallowed enlarge transition, not a position drift after enlargement.

| PR | Workflow run | Attempt | Failed job | Command used for the log | Outcome |
| --- | --- | ---: | --- | --- | --- |
| #353 | Release gates `52726605330` | 1 | Offline archive `163185574382` | `gh api repos/xmms-classic/xmms-classic/actions/jobs/163185574382/logs` | `test-scale-seams` failed in 12.64 s; only this test failed (178 ok, 1 fail) |
| #354 | Release gates `52741692164` | 1 | Offline archive `163236298864` | `gh api repos/xmms-classic/xmms-classic/actions/jobs/163236298864/logs` | `test-scale-seams` failed in 13.05 s; `test-scale-layout-restart` also failed in 14.43 s (177 ok, 2 fail) |

PR heads were `f91fbf85d12820b6095f009bd3dfa2f9363800b7` (#353) and
`f237e5118b18c99db17bab19133d78b4ae710a1f` (#354). Both workflows passed on
attempt 2, which does not change the attempt 1 failure evidence.

The PR #354 `test-scale-layout-restart` failure was
`/scale-layout/explicit-override-enlarge-restore` at
`tests/test-scale-layout-policy.c:104`, saved `skin_enlarge` `"TRUE"` instead
of `"FALSE"`. It is tracked separately in xmms-classic-9fbp.18; this
investigation did not reproduce that restart transition and does not claim the
same faulty transition.

## Original flags, geometry, load and state

- Archive job environment: `LC_ALL=C.UTF-8`, `TEST_SELECTION=pr`,
  `XMMS_ARCHIVE_TEST_SELECTION=pr`.
- Offline setup in `tools/source-archive.sh`:
  `meson setup build --prefix=/usr --libdir=lib --buildtype=debugoptimized
  -Dgtk-mcp=disabled --wrap-mode=nodownload`; compile with 4 jobs.
- Runner: `ubuntu-24.04`, GCC 13.3.0, GTK 4.14.5, Meson 1.3.2, Xvfb
  21.1.12, 4 CPUs. Job logs show 179 non-audio tests.
- Test runner: private temporary `HOME`, `TMPDIR`, `XDG_RUNTIME_DIR` and
  `Xvfb -noreset -displayfd 3 -screen 0 2560x1440x24 -nolisten tcp`;
  `GTK_A11Y=none`, `MALLOC_PERTURB_=0`, `GSK_RENDERER=cairo`,
  `GDK_BACKEND=x11`, `XMMS_TEST_ISOLATION=1`.
- `test-scale-seams` is `is_parallel: false`, so Meson ran it alone; there
  was no concurrent Meson test. The archive job's test process was the only
  player workload.
- `hundred-toggles-without-drift` state: layout `scale=1`, origin `40,40`,
  main on top, CoverViewerXP on the right, snap enabled, equalizer scale
  linked, cover `275x232`, cover enabled and `auto_hide=FALSE`; config
  `save_window_positions=TRUE`, `skin_scale=1.0`, `skin_autoscale=FALSE`,
  `skin_enlarge=FALSE`, `window_scale=1`, player unshaded. Each toggle
  alternates 1x `40,40 275x116` and 2x default `730,256 550x232`.

## Attempts before the deterministic reproduction

Host: Ubuntu 26.10, GCC 15.3.0, GTK 4.24.1, Meson 1.10.1, Xvfb 21.1.24,
12 CPUs. All attempts used isolated profiles/temporary homes and private
Xvfb displays unless noted.

| Attempt | Environment and command | Result |
| --- | --- | --- |
| Focused debug baseline | `just test test-scale-seams` | Passed 11/11; hundred toggles 6.62 s |
| Debugoptimized under CPU load | Direct binary, 8 busy loops, 10 runs | Passed 10/10; hundred toggles 6.79–8.24 s |
| Debugoptimized parallel | 4 workers x 10 direct runs | Passed 40/40 |
| Exact archive-like container | `localhost/xmms-classic-deb:24.04-meson` (Ubuntu 24.04, GCC 13.3.0, GTK 4.14.5, Meson 1.3.2), offline debugoptimized build from `git archive HEAD`, `--cpus=4` | 15/15 focused `meson test` runs passed; test time 15.13 s |
| Full non-audio selection in container | `meson test -C build --no-rebuild --no-suite audio --print-errorlogs --logbase pr-non-audio` | `test-scale-seams` passed in 15.10 s (other unrelated container lint failure noted separately) |
| Container stress | 8 concurrent workers x 12 direct runs | Passed 96/96 |

Blind repetition did not reproduce the intermittent signature, so the
transition was traced in code and exercised with a deterministic file-sync
gate.

## Faulty transition

`xmms/settings_sync.c` monitors `$HOME/.xmms/config.sync`. The config writer
rewrites that journal after every save, including every Ctrl+D toggle.
`sync_load_thread` read the file asynchronously and `sync_loaded` applied its
keys without checking that the file still matched the snapshot that was read.

A stale read can finish after a newer local `skin_enlarge` save has committed:
`config_save_key_pending()` is false because the newer save cleared the
pending entry, and `config_save_key_modified()` is false because the baseline
matches the current local value. `prefs_config_sync_value()` then accepts the
older `skin_enlarge` value. `prefs_effects_sync_key_mask()` maps that key to
`PREFS_EFFECT_ENLARGE_MENU`, which updates `cfg.skin_enlarge` and the menu
action state without resizing windows. The next Ctrl+D toggles the action
back to the value already in `cfg.skin_enlarge`; `mainwin_set_enlarged()`
returns early or `skinnedwin_set_scale_all()` sees no scale change. Windows
stay at the old scale, producing the observed `got 1x, want 2x` signature.

The fix in `xmms/settings_sync.c` records `g_stat()` before and after the read,
discards the snapshot if the file changed during or after the read, and
schedules another load while the path still exists. `sync_loaded()` validates
the current path's stat against the snapshot before observing orders or
applying values. Stable external journal updates keep the existing behavior.

## Deterministic regression and before/after

Added `/scale-seams/stale-sync-snapshot-keeps-toggle` to
`tests/test-scale-seams.c`. It gates the journal read through a symlink to a
FIFO whose apparent size matches the payload length, replaces `config.sync`
with a newer gate while the old read is blocked, releases a stale
`skin_enlarge=TRUE` snapshot, waits until the reload is blocked, and then
sends Ctrl+D expecting the 2x boxes. This reproduces the exact stale snapshot
sequence without sleeps as readiness checks.

| Build | Command | Result |
| --- | --- | --- |
| Before fix (reverted `settings_sync.c`) | Direct binary, `-p /scale-seams/stale-sync-snapshot-keeps-toggle`, 3 attempts | Failed 3/3 with the exact archive signature `box 0 got 40,40 275x116 view=1 want 730,256 550x232 view=1` |
| After fix | Same direct command, 5 attempts | Passed 5/5 in 0.62–1.06 s |
| After fix, full executable | `meson test -C build/debugoptimized --no-rebuild test-scale-seams` | Passed 12/12 cases |
| After fix, config sync coverage | `meson test -C build/debugoptimized --no-rebuild test-config-sync test-prefs-config-sync test-two-core-launch` | Passed 3/3 including peer enlarge sync |

## Coverage retained and rollback

- The temporary xmms-classic-9fbp.17 PR deferral remains active through
  2027-01-13 UTC: `test-scale-seams` stays in `pr-deferred`, `ui` and
  `integration` suites, with all 12 cases including the new regression case
  required in the inventory. Nightly, full, release and targeted local runs
  execute it, and its quarantine assessment now records the verified fix.
- No workflow, timeout or assertion changes are part of this fix. The new
  regression case is required by `tests/expected-inventory.json` so strict
  result checks reject its omission.
- Rollback: revert the `xmms/settings_sync.c` snapshot validation and the new
  `test-scale-seams.c` case. No config file format, ABI, socket or data
  migration changes are involved; the PR deferral remains in place.

## Local checks on the fixed tree

Focused commands above used the debugoptimized profile. Final local checks
used the debug and debugoptimized profiles on the host:

| Check | Command | Result |
| --- | --- | --- |
| Focused suite | `just test test-scale-seams` | Passed, 1 executable with 12/12 cases |
| Config sync coverage | `meson test -C build/debugoptimized --no-rebuild test-config-sync test-prefs-config-sync test-two-core-launch` | Passed 3/3 |
| Layout restart coverage | `meson test -C build/debugoptimized --no-rebuild test-scale-layout-restart` | Passed 1/1 |
| Host C lint | `just lint` | Passed; Cppcheck 2.21.0 and changed-code formatting checks ok |
| Pinned C lint | `just pinned lint` | Passed; Cppcheck 2.13.0 and 45 reviewed suppressions match |
| Guards | `sh tools/ci-steps.sh encoding-guard`; `file-length-guard`; `comment-ratio-guard`; `architecture-guard` | Passed |
| Final preflight | `just preflight` | Failed at PR core step 8/10 on unrelated deferred `test-first-drag-e2e-representative`: got `1175,20 360x360`, want `40,30 360x360` (known xmms-classic-9fbp.10 signature) while another worktree's CPU spinners held load average about 13.8. Not retried blindly. |

Skipped local optional tools reported by `just lint`: `clang-format`,
`clang-tidy`, `shellcheck`, `shfmt`, `actionlint`. Pinned CI has not been run
for this branch; only the local pinned Cppcheck image was used.
