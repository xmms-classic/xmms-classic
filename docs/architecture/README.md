# XMMS Classic — Architecture

This directory documents the internal architecture of XMMS Classic: UI, audio
pipeline, plugins, external control, playlist/streaming side paths, and
build/test layout. [XMMS Classic architecture](xmms-classic-architecture-v3.md)
is the primary account of how the player works; it is published on the
website. The other documents here are module-level references for working in
the code. For the system-level view of processes, containers, threads,
and dependency rules, start with [docs/ARCHITECTURE.md](../ARCHITECTURE.md).

| Document | Contents |
| --- | --- |
| [XMMS Classic architecture](xmms-classic-architecture-v3.md) | Primary overview: how XMMS 1.2.11 worked, how XMMS Classic works today, what remains to implement |
| [System overview](../ARCHITECTURE.md) | Processes, containers, threads, module boundaries, dependency rules. Start here for the system view |
| [UI interaction](ui-interaction.md) | Windows, skinned widgets, core APIs, idle loop, remote control. Start here to follow the UI code |
| [Skinned windows](skinned-windows.md) | Baseline vs enlarged sizing, GTK/X11 geometry, shapes, docking, playlist font scaling |
| [Processing pipeline](processing-pipeline.md) | End-to-end PCM path, plugin roles, threading, visualization side-channel |
| [Plugin system](plugin-system.md) | Discovery, loading, vtables, enable/disable lifecycle |
| [External control](external-control.md) | libxmms, wmxmms, General plugins, control socket clients |
| [Shared settings](shared-settings.md) | Multi-instance config merge, baselines, `config.sync` journal and conflicts |
| [Vis client ABI](vis-client-abi.md) | `xmms-vis` host, frame polling, thin ABI, vis host plugin layout and assets |
| [Vis host plugin developer guide](../vis-host-plugins.md) | Building, rendering, packaging, and testing a vis host plugin with the OpenGL Spectrum and Santa DJ examples |
| [Playlist and streaming](playlist-and-streaming.md) | Get-info thread, lazy metadata, HTTP/Icecast inside Input plugins |
| [Build and test](build-and-test.md) | Meson layout, `meson test`/`just test`, packaging, CI |
| [Skins](skins.md) | Hard requirements for WinAmp 2 / XMMS skin files (artists + developers) |

Module references use [Mermaid](https://mermaid.js.org/) diagrams, which render on
GitHub and most Markdown previewers. The primary overview embeds static SVG figures
from `site/assets/images/architecture/` so the Markdown and website show the same
diagrams.

## Quick map of the tree

```
xmms/                 Core player (GTK UI, playlist, plugin glue)
libxmms/              Shared helpers (config, titles, remote control API)
Input/                Input plugins  (decode → PCM; some embed HTTP)
Output/               Output plugins (PCM → device / file)
Output/core/          Shared ring, worker loop, effect stage, conversion helper
Effect/               Effect plugins (in-place PCM transforms)
Visualization/        Vis plugins    (PCM / spectrum renderers)
vis/                  Vis client host runtime and vis host plugin sources (vis/plugins/<name>)
General/              General plugins (IR, joystick, song change; not on PCM path)
wmxmms/               Dockapp client (libxmms remote API)
tests/                Regression suite (meson test / just test)
packaging/ tools/     Debian packaging and release helpers
```

## Two-sentence overview

**UI is a skinned client of core services** (playlist, input/output glue,
config, control socket)—not the media engine itself. See
[UI interaction](ui-interaction.md).

**Playlist picks a file → an Input plugin decodes it to PCM → the selected
Output plugin runs enabled Effect plugins, converts and buffers the samples in
`Output/core`, and writes them to the audio device, while a time-stamped PCM tap
feeds Visualization and the built-in analyzer/scope.**

## Suggested reading paths

| If you want to… | Read |
| --- | --- |
| Understand the whole player first | [XMMS Classic architecture](xmms-classic-architecture-v3.md) |
| Get the system view first | [System overview](../ARCHITECTURE.md) |
| Learn the desktop UI | [UI interaction](ui-interaction.md) → [processing pipeline](processing-pipeline.md) |
| Write or debug a plugin | [Plugin system](plugin-system.md) → pipeline or [external control](external-control.md) for General |
| Write a vis host plugin | [Vis host plugin developer guide](../vis-host-plugins.md) |
| Drive XMMS from another program | [External control](external-control.md) |
| Understand playlist titles / HTTP URLs | [Playlist and streaming](playlist-and-streaming.md) |
| Understand double size or skinned window sizing | [Skinned windows](skinned-windows.md), [ADR-0008](../adr/0008-baseline-relative-skin-scale.md) |
| Run tests or change the build | [Build and test](build-and-test.md), [CONTRIBUTING.md](../../CONTRIBUTING.md) |
| Draw or package a skin | [Skins](skins.md), [manual §2.3](../manual.md#23-skin-installation) |
