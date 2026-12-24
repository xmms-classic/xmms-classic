# graft and unslop trigger walkthrough

Aligned files: `AGENTS.md`, `.agents/skills/graft/SKILL.md`, and
`.agents/skills/unslop/SKILL.md`.

The narrow rules:

- `graft` answers source navigation, behavior, symbol, and change-impact
  questions. Beads updates, PR metadata lookups, and background notifications
  alone need no `graft` call.
- `unslop` applies to durable human-facing writing and final replies. Interim
  progress messages and tool chatter are excluded.
- No turn carries a mandatory graft token-savings footer.

## Symbol rename

Before: `graft` described itself as required for "ANY task here", so a rename
triggered broad source reading and a mandatory savings footer.

After: the agent asks `graft callers OldSymbol --depth 2` before the rename,
edits the named locations, and runs the focused test. The reply has no savings
footer.

Verification: the skill description now names source navigation and
change-impact analysis, and `AGENTS.md` sends structural source questions to
`graft`. The footer section is gone from the skill.

## Tracker-only task

Before: "For ANY task here" implied a graft call even to claim a bead or update
a status.

After: the agent runs `bd update <id> --claim` or `bd comment <id> ...` and does
not call `graft`. If the comment is durable text, unslop applies to that
comment. No source lookup happens.

Verification: the routing table in `AGENTS.md` and the graft skill description
both state that Beads updates need no graft call.

## Interim update

Before: unslop covered "anything a person will read", including a progress line
such as "Launched background task; waiting."

After: the interim update is plain tool progress and skips unslop. The same
agent applies unslop when writing the durable issue, commit, or final reply.

Verification: the unslop description and "When to apply" section list durable
writing and final replies, and explicitly skip interim progress messages and
tool chatter.

## PR description

Before: broad graft wording could invite source lookup while filling a PR body.

After: the agent uses the PR metadata already in hand, does not call `graft`,
and runs the title and body through unslop before posting. The body still cites
the Beads ids and local or CI evidence.

Verification: `AGENTS.md` limits graft to source questions and keeps unslop for
PR titles and bodies.

## Final reply

Before: the final reply closed with a graft savings tally even when only tracker
or CI commands ran.

After: the final reply uses unslop. It has no token tally. A graft call happened
earlier only because the task asked a source question.

Verification: the graft skill contains no per-turn savings requirement, and the
unslop skill includes final replies in its scope.
