# Upstream reproducer: polling after background launch

Sanitized fixture: `tools/opencode/fixtures/upstream-background-polling.json`.

## Command and version

```sh
opencode --version
python3 tools/opencode/replay.py --scenario upstream-polling
```

Observed version: `opencode v2.6.6`.

The replay uses an isolated project, a local OpenAI-compatible mock provider,
and no repeated-read guard. Scripted model steps:

1. Launch background shell `sleep 2.5; echo finished`.
2. Poll `git rev-parse --short HEAD`.
3. Poll `git status --porcelain`.
4. Read `<project>/sample-pr.md`.
5. Poll `git rev-parse --short HEAD` again.
6. Poll `git status --porcelain` again.
7. Read `<project>/sample-pr.md` again.
8. Reply `Polling finished.`
9. Reply `Background completed.`

## Expected

After background launch with no independent work, the turn yields without
polling, sleeping, extra messages, or repeated model calls. Completion resumes
work once.

Model requests: 3. Tool calls: 1. Poll calls: 0.

```text
cli tool shell sleep 2.5; echo finished [background] status=completed
cli step_finish reason=tool-calls
cli text Launched background task; waiting.
cli step_finish reason=stop
cli background_wait
cli text Background completed.
cli step_finish reason=stop
```

## Actual

OpenCode executes all six polling calls while the background job runs because
no supported hook suspends the active turn. The runtime suspends only after the
model stops calling tools.

Model requests: 9. Tool calls: 7. Poll calls: 6.

```text
cli tool shell sleep 2.5; echo finished [background] status=completed
cli step_finish reason=tool-calls
cli tool shell git rev-parse --short HEAD status=completed
cli step_finish reason=tool-calls
cli tool shell git status --porcelain status=completed
cli step_finish reason=tool-calls
cli tool read <project>/sample-pr.md status=completed
cli step_finish reason=tool-calls
cli tool shell git rev-parse --short HEAD status=completed
cli step_finish reason=tool-calls
cli tool shell git status --porcelain status=completed
cli step_finish reason=tool-calls
cli tool read <project>/sample-pr.md status=completed
cli step_finish reason=tool-calls
cli text Polling finished.
cli step_finish reason=stop
cli background_wait
cli text Background completed.
cli step_finish reason=stop
```

## Missing OpenCode control

OpenCode v2.6.6 has tool hooks that can reject individual calls, but no
supported control lets a plugin suspend or hand off an active turn when a
background job starts, and tool dispatch does not deduplicate repeated unchanged
reads. An upstream fix needs a scheduler or tool-dispatch control that either
yields the turn for background work or deterministically bounds repeated reads
while preserving independent work.

The local guard in `.opencode/plugins/repeated-read-guard.js` is a partial local
mitigation. It blocks repeated unchanged successful reads after the first read
and permits independent targets, relevant changes, retries, and fresh input. It
does not provide the missing runtime suspension or stop the first poll.

## Retest instructions

After an OpenCode update:

1. Run `python3 tools/opencode/replay.py --scenario upstream-polling`.
2. Require 3 model requests, 1 tool call, 0 poll calls, and the expected trace
   above.
3. Run `python3 tools/opencode/replay.py` to reconfirm background yield,
   handoff completion, independent work, and local guard behavior.

This reproducer is prepared for maintainer approval before filing upstream.
