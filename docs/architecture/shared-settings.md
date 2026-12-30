# Shared settings

Multiple player instances can run against the same `~/.xmms/config`. Each
instance keeps live `Config` state in memory, merges only keys changed
relative to its baseline into the shared file, and keeps independent changes
from other instances instead of replacing the whole file. Window placement, the active output and playback stay independent
per instance; the shared `[xmms]` preference keys are the coordinated surface.

Primary sources: [`config_save.c`](../../xmms/config_save.c),
[`config_merge.c`](../../xmms/config_merge.c),
[`config_journal.c`](../../xmms/config_journal.c),
[`settings_sync.c`](../../xmms/settings_sync.c),
[`prefs_config.c`](../../xmms/prefs_config.c),
[`config_persist.c`](../../xmms/config_persist.c), and
[`configupdate.c`](../../libxmms/configupdate.c).

## Baseline and save plan

At startup `read_config()` loads `config` and records the loaded section/key
values as the merge baseline; `prefs_config_save_baseline()` records the
known Preferences keys after startup initialization. A missing `config` file
initializes starter settings and records their written values as the merge
baseline only after that write succeeds. A failed starter write leaves the
baseline empty and reports the error. An existing unreadable file is not
treated as missing: XMMS preserves it, refuses to replace it through the
writer, and reports the read error. Preferences edits arrive through
`CMD_CONFIG_APPLY`, are validated as one batch, compared with their
per-edit baselines and live values, and either merged, reported unchanged or
reported as a per-setting apply conflict to the Preferences client. Changed
edits schedule a save.

`save_config()` builds a desired snapshot and a removal list, then
`config_merge_plan_capture()` marks each key dirty when it is absent from the
baseline or its desired value differs from the baseline. The ordered writer
replaces queued snapshots with the newest one.

A Preferences form sends only fields the user deliberately changed since its
loaded baseline; untouched fields in a stale form are skipped even if another
player changed them. A deliberately changed field whose loaded baseline no
longer matches the live value returns a per-setting conflict and keeps the
newer value, after which the form refreshes to the accepted value and advances
its baseline. A deliberately accepted edit receives its order at acceptance,
including Apply and OK batches. A stale unchanged field therefore never
acquires a new order or wins a merge.

## Worker merge and conflicts

The persistence worker takes the profile directory `flock`, re-reads the
current `config` file, and applies the plan to that fresh file:

- a dirty key whose current value still matches its baseline takes the desired
  value or removal;
- a clean key keeps the current accepted value from disk; it restores the
  in-memory value only when `config.sync` still records the desired or baseline
  value as the last accepted shared write, rejecting an unaccepted direct edit;
- a dirty key whose current value changed from its baseline resolves the
  change with the edit order below when both values have accepted orders;
  otherwise it keeps the saved value, emits a `g_debug` diagnostic naming the
  section, key and saved value, and records a conflict in `ConfigMergeResult`.

The merged `ConfigFile` is serialized to a temporary file, fsynced and renamed
over `config`, so the last valid file remains on failure. Independent edits
from different instances merge. The merge baseline is updated on successful
completion.

## Edit order and recovery

Each deliberate shared edit receives an order when the player accepts it, not
when a save starts. The order is a 64-bit hybrid wall-clock timestamp in
microseconds and the player session identifier. A player advances its clock
past any order it has issued or observed, so an edit accepted after observing
another edit is later even if the wall clock has not advanced. Orders compare
by timestamp and then by session identifier: numeric session identifiers
compare numerically, other identifiers compare bytewise. If both fields are
equal, the saved value wins. This deterministic tie rule keeps the merge
idempotent.

Save snapshots carry the order fixed at acceptance for each dirty key. Retries,
coalesced snapshots, unchanged fields, peer updates, reconciled Apply readbacks
and shutdown saves reuse an existing order or add none. The equalizer curve is
one ordered change: the format marker, preamp and ten band gains receive the
same order when a player accepts a curve edit or completes first-use
migration. A collision accepts or keeps the whole curve, unrelated edits still
merge, and an ordered loss is reconciled into live state without recording a
new local edit. Returning a key to an earlier value or removing it creates a
new edited value and receives a new order. For the same key, the latest
deliberately accepted edit wins according to the order fixed at acceptance even
when saves persist in the opposite order. A merge also compares the recorded
order when the disk value equals the local baseline, so a newer peer edit that
returns a key to that value keeps priority over an older delayed save.

Scale-derived bookkeeping keys (`xmms.doublesize` and `xmms.window_scale`)
follow the current baseline or effective scale instead. They apply their
derived value without recording an order or reporting a conflict, while the
deliberate `xmms.skin_enlarge` choice uses the ordinary ordered path. Peer
synchronization updates the shared Enlarge choice and menu state without
resizing another running player's windows.

The journal stores the merged configuration plus an `[xmms-config-order]`
section. Each line key is the hex-encoded section and key separated by `.` and
each value is `<timestamp>:<session>`. An order line for a key absent from the
snapshot is an ordered removal. Order lines survive journal writes only while
the journal value still matches their key, so an external edit or a manual edit
while stopped drops stale metadata instead of inheriting it.

When the merge worker applies a dirty key whose disk value changed from its
baseline, it compares the local order with the order recorded for the current
disk value. A newer local value or removal wins and updates the journal order.
A newer or equal saved order stays; the local edit is recorded as an ordered
loss without a conflict notice so a later shutdown save cannot replay it. A
disk value without a matching journal order, including a missing journal, an
old journal without metadata, or an external edit during playback, keeps the
saved value, records a conflict and emits the quiet `g_debug` diagnostic. Old
profiles remain readable, and the next successful write adds the metadata
section.

## Sparse writer updates

Bundled writers submit only their intended keys and removals through
`xmms_cfg_apply_default_changes()` in `libxmms/configfile.h`. Each
`XmmsCfgChange` names a section and key; a non-NULL value sets or replaces the
key and a NULL value removes it. The public libxmms signatures and exported
plugin vtable ABI are unchanged. Explicit `xmms_cfg_write_file()` calls for
exports, preset files and other paths outside the shared profile keep their
existing direct behavior.

### Approved plugin writer path

A bundled plugin that changes shared profile settings reads the profile with
`xmms_cfg_open_default_file()` (or the shared General/Input helpers), compares
its desired values with the profile it loaded, and submits only the changed
keys and explicit removals through `xmms_cfg_apply_default_changes()`. New
plugin save code must not call `xmms_cfg_write_default_file()`, pass
`xmms_cfg_get_default_filename()` or an explicit `xmms_user_path("config")`
target to `xmms_cfg_write_file()`, or rewrite that path with file APIs such as
`fopen()` or `g_file_set_contents()`.

Private plugin files, including the CD `cdinfo` database, cover exports and
other plugin-owned data, keep using explicit private targets with
`xmms_cfg_write_file()` or direct file APIs. Standalone and third-party
plugins outside the bundled families keep the public libxmms API and are not
restricted by the source guard. `tools/check-plugin-config-writes.py` scans
all bundled plugin families, including optional ALSA, OpenGL, ffaudio and
MikMod sources even when those plugins are disabled locally. An unclassified
`xmms_cfg_write_file()` target needs a narrow reviewed entry in
`tools/plugin-config-write-exceptions.tsv`; whole-profile default writes and
explicit shared-profile paths are never accepted.

Inside the player core, an accepted change records its local edit order
immediately and joins the player's pending sparse updates. Every later save
snapshot includes those pending changes until the snapshot commits or loses an
ordered conflict, so coalesced snapshots, delayed writes, retries and shutdown
saves cannot drop them. The ordinary merge worker re-reads `config` under the
profile lock, applies only the listed changes and removals, keeps unrelated
edits and unknown sections, and replaces the file atomically. A failed write
leaves the last valid file in place and keeps the sparse update pending with
the same observer error and retry path as player saves. Pending accepted values
are visible to control `CMD_CONFIG_GET` before disk completion. A later edit to
the same key through any writer supersedes the earlier order; repeated
submission of the same pending value reuses its order and action.

Unregistered single-key `CMD_CONFIG_SET` requests use one sparse change.
Visualization host enablement writes `[xmms] enabled_vis_host_plugins`, or
removes that key when the enabled set becomes empty, through one sparse change.
When no player core handler is registered, as in isolated plugin tests,
libxmms applies the same sparse change list to a freshly read default file
under the config lock and replaces it atomically.

The bundled General plugins (CoverViewerXP, Song Change, joystick and
infrared) use [`general_config.c`](../../General/general_config.c) to compare
their desired settings with the profile they loaded and submit only changed
keys or explicit removals. A delayed save with an unchanged stale profile
therefore leaves newer shared values in place, while per-session cover
placement still writes independently of shared CoverViewerXP preferences.
Bundled Input writers (ffaudio save and legacy migration, CD audio, MikMod,
mpg123 and Vorbis), Output writers (ALSA and Disk Writer), Effect writers
(Echo and Extra Stereo) and Visualization writers (Blur Scope and OpenGL
Spectrum) submit only the keys they write or remove. Shared Preferences keys
continue to use `CMD_CONFIG_APPLY`.

## Successful merges, diagnostics and failures

A successful merge is quiet: conflict diagnostics are `g_debug` messages
visible only with opt-in logging such as `G_MESSAGES_DEBUG=all`, and no
warning, dialog, toast or status message is shown. Conflict reporting is
separate from reconciliation: after an accepted equalizer curve wins a
collision, the main loop applies that committed curve to live state so a later
save cannot replay the losing snapshot.

Real persistence failures remain actionable. A failed config or `config.sync`
journal write stays pending, retries with bounded backoff, keeps applied
values active in memory and reports the error through the save observer.
While running, the player shows the error with Retry and Dismiss; while
quitting, it shows Retry and Exit Anyway with the failure detail. Manual retry
writes the latest pending snapshot rather than an older failed one.

## Accepted-write journal and peer sync

After a successful config write, `config_journal_build()` serializes the
merged configuration snapshot and `config_journal_write()` replaces
`~/.xmms/config.sync` atomically; a no-dirty save refreshes or removes the
journal. The journal records accepted shared writes so another instance does
not restore a stale clean baseline over a newer accepted value and can tell
an unaccepted direct config edit apart from an accepted peer write.

`settings_sync_start()` watches the user directory for `config.sync` and its
temporary siblings. A change loads the journal on a worker thread and applies
each `xmms` key on the main context through `prefs_config_sync_value()`.
Other sections stay in the journal for merge acceptance checks only. Known
Preferences keys update live `Config` state and apply their runtime effects
unless the instance has a local pending edit, a pending config write for that
key, or a modified baseline. The accepted value also updates the merge
baseline. `settings_sync_stop()` removes the watch during shutdown.

## Boundaries

Preferences never writes `config` directly: the core validates edits, applies
accepted changes in memory, and persists through the merge writer and
journal. Bundled plugin settings submitted through `libxmms` use the sparse
update path described above, and the plugin config writer guard rejects new
whole-profile rewrites in bundled plugin sources. Private plugin files and
the public legacy libxmms API for code outside the migration remain
supported. The journal and watcher cover the shared Preferences settings;
per-instance placement, active output and secondary playlists remain owned by
their own storage.
