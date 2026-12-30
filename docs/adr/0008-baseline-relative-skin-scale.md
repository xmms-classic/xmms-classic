# The skin size toggle is relative to the baseline scale

Autoscale picks a 1×–3× baseline from the display resolution and `Xft.dpi`,
but the legacy DoubleSize toggle still treated any scale above 1× as checked
and switched to absolute 1× when unchecked. On a 4K display, unchecking it
made the skinned windows tiny, and a 3× autoscaled display reported
"DoubleSize" as checked while actually drawing at triple size. A fresh
install also forced 2× everywhere by seeding `doublesize=TRUE` and
`skin_scale=1.5`.

## Decision

The startup scale is a **baseline scale**, chosen from an explicit
`skin_scale` coefficient, or from autoscale signals, or from the legacy
`doublesize` bit when autoscale is disabled and no `skin_scale` is set.
A persisted boolean `skin_enlarge` (absent means false) records a deliberate
one-step enlargement above that baseline, capped at 3×. The Ctrl+D and
Options menu control represents that enlargement choice, not whether the
rendered scale is above 1×: it is labelled Double size at a 1× baseline,
Triple size at a 2× baseline, and shown disabled as Maximum size at 3×.
A fresh install seeds autoscale defaults with `doublesize=FALSE`,
`skin_autoscale=TRUE`, `skin_scale=0`, and `skin_enlarge=TRUE`, preserving the
existing fresh-install 2× opening size on a typical 1080p desktop and capping
at 3× on larger or HiDPI displays. Classic 1× on a large display remains
available explicitly through `skin_scale=1.0`. Existing autoscale configs
ignore the old saved `doublesize` bit as toggle state and keep their baseline
size unless `skin_enlarge=TRUE` is present; the `skin_autoscale=FALSE` opt-out
path keeps reading that bit as its baseline.

`skin_enlarge` is a deliberate shared edit and carries its acceptance order
when a player changes it. `doublesize` and `window_scale` are derived
bookkeeping written by automatic scale selection and layout persistence; they
never claim deliberate edit priority and never report a merge conflict. A
running peer keeps its window sizes and arrangement when another player saves
Enlarge, and a later unrelated save or exit from that peer cannot undo the
newer ordered choice.

## Considered options

- **Keep DoubleSize as an absolute 1×/2× toggle** — rejected. It makes the
  only size control drop HiDPI users to unreadably tiny windows and lies
  about triple-size sessions.
- **Replace the toggle with a scale submenu now** — rejected for this
  change. It is discoverable, but needs a new menu and protocol surface
  for explicit scale selection; the relative toggle fixes the regression
  without expanding Preferences.
- **Treat `skin_enlarge` as an absolute scale override** — rejected. A
  saved override would fight the monitor resolution and DPI decisions on
  the next launch; a relative step keeps the display baseline authoritative.

## Consequences

- Toggling the size control never shrinks windows below the baseline the
  display signalled.
- `cfg.doublesize` remains a derived effective factor for rendering, while
  the persisted `doublesize` key remains a legacy compatibility value for
  opt-out configs; user intent is persisted in `skin_enlarge`.
- Automatic display detection still updates the legacy `doublesize` fallback
  and `window_scale` bookkeeping, without giving them deliberate edit order.
- A saved enlargement choice survives restart on top of whatever baseline
  the current display selects.
- Explicit scale selection in Preferences is left as a follow-up.
