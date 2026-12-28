# Issue tracker: beads (bd)

Issues and specs for `xmms-classic/xmms-classic` live in the repository's beads database, `.beads/`, managed with the `bd` CLI (v1.3.x, installed as `bd` and `beads`). The database is committed to git, so issues travel with clones and are reviewable in pull requests.

Issue IDs look like `xmms-classic-<hash>` (e.g. `xmms-classic-a3f2dd`); the prefix is stored in the beads database and can be changed with `bd rename-prefix`. Always quote IDs in full — there is no `#42` number space.

GitHub remains the public face for humans (`SECURITY.md` and `docs/manual.md` point there). When an issue mirrors a GitHub issue, record it with `--external-ref gh-<n>` at creation time.

## Conventions

- **Check the workspace first**: `bd context` prints the beads dir, repo root, and database (`xmms_gtk4`); `bd where` resolves the workspace. Run `bd` from inside this checkout only — never file issues into another repository's database. This replaces the old "confirm the GitHub repo before the first `gh issue create`" check.
- **Create an issue**: `bd create "Title" --description "..." -t task -p 2 --json`. Long bodies: `--body-file -` reads stdin. Also useful: `--acceptance`, `--design`, `--parent`, `--deps`, `--external-ref`, `--due`. Types: `bug|feature|task|epic|chore|decision|spike|story|milestone`. Priorities: `0` critical … `4` backlog (default `2`). There is no `--labels` flag — apply labels afterwards with `bd tag`.
- **Read an issue**: Load only the fields you need instead of context-heavy full nested JSON: `bd show <id> --json | jq '{id,title,description,acceptance_criteria,dependencies:[.dependencies[]|{id,status,dependency_type}]}'`, or `bd show <id> --brief` when a short summary is enough. For fuller detail, `bd show` also takes `--children`, `--include-comments`, `--include-dependents`, `--refs` (reverse lookup), `--brief-deps`, and `--long`.
- **List issues**: `bd list --status open --json` (comma-separated for multiple statuses; `--all` includes closed), with `--label`, `--label-any`, `--parent`, `--type`, `--sort`, `--brief`. For anything more complex use the query language: `bd query "status=open AND priority<=2 AND assignee=none" --json`.
- **Make an issue a sub-issue of a parent**: create with `bd create ... --parent <parent>`, or reparent afterwards with `bd update <child> --parent <parent>` (empty string removes the parent). List children with `bd children <parent>` or `bd list --parent <id>`. Without a parent link, put `Part of <parent-id>` at the top of the child description.
- **Blocking**: `bd dep add <blocked> <blocker>` (equivalently `bd dep <blocker> --blocks <blocked>`; `bd dep relate` for a bidirectional `relates_to` link, `bd dep remove` to undo). Cycles are rejected. A ticket is unblocked when every blocker is closed. Dependency-blocked issues keep `status=open`, so find them with `bd blocked`, not with a status filter.
- **Count open blockers**: `bd dep list <id> --json | jq '[.[] | select(.status != "closed")] | length'` (0 means startable). `bd show <id>` embeds `dependencies[]` with each blocker's `status`; the narrowed read above selects it.
- **Comment on an issue**: `bd comment <id> "..."` (`--file` or `--stdin` for long text). Append to the notes field instead with `bd note <id> "..."`.
- **Apply / remove labels**: `bd tag <id> <label>` / `bd label remove <id> <label>`; inspect with `bd label list <id>` and `bd label list-all`. Labels are free-form strings, so the vocabulary in `docs/agents/triage-labels.md` is enforced by convention, not by the tool.
- **Claim / release / assign**: `bd update <id> --claim` atomically claims (sets assignee to you, status to `in_progress`); `bd unclaim <id>` releases; `bd assign <id> <name>` assigns to someone else; `bd reclaim` recovers a stale claim from a crashed worker. `bd heartbeat <id>` refreshes a lease.
- **Close**: post the explanation first — `bd comment <id> "..."` — then `bd close <id> --reason "..."`. Reopen with `bd reopen <id>`.

## Storage and sync

The Dolt database under `.beads/` is the source of truth; `.beads/issues.jsonl` is a passive export for viewers and interchange, **not** the sync protocol. Commit `.beads/` changes together with the work they describe. Once this repository has a git remote, `bd dolt push` publishes issue history to `refs/dolt/data` on that remote. Do not hand-edit `.beads/` files.

## Pull requests as a triage surface

Pull requests still live on GitHub and are handled with the `gh` CLI; only issues moved to beads. A bare `#<n>` in PR discussion always means a pull request (or a GitHub issue that has not been migrated), never a bead — resolve with `gh pr view <n>`.

On `gh` 2.46, `gh pr edit` can fail with a retired GraphQL field; update a
pull request body through the REST API instead:
`gh api -X PATCH repos/xmms-classic/xmms-classic/pulls/<n> -F body=@file.md`.

**PRs as a request surface: no.** _(Set to `yes` if this repo treats external PRs as feature requests; the `triage` skill reads this flag.)_

When set to `yes`, PRs run through the same labels and states as issues, using the `gh pr` equivalents — but the tracking issue itself is a bead:

- **Read a PR**: `gh pr view <number>`, then `gh pr view <number> --comments` (off a TTY, `--comments` prints only the comments, not the body), and `gh pr diff <number>` for the diff.
- **List external PRs for triage**: `gh api --paginate 'repos/{owner}/{repo}/pulls?state=open' --jq '.[] | select(.author_association | IN("OWNER","MEMBER","COLLABORATOR") | not) | {number, title, author: .user.login, author_association, labels: [.labels[].name]}'`.
- **Comment / label / close**: `gh pr comment`, `gh pr edit --add-label`/`--remove-label`, `gh pr close`.

## When a skill says "publish to the issue tracker"

Create a bead (see **Create an issue** above).

## When a skill says "fetch the relevant ticket"

Read it as in **Read an issue** above.

## Wayfinding operations

Used by the `wayfinder` skill. The **map** is a single bead with **child** beads as tickets.

- **Map**: a single bead labelled `wayfinder:map`, holding the Notes / Decisions-so-far / Fog body: `bd create "Wayfinding map ..." --description "..." --json`, then `bd tag <map> wayfinder:map`.
- **Child ticket**: a bead parented to the map (`--parent <map>` or `bd update <child> --parent <map>`) and labelled `wayfinder:<type>` (`research`/`prototype`/`grilling`/`task`). Once claimed, the ticket's assignee is the driving dev.
- **Blocking**: see **Blocking** under Conventions.
- **Frontier query**: `bd list --parent <map> --status open --json`, drop any with an open blocker (see **Count open blockers**) or an assignee (`bd query "parent=<map> AND status=open AND assignee=none" --json`); first in map order wins.
- **Claim**: `bd update <id> --claim`, the session's first write.
- **Resolve**: `bd comment <id> "<answer>"`, then `bd close <id> --reason "<answer>"`, then append a context pointer (gist + link) to the map's Decisions-so-far with `bd note <map> "..."`.
