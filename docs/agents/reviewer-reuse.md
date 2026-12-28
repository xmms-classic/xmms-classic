# Reviewer session reuse walkthrough

The Standards and Beads Spec reviewers stay the same through fix rounds and
final clearance. These walks use illustrative session IDs and revisions; the
shape of the requests matches `.agents/skills/code-review/SKILL.md` and
`.agents/skills/implement-spec/SKILL.md`.

Recorded fields for every request: session ID, axis, reviewed revision, request
type, and verdict or finding IDs.

## Compact handoff template

Send this with each initial or recovery brief before the reviewer runs any
command. Keep the other axis's verdict out of the initial handoff.

```text
Standards handoff. Fixed point 0000000, reviewed revision 1111111
(full: 1111111111111111111111111111111111111111).
Commits:
1111111 fix(playlist): guard stale track on reload

Diff stat:
 docs/agents/reviewer-reuse.md | 40 +++++++++
 tools/opencode/session_report.py | 120 ++++++++++++++++++++----
 2 files changed, 140 insertions(+), 20 deletions(-)

Changed files:
M docs/agents/reviewer-reuse.md
M tools/opencode/session_report.py

Risk hotspots:
- tools/opencode/session_report.py:200-260 - parent and child token aggregation
- docs/agents/reviewer-reuse.md:1-40 - clearance and recovery wording

Prior state: fresh initial review; no findings.
Commands: git diff 0000000...1111111; git log 0000000..1111111 --oneline.
Read the complete diff. Use graft ask "<question>" --source for structure and
narrow ranges for missing context; docs, new or missing paths may use targeted
grep or range reads. Do not re-read whole source files.
```

## Clean diff

Initial revision `1111111111111111111111111111111111111111` on top of fixed point
`0000000000000000000000000000000000000000`.

| Session ID | Axis | Reviewed revision | Request | Result |
| --- | --- | --- | --- | --- |
| `ses_standards_clean_01` | Standards | `1111111` | Initial review of `git diff 0000000...1111111` with standards files and smell baseline | No findings, clear on `1111111` |
| `ses_spec_clean_01` | Beads Spec | `1111111` | Initial review of `git diff 0000000...1111111` with `bd show` acceptance criteria | No findings, clear on `1111111` |

Initial requests, sent in parallel:

```text
Standards initial review. Use the handoff above for 0000000...1111111.
Review the complete diff against AGENTS.md, docs/STANDARDS.md and the relevant
standards docs. Use graft first for structural context and narrow ranges only.
Cite per-file or hunk violations and judgement-call smells. Report findings only.
```

```text
Beads Spec initial review. Use the handoff above for 0000000...1111111.
Read the bead with bd show <id> --json. Check missing or partial requirements,
scope creep, and wrong implementations that look complete. Quote the spec line.
Inspect the complete diff and use graft or narrow ranges for context. Report
findings only.
```

No fix is needed. The initial verdicts are the final clearance on `1111111`.
No follow-up sessions are started.

## Diff with two fix rounds

Initial revision `aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa` on top of fixed point
`0000000000000000000000000000000000000000`.

| Session ID | Axis | Reviewed revision | Request | Result |
| --- | --- | --- | --- | --- |
| `ses_standards_fix_01` | Standards | `aaaaaaa` | Initial review | Findings `STD-1`, `STD-2` |
| `ses_spec_fix_01` | Beads Spec | `aaaaaaa` | Initial review | Findings `SPC-1`, `SPC-2` |

Round 1 fix `bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb` changes two files and fixes
`STD-1` and both spec findings while leaving `STD-2` open. Both requests go back
to the two original sessions.

| Session ID | Axis | Reviewed revision | Request | Result |
| --- | --- | --- | --- | --- |
| `ses_standards_fix_01` | Standards | `bbbbbbb` | Targeted follow-up for `STD-1`, `STD-2` with `git diff aaaaaaa..bbbbbbb` and surrounding context | `STD-1` resolved; `STD-2` open |
| `ses_spec_fix_01` | Beads Spec | `bbbbbbb` | Targeted follow-up for `SPC-1`, `SPC-2` with `git diff aaaaaaa..bbbbbbb` and acceptance criteria | `SPC-1` and `SPC-2` resolved; no new findings |

Round 1 requests:

```text
Standards follow-up. Same axis and session. Previous review aaaaaaa, now bbbbbbb.
Findings assigned to Standards: STD-1 and STD-2. Review the changed hunks from
git diff aaaaaaa..bbbbbbb and the interaction with the current diff. Mark each
finding resolved or open and report any new Standards regression. Do not
re-review unrelated code from scratch.
```

```text
Beads Spec follow-up. Same axis and session. Previous review aaaaaaa, now bbbbbbb.
Findings assigned to Spec: SPC-1 and SPC-2. Review the changed hunks from
git diff aaaaaaa..bbbbbbb and the acceptance criteria. Mark each finding resolved
or open and report any new Spec gap. Do not re-review unrelated code from scratch.
```

Round 2 fix `cccccccccccccccccccccccccccccccccccccccc` fixes `STD-2` and adjusts
the spec behavior touched by the earlier fix. Targeted follow-ups go to the same
sessions again.

| Session ID | Axis | Reviewed revision | Request | Result |
| --- | --- | --- | --- | --- |
| `ses_standards_fix_01` | Standards | `ccccccc` | Targeted follow-up for `STD-2` and the round 2 hunks `git diff bbbbbbb..ccccccc` | `STD-2` resolved; no new findings |
| `ses_spec_fix_01` | Beads Spec | `ccccccc` | Targeted follow-up for the round 2 spec hunks `git diff bbbbbbb..ccccccc` | No new findings; prior findings stay resolved |

Final clearance requests are sent to the same two sessions on `ccccccc`:

| Session ID | Axis | Reviewed revision | Request | Result |
| --- | --- | --- | --- | --- |
| `ses_standards_fix_01` | Standards | `ccccccc` | Final clearance on `ccccccc`, list `STD-1` and `STD-2`, full diff plus changed hunks | Clear on `ccccccc` |
| `ses_spec_fix_01` | Beads Spec | `ccccccc` | Final clearance on `ccccccc`, list `SPC-1` and `SPC-2`, full diff plus changed hunks | Clear on `ccccccc` |

Final clearance request:

```text
Final Standards clearance. Review revision ccccccc. All findings for this axis
are STD-1 and STD-2. Check the full diff and the changed hunks with enough
context for interactions. Reply clear on ccccccc or list remaining findings.
```

A later edit `dddddddddddddddddddddddddddddddddddddddd` changes only comments in
the changed hunks. The old clearance is stale for the affected axis, Standards.
Send the Standards session `git diff ccccccc..ddddddd` and require explicit
clearance on `ddddddd`. Record Spec's clearance on `ccccccc` as unaffected by a
comment-only edit with that reason. If the edit changed behavior or acceptance
criteria, Spec is also affected and both axes re-clear.

## Lost or interrupted reviewer session

Suppose the Standards session is lost with `STD-1` still open. Export its
transcript to recover its findings, verdict, and reviewed revision. If it is
genuinely unavailable, start one clearly named recovery session for Standards,
seeded with the compact handoff for the current revision, the `STD-1` status,
the earlier reviewed revision, and the changed hunks. Ask it to resolve `STD-1`
and report Standards regressions only. Do not start a new Spec session or
another full initial round. Start a fresh full round only when evidence shows
the earlier findings or verdict cannot be trusted, and record that evidence.

## Verification against the skills

- `.agents/skills/code-review/SKILL.md` sends a compact handoff upfront, starts
  fresh initial sessions on the complete diff, requires graft-first structural
  checks with narrow ranges and docs/new/missing-path fallback, targets fixes
  and final clearance to the same sessions, re-runs only affected axes, and
  marks post-clearance edits stale for affected axes.
- Its recovery section resumes or seeds a single-axis recovery session from
  recorded findings and handoff, and requires recorded evidence before a fresh
  full round.
- `.agents/skills/implement-spec/SKILL.md` step 6 builds the compact handoff,
  points the batch workflow at the same two-axis session reuse and clearance
  rule, and sets a measured parent-growth and review-round efficiency target.
- Both walks keep initial judgments independent and keep each reviewer
  responsible for only its axis through the last fix.
