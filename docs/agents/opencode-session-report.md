# OpenCode session report

`tools/opencode/session_report.py` analyzes one OpenCode session export without
changing XMMS build files or CI workflows. It works independently of the
repeated-read guard plugin.

## Commands

```sh
opencode --version
opencode session export <session-id> > /tmp/opencode/session.json
python3 tools/opencode/session_report.py /tmp/opencode/session.json
python3 tools/opencode/session_report.py --json /tmp/opencode/session.json
python3 tools/opencode/session_report.py < /tmp/opencode/session.json
python3 tools/opencode/session_report.py /tmp/opencode/session.json \
  --child /tmp/opencode/first.json --child /tmp/opencode/retry.json
python3 -m unittest tools/opencode/test_session_report.py
```

`opencode session export --sanitize` redacts transcript text, tool inputs, tool
outputs, and metadata. Keep raw exports local and do not commit them. Use
`--sanitize` only when sharing a minimal redacted export. The report flags
redacted or missing fields as unavailable instead of guessing.

## Reading the efficiency report

The report accepts V2 exports with `info` and `messages` at the top level or
inside the API's `data` object. Each session has its own `efficiency` block in
JSON. Missing measurements appear as `null` in JSON and `unavailable` in text.

- **Measured prompt tokens** show context occupancy at the start of a model
  step. Each assistant message needs `tokens.input`, `tokens.cache.read` and
  `tokens.cache.write`. Their sum includes cached context. The report shows
  the first and latest steps, the peak among measured steps and the number
  measured. A missing endpoint stays unknown. The export supplies no window
  limit for a percentage.
- **Cumulative tokens** come from `info.tokens`. Fresh input (`input`), cache
  reads, cache writes, output and reasoning each have their own counter.
  Reusing a prompt over several steps can make these totals much larger than
  the context window.
- **Estimated tool output** uses one token per four characters, rounded up
  after summing visible tool results. The five largest sources rank by text
  length. The report shows how many calls have readable text. Missing,
  redacted or non-text results leave the total unknown. The ranking still
  covers readable calls. Commands, file names and result text stay private.
- **Graft and Beads calls** count shell calls starting with `graft` or `bd`,
  including `bd show` piped to `jq`. Compound output stays under `shell`.
  Hidden commands make both counts unknown.
- **Before first delegation** compares the first prompt with the prompt for
  the first `subagent` call. Growth can be negative after compaction. Only
  earlier assistant messages contribute tool calls and estimated tool tokens.
  A completion notification alone gives no launch time.
- **Repeated targets** count mentions after the first of the same `read` path
  or literal path in simple `cat` and `sed -n` range commands, including
  chains joined by `;` or `&&`. Searches match `grep` or `glob` tool calls
  with identical arguments. Different line
  ranges, revisions and retries can share a path. Use the reread counts below
  to check for identical results.

Pass each direct child export once with `--child`. Each must have a distinct
`info.id` and an `info.parentID` matching the parent. Each `child_attempts`
entry reports its own usage and counts distinct read paths and searches shared
with the parent. Matching uses the exported strings, so paths in different
worktrees can differ. Shared targets suggest where to check for duplicate
work. Parent totals exclude all child transcripts.

## Report definitions

- Session boundary: one top-level exported session. Nested child transcripts
  are not part of that export; synthetic subagent references are counted
  separately by distinct child session ID and notification count. Export a
  child session separately to analyze its own messages.
- Assistant messages: top-level messages with `type: assistant`. A message with
  several parts counts once in message metrics.
- Tool calls and text parts: `tool` and `text` content parts across assistant
  messages.
- Output tokens: `info.tokens.output` from the export. The report records this
  source and marks tokens unavailable when the field is missing.
- Command groups:
  - HEAD reads: simple shell commands normalized to
    `git rev-parse --short HEAD`.
  - Status variants: simple shell commands starting with `git status`, including
    `--short --branch`, `--porcelain`, and `--porcelain=v1`. Compound commands
    containing `&&`, `;`, pipes, redirections, or substitutions are not grouped
    as simple status variants.
  - PR body reads: `read` tool calls whose target basename matches `*-pr.md` or
    `pr.md`.
  - PR title reads: `read` tool calls whose target basename matches
    `*-pr-title.txt` or `pr-title.txt`.
- Group totals include first calls and failed calls. Distinct identities,
  repeats after first, changed results, and failed calls are reported separately
  so group totals are not confused with repeat counts.
- Reread identity for `read`: tool, target path, offset/limit arguments, and
  result digest. Repeated command identity for `shell`: tool, normalized command,
  workdir, and result digest. Separate targets stay distinct. The same target
  with a different result is a changed revision, not a repeat. A failed call is
  counted as a failed call and a later success for that target is a legitimate
  retry, not a repeated unchanged read.
- Status-only message: assistant message with at least one text part, no tool
  parts, plain text without heading, list, table, or code fence, and at most 200
  visible characters. Mixed messages have both text and tool parts. A message
  with several parts counts once.
- The `unavailable` list covers these original metrics. Redacted exports retain
  structural counts but can hide command groups, rereads, status-only messages
  and nested metadata.

## Deterministic fixture

`tools/opencode/fixtures/session-report-events.json` is a sanitized representative
export. The unit test checks:

- 371 assistant messages, 418 tool calls, 322 text parts, and 53,122 output
  tokens.
- Group totals: HEAD 66, status 74, PR body 49, PR title 47; sum 236 of 418
  calls, rounded share 56%.
- Rereads 92, repeated commands 135, failed calls 1, successful retries 1,
  changed revisions 3, status-only messages 30, mixed messages 50, narrative-only
  messages 5, tool-only messages 286.
- Nested sessions referenced 1 with 2 notifications and no child transcripts.
- Separate targets, changed revisions, mixed messages with several parts,
  legitimate retries, and a redacted minimal export.

`tools/opencode/fixtures/session-report-redacted.json` is the minimal redacted
export attached for missing-field coverage.

`tools/opencode/test_session_report.py` builds synthetic V2 sessions for
prompt growth, output estimates, incomplete counters and child comparisons.

## Verification against an available export

OpenCode version at verification: `opencode v2.6.6`.

Exported session `ses_d59a1c0d6ffdaMkMvMngCzN9R7` showed:

- Full current export: 389 assistant messages, 447 tool calls, 329 text parts,
  64,800 output tokens. Four group totals remained 66, 74, 49, and 47; sum 236 of
  447 calls (53%). Rereads 115, repeated commands 138, failed calls 3, successful
  retries 0, changed revisions 14, status-only messages 3, mixed messages 319,
  narrative-only messages 7, tool-only messages 60, nested sessions referenced 6
  with 10 notifications, no unavailable fields.
- The earlier measurement point represented by the sanitized fixture has the
  exact 371/418/322/53,122 totals and 236/418 = 56% share.
- Sanitized export of the same session still reports 389 assistant messages, 447
  tool calls, 329 text parts, 64,800 output tokens, 319 mixed messages, and 60
  tool-only messages. Command groups, rereads, repeated commands, changed
  revisions, status-only messages, narrative-only messages, nested session
  references, failed calls, and retries are marked unavailable because inputs,
  outputs, text, and metadata are redacted.

This earlier verification covered the original metrics. The representative
fixture has session totals but lacks per-message prompt measurements.
