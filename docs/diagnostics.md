# Diagnostics and coverage reports

Optional diagnostic profiles for the Meson build run through the same Just
commands, shared scheduler, per-worktree lock, and bounded logs described in
[dev-profiles.md](dev-profiles.md). Normal `debug`, `release`,
`debugoptimized`, and `ci` profiles add no sanitizer or coverage flags.

## Verification gates

`just check` is the local verification gate. It runs three steps in order and
stops at the first failure:

1. build the `debug` profile;
2. run `just lint` (mandatory Cppcheck plus the available changed-code
   checks);
3. run the canonical 11-test `smoke` suite (including the pytest CLI cases;
   the locked uv environment is provisioned on first use).

Each step composes the existing Just recipes, so it keeps the profile,
scheduler, per-worktree lock, bounded logs, and focused-run bounds. Step
names and pass/fail lines are printed with the `check` gate prefix.

`just deep-check` is the scheduled or on-demand extended gate. It runs, in
order, AddressSanitizer, UndefinedBehaviorSanitizer, coverage with reports,
the controlled warning-policy build for each available compiler,
ThreadSanitizer, and Valgrind memcheck. The sanitizer, coverage, and
warning-policy steps build their own profiles or temporary build
directories through the shared bounds. TSan and Valgrind report honest
skips and exit zero when their runtime or tool is unavailable; they are
optional and not part of normal builds. Failures stop the gate and keep
the bounded log naming the failed step.

## Controlled warning policy

Meson builds with `warning_level=1` (`-Wall`) and `-Wpointer-arith`.
Controlled jobs pass `-Dwerror=true`; the `ci` profile does this and
`just warning-policy` verifies every available compiler in clean temporary
builds. Normal profiles keep warnings as errors off until the controlled
build passes cleanly.

The legacy warning categories below are explicit, reviewed suppressions in
`meson.build`, not silent disables. Remove an entry once its category is
fixed so the diagnostic becomes visible again:

| Legacy category | Suppression | Reason |
| --- | --- | --- |
| GTK/GLib deprecated APIs | `-Wno-deprecated-declarations` | Legacy GTK4/GLib calls remain until separate modernization. |
| GLib macro deprecation pragmas | `-DGLIB_DISABLE_DEPRECATION_WARNINGS` | GLib 2.90 turns deprecated macros into pragma warnings. |
| Signed/unsigned char buffers | `-Wno-pointer-sign` | Legacy plugin and decoder buffers use `guchar`/`char` interchangeably. |
| Unchecked GLib/GIO results | `-Wno-unused-result` | Legacy call sites predate `warn_unused_result` annotations. |
| Unused variables/functions/values | `-Wno-unused-but-set-variable`, `-Wno-unused-variable`, `-Wno-unused-function`, `-Wno-unused-value` | Legacy analysis loops and test fixtures carry unused values. |
| Fixed-width sprintf buffers | `-Wno-format-overflow` | Legacy CD and configuration formatting uses bounded legacy buffers. |
| Const qualifier discards | `-Wno-discarded-qualifiers` (GCC), `-Wno-incompatible-pointer-types-discards-qualifiers` (Clang) | Legacy plugin and model interfaces expose writable `char *` for string literals. |
| Overlapping sprintf | `-Wno-restrict` (GCC) | Legacy CDDB formatting overlaps its buffer until a separate fix. |

Three genuine build issues surfaced by the Clang/GCC clean-build check were
fixed instead of suppressed: an out-of-range hex escape in
`tests/test-text-filter.c`, an unconditional `_GNU_SOURCE` redefinition in
`tests/test-playlist-model.c`, and an excess initializer in
`tests/test-vis-christmas-tree.c`.

`tools/check-warning-policy.py` recorded both compilers passing with
`-Dwerror=true` and zero warnings (GCC 15.3.0 and Clang 22.1.8, debug
buildtype); the machine-readable details, including the exact warning
flags, are in [`measurements/warning-policy.json`](measurements/warning-policy.json).
A missing compiler is reported as a skip, never installed.

## Audio optimization flags

The historical Autotools build added `-ffast-math -funroll-all-loops`
(plus inlining). `tools/compare-audio-flags.py` compared those flags with
standard Meson `debugoptimized` and `release` levels using a deterministic
FFT and audio-analysis fixture plus the existing audio correctness tests
for GCC 15.3.0 and Clang 22.1.8. Standard levels were bit-exact across
compilers; `-ffast-math` changed the floating-point result by at most
`1.2e-7` while all tests still passed, and the historical flags gave only
modest timing gains with larger binaries. Normal Meson builds therefore
stay on standard optimization levels; the full method, numbers, and
decision are in [`measurements/audio-flags.md`](measurements/audio-flags.md)
and [`measurements/audio-flags.json`](measurements/audio-flags.json).
The historical Autotools flags remain only in the comparison measurements.

## Sanitizer profiles

| Command | Profile directory | What it does |
| --- | --- | --- |
| `just asan [tests...]` | `build/asan/` | Configures with `-Db_sanitize=address`, builds the compiled smoke tests (or the named compiled tests), and runs them with `ASAN_OPTIONS`/`LSAN_OPTIONS` and the reviewed suppression files. |
| `just ubsan [tests...]` | `build/ubsan/` | Configures with `-Db_sanitize=undefined`, builds and runs the same bounded set with `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` and its suppression file. |
| `just tsan [tests...]` | `build/tsan/` | Probes the C compiler's ThreadSanitizer runtime, then builds with `-Db_sanitize=thread` and runs the bounded set with `TSAN_OPTIONS`. If the compiler or runtime cannot execute a TSan probe, the command prints a skip and exits zero without installing anything. |

The sanitizer recipes default to the ten compiled C smoke tests used by the
bounded diagnostics. Passing compiled test names, for example
`just asan test-prefs-config`, builds only those targets and runs them instead;
shell-backed and pytest-backed tests are rejected with a hint to use
`just test <name>`. Runtime options stop on the first finding so
an unsuppressed ASan, LSan, UBSan, or TSan error fails the command.

The bounded set avoids legacy partial-link test targets such as
`test-alsa-volume` whose Meson definitions rely on linker garbage collection
to drop unused
plugin slices; ASan's global instrumentation keeps those slices alive, so the
full test graph does not link under sanitizers yet. Extended non-smoke runs
also exposed leak-check findings in test fixtures that need separate triage.
The smoke suite is clean under all three sanitizers on the supported Linux
toolchain; no baseline suppressions are active.

## Valgrind

`just valgrind [tests...]` uses the `debug` profile, builds the compiled smoke
tests (or the named tests), and runs each executable under Valgrind memcheck
with definite and indirect leak errors enabled. Per-test logs are written to
the ignored `build/valgrind/` directory. Missing or unusable Valgrind prints
an actionable skip and exits zero; nothing is installed automatically.
`just valgrind` is opt-in and is not part of normal builds or default test
runs.

## Coverage

`just coverage [tests...]` uses the `coverage` profile
(`--buildtype=debugoptimized -Db_coverage=true`). With no names it builds the
full graph, clears stale `*.gcda` files under `build/coverage/`, and runs the
canonical `unit` suite. Passing compiled test names builds and runs only those
tests instead.

Reports are written under the ignored `build/coverage/reports/` directory:

- `aggregate/index.html`, `aggregate/coverage.xml`, `aggregate/coverage.json`
  for production components (`libxmms`, `xmms`, `prefs`, all plugin
  categories, `vis`, and `wmxmms`);
- `components/<component>/index.html`, `coverage.xml`, and `coverage.json`
  for every component above plus `tests`;
- `summary.json` and `summary.txt` with aggregate and per-component line and
  branch rates.

The Cobertura XML and gcovr JSON files are the machine-readable line and
branch reports; `tools/coverage-report.py` invokes `gcovr` once per component
and once for the aggregate. Hidden `tests/` sources are reported separately
so they do not skew the production aggregate. `just coverage` requires
`gcovr` and `python3`; if either is absent it fails with an install hint and
changes nothing.

## Suppression files

All suppression files live under `tools/` and start with comments defining
their narrow format and the review rule: suppress a specific reviewed site,
never an entire runtime or suite.

| File | Used by | Format |
| --- | --- | --- |
| `tools/asan-suppressions.txt` | `ASAN_OPTIONS` in `just asan` | ASan interception/mismatch/ODR rules |
| `tools/lsan-suppressions.txt` | `LSAN_OPTIONS` in `just asan` | `leak:<symbol>` rules |
| `tools/ubsan-suppressions.txt` | `UBSAN_OPTIONS` in `just ubsan` | UBSan rule names |
| `tools/tsan-suppressions.txt` | `TSAN_OPTIONS` in `just tsan` | TSan race/thread-check rules |
| `tools/valgrind-suppressions.supp` | `--suppressions` in `just valgrind` | Valgrind suppression blocks |

No baseline suppression entries are active for the bounded smoke suite.
Reviewed LSan entries cover the documented process-lifetime config filename
cache and concrete fontconfig, pango, GTK layout/init and Mesa EGL allocation
symbols from headless GUI process caches. Library-wide module patterns are
not accepted because they can hide project allocations; `test-diagnostics`
rejects them, and review must justify any addition in its pull request.
