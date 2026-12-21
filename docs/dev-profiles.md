# Worktree development profiles and local container checks

How one developer works on several XMMS features in parallel worktrees on
one desktop: `make run`, `make test-local TESTS=...` and `make gate-local`,
as approved in [docs/parallel-development.md](parallel-development.md).
The design there stays normative; this page records what is implemented and
where state lives.

## Commands

| Command | What happens |
| --- | --- |
| `make run` | Bring the native build up to date (10-minute bound behind the per-worktree build lock), then launch `./xmms/xmms-classic` with this worktree's development profile. A failed or timed-out rebuild stops the launch. |
| `make test-local TESTS=test-xentry` | Build and run the named tests in a fresh disposable container (10-minute bound, 2 minutes per test executable). Names resolve against the tests/Makefile inventory; unknown or empty selections are rejected. |
| `make test-local` | Run the documented smoke suite in the same environment: `test-xentry`, `test-util-header`, `test-xmms-paths`, `test-charset-repair`, `test-ctrlproto`, `test-ctrlsocket-address`, `test-text-filter`, `test-jtf-search`, `test-eq-state`, `test-vis-frame`. |
| `make gate-local` | The full CI gate — configure, build, check, lint, distcheck — in clean containers, one per step, within a 45-minute overall bound. Nothing is reused across gate runs. |

Every bound kills the owned process tree and any container on timeout,
keeps a log naming the stalled operation, and fails without retrying.
Manual playback and debugger sessions are exempt.

## Development profiles

Each worktree has a persistent ID created at setup, stored in the worktree's
Git admin area (`<main-repo>/.git/worktrees/<name>/xmms-profile-id`), outside
the checkout. Removing the worktree and checking out a fresh one at the same
path mints a fresh ID. The profile data itself lives in the home directory
and survives worktree removal until explicitly deleted:

```text
~/.local/share/xmms-classic/worktree-profiles/<id>/
  user/     XMMS_USER_DIR: settings, playlists
  tmp/      private TMPDIR: filesystem control sockets, no shared
            abstract socket names
  logs/     build logs from make run
  runs/     per-run container state; failure runs are kept, success is
            cleaned up
~/.cache/xmms-classic/worktree-profiles/<id>/
  focused/  private writable build copy reused by focused runs only;
            wiped automatically after an interrupted build
```

`tools/worktree-profile.sh` manages the registry: `ensure` (idempotent,
run by the make targets), `list` (retained profiles by ID and last known
path), `delete <id>` (profile plus cache, explicit only), and
`prune-cache <id|path>` (drop only the container build cache, for example
after a direct `git worktree remove`).

The player core and the control clients it spawns inherit `XMMS_USER_DIR`
and `TMPDIR`, so a worktree's player, its preferences client and its vis
clients share one private profile and one private control socket. Manual
`wmxmms` or debugger launches must export the same variables, printed by
`tools/worktree-profile.sh ensure`. Direct `./xmms/xmms-classic`
invocation is unchanged and still uses the usual `~/.xmms` profile.

## Container checks

Rootless Podman runs the same digest-pinned Ubuntu Noble image CI pins
(see `ci/Dockerfile` and the `IMAGE` line in
`.github/workflows/release-gates.yml`); override with `XMMS_CI_IMAGE` only
for deliberate local rebuilds. The image is pulled before an offline run
starts; a failed pull stops the run. Containers run with `--init --rm
--network=none`, no host session sockets, no audio devices and no ALSA
null override, matching CI device isolation.

Before each run the sources are snapshotted: tracked and untracked-but-not-
ignored files, including uncommitted edits and deletions, excluding build
products, Git metadata and local tracker state. If the tree changes during
capture the run fails and can simply be rerun. Focused runs sync that
snapshot into the per-worktree build copy and reuse its compilation
outputs; gate runs build from scratch in clean containers. Runtime state
stays out of the cache, each run gets its own Xvfb display, session bus,
HOME, runtime dir and TMPDIR, and per-test logs are kept for failures.
