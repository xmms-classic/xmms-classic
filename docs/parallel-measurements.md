# Worktree measurements

On the 12 CPU Ubuntu desktop, use one fresh detached worktree, then
three fresh worktrees started together. Use the pinned Noble image with
rootless Podman, networking disabled, Xvfb, a private session bus and
null audio. Start with an empty build directory in each worktree.
Append a newline to `libxmms/xentry.c` between cold and warm builds.
Run `test-xentry`. Record elapsed seconds and each container's cgroup
`memory.peak` and `pids.peak`. The peaks need not coincide.

## Before rollout

At `8eba4dd`, copy the source files into private writable directories.
Time `./configure` and `make -j12` together, then the incremental
`make -j12`, then building and running `test-xentry` in `tests/`.
The old commands have no slot queue. Concurrent builds compete for CPU.

The first pass took 69.51 seconds alone and 118.43 to 119.55 seconds
with three worktrees, including container startup. Peak memory and task
counts were 1,055 MiB and 167 alone. The three concurrent runs peaked
at 957 MiB and 156 tasks, 1,019 MiB and 125 tasks, and 903 MiB and 132
tasks respectively.

A second pass timed each phase inside the containers, in seconds:

| Worktree | Configure and build | Warm build | Compile test | Run test | Peak MiB | Peak tasks |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Alone | 41.99 | 24.68 | 0.609 | 0.011 | 1056 | 167 |
| Concurrent A | 64.93 | 37.44 | 0.598 | 0.011 | 936 | 134 |
| Concurrent B | 63.56 | 37.74 | 0.636 | 0.011 | 987 | 167 |
| Concurrent C | 64.36 | 37.49 | 0.628 | 0.011 | 991 | 156 |

For [run 50614441750](https://github.com/xmms-classic/xmms-classic/actions/runs/50614441750),
GitHub reported 2 seconds queued and 7 seconds running for classification.
The sequential gate queued for 3 seconds and ran for 14 minutes 39 seconds.
Queue time is `started_at - created_at` for each job.

## Test cost audit

The `check` target has 96 prerequisites. They include ten shell tests,
compiler and source checks, and programs that exercise the player and
its plugins. Some programs run more than once with different arguments.
Keep all 96 targets, including the pixel comparisons.

For the full suite, use an offline container with four CPUs, no audio
device, a private home, a private session bus and Xvfb. The ALSA null
device consumes data immediately. In a trial run it reported 3,482 ms
of playback after about 10 ms, which violates `test-output-pacing`.
Use the same device access as CI for the comparison.

Time `./configure`, `make -j4`, `make check`, `make lint` and
`make distcheck` in order. In a disposable copy of `tests/Makefile`,
record elapsed time around each compiler command and around each test
program or script. Include linking in compiler time. Apply a 120 second
timeout to each invocation, including the copy in the distribution.
Count shell tests with execution, including any setup they perform.

### Ranked costs and before/after

Both comparison runs use the same script, the same pinned image digest,
four CPUs, no network, no audio device, a private home, a private
session bus and Xvfb. Every compiler command and test run is wrapped
with a 120 second timeout. The before run snapshots `8e4c33e`; the
after run snapshots the audit tip. Both runs execute the same 91 test
invocations per stage, checked programmatically, and no invocation hit
the timeout in either run.

| Stage | Before (s) | After (s) | Change |
| --- | ---: | ---: | ---: |
| `./configure` | 12.96 | 12.87 | unchanged |
| `make -j4` | 38.03 | 37.38 | unchanged |
| `make check` | 354.00 | 276.45 | −77.55 |
| `make lint` | 35.08 | 34.40 | unchanged |
| `make distcheck` | 437.06 | 389.98 | −47.08 |
| Gate total | 877.13 | 751.08 | −126.05 (−14%) |

Ranked execution costs in `make check` (seconds, before → after):

| Test | Before | After | Note |
| --- | ---: | ---: | --- |
| test-save-dialog | 48.79 | 14.77 | waits for the chooser to settle, then for its unmap, instead of fixed sleeps |
| test-c-lint.sh | 34.88 | 0.10 | checkout check leaves the full scan to `make lint`; distcheck keeps its scan (35.35 → 34.63) |
| test-menu-flyout-edge | 26.43 | 26.37 | kept unchanged: the pointer waits are the coverage |
| test-hidpi-startup | 22.49 | 21.89 | kept unchanged: unique startup path |
| test-golden-parity | 18.26 | 18.17 | kept unchanged: pixel parity |
| test-playlist-wheel | 11.31 | 11.22 | kept unchanged |
| test-dock-resnap | 7.99 | 7.93 | kept unchanged |

Total test execution fell from 239.07 to 169.00 s in `make check`.
Compilation is measured separately from execution. The thirteen
preset, menu and preference plugin targets recompiled the same eleven
sources once per target: 20.99 s per gate for the group. Building the
eleven shared objects once and relinking the consumers costs 10.50 s.
Total compiler time for tests fell from 88.74 to 76.92 s per gate
(43.55 + 45.19 → 38.05 + 38.87). Nothing outside the three changed
areas moved by more than 0.6 s per target, so no further cleanup is
justified by this data. The remaining large targets above are unique
coverage, and trimming their waits would trade reliability for
seconds.

### Coverage decisions

* The five preset binaries need different input files and assertions.
  For example, importing a partial preset preserves existing band values,
  while loading an incomplete profile fills missing fields with zero.
  Build their four common sources once. Reuse objects for the four menu
  and four preference plugin tests with matching compiler options too.
  Leave the visualizer fixtures separate because their defines vary.
* Keep the save dialog's four Escape cycles. Cancel only after the
  chooser settles for 500 ms. Pressing Escape while the chooser is
  still populating makes GTK log gtk_box_remove assertion failures in
  the player, which the CRITICAL scan treats as a failure. Without
  the settle the rewrite passed `make check` and failed `distcheck`
  in the same gate, and failed 4 of 4 native runs. Observe the dialog
  unmapping before opening the next one. Watch the player for eight
  seconds after the last cancel to catch delayed crashes. The old
  loop could pass even when the dialog stayed open. Removing the
  Escape call still fails the test with "Save playlist stayed open
  after Escape", so the faster loop keeps the regression coverage.
* Keep the menu pointer waits. They cover hover delays and check that a
  submenu stays open after the pointer leaves. An immediate assertion
  could miss a delayed dismissal.
* In a checkout, `make lint` runs the full Cppcheck scan. `make check`
  exercises the wrapper with clean and faulty fixtures and checks the
  command arguments. `distcheck` still scans the unpacked sources, where
  a missing file or suppression could change the result.
