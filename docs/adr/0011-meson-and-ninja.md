# Build XMMS Classic with Meson and Ninja

We chose Meson and Ninja to describe the player, helpers, libraries, and plugins in one build graph and simplify incremental builds. Compiler caching with ccache is optional. Keep Autotools available during migration, then retire it once the [migration checks](../BUILD-MIGRATION.md) pass so maintainers only need to update one build system.

[Linux x86-64 with GTK4 and X11](0005-supported-platform-linux-x86_64.md) remains the supported target. Keep platform assumptions explicit so a future Windows 11 port can reuse the build definitions. Avoid unnecessary barriers for macOS and BSD without promising support.

The [Snap recipe](0008-snap-store-packaging.md) and [vis host plugin layout](0009-vis-host-plugin-layout.md) still describe the current build. Update those decisions when their replacements ship.
