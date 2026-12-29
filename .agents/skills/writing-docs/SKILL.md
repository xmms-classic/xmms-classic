---
name: writing-docs
description: Write or check docs/ content and generated site pages.
---

# Writing ./docs documents

Prose under `docs/` and the `site/` pages generated from it: architecture
guides, history articles, manuals, references. Architecture writing is the
strict case; the general-article rules relax the shape, never the voice.

Workflow: establish the facts first (source code, primary sources, existing
docs), draft, then run the audits under Delivery. Every rule below is a
correction the maintainer's review had to make; treat each as hard.

## Voice

- Open with what the thing is and what it does. Anecdotes, rhetorical
  questions, and "how can X happen" hooks read as pretense and get cut.
- Factual over clever. A sentence that tries to sound wise while carrying no
  fact is deleted outright; leave the gap open when nothing real fills it.
- The article never narrates its own tone ("There is still room for a little
  fun, too").
- State each fact once. Folksy restatements of the obvious ("You have music.
  You want to listen to it.") read as AI filler.
- One light human aside, like a player with a ridiculous skin, earns its
  place. Self-congratulation, promotion, and drama never do.
- Finish drafting with `unslop` over the prose you wrote or changed.

## Era attribution

Every claim names which project and time it is about. Bare "the team", "the
project", "we", or "now" leaves the reader guessing between upstream XMMS
(1997-2007) and XMMS Classic. Use one of four explicit subjects:

- **XMMS 1.2.11** for inherited legacy behavior,
- **an earlier XMMS Classic build**, dated, for superseded behavior,
- **XMMS Classic** for the current reviewed state,
- **planned work**, labeled as such; a plan never describes what the player
  does today.

Audit section by section; readers confuse eras easily. Historical detours
that don't serve the reader stay out even when they happened. Outside
contributions are credited once in `CONTRIBUTORS.md`; the article repeats a
credit only when the reader needs it.

## Content selection

An architecture or technical article answers three questions in order:

1. How XMMS 1.2.11 worked.
2. How XMMS Classic works today.
3. What remains to complete it and where the implementation stands.

- One subject per section. A section that confuses is removed whole; patching
  it keeps the confusion.
- The mechanism is the content. War stories (bug incidents, freeze anecdotes,
  debugging narratives) and intermediate experiment results (benchmark
  tables, measured timings of older builds) stay out. A number describes
  current behavior or a stated target.
- Simplifying the language never drops the mechanism: every covered behavior
  keeps its technical explanation.
- Skip meta notes about the document ("Section 1 covers...") and closing
  "source notes and further reading" sections.
- Write for junior and mid-level developers: define each term at first use in
  the same sentence (`**process**`, a running program with its own memory),
  then use the short name. A plain phrase beats architecture jargon.

## History and general articles

- Narrative, chronology, and lightness are allowed; the voice and era rules
  above still bind.
- Every historical claim (title, author, date, version, URL) is verified
  against the original or an archived copy before it is written. Sources with
  similar names are different documents; attribute each to its own author.
- A factual correction is narrow: preserve the narrative, formatting,
  citation numbering and style of the surrounding text, and leave unrelated
  prose alone.
- Typography is content too: view the rendered page and give headings visible
  space above and below.

## Sources and links

- Source links point at the current `main` branch; documentation links do the
  same.
- Tracker references (Beads issues) stay out of documents. PR links are rare
  and descriptive hyperlinks, never bare PR numbers.

## One source of truth

- The Markdown under `docs/` is the editable source; `site/` pages are
  generated from it (`tools/build-*-page.py`). Commit source and generated
  page together and let the freshness check pass. Sources live under `docs/`,
  never the repository root.
- Before reorganizing sources, spell out what the change does to the existing
  generated files and the published pages.
- Diagrams must stay static with no JavaScript or third-party embeds. The
  primary architecture article (`xmms-classic-architecture-v3.md`) embeds
  hand-authored SVGs from `site/assets/images/architecture/` and links them
  in its captions; edit those SVGs directly and keep their labels consistent
  with the prose. Other articles that render Mermaid in the page generator
  use hand-authored HTML/CSS figures or a figure table: keep labels in both
  the Mermaid block and the renderer.
- When two documents cover the same ground, name one the primary narrative
  and demote the rest to module references carrying source paths, invariants
  and tests. Fix contradictions against the code. Delete only after
  confirming nothing unique remains, and update the index so the primary
  document is named.

## Third-party sources

Code imported from another project earns minimal acceptable attribution in
`CONTRIBUTORS.md`: upstream project and team, the exact version, the
file-level copyright holders, and a link to the source record in
`CONTRIBUTING.md`. Confirm the shipped files still match the recorded
checksums before writing the credit.

## Delivery

1. Draft or edit under `docs/`; regenerate every affected page.
2. Audit: every section passes era attribution, and no war story, measurement
   dump, or meta note survives.
3. `unslop` the new prose.
4. Run `sh tools/ci-steps.sh architecture-page`,
   `sh tools/ci-steps.sh history-page`, `sh tools/ci-steps.sh encoding-guard`,
   `git diff --check`, and assemble the site into a scratch directory.
5. View the rendered page at mobile and desktop widths; figures and tables
   must not overflow.
6. Confirm the document is linked from its index and the site navigation, and
   report where it publishes (the site updates on merge to `main`).
7. On approval, complete the PR once checks pass, and keep nothing unrelated
   in the commit.
