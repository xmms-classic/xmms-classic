---
name: pr
description: "Use when writing a PR body for XMMS Classic."
metadata:
  credits:
    skill: show-me
    author: Dex Horthy
    organisation: Humanlayer
    url: "https://github.com/humanlayer/skills/blob/main/plugins/show-me/skills/show-me/SKILL.md"
---

Use this template for the PR body:

```markdown
## Summary

<diagram, diff-sketch, or tree, plus the bead ids this PR closes>

## Evidence

- **Before:** <failing test/output or current behavior>
  **After:** <passing test/output or new behavior>

## Merge Danger

**Door:** <one-way or two-way>

**Blast Radius:** <one-word description>

<optional: potential ramifications of merge>
```

## XMMS Classic rules

- Keep prose brief. Use the user's domain language from `GLOSSARY.md`, and
  reference Beads ids (`xmms-classic-...`), not `#123` issue assumptions.
- Summary should state the user-visible change and list the Beads tickets
  resolved. A small tree, call-path sketch, or diff sketch helps when it makes
  the change shape obvious. Keep it compact.
- Evidence should list the expected CI tier from `just checks-for-diff`, the
  tested revision, exact focused checks run and their results, each skipped tool
  with its reason, and pinned CI image, run, and job outcomes separately. A
  local pass with unavailable tools is not complete CI coverage. Do not infer a
  cause from a job name; link logs and reproductions. Mention the full CI gate
  when it ran. For docs or agent-tooling changes, state the non-player fast path
  and proofread or standalone-test evidence. Follow
  `docs/agents/verification-reports.md` for the report shape.
- Merge Danger must include one-way or two-way door and blast radius. Call out
  ABI, plugin vtable, package, configuration, or release implications when
  relevant.
- Never mention personal paths, credentials, live radio URLs, or stored music
  collections. Do not include `.beads` files in the PR; push tracker changes
  separately with `bd dolt push`.
- Run the title and body through `unslop` before posting. If `gh pr edit`
  fails with the retired GraphQL field, update the body with
  `gh api -X PATCH repos/xmms-classic/xmms-classic/pulls/<n> -F body=@file.md`.
- Merge only when required checks are green and the branch is up to date.
  Use the repository's normal merge commit flow, then remove worktrees and
  remote/local branches and close the corresponding beads.
