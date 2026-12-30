# wmxmms responsive client verification

Ticket: xmms-classic-krf.5.6 (Keep wmxmms responsive).

## Change

`wmxmms` now runs playback state, subscription notifications, track-length
lookup and every playback or window command through background workers. The
GTK timer reads a copy of the latest cached state and never calls the control
socket. Subscribed cores update the cache from v2 playback and position
notifications; legacy and unsupported cores use asynchronous v1 polling and
one-shot commands in the same workers.

The command worker keeps transport, window, seek and playlist operations in
arrival order. Consecutive pending volume changes replace the queued volume
value, while an in-flight request is allowed to finish and the final value is
then sent, including on slider release. GTK remains free during delayed replies
and during volume drags. Position notifications continue to update the cached
state while a volume or button reply is delayed, and the UI consumes the
latest state at its fixed timer rate instead of building a notification queue.

The architecture doc and external-control doc describe the adopted client.

## Local checks

Tested revision: `a7de759aa0f5504b25e4ff7d5b8d80ec61aaa2dc` on branch
`feat/krf-5-6-wmxmms`, based on integration tip
`28bf4105aa30fef13c63b1edc7d73edb45fa1d33` (`integration/xmms-classic-krf`). Host: Ubuntu 24.04, GCC, Meson
1.10.1, GTK 4, isolated test-runner profiles, private displays and sockets.

| Check | Command | Result |
| --- | --- | --- |
| Focused wmxmms, control and guard tests | `just test test-wmxmms-playback test-wmxmms-async test-wmxmms-dock test-ctrlserver test-ctrlserver-registry test-inventory test-architecture-guard` | Passed; `Ok: 7, Fail: 0, Skipped: 0` |
| C lint and changed-code quality | `just lint` | Passed; Cppcheck 2.21.0 baseline passed; Meson and Justfile formatting ok |
| Architecture guard | `python3 tools/check-architecture.py --quiet` | Passed |
| File length and comment ratio | `sh tools/ci-steps.sh file-length-guard`; `sh tools/ci-steps.sh comment-ratio-guard` | Passed |
| Encoding guard | `sh tools/ci-steps.sh encoding-guard` | Passed |
| Change scope | `just checks-for-diff integration/xmms-classic-krf` | Reported player scope and recommended `just test test-wmxmms-async test-wmxmms-dock`, `just lint`, encoding and architecture guards |

Skipped local tools reported by `just lint`: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint` are not installed on the host. Pinned
CI has not run for this branch.

## Coverage added

- `test-wmxmms-async` uses the fake control peer and real control protocol
  codecs to test a subscribed slow peer, a legacy-only peer and a vanished
  core. It checks coalesced volume with the final value preserved, ordered
  button commands, track-length lookup, playlist and window commands, and
  position notification updates while a volume reply is delayed.
- `test-wmxmms-dock` launches the real `wmxmms` binary on a private Xvfb
  display against the fake control peer. It drags the volume slider and clicks
  transport buttons against both a slow subscribed peer and a legacy-only
  peer, then checks the final volume, ordered commands, window liveness and
  absence of X errors.
- Existing `test-wmxmms-playback` cases still cover subscription recovery,
  replacement cores, intentional exit and legacy/unsupported fallback.

## Risks

- The command worker uses existing synchronous one-shot v1 calls off GTK with
  no socket deadline. A peer that accepts a connection and never replies can
  hold that worker, delaying later queued commands and client teardown; GTK
  stays responsive because it reads only cached state.
- Fallback state polling can block the state worker on a slow getter, leaving
  the last cached state visible until the getter returns.
- Volume coalescing only combines adjacent pending volume entries. An
  intervening button command keeps arrival order and prevents later volume
  updates from merging across it, so some intermediate values may still be
  sent.
