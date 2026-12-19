# Handoff: deterministic release gates (CI enforcement)

Date: 2026-12-19
Baseline: `main` at `11650ba` (PR #154 merged; v0.1.8 released)

## What this handoff covers

The maintainer approved full CI enforcement: every pull request runs the
release gate suite in a pinned Ubuntu 24.04 image, and a merge ruleset makes
green gates mandatory with no bypass. The rollout is mid-flight. Follow the
steps below in order; each has its verification built in.

## Already done

- v0.1.8 is fully released: tag `v0.1.8` at `5b66b88`, GitHub Release
  published, snap on `latest/edge`. Do not move the tag; published releases
  are immutable.
- PRs #149-#154 merged (README embed, Santa DJ gif, 0.1.8 prep, lint
  suppression resync, Pango test-lifetime fix, CI image).
- `ci/Dockerfile` and `ci-image.yml` merged (PR #154); the image is pushed:
  `ghcr.io/xmms-classic/xmms-classic/ci-noble@sha256:7dc77834c54234b00e33c7ae78ce3d486748527ca25d9c6e8023c8526a96ad15`
- `docs/releases.md` updated for the pinned image and the PR gates.
- The gates workflow with two tiers (docs/site-only changes get a fast ack;
  everything else gets the full suite) is written and ships in the same PR as
  this handoff.

## Step 1: merge the gates pull request

The PR from branch `ci/gates-workflow` contains `release-gates.yml`, the deb
build job swap in `release-linux-packages.yml` to the same image, the
`docs/releases.md` updates, and this file. It deliberately triggers the heavy
gates tier on itself: that run is the proof the image works. Merge only after
`gates (noble pinned image)` passes there. If it fails, the failure is real;
fix forward in a follow-up PR on the same branch.

## Step 2: create the merge ruleset

After the gates PR merges, require the checks on `main`. Contexts must match
the check names exactly; confirm them on the gates PR before creating.

```sh
gh api -X POST repos/xmms-classic/xmms-classic/rulesets --input - <<'JSON'
{
  "name": "main requires release gates",
  "target": "branch",
  "enforcement": "active",
  "conditions": {"ref_name": {"include": ["~DEFAULT_BRANCH"], "exclude": []}},
  "bypass_actors": [],
  "rules": [
    {"type": "deletion"},
    {"type": "pull_request", "parameters": {
      "required_approving_review_count": 0,
      "dismiss_stale_reviews_on_push": false
    }},
    {"type": "required_status_checks", "parameters": {
      "strict_required_status_checks_policy": false,
      "required_status_checks": [
        {"context": "gates (noble pinned image)", "integration_id": null},
        {"context": "Comment ratio guard", "integration_id": null},
        {"context": "File length guard", "integration_id": null}
      ]
    }}
  ]
}
JSON
```

Notes:

- `required_approving_review_count: 0` means a solo maintainer's PRs work with
  no review; the PR and its checks are still forced.
- `bypass_actors` stays empty on purpose: the ruleset binds agents and admins
  equally. To change that later, list actors under bypass or set enforcement
  to `evaluate` (dry run) by PATCHing the ruleset.

Verify: open a docs-only PR (fast tier) and a trivial code PR (heavy tier);
both must be mergeable once their checks pass, and a fresh PR must block
while checks are pending. `gh api repos/xmms-classic/xmms-classic/rulesets`
lists the ruleset.

## Step 3: cleanup

- `/tmp/opencode/xmms018-check/` holds the v0.1.8 verification artifacts, gate
  logs, and a QEMU image (~800 MB). Safe to delete once this handoff is
  trusted; `verify.py` and `smoke.sh` are worth salvaging into `tools/` if
  release smoke tests get automated.
- `/tmp/opencode/drafts/` held the gates workflow draft; superseded by the
  merged file.
- The repo root carries the maintainer's untracked Santa DJ capture
  (`2026-12-19 11-29-36.mp4`); his call to move or gitignore.

## Gotchas learned on 2026-12-19

- The ghcr package is private. CI reads it with `GITHUB_TOKEN` plus
  `packages: read` and an explicit `docker login`; anonymous pulls fail. Make
  it public only if you want unauthenticated pulls.
- The image digest is pinned in two files (`release-gates.yml`,
  `release-linux-packages.yml`). Rebuilding the image without re-pinning
  breaks nothing immediately but silently abandons determinism; the Dockerfile
  header spells out the re-pin procedure.
- `tools/cppcheck-suppressions.txt` pins legacy diagnostics by line number
  (Cppcheck 2.13 in the image). A PR that shifts a suppressed line breaks lint
  with "cannot register existing type" style surprises only at gate time; the
  fix is resyncing the line (PR #152 is the template).
- `xvfb-run --auto-servernum` hangs forever inside a Docker container unless the
  container runs with an init (`docker run --init`). Without one, Xvfb's
  readiness signal never reaches `xvfb-run`'s `wait`, and the step sits silent
  until its timeout. Keep the hard `timeout-minutes` on every step anyway.
- Git hooks rebuild the tree on branch switches and rebases; export
  `XMMS_SKIP_BUILD_HOOK=1` for mechanical git work in a worktree that has no
  configured build.

## Reference points

- Release runbook: `docs/releases.md` (updated for the pinned image).
- Release workflow: `.github/workflows/release-linux-packages.yml`.
- Snap Store publish is still a manual dispatch after a release is public
  (`snap-publish.yml`, channel `edge` for 0.1.x).
- The failed 0.1.8 runs for archaeology: runs 50448204280 (lint suppression),
  50448933313 (keep-awake crash), 50458642860 (green, published).

## Rollout status (2026-12-19)

- Step 1: PR #155 merged as `26a1277`; `gates (noble pinned image)` passed on
  its final head commit (run 50484452422).
- Step 2: ruleset `main requires release gates` created (id 29982136),
  requiring the gates check plus the two CI guards on `main`. Verified with a
  docs-only PR (fast tier) and a code PR (heavy tier, #156); both were
  mergeable once their checks passed, and a fresh PR blocked while checks were
  pending.
- Step 3: `/tmp/opencode/xmms018-check/` and `/tmp/opencode/drafts/` removed.
  The Santa DJ capture was left to the maintainer; the repo root is clean.

The gates PR also fixed two things it shipped with: the deb build job got
`packages: read` plus explicit container credentials for the private image,
and the package recipe checks now track the pinned image instead of the old
apt install step. The gate containers run with `--init`, because `xvfb-run`
without an init never receives Xvfb's readiness signal and blocks until the
step times out.
