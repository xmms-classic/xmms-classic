# WAV input retirement, 2026-12-31

Ticket `xmms-classic-tqz.25`. This records the retirement gate from
[ADR 0013](../adr/0013-ffaudio-format-support.md): legacy WAV versus ffaudio
sample values, the actual workflow, the support decision and the rollback
revision. The merged tree also contains the AAC retirement from
`xmms-classic-tqz.24` at integration tip
`dd4848427aad53d77212d3192c2917f1f626779f`.

## Revision and rollback

- Retirement implementation tested in merge commit
  `994c5408fabbc343073661d3bb5113773c29cfdc` on branch
  `ticket/xmms-classic-tqz.25`.
- Last revision with the legacy WAV input: integration base
  `669e4b298ad1d0599a8e0f7c76f03fe2ff3a94d9`. The legacy WAV source, its
  build target and its tests existed there. Reverting the WAV retirement
  change or restoring `Input/wav` (`wav.c`, `wav.h`), the `wav_plugin` and
  `wav_stage` targets, and the removed WAV ABI assertions from that revision
  restores the plugin.
- Legacy WAV had no configuration section of its own. The `ffaudio` section,
  its one-time migration from preserved legacy `vorbis` and `MPG123` keys,
  and user state such as `disabled_iplugins` are unchanged. After retirement
  `test-ffaudio-ownership` verifies that disabling ffaudio leaves no legacy
  WAV fallback claimant.

## Parity workflow and results

The comparison used `build/parity` built from the pre-retirement base with
`-Dffaudio=enabled`, FFmpeg 8.1.2 on Ubuntu 26.10 (GCC 15.3.0, Meson
1.10.1), and the existing `tests/input-harness.c` driver. Deterministic WAV
fixtures were written directly in `/tmp/opencode/wav-fixtures/` with known
format chunks and sample bytes, then decoded through `libwav.so`,
`libffaudio.so`, and the local `ffmpeg` CLI.

| Case | Legacy WAV | ffaudio | Result |
| --- | --- | --- | --- |
| 12-bit PCM, `bits_per_sample=12`, `block_align=2/4` | Raw signed 16-bit words `[-32768, 32752, 0, 16, -16, 32752, -32768, 256]` mono; stereo `[-32768, 32752, 16, -16, 0, 256]` | Same words; FFmpeg 8.1.2 labels the stream `pcm_s16le` | Exact known values, including left alignment of 12-bit signed extremes (`-2048`/`+2047` in the 16-bit container) and stereo interleaving |
| Extensible PCM 16-bit (`0xfffe`, PCM GUID) | `[-32768, 32767, 0, 1234, -1234, 16, -16]` | Same | Byte-exact |
| Extensible float32 and standard float32/64 | Truncated toward zero and scaled by 32767 (`-32767`, `16383`, ...) | Rounded/saturated like the FFmpeg CLI (`-32768`, `32767`, `0`, `16384`, `-16384`, `8192`, `-8192`) | Difference at most 1 S16 LSB; ffaudio matches the independent FFmpeg CLI reference |
| A-law and μ-law | Inverted sign bit relative to G.711 and the FFmpeg CLI | Standard G.711 values; A-law bytes `2a aa d5 e6 66 d4 54` decode to `[-32256, 32256, 8, 1248, -1248, 24, -24]`; μ-law bytes `00 80 ff ca 4a fd 7d` decode to `[-32124, 32124, 0, 1244, -1244, 16, -16]` | Intentional correction of the legacy sign defect; ffaudio matches the independent reference |
| Malformed huge data length (`0xfffffff0`) | Accepted, reported a 268,435,000 ms length and emitted 1024 bytes of garbage | Rejected; title length `-1`, File Info duration/bitrate/rate/channels `N/A` | Bounded or unknown |
| Malformed huge or zero sample rate | Legacy hit an invalid output rate assertion for `0xffffffff` and hung on zero rate | Rejected; unknown metadata and File Info | Bounded or unknown |
| Malformed huge average-bytes field | Ignored average bytes | Accepted with bounded recalculated bitrate (`530285` bps on the host) | Bounded |
| Valid RIFX | Existing rejection case | Rejected | `/ffaudio/reject` coverage retained |

The legacy WAV plugin metadata arithmetic also differed on short or 12-bit
clips (for example truncating sub-second durations to `0` and using
`bits_per_sample / 8` for rate calculation). The support decision is to retire
the legacy plugin and keep ffaudio's bounded metadata handling.

The new `tests/test-ffaudio-wav.c` cases keep the known 12-bit samples,
extensible PCM and float values, G.711 companded values, malformed-header
bounds and equalizer behavior. Equalizer availability changes from legacy
WAV's `EQ UNAVAILABLE:` to ffaudio's native decibel equalizer. The bypass case
with stored non-zero settings matches unprocessed WAV output exactly; the
migrated legacy-unit curve (`10` legacy units on the 1 kHz band) measured a
RMS ratio of `2.0000`.

## Local verification

| Check | Command | Result |
| --- | --- | --- |
| Focused merged-tree tests | `meson test -C build/parity --no-rebuild --print-errorlogs test-ffaudio test-ffaudio-file-info test-ffaudio-ownership test-audio-output test-input-plugin test-abi-compat test-plugin-linkage test-ffmpeg-builds test-package-ffaudio test-package-commands test-build-parity test-source-archive test-dev-just test-inventory test-architecture-guard test-file-length-guard` | 16/16 OK |
| Pinned C lint | `just pinned lint` | Passed with Cppcheck 2.13.0; 45 reviewed suppressions matched |
| Minimal FFmpeg build | `sh tools/ffmpeg-build-check.sh minimal build/wav-retire-minimal` | Passed; 2 required tests OK, 9 documented skips; staged install omitted FFmpeg and retired WAV artifacts |
| Native staged install and audit | `DESTDIR=/tmp/opencode/wav-retire-stage meson install -C build/parity --no-rebuild`; `python3 tools/package-audit.py --format native --version 0.2.0 --stage /tmp/opencode/wav-retire-stage --report /tmp/opencode/wav-retire-audit-merged.json` | Passed; staged inputs were `libcdaudio.so`, `libffaudio.so`, `libmpg123.so`, `libtonegen.so`, `libvorbis.so`; `libwav.so` and `libaac.so` were absent; FFmpeg codec probe passed |
| Native staged smoke | `env -u DISPLAY XMMS_SMOKE_PLAYBACK_SECS=2 sh tools/package-smoke.sh --version 0.2.0 --checks playback,discovery,ffaudio,eq,legacy-plugin /tmp/opencode/wav-retire-stage` | All five checks `ok`; WAV playback, bypassed/enabled EQ, ffaudio exports and legacy tonegen loading passed |
| Final preflight | `just preflight` | Passed: 62 tests (34 core, 18 audio-fast, 10 packaging), 805 required TAP cases, 0 documented optional skips. Quarantined `test-scale-seams` failed separately as a non-blocking known window test; `test-first-drag-e2e` passed. |
| Other checks | `sh tools/ci-steps.sh file-length-guard`, `sh tools/ci-steps.sh comment-ratio-guard`, `sh tools/ci-steps.sh encoding-guard` | Passed |

Optional local tools absent from the quality run: `clang-format`, `clang-tidy`,
`shellcheck`, `shfmt` and `actionlint`. The pinned CI image was not run for a
PR because this branch has no PR; the local `just pinned lint` result covers
Cppcheck 2.13.0 only.

## Evidence used, gaps and blockers

- [The 2026-12-31 performance report](2026-12-31-ffaudio-performance.md) at
  `c63fa80` records legacy and ffaudio WAV throughput, seek, paced CPU, peak
  RSS and package footprint; the WAV PCM comparison there was byte-identical
  to the FFmpeg reference. Its proposed retirement budgets are **not signed
  off by a human reviewer**. `xmms-classic-tqz.15` remains in progress and
  that sign-off is an open release gate; this report does not claim approval.
- [The 2026-12-31 package validation](2026-12-31-ffaudio-packages.md)
  provides native, Debian, AppImage and strict Snap evidence from before the
  retirements. This ticket re-verified the native stage and the shared
  packaging contracts; it did not rebuild full DEB/AppImage/Snap artifacts
  after retiring WAV.
- No pinned CI workflow run exists for this branch (no PR or push to CI).
  Pinned CI evidence remains unknown until the batch PR runs.
