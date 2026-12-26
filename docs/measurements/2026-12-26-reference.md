# Responsiveness with 100,000 playlist entries

Reference for `xmms-classic-krf.1.4` on `feat/krf-14-reference`. The player
is `8cac80f0af28df6ec7c12d5b9d5fa2d4edd49601`. The measurement tools in
this change add a mono WAV discard sink and drive the existing traces.

Jump to file took 5.57 s stopped and 7.24 s during combined playback.
Preferences missed its 100 ms target on every launch. The four-second
peer test froze the player UI and disconnected Santa DJ while audio kept
reaching the sink.

## Results

| Interaction in ms | Individual | Combined |
| --- | ---: | ---: |
| Jump trigger to mapped dialog | 5566 | 7237 |
| Search burst through dismissal | 15874 | 11943 |
| Preferences first frame, cold / warm | 725 / 616 | 661 / 702 |
| Plugin edit round trips | 30 / 41 | 34 / 42 |
| Apply spans | 287 / 309 | 311 / 316 |
| OK to window gone | 423 / 425 | 440 / 473 |
| Player callback p95, playback | 0.160 | 0.265 |
| Santa DJ GL work p95 | 13.677 | 12.596 |
| Santa DJ pixel interval p95 | 47.076 | 46.993 |

The stopped core used 1, 1 and 1 ticks with tracing off, 1, 1 and 2
with tracing on. At 100 ticks/s the averages were 0.33% and 0.44% of
one core, below the provisional 1% threshold over these short samples.
With tracing off the stopped Jump open and edit spans were 5.52 and
15.52 s. Warm Preferences mapped in 634 ms versus 636 ms traced.
With tracing off under combined load, Jump opened in 7.03 s, edits took
19.20 s and warm Preferences mapped in 725 ms versus 715 ms traced.
The direction of the differences varies. One pair per workload cannot
separate trace overhead from machine load. Across 8428 writes in six
playback runs the sink counted zero late and zero ahead.

The 450 ms peer held up a cover query for 326 ms and a Santa socket
wait for 447 ms. Of 40 wheel probes, 35 completed over one second late
in the combined run, after Jump to file. The longest took 19.834 s.
Stopped, the maximum was 154 ms. Draw intervals above 16.667 ms were
22/38 versus 15/16 for scrolling and 4/4 in each resize. Move intervals
exceeded that budget 5/7 and 7/7 times. Both panels reached 325x288.
All 83 individual and 705 combined Santa pixel intervals exceeded the
budget, though only 3/85 and 1/707 GL work spans did. First GL work
alone cost 639 and 640 ms. Combined audio arrival gaps peaked at
50.212 ms across 2857 intervals.

## Reproduce

Use the Meson debug profile. Install Xvfb, xwininfo, libXtst, Pillow with
XCB support, FFmpeg and the software GL drivers. From the worktree root:

```sh
just build
for mode in half play vis art solo solo-off peer all all-off; do
    python3 tools/measure-input.py "$mode" || exit 1
done
python3 tools/summarize-reference.py docs/measurements/data/{half,play,vis,art,solo,solo-off,peer,all,all-off}
```

Each mode replaces `input.jsonl` and `run.log` in its own directory.
`XMMS_MEASURE_OUT` overrides that directory per invocation. The runner
clears the environment and uses `tests/meson/run-test.sh --xvfb`, a new
HOME, XDG directories, XMMS_USER_DIR and TMPDIR. The control socket lives
under TMPDIR. Only the private discard output receives audio. The ALSA
configuration defines null devices. No network media or personal files
enter the run.

Ubuntu 26.10, Linux 7.3.0-23-generic, Ryzen 5 3600, 6 cores, 12 threads,
30.3 GiB RAM, GTK 4.24.1, GLib 2.90.0, Cairo, Mesa 26.2.4 software GL,
Xvfb 21.1.24 at 1600x1000x24. No window manager, compositor or physical
refresh. Santa DJ reported direct GL with a 16 ms refresh hint. The
16.667 ms column uses a nominal 60 Hz budget. X11 pixel changes and GTK
draws cannot establish physical presentation, 99% frame delivery or
Wayland performance. The host was shared. Some runs overlapped other
private X servers. Rerun serially on a quiet machine for comparisons.

## Workloads

Each fresh core reads an extended M3U with 100,000 references to the same
120-second, 440 Hz mono WAV. The driver checks the count over the control
socket. Identical titles stress result size. They omit the cost of scanning
100,000 distinct files. `half` measures startup with 50,000 rows.

- `play` runs playback alone. `vis` adds the Santa DJ process and the
  pixel observer from [measure-vis.sh](../../tools/measure-vis.sh).
- `art` plays with CoverViewerXP. `art.png` captures the generated orange
  cover and timed LRC lines after the driver toggles lyrics. It moves the
  panel 80 px in eight steps and resizes it from the lower right with 12
  motion events. Motion injection sleeps 25 ms between steps.
- `solo` starts stopped. After one second it samples user plus system
  ticks from the core's `/proc/PID/stat` in three 3 s windows. This is the
  only XMMS process then. It sends 40 wheel events 18 ms apart, opens
  Jump to file and types three periods, two backspaces and Escape. Only a
  single period matches the WAV extension. It then holds a partial request
  for 450 ms and releases it before Preferences.
- `all` combines playback, cover, lyrics and Santa DJ, holds the partial
  request during scrolling, searches, moves and resizes the panel, then
  edits Preferences. `peer` holds the request for four seconds during
  playback with both plugins and times a second client's query.
- Preferences uses the [measure-prefs.sh](../../tools/measure-prefs.sh)
  trigger and XTest driver. Cold means the first launch in that core.
  Warm means a new Preferences process in the same core. No system cache
  flush. Each launch toggles the first input plugin, clicks Apply and then
  OK. Check `ipc.request.done` command 62 for the edit. First frame starts
  at the driver trigger. OK ends when the X window disappears. Apply spans
  the internal apply operation. Map checks include polling delay.
- `-off` leaves `XMMS_TRACE` unset. Only driver boundaries and the sink's
  close report remain. The same XTest pacing and observer load apply.

The [aggregate](2026-12-26-reference.txt) gives raw counts, nearest ranks,
maxima, population variance in ms², threshold counts and every sample over
one second. Durations are milliseconds. With few samples p95 and p99 often
equal the maximum. These are observations from one session per mode.
`input.dispatch` measures capture to a main-loop probe. It can include
later interactions. Draw and move intervals include injection pacing and
coalescing. `vis.pixels` samples a 250x100 region. A changed hash is a
proxy for visible progress. The sink compares buffered audio time before
each write against monotonic elapsed time in whole milliseconds. `late`
counts writes after exhaustion except the first, `ahead` counts leads over
60 ms. Consecutive late writes can describe one gap. Device underruns and
causal attribution to the GUI remain unknown.

## Why the UI stopped

The four-second peer replay isolates a dependency between audio UI and
control traffic. `xmms/controlsocket.c` accepts one client and calls
`xmms_ctrl_recv_request` before accepting the next. `libxmms/ctrlproto.c`
reads the whole header. The test client supplied one byte. While the
server waited, `General/coverviewerxp/cvr_dirty.c` called
`xmms_remote_get_playlist_length` from its timer. The call took 3878.031 ms
of a 3880.194 ms callback. Player ticks stopped for 3893.775 ms. The
second client's query returned after 4000.988 ms. Santa DJ failed three
polls and exited with `core-lost`. The core reported three broken pipes
when it resumed. All 918 sink writes stayed within the software budget.
A pilot observer lost its drawable on client exit. The current driver stops
that observer before the four-second hold.

Startup precedes the first player draw. `xmms/main.c` calls `playlist_load`
before showing the windows. `xmms/playlist_load.c` inserts each M3U row via
`__playlist_ins_with_info` in `xmms/playlist.c`. Appending with
`g_list_insert` at position -1 walks the growing list. The half-size run
checks the scaling of that path. Mapping took 3.28 s for 50,000 rows and
20.93 s in the playback-only 100,000-row run. The wall times also include
plugin and GTK startup, so they do not isolate list traversal.

Jump to file snapshots the entire playlist and calls `mainwin_list_fill`
on opening and on each edit. `xmms/mainwin_jtf.c` and `xmms/mainwin_list.c`
show why the number of matches matters: GTK removes all the rows and
creates one widget per match on the UI thread. The shortcut span measures
the initial fill. Subsequent gaps between player and cover ticks during
search include rebuilding and clearing the list. Scroll dispatch probes
queued before the shortcut can complete after it. Their long tails overlap
that same pause. The dialog lacks per-key paint traces, so the search span
covers the whole burst through dismissal.

The five player tick gaps over a second were 5.50 s on open and
1.27, 1.59, 3.01 and 9.80 s during edits in the stopped run, sorted
within the burst. In the combined run they were 6.67 s on open and
1.52, 1.61, 3.48 and 5.19 s during edits. The five cover timer gaps
followed the same pattern. The 21.38 and 18.61 s key probe delays
span both opening and edits. Neither trace shows a separate socket
wait of that magnitude.

### Excluded pilots

- The first combined control stopped after the search marker. Jump
  opened in 7.21 s. The wrapper retained no driver diagnostic, so a
  timeout versus failed input injection remains unresolved. I doubled
  the dismissal polling limit from 1500 to 3000 probes and reran the
  entire control. All nine reported runs completed. Only the deliberate
  four-second hold produced failed Santa polls.
- An unbounded partial header left the UI thread sleeping on a Unix
  socket until the driver's 3000 Jump window probes ran out. Santa DJ
  reported three poll failures and exited. The bounded replay above
  confirmed the dependency. A separate close timeout came from sending
  Return while Apply still had focus. The trace showed a second Apply.
  The driver now clicks OK directly.
- FLAC lacked a decoder here. The initial WAV exposed a format mismatch:
  the decoder supplied signed little-endian rather than native-format
  PCM. The sink now accepts both 16-bit mono identifiers. These attempts
  contribute no playback samples.
- An empty plugin list triggered the first-run CoverViewerXP migration.
  Individual runs now set its migration marker. Earlier letter queries
  could match random temporary directory names because `jtf_search.c`
  searches full paths. Their opening and edit stalls followed the same
  fill path. Across two traced combined pilots, opening took 7.07 and
  7.61 s and the edit burst took 1.93 and 12.37 s. A 1.017 s first Santa
  dispatch gap included 720 ms in `vis.gl.first`; a visualizer pilot
  showed 1.118 s including 819 ms there. The remaining startup time was
  outside that GL span. One apparent 1.001 s resize gap was the next
  timed lyric during the post-resize pause. The driver now marks release.

## Verification

Local Meson 1.10.1 debug checks against the revision above and the new
sink. `just build` and all four focused commands exited 0, one pass each:

```text
just test test-prefs-launch         1.52 s
just test test-output-core          0.02 s
just test test-playlist-wheel      12.31 s
just test test-vis-christmas-tree   7.31 s
```

`just checks-for-diff` selected player checks. `just lint` passed the
Cppcheck 2.21.0 baseline, Meson formatting and Justfile formatting.
`sh tools/ci-steps.sh encoding-guard` passed six tests. Ruff 0.17.8 passed
on the two Python tools. The summarizer rejected a truncated pilot after
OK. These measurements run manually and add no CI timing assertions.

Local lint skipped C formatting and analysis, shell checks and workflow
lint because clang-format, clang-tidy, shellcheck, shfmt and actionlint
were absent. Install the first four with apt and actionlint 1.7 or newer
from its upstream releases. Pinned CI evidence is unknown. No workflow
ran as part of this measurement. Retrieve the integration PR's merge SHA,
image digest, job results and logs with `gh run view` when available.
