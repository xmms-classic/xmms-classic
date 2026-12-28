# Graph maintenance

`graft/INDEX.md` lists the Markdown cards. After editing, query the CLI for
current spans. Routine edits need no rebuild.

If a checkout change left the index pointing at missing paths and symbol
lookup failed, run `graft build` to refresh it. This rebuilds the language
model layer. Add `--deep` only when asked for a concept map. `graft check`
exits nonzero for stale `graft/` output in CI.

## MCP equivalents

Use the same query rules when the graft MCP server is connected.

| CLI | MCP tool |
| --- | --- |
| `ask` | `graft_find_code` |
| `grep` | `graft_find_all` |
| `skeleton` | `graft_file_api` |
| `callers` | `graft_trace_calls` with `direction` and `depth` |
| `map` | `graft_repo_map` |
| `check` | `graft_check_freshness` |
