# OpenCode repeated-read guard and replay

The local guard is `.opencode/plugins/repeated-read-guard.js`. It uses OpenCode
v2.6.6 supported plugin hooks and stays outside the XMMS build and CI jobs.

## Supported controls tested

| Control | Supported in v2.6.6 | Use |
| --- | --- | --- |
| `ctx.tool.hook("execute.before")` | Yes | Inspect tool input, reject a repeated unchanged read by throwing |
| `ctx.tool.hook("execute.after")` | Yes | Record completed successful results, failed calls, and state-changing tools |
| `ctx.session.hook("prompt")` | Yes | Clear guard state for fresh user input |
| `ctx.event.subscribe` | Yes | Observe `experimental.job.updated` and `session.synthetic` events; clear on background completion |
| Suspend an active model turn | No supported hook | Runtime suspends only after the model ends its turn; see the upstream reproducer |

`experimental.job.updated` also fires for foreground shell probes. The guard
records a job as background only after seeing status `running`, so foreground
`git status` and `git rev-parse` completions do not reset the limit.

## Workflow selection and source reads

For a leading `@implement-spec` ticket request, `workflow-routing.js` adds
the project skill to the V2 prompt before the first model request. A selected
skill already supplies that attachment. Both routes check `skill` permission.
On OpenCode 2.6.6 a denial stops the request with CLI exit 1. A quoted example
or an embedded mention leaves the prompt unchanged.

The guard asks each session to use Graft before broad source discovery.
It recognizes whole source files, requests over 160 lines, simple `cat`,
`sed`, `head` and `tail` commands and recursive searches. Use `graft ask "<question>" --source`
for structure. A completed query attempt, including a failed lookup, permits
fallback until the next user prompt. A known file range of up to 160 lines
can be read directly. Documentation and metadata stay available.

For an unchanged source file, the guard checks large ranges across shell and
`read` calls. It suggests missing lines when at least 100 lines overlap and
cover at least half the new range, or when an open-ended range overlaps by
at least 100 lines. Ambiguous shell syntax and commands that may change state
pass through unchanged. Each worker keeps its own history.

## Exact repeats

The guard tracks read-like calls: `read`, `grep`, `glob`, and simple shell probes
for `git rev-parse --short HEAD`, `git rev-parse HEAD`, `git status`, and
`gh pr view` or `gh pr list`.

- Limit: 1 completed unchanged successful call per identity per state
  generation. The next identical call is rejected with a repeated-read error.
  Alternating HEAD, status, and PR reads are separate identities, so each first
  read is allowed and each repeated read is blocked.
- Identity: tool plus canonical input target and arguments. For a file read, a
  changed file modification time or size permits a new read. The session report
  separately uses result digests to distinguish changed revisions.
- Failed calls: tool errors and shell commands with nonzero exit are not
  recorded as successful reads, so retrying a failed call is allowed.
- Different targets: another path, pattern, command, or workdir is a different
  identity and is allowed.
- Relevant changes: a successful `write`, `edit`, `patch` or potentially
  mutating shell command, or a background job completion, clears the session's
  read history. A changed file stat invalidates entries for that file.
- Fresh input: the prompt hook, background completion notification, and
  synthetic session events clear read state.
- State is in memory per OpenCode server session. A restart starts a fresh
  generation.

## Replay command and observed trace

Replay version: `opencode v2.6.6`.

```sh
python3 tools/opencode/replay.py
python3 tools/opencode/replay.py --scenario guard-repeated-reads
python3 tools/opencode/replay.py --scenario workflow-discovery --json
python3 -m unittest tools/opencode/test_session_report.py
```

The replay creates a temporary Git project with isolated home, configuration,
data, cache and state directories. It scripts responses on a loopback provider.
The default run removes these directories on exit.

`workflow-discovery` sends the same synthetic ticket request as plain text
and with a V2 skill attachment. A fixture hook supplies the attachment. Each
control uses the compact catalog alone. The other runs load all project plugins.
The mock counts copies of a marker in the workflow body on every request,
including the first. It also tests a denied skill and a discussion of the syntax.

Compare `observed` for `plain-control` and `plain`, or `structured-control`
and `structured`. Each array has one value per parent request. `source_lines`
counts occurrences of synthetic source lines, including repeats. `message_bytes`
measures the UTF-8 size of the serialized message array. `delegation_bytes`
is that size when the parent calls `subagent`. The mock checks that the child
gets the ticket, file ownership and discovery constraint without the parent's
source output. The script fixes the handoff and tool sequence, so these counts
cannot predict live model choices, token use or time to delegation.

`worker-discovery` runs a general subagent inside the isolated server. The
mock scripts a chained source dump, a Graft lookup that reports an unindexed
file, two overlapping ranges and a three-line read. `worker_source_lines`
counts source lines in the child's requests only.

Observed results:

- `background-yield`: 3 model requests, one background shell call, no polling
  calls, `background_wait` observed, one completion event, completion resumes
  work once.
- `background-handoff`: 3 model requests, one resume, completion event arrived
  while the handoff response was in flight.
- `background-failure`: 3 model requests, no polling, and one resume when the
  background command exited with status 2.
- `independent-work`: 4 model requests; an independent `read` completed while
  the background job was still running, then completion resumed work once.
- `guard-repeated-reads`: 17 scripted steps across two prompts in one server
  session. First HEAD, status, and PR reads succeeded. The second unchanged
  reads were blocked. A different target with identical content succeeded.
  Failed shell calls were allowed twice. A successful write cleared the state,
  then HEAD, status, and PR reads succeeded again. Fresh user input cleared the
  state in the same session and permitted a new HEAD read.
- `upstream-polling`: no-guard run made 9 model requests, executed 6 polling
  calls plus the background launch, and resumed once on completion.

Observed guard trace for `guard-repeated-reads`:

```text
allow shell git rev-parse --short HEAD
success shell git rev-parse --short HEAD count=1
allow shell git status --porcelain
success shell git status --porcelain count=1
allow read <project>/sample-pr.md
success read <project>/sample-pr.md count=1
blocked shell git rev-parse --short HEAD previous=1
blocked shell git status --porcelain previous=1
blocked read <project>/sample-pr.md previous=1
failed shell sh -c 'exit 3'
failed shell sh -c 'exit 3'
allow read <project>/other-a.txt
success read <project>/other-a.txt count=1
allow read <project>/other-b.txt
success read <project>/other-b.txt count=1
clear reason=write-success
allow shell git rev-parse --short HEAD
success shell git rev-parse --short HEAD count=1
allow read <project>/sample-pr.md
success read <project>/sample-pr.md count=1
allow shell git status --porcelain
success shell git status --porcelain count=1
clear reason=fresh-input
allow shell git rev-parse --short HEAD
success shell git rev-parse --short HEAD count=1
```

Observed trace for `background-yield`:

```text
cli tool shell sleep 0.4; echo finished [background] status=completed
cli step_finish reason=tool-calls
cli text Launched background task; waiting.
cli step_finish reason=stop
cli background_wait
cli text Background completed.
cli step_finish reason=stop
```

## Outstanding runtime control

The local guard bounds repeated reads. It cannot stop the first poll or suspend
an active model turn that keeps calling different tools. The sanitized upstream
reproducer, expected trace, actual trace, and retest instructions are in
`docs/agents/opencode-upstream-background-repro.md` and
`tools/opencode/fixtures/upstream-background-polling.json`.
