# Supported platform is Linux on x86-64

The fork is maintained for modern Linux on x86-64. We removed the output
backends that cannot run there: the Solaris plugin, the BSD Sun plugin, the
eSound plugin, and the native OSS plugin. ALSA and Disk Writer remain.

This decision meets the three ADR criteria. It is hard to reverse: restoring a
backend means recovering it from history and re-establishing its build probes.
It is surprising without context: upstream XMMS shipped these plugins, so a
reader may expect them. And it trades away portability: the tree no longer
builds a native sound backend for Solaris or the BSDs.

## Considered options

- **Keep every backend and keep porting it** — rejected. Solaris and BSD Sun
  never build in this fork's CI, eSound was already disabled by the Debian
  recipe and the release workflow, and native OSS has been superseded by ALSA
  since the 2.6 kernel. Paying maintenance for code no supported build compiles
  is not a portability feature.
- **Keep OSS for old Linux systems** — rejected. `/dev/dsp` on a modern Linux
  system is ALSA's OSS emulation (`snd-pcm-oss`) or an out-of-tree OSS4
  install. A native OSS backend adds a second code path and conversion layer
  for a device that the default ALSA backend already serves through emulation.
- **Keep eSound as an optional backend** — rejected. It was already off in the
  two distribution paths the project ships, and it duplicates the output ring
  and worker loop instead of using `Output/core`.

## Consequences

- Supported builds are Linux x86-64 with GTK4 on X11 (XWayland on Wayland).
  Other Linux architectures still build from the same C sources, but are not a
  tested target.
- The plugin list is `alsa` and `disk_writer`. `configure` no longer accepts
  `--disable-esd`, `--disable-oss`, `--with-dev-dsp`, or `--with-dev-mixer`.
- CD audio loses its OSS mixer volume option; CD-ROM drive mixing and digital
  audio extraction remain.
- The second output adapter is Disk Writer, a file sink rather than a device,
  which is enough to keep `Output/core` a real seam rather than a
  single-adapter abstraction.
- Non-Linux `#ifdef` branches and 32-bit x86 assembly were removed in a
  follow-up cleanup; this decision itself removed the plugins, not every host
  check.
