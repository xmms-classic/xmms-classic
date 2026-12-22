# Diagnostics and coverage reports

Optional diagnostic profiles for the Meson build run through the same Just
commands, shared scheduler, per-worktree lock, and bounded logs described in
[dev-profiles.md](dev-profiles.md). Normal `debug`, `release`,
`debugoptimized`, and `ci` profiles add no sanitizer or coverage flags.

## Sanitizer profiles

| Command | Profile directory | What it does |
| --- | --- | --- |
| `just asan [tests...]` | `build/asan/` | Configures with `-Db_sanitize=address`, builds the compiled smoke tests (or the named compiled tests), and runs them with `ASAN_OPTIONS`/`LSAN_OPTIONS` and the reviewed suppression files. |
| `just ubsan [tests...]` | `build/ubsan/` | Configures with `-Db_sanitize=undefined`, builds and runs the same bounded set with `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` and its suppression file. |
| `just tsan [tests...]` | `build/tsan/` | Probes the C compiler's ThreadSanitizer runtime, then builds with `-Db_sanitize=thread` and runs the bounded set with `TSAN_OPTIONS`. If the compiler or runtime cannot execute a TSan probe, the command prints a skip and exits zero without installing anything. |

The sanitizer recipes default to the canonical ten-test smoke suite. Passing
compiled test names, for example `just asan test-prefs-config`, builds only
those targets and runs them instead; shell-backed tests are rejected with a
hint to use `just test <name>`. Runtime options stop on the first finding so
an unsuppressed ASan, LSan, UBSan, or TSan error fails the command.

The bounded set avoids three legacy partial-link test targets
(`test-alsa-volume`, `test-mpg123-file-duration`, and `test-mpg123-fileinfo`)
whose Meson definitions rely on linker garbage collection to drop unused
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

No baseline suppression entries are active for the smoke suite. Review and
justify any addition in its pull request.
