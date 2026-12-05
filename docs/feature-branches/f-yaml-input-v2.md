# `f/yaml-input-v2`

Topic group: Input and I/O. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/yaml-input-v2` |
| Tip SHA | `481d381f8e0a4179295664824839a8ad0768d723` |
| Base | `336fdc411ebd8688a8abf17af1f6586d37feb37b` (`upstream/dev` merge-base, 2026-09-10) |
| Commits on top of base | 5 |
| Last commit | 2026-09-15 |
| Files changed | 6 files changed, 1182 insertions(+) |
| Related PR / issue | None |
| Status | Design spec, rev 6 — waiting on lead-developer feedback, not yet in a PR |

## Goal
A first YAML branch (now `f/yaml-input`, superseded) added 32,364 lines, 16,272 of them
in 30 hand-written `*_Yaml.f90` readers that mirror the text readers one for one. In one
month, three upstream input changes had to be mirrored by hand in that duplicate set. This
branch is a design-only redesign. It makes the existing text parse layer format-aware,
instead of writing a parallel YAML reader per module. A parameter then becomes readable
in YAML the day its `ParseVar` line exists in the text reader. No source code lands in
this branch; it holds only the specification and its reviews.

## Approach
- Core idea: a new backend module, `NWTC_InputSource`, holds the parsed YAML deck. When a
  reader calls `ParseVar` with a label, the backend builds the text record that label
  would have had. It hands that record to the unchanged text-parsing code, so the result
  is bit-identical to a text read.
- A `GetRecord` seam sits between `NWTC_YamlInput` and `NWTC_IO`. An arena holds materialized
  records behind it (`docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md`, in-branch).
- Readers that still read a Fortran unit directly (`ReadVar(UnIn, ...)`), about a third of
  OpenFAST including the `.fst` glue, are modernized to `FileInfoType` + `Parse*` first.
  This happens as separate YAML-free PRs, before any YAML code lands.
- Four adversarial design reviews are committed beside the spec: `...-codex-review-r1.md`
  through `...-codex-review-r4.md`, plus `...-codex-architecture-opinion.md`. Rounds 1–3
  found defects that were fixed; round 4 is "sound with changes," applied in rev 6.
- A proposed PR sequence (0 spikes, 1–2 reader modernization, 3 text-only seam, 4 native
  YAML, 5 r-test companion, 6 polish) is written up in a local brief,
  `docs/yaml-v2-pr-breakdown.md` (not part of this git branch).

## Results
Design only — no code to measure. The brief estimates the YAML feature itself (PR 4) at
about 9,400 lines (about 5,200 Fortran, about 900 Python harness, about 2,000 tests, about
1,200 docs), versus 32,364 lines for the superseded v1 branch (source: `docs/yaml-v2-pr-breakdown.md`, a workspace document not in-branch).

## Testing
Not applicable — the branch contains only design documents, no code or tests.

## Caveats and open items
- The older `f/yaml-input` (v1, 30 hand-written `*_Yaml.f90` readers) is superseded and will
  not be opened as a PR. It was not pushed in its current local state (local notes).
- This branch (v2) is a specification awaiting lead-developer sign-off. No implementation
  work (spikes M0/Y1 or PR 1 onward) has started per the local brief.
- The brief recommends a native 2,500-line YAML parser over a C library dependency, for
  licence terms, `file:line` provenance, and `!include` support. This is flagged as a
  decision the leads still need to make.
- MoorDyn is explicitly out of scope for native YAML in this design (its reader is a custom
  two-pass walker). It is referenced by path from a YAML `.fst`.

## Commits
| SHA | Subject |
|---|---|
| `51cd3a771` | docs: YAML input v2 design spec (arena-materialized parse layer), rev 5 |
| `e7665b64f` | docs(yaml-v2 spec): developer internals page as PR deliverable; glossary; line breakdown |
| `2d7424bfb` | docs(yaml-v2): archive Codex architectural second opinion (simplification) |
| `02a1219dc` | docs(yaml-v2 spec): rev 6 — modernize all readers first, NWTC_InputSource boundary, named cuts |
| `481d381f8` | docs(yaml-v2 spec): rev 6 consistency edits; Y1 spike moved before M1 so modernization is only spent on a proven mechanism |

## References
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md` (spec, rev 6)
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r1.md` through `r4.md`
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-architecture-opinion.md`
- Local brief: `docs/yaml-v2-pr-breakdown.md` (PR sequence brief for lead developers)
- Related branch: `f/yaml-input` (v1, superseded, not to be opened as a PR)

---
