# Verification reports and PR evidence

Keep three kinds of evidence separate in every verification report and PR body:

1. Local checks: tested revision, exact commands, environment, and results.
   For pytest scenarios record the locked uv environment and whether it was
   already provisioned, synced offline, or freshly provisioned; name `uv` and
   the test/case results. Never report a global `pytest` run as verification.
   `just test <name>` freshens on-demand test targets and provisions `.venv`
   through `tools/provision-pytest-env.sh`; `tools/provision-pytest-env.sh
   --check` proves the environment is fresh. A provisioning failure is a
   failed check, not a skip.
2. Skipped local tools: each tool, why it did not run, and what coverage is
   missing. A local pass with skipped tools is not complete CI coverage.
3. Pinned CI evidence: image digest, workflow run, tested revision, job IDs and
   outcomes, and links to logs. For archive failures include the preserved
   `archive-verification-logs/*/meson-logs/testlog.json` path when present.

Mark missing evidence as unknown. Never infer a cause from a job name or a local
skip. Retrieve logs before diagnosing:

```sh
gh run view <run-id> --json name,headSha,conclusion,jobs
gh run view <run-id> --job <job-id> --log
gh api repos/xmms-classic/xmms-classic/actions/jobs/<job-id>/logs
```

`gh run view --job <job-id> --log` can return empty for a job while the REST
log endpoint returns the full log. Record which command produced the evidence.

Wait for workflow runs with the compact helper instead of `gh pr checks
--watch` or `gh run watch`, which either miss active runs or stream the whole
job tree on every refresh. The helper prints one line per run whenever a status
or conclusion changes and exits non-zero when any run fails. On failure it
prints each failed job's name, ID, and conclusion with a
`gh run view <run> --job <id> --log` hint, or a run-level log hint when the job
query fails:

```sh
tools/ci-wait.sh --pr <n>   # runs of a pull request head commit
tools/ci-wait.sh v0.2.0 --event workflow_dispatch \
    --workflow release-linux-packages.yml   # tag or dispatch runs
```

The helper retries transient network and TLS failures during PR or ref
resolution, run listing, and failed-job listing with bounded backoff. Retry
delays are limited to the documented 0-30 second range, and every retry sleep
is bounded by the remaining overall timeout; the helper prints a diagnostic if
the timeout budget or retries are exhausted. Permanent gh failures, including
404 bodies whose URL happens to contain a status-like number, are not retried.
`tools/ci-wait.sh --help` lists the timeout, retry, filter, and repository
options.

## Report template

- Tested revision: full commit hash under test, branch or PR, and the merge
  commit if CI tested a pull request merge ref.
- Local checks: command, environment or profile, tool version, exit status, and
  decisive output. Include the pytest environment/provisioning state and TAP
  test/case results for Python scenarios, and quote the failing TAP case path
  or node ID from the diagnostics.
- Skips: tool, reason such as not installed or version below the minimum, and
  install hint. State that the skipped check is not covered. Do not list a
  missing or stale pytest environment as an optional skip; it fails the run.
- Pinned CI: workflow name and run ID, image digest with `sha256:`, run
  conclusion, and each job name, ID, step result, and conclusion. Keep worker
  failures separate from the aggregate gate.
- Unknown evidence: what is missing, how to retrieve it, and that the cause
  remains open until retrieved.

## Worked example: release gates run 51521830688

This example concerns PR #256's tested changes. The repair has a separate owner;
this report only records evidence and reproductions.

Tested tree and CI context:

- PR #256 head commit: `458b9c1d4d6a46f32b88853b67a90bb85bf71f4c`.
- CI merge commit checked out by actions: `ae658492137036fbe581b0f56fb12e4048f09f6f`,
  merging the PR head into main `1f6215dff94c56307f9009a8695a5111a7024736`.
- Workflow: `Release gates`, run
  `https://github.com/xmms-classic/xmms-classic/actions/runs/51521830688`,
  conclusion `failure`.
- Pinned image:
  `ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`.

### Local checks

| Check | Command | Environment | Result |
| --- | --- | --- | --- |
| Mandatory local Cppcheck | `sh tools/ci-steps.sh lint` in the extracted tested tree | Host, Cppcheck 2.21.0, no pinned container | Passed, exit 0, output `Running Cppcheck 2.21.0` |
| Local pinned-image Cppcheck | `podman run --init --rm --network=none -e LC_ALL=C.UTF-8 -v /tmp/opencode/repro-256:/src -w /src ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15 bash -ec 'sh tools/ci-steps.sh lint'` | Podman 5.8.6, Cppcheck 2.13.0, `LC_ALL=C.UTF-8` | Failed, exit 1, `Running Cppcheck 2.13.0` and the `tests/test-ffaudio-policy.c:334:25` diagnostic |

Skipped local tools at report time:

| Tool | Reason | Install hint |
| --- | --- | --- |
| `clang-format` | Not installed on host | `sudo apt install clang-format` |
| `clang-tidy` | Not installed on host | `sudo apt install clang-tidy` |
| `shellcheck` | Not installed on host | `sudo apt install shellcheck` |
| `shfmt` | Not installed on host | `sudo apt install shfmt` |
| `actionlint` | Not installed on host | Install from https://github.com/rhysd/actionlint/releases |

The mandatory local Cppcheck pass did not cover those optional checks. It also
did not cover the pinned image's Cppcheck 2.13.0, which caught the failure. Local
coverage was therefore incomplete and cannot be reported as full CI coverage.

### Pinned CI jobs

| Job | Job ID | Steps and outcome |
| --- | --- | --- |
| `C lint (noble pinned image)` | `159227278926` | `C lint` failed. It ran `sh tools/ci-steps.sh lint` in the pinned image and exited 1 with `tests/test-ffaudio-policy.c:334:25: error: Allocation with g_strdup, g_hash_table_add doesn't release it. [leakNoVarFunctionCall]` from Cppcheck 2.13.0. |
| `Dual build: Meson with GCC and Clang (ubuntu-24.04)` | `159227278924` | GCC setup and GCC build passed. `GCC test suite` failed: `42/99 xmms-classic:unit+portability / test-c-lint FAIL 32.41s exit status 1`. The same Cppcheck diagnostic appears in the log with `not ok - accepts the reviewed legacy baseline` and `1 C lint checks failed`. Clang setup, build, and test steps were skipped after the failure. |
| `Offline archive (ubuntu-24.04)` | `159227278869` | `Offline archive verification` failed while running `XMMS_ARCHIVE_TEST_SELECTION="$TEST_SELECTION" sh tools/source-archive.sh` with `TEST_SELECTION=pr` and `LC_ALL=C.UTF-8`. The archive built, then `test-c-lint` failed with the same Cppcheck diagnostic. Summary: 98 ok, 1 fail. |
| `gates (noble pinned image)` | `159229740143` | `Evaluate gates` failed. It echoed `build-test: failure`, `archive: failure`, and `meson dual build: failure` from the three workers and printed `Release gates failed; see the worker jobs above.` It had no new diagnostic or independent failure. |

Primary diagnosis for all three worker failures: Cppcheck 2.13.0 in the pinned
image reports `leakNoVarFunctionCall` at `tests/test-ffaudio-policy.c:334` in
`add_policy_case`, with the exact line `g_hash_table_add(seen, g_strdup(path));`.

The aggregate job has no own failure. It is a summary gate that checks the three
worker results and fails when any worker fails, which it did because all three
reported the same lint diagnosis.

### Reproductions

| Diagnosis | Reproduction command | Environment | Result |
| --- | --- | --- | --- |
| Pinned-image Cppcheck failure | `sh tools/ci-steps.sh lint` in the extracted tested tree at `458b9c1d` | Pinned image digest `sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`, Cppcheck 2.13.0, `LC_ALL=C.UTF-8`, `--network=none` | Reproduced, exit 1 with the exact diagnostic and source line |
| Same command on host | `sh tools/ci-steps.sh lint` in the same extracted tree at `458b9c1d` | Host, Cppcheck 2.21.0 | Failed to reproduce, exit 0; the diagnostic is specific to Cppcheck 2.13.0 |
| Dual-build and archive `test-c-lint` failures | Same worker log diagnostic plus pinned image `tools/ci-steps.sh lint` above | Same pinned image or runner toolchain with Cppcheck 2.13.0 | Covered by the same reproduction; `tools/run-c-lint.sh` is the command `test-c-lint` exercises |

The untracked extraction for reproduction was `/tmp/opencode/repro-256`, created
without changing the PR worktree:

```sh
rm -rf /tmp/opencode/repro-256
mkdir -p /tmp/opencode/repro-256
git archive 458b9c1d4d6a46f32b88853b67a90bb85bf71f4c | tar -x -C /tmp/opencode/repro-256
cd /tmp/opencode/repro-256
sh tools/ci-steps.sh lint
```

Host result: exit 0 with `Running Cppcheck 2.21.0`. The same extracted tree run
through the pinned image command above failed with the Cppcheck 2.13.0
diagnostic.

### Guardrail decision

The existing checks already detect this failure: `C lint` in the pinned image
and `test-c-lint` in the dual build and archive jobs all failed. There is log
evidence and a pinned-image reproduction, and no demonstrated gap in existing
checks. No new guardrail is proposed here. Open an upstream or tooling issue
only if a later check fails to catch a reproduced diagnostic.

## Unknown evidence

If a job log cannot be retrieved, record the job ID and the failed retrieval
command, mark the failing step and cause unknown, and leave the diagnosis open.
Retry with the REST log endpoint, download the run log artifact if present, or
rerun the pinned image command against the same tested revision. Do not turn a
skipped local tool or a job name into a cause.
