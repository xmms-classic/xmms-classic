# Shared settings merge verification

Ticket: xmms-classic-krf.8.3 (Merge shared settings). Related:
xmms-classic-ad8q.2.4 (Protect shared profiles against stale migration
writes).

## Change

Three-way configuration merge keeps the accepted disk value for non-dirty
keys, restores a local value only when the journal confirms it was the last
accepted shared write (rejecting an unaccepted direct config edit), tracks
loaded defaults separately so omitted initial keys are not dirty by default,
and rejects a conflicting local value until it changes again. Same-key
conflicts store the saved winner as the baseline, report structured conflicts
to callers, notify the save observer, and reconcile the losing equalizer
state with the winner through the equalizer subsystem (updating cfg, audio
and UI). Conflicts use a separate notification observer/serial and dialog
(Dismiss only) without altering persistence-failure state. The sync journal
is a full snapshot of the merged configuration written atomically after the
configuration commit; a journal write failure fails the save and retries. A
no-dirty save rewrites the snapshot from the current disk state, and startup
no longer replays a journal left by a previous run.

Equalizer migration snapshots record stale and conflicting states, keep
the original first backup, preserve the marker and ten bands plus preamp
as one curve, and reject a stale migration snapshot without overwriting a
newer curve. Local pending protection uses the merge state's pending keys
until the asynchronous commit completes instead of a duplicate local
pending set cleared at flush time.

## Local checks

Base revision: `d2705cb39173cefd5b2d02499d095aa439682350` on branch
`krf-review-fix-merge`. Host: Ubuntu 24.04, Linux 7.3.0-23-generic, GCC
15.3.0, Meson 1.10.1, Ninja 1.13.2, GTK 4.24.1, GLib 2.90.0, Cppcheck
2.21.0, just 1.45.0. Tests used the debug Meson profile and the isolated
test runner profiles, displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Focused configuration, preferences, equalizer, migration, two-core launch, preset live, inventory and architecture tests | `just test test-config-sync test-prefs-config test-prefs-config-sync test-prefsclient test-config-persist test-config-persist-recovery test-config-eq test-eq-store-migration test-two-core-launch test-prefs-launch test-prefs-preset-live test-prefs-save-local test-prefs-general-reload test-cvr-upgrade test-cvr-default test-inventory test-architecture-guard test-vis-host-early-exit test-vis-host-lifecycle test-eq-state test-equalizer-window` | Passed; `Ok: 21, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed, changed-code Meson and just formatting ok |
| Guards | `sh tools/ci-steps.sh architecture-guard`; `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard`; `sh tools/ci-steps.sh encoding-guard` | Passed |
| Working-tree file length and comment ratio for the changed and new C files | `python3 tools/check-file-length.py --baseline tools/file-length-baseline.txt ...`; `python3 tools/check-comment-ratio.py ...` | Passed; merge state split into `xmms/config_merge_state.c`, all changed files under 500 lines and 5% comments |
| Controlled warning policy | `just warning-policy` | Blocked by an unrelated pre-existing `-Werror` failure in `tests/cmdline-deny-self-socket.c` (`'_GNU_SOURCE' redefined`); `clang` is not installed |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host.
Pinned CI has not run for this branch.

## Coverage added

- `test-config-sync`: replacing-journal external edit `snap_distance=30`,
  unrelated `dim_titlebar` save, second no-dirty save, stale journal
  cleanup, journal write failure surfaced, same-key conflict observer and
  second save not overwriting the winner, EQ group conflict stale and
  conflict flags, stale migration snapshot with preserved backup, and the
  two-process first-run migration interleaved with unrelated preference
  edits plus a same-curve conflict. The two-process child asserts one side
  sees an EQ conflict and its in-memory curve matches the saved winner.
- `test-prefs-config-sync`: local pending protection remains active until
  the async commit completes.
- `test-two-core-launch`: stale startup journal is ignored, the first-run
  migration runs while unrelated preference edits are applied, the shared
  curve conflict keeps the winner, the backup matches the original, and
  the equalizer checks use bounded condition polling instead of fixed
  sleeps.
- `test-config-eq`: same-key conflict keeps the saved curve and reports
  stale/conflict state.

## ad8q.2.4 evidence

The two-process migration test starts both children from the same legacy
`equalizer_preamp=10` / `equalizer_band0=-10` profile while the profile
directory is locked, lets both prepare edited curves and unrelated
preference edits (`dim_titlebar`, `snap_distance`,
`pause_between_songs_time`, `show_numbers_in_pl`), then releases the
writers. It asserts the first backup equals the original legacy file, the
marker and all eleven gain values belong to one winning curve, both
children's unrelated preference edits survive, at least one child reports
the equalizer conflict, and the losing child's in-memory curve equals the
saved winner. The separate stale-snapshot case verifies `stale` and
`conflict` are reported, the backup is unchanged, and a repeated stale
save does not overwrite the newer curve.

## Risks

- The sync journal is a full snapshot of the merged configuration, so a peer
  reads the whole file on each atomic replace even though only known shared
  preferences are applied live.
- Conflict notification reuses the save-observer error path; the player
  shows the conflict message while the journal reconciles the in-memory
  preference value asynchronously.
- A journal write failure fails and retries the save after the config file
  rename already succeeded; a permanent journal failure keeps the save in
  the retry/failed state even though the configuration file holds the new
  values.
