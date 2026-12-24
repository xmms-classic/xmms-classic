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
python3 -m unittest tools/opencode/test_session_report.py
```

`opencode session export --sanitize` redacts transcript text, tool inputs, tool
outputs, and metadata. Keep raw exports local and do not commit them. Use
`--sanitize` only when sharing a minimal redacted export. The report flags
redacted or missing fields as unavailable instead of guessing.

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
- Unavailable fields are listed explicitly. Structural counts remain possible
  when content is redacted; command grouping, rereads, status-only messages, and
  nested metadata become unavailable.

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

No upstream field request is required for raw v2.6.6 exports; all fields used for
the measurement totals are present. If maintainers want sanitized reports
without raw content, the upstream request would add an opt-in non-sensitive
aggregate summary or structural metadata to sanitized exports. The attached
redacted fixture and test define the missing-field behavior: preserve structural
counts and flag content-dependent counts unavailable.
