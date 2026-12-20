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

For [run 50614441750](https://github.com/xmms-classic/xmms-classic/actions/runs/50614441750),
GitHub reported 2 seconds queued and 7 seconds running for classification.
The sequential gate queued for 3 seconds and ran for 14 minutes 39 seconds.
Queue time is `started_at - created_at` for each job.
