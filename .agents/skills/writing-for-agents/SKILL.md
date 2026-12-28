---
name: writing-for-agents
description: Write or revise skills, AGENTS.md, CLAUDE.md and agent references.
---

# Write instructions for agents

Start with the decision an agent needs to make. List the distinct situations
that change the next action. Keep one trigger per situation and test the
wording against a nearby task that should skip it.

## Decide what loads

- Put rules every task needs in `AGENTS.md`. Each word there and in advertised
  skill descriptions consumes context on every step.
- Put a task's procedure in its skill. Keep common decisions and hard
  constraints next to the step they affect.
- Move rare branches, long examples and reference tables to a separate file.
  At the decision point, name both the trigger and what the file answers.
  "For a failed release upload, follow `recovery.md`" gives the agent a reason
  to open the file. "See also" leaves the choice to chance.
- Keep one authoritative copy. Point to `--help`, a recipe or a config file
  for routine lookups. Preserve local conventions and failure modes the
  command itself cannot explain.

## Write the steps

1. Put actions in execution order. State each stopping condition in observable
   terms. "Account for every changed file" gives a reviewer a check they can
   finish. "Understand the diff" leaves the scope open.
2. Lead with a familiar verb or domain term. Use the same name throughout.
   State the desired action first. Reserve prohibitions for hard limits and
   give the safe action alongside them.
3. Group each rule with its exceptions. Separate discovery from edits when
   later steps tempt the agent to skip checks. Use a separate file or handoff
   when the next phase must stay out of context until a check passes.
4. Cut repeated instructions, synonyms for the same trigger, stale facts,
   and advice the agent already follows. Preserve executable examples when
   syntax or order matters.

## If this is a skill

- Match the `name` and directory ID. Put `description` in YAML frontmatter.
  For automatic discovery, lead with the task and include distinct triggers.
  Test both a prompt that should match and one that should go elsewhere.
- For explicit invocation only, use `disable-model-invocation: true` or
  `metadata` with `opencode/autoinvoke: false` for OpenCode alone. Keep a short
  human description. The user must remember the ID or have a way to find it.
- Split skills when they have independent triggers. Keep variants behind a
  single entry point if the agent must choose between them. If several manual
  skills share a reference, link the same plain file from each.

Before finishing, check every pointer from its caller's directory and walk
each distinct branch to its stopping condition. Compare the text loaded for
the common case before and after the edit.
