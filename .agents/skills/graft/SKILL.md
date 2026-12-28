---
name: graft
description: Locate symbols, trace behavior and assess source changes in XMMS.
---

# Query the source graph

Use the command that answers the question. Skip source lookup for tracker
updates, PR metadata and background notices. Most source tasks take one call.

## Choose a query

- **Where or how does this work?** `graft ask "<question>" --source` ranks
  matches and inlines up to eight lines per definition. Ask once per distinct
  question. For a failure, ask about the symptom, then trace the suspect if
  needed. Switch tools on weak hits. Avoid repeating equivalent queries.
- **Known symbol or every occurrence:** `graft grep "<pattern>"` searches
  indexed files by regex, groups hits by symbol and reports unreadable files.
  Use `--fixed` for literals, `-i` to ignore case. Prefer a bare name over a
  guessed signature. If the signature missed, strip it to the name. Use Grep
  directly for unindexed docs, configs or new files.
- **File API:** `graft skeleton <file>` lists types, functions and spans.
  Consult it once for the file you need.
- **Impact:** `graft callers <symbol> --depth 2` shows incoming references
  for review, deletion or signature changes. Before renames, refactors or
  multi-file changes, use `--depth all` to see every connected file. For
  outgoing dependencies use `--direction out`. Bare or qualified names work.
- **Architecture:** `graft map` identifies directory clusters and hubs.
  Follow only relevant hub cards. `--max-dirs N` widens the map.

## Use the result

- Scope `ask`, `grep` or `callers` with `--in <path>`. In a multi-repo
  workspace, use the hit's `[scope/]` prefix. Limit `ask` with `-n N`
  if the default eight hits are too many. Never pipe output through `head`,
  `tail` or `sed -n`. The CLI reports its own omissions.
- Edit or cite the returned `file:line` or `covers:` spans directly.
  For truncated code, read just the missing range or add `--full` to
  `ask --source`. Only follow up for missing details or exhaustive coverage.
- Queries refresh the graph, including uncommitted edits. Markdown cards in
  `graft/` can lag until the turn ends. If a path vanished after a branch
  switch, locate the symbol with `graft grep` before reading it.

For index maintenance, missing paths after a move, or the MCP equivalents,
see [REFERENCE.md](REFERENCE.md).
