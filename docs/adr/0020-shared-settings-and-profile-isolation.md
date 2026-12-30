# Resolve shared settings quietly and isolate development profiles

XMMS Classic keeps the latest deliberate edit to each shared setting
and resolves conflicts without interrupting playback. Separate profiles
let developers run several builds on one desktop without changing
the installed player's settings or sending it commands.

## Why a single player could report a conflict

XMMS Classic originally [recorded an empty configuration and wrote starter
settings](../../xmms/mainwin_config.c) on first launch. The starter file
contained `doublesize=FALSE`. If automatic scaling then selected a baseline
above 1x, the [next save](../../xmms/config_journal.c) requested `TRUE`.
The [merge](../architecture/shared-settings.md) saw three different
values: missing at load, `FALSE` on disk and `TRUE` in memory. A single
player could therefore treat its own startup write as a competing edit.

## Implemented changes

### First launch and save results

After successfully writing the starter settings, XMMS Classic uses
them as the starting point for later saves. Automatic scaling keeps
the legacy `doublesize` value separate from the user's Enlarge choice.
Existing configurations that rely on `doublesize` with automatic scaling
disabled retain their [fallback behaviour](0008-baseline-relative-skin-scale.md).

A successful merge produces at most a debug log entry for a conflict.
The player keeps the existing save error and retry controls for
failures such as an unwritable directory. Installed players retain
their normal profile and single-player default without new prompts.

### Players sharing a profile

Preferences submit only the settings the user changed. Each player
records the order of deliberate edits when it accepts them, so a
delayed write, retry or shutdown cannot undo a newer choice. Independent
edits survive in either save order. A calculated default or an
unchanged field in an open Preferences window carries no new edit.

Existing live updates continue. Saving Enlarge in one player leaves
another running player's windows in place. Playback, placement and
playlists keep their existing per-session ownership.

Bundled plugins use the same protected read, merge and write path as
the player, preserving the public plugin API. Users can edit configuration
files while XMMS Classic is closed. During playback, the player
preserves unrelated external edits where possible. An external editor
cannot establish the order of its changes relative to player actions.

### Development and testing

Each profile owns its settings, playlists and control sockets. The player
and its control clients must agree on all three. A private settings
directory alone can still leave a developer controlling the installed
player.

- `just run` and direct launches of an uninstalled worktree build use
  the same persistent [development profile](../dev-profiles.md). Rebuilds
  keep it. A new worktree starts fresh even at a previously used path.
- GTK inspection through `just run-mcp` has a separate persistent
  profile per worktree, with an explicit reset for first-run testing.
- Each automated test starts with a temporary profile. A test can
  deliberately share that profile between its own players.

If isolation fails, the launch stops with a diagnostic before reading
or writing the user's settings or contacting their player.

## Acceptance checks

1. Start one player with an empty profile at 1x and at a higher automatic
   scale. Let the initial layout save, then restart. Verify the saved
   scale, Enlarge choice and absence of a conflict. Repeat with an older
   configuration that uses the legacy fallback.
2. Force a real save failure, restore access and retry. Verify that the
   error is visible and the pending changes survive.
3. Delay player A's save until after B saves a newer edit to the same
   setting. Close in both orders. Verify B's choice after restart, along
   with independent edits from a stale Preferences window and a plugin.
4. Run an installed player, two worktrees, GTK inspection and an automated
   test together. Verify that changes and commands reach only their
   intended profile. Repeat with a direct build launch, an MCP reset and
   a profile directory that cannot be created.
