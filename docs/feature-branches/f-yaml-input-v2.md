# `f/yaml-input-v2`

Topic group: Input and I/O. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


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

## Background
At the `upstream/dev` base, OpenFAST's `NWTC_IO` parse routines (`ParseVar`, `ParseChVar`,
`ParseAry`, `ParseAryRecords`, the `*VarWDefault` family) read labelled records out of a
pre-populated `FileInfoType%Lines` array built by `ProcessComFile` from a text file (spec
§3, in-branch). About a third of OpenFAST's readers, including the `.fst` glue, still read
a Fortran unit directly with `ReadVar(UnIn, ...)` instead of going through
`FileInfoType`; by file count the legacy group spans FAST glue (113 `ReadVar` call sites),
ElastoDyn (166), FAST.Farm (79), SubDyn (76), IceDyn (74), TurbSim (69), BeamDyn (57),
AeroAcoustics (41), ExtPtfm (40) and FEAMooring (37) (spec §3, measured on `upstream/dev`,
2026-09-15). The superseded v1 branch (`f/yaml-input`) added a 32,364-line delta: 30
hand-written `*_Yaml.f90` readers (16,272 lines) duplicating the text readers, a
`YamlInput.f90` parser (2,523 lines) plus its tests (1,325), a per-module test converter
`yamlDeckConverter.py` (5,064 lines), an equivalence harness and CTest wiring (2,383), docs
(3,111) and module/registry/driver support (2,711) (spec §1, table). That duplicate set
drifted from upstream three times in one month (SeaState `CurrFile`, SubDyn `MDivSize`,
AeroDyn generalized support) with no automated guard against drift (spec §1). This branch
was opened to replace that design before any PR of v1 is opened (spec header, decision D2).

## Approach
- **Core idea (spec §4.1):** a YAML deck is parsed by a new `NWTC_YamlInput` module into a
  document held by an attachment table in a new `NWTC_InputSource` module (the "arena").
  The reader's `FileInfoType` is never written after `Yaml_Open`; it carries a handle and a
  pre-allocated blank `Lines` array. Every `Parse*` call that carries a label asks the arena
  for the record the text format would have had for that label, through one seam,
  `GetRecord(FileInfo, LineNum, Label, Kind, Line, FileName, FileLineNo, ErrStat, ErrMsg)`
  (spec §4.1). The unchanged text-parsing code (`GetWords`, `ChkParseData`, `READ`) then
  runs on that record, so results are bit-identical to a text read. `FileInfo` stays
  `INTENT(IN)` everywhere; no reader signature changes.
- **Module dependency DAG (spec §4.3):** `NWTC_Base -> SysSubs -> NWTC_Library_Types ->
  NWTC_YamlInput -> NWTC_InputSource -> NWTC_IO -> modules`. `NWTC_YamlInput` handles only
  YAML syntax (tree, includes, anchors, merge keys, `!raw`, provenance); `NWTC_InputSource`
  is the new backend (attachment table, handles, key index, slots, scopes, `GetRecord`,
  record mode, text-vs-YAML dispatch); `NWTC_IO` is an unchanged public facade — the
  existing `Parse*` family stays there and calls `GetRecord` at the seam.
- **Attachment, handle and generation (spec §4.2):** `FileInfoType` gains two integer
  components, `YamlHandle` (0 = plain text) and `YamlRoot`, in
  `Registry_NWTC_Library.txt`. A handle encodes a table index plus a generation counter
  that increments on entry reuse; a stale handle (after `Yaml_Close`) is refused with a
  fatal error. Handles are process-local by design (no cross-process salt): the generation
  check covers same-process reuse, and no reader dereferences a restart-unpacked handle.
  One active parse per attachment; a second parse of one subtree calls `Yaml_Attach` to
  clone explicitly — there is no implicit clone.
- **Slot state machine (spec §4.5):** each attachment keeps a dense array, `slots(1:budget)`,
  indexed by the reader's cursor. A slot is `empty`, `materialized(label, node, record)`,
  or `staged(key, record)` (set by a table helper for the next seam call to consume). This
  state machine is what makes rewinds, retries (the `WDefault` second pass, AeroDyn's
  tail-fin rewind, SeaState's `WaveMod` retype) and repeated-label reads behave exactly as
  the text path does, including the case where a repeated scalar read fails without
  mutating the slot — the same way StrucCtrl's existing fallback already handles a repeated
  `PrescribedForcesFile` label in text mode (spec §4.5, citing `StrucCtrl.f90:2226-2233`).
- **Read-ahead helpers (spec §4.8):** `TableHeader`, `StageTableRow`, `GetTableRow`,
  `CheckTableRows` and `RawRecord` give a text no-op and a YAML materialization for the
  roughly 47 sites that read table rows or raw records directly out of `%Lines` instead of
  through a `Parse*` call (the classification in spec §3 counts about 52 such sites across
  the ten phase-1 readers, 5 of which stay text-only as second-order files).
- **Record mode (spec §4.9):** the test-side YAML converter is replaced by a reader-driven
  recorder: running a text deck with recording on makes each seam call append an entry,
  aggregated per (scope, label); arrays and table rows are emitted as `!raw` first, then
  canonicalized to a plain flow sequence when a round-trip `READ` comparison confirms it is
  lossless.
- **Reader modernization (M1, spec §4.10):** the roughly 1,100 `ReadVar`/`ReadAry` call
  sites across 32 files are converted to `FileInfoType` + `Parse*` first, as its own
  YAML-free commit stack, one commit per reader, text-suite bit-identical at every commit.
  This happens before any YAML code lands (rev 6 decision, spec header and §4.10).
- **Proposed PR sequence** (not part of this branch's commits): spikes (M0, Y1, throwaway)
  -> PR 1/2 reader modernization -> PR 3 text-only seam -> PR 4 native YAML -> PR 5 r-test
  companion -> PR 6 polish (`docs/yaml-v2-pr-breakdown.md`, a workspace brief, not in-branch).
- **Review process:** four adversarial Codex (gpt-5.6-sol) design reviews are committed
  beside the spec, `...-codex-review-r1.md` through `...-codex-review-r4.md`, plus one
  architectural second opinion, `...-codex-architecture-opinion.md`. Round 4's verdict on
  rev 4 was "sound with changes"; its three findings are closed in rev 5/rev 6 (spec §11).

## Design decisions
From the design-interview table (spec §2) and the rev-6 header:
- **D1 — rework the Fortran delta, not the deck format or harness.** The dominant pain
  measured against v1 is the Fortran code delta (16,272 duplicate lines); the deck schema
  and harness are downstream of that choice, not the driver of it.
- **D2 — rework before any PR.** v1 is not pushed to a PR; this spec replaces its
  architecture before upstream sees either branch.
- **D3 — allowed levers.** Make the NWTC parse layer (`ParseVar`/`ParseAry`/`FileInfoType`)
  YAML-aware, and modernize legacy unit-based readers to `FileInfoType`. Rejected
  alternatives: build-time code generation and a Python-only path.
- **D4 — negotiable deck schema.** Keep the spirit of YAML (sections, includes, anchors,
  merge keys, table syntax) where cheap; regenerate existing example decks rather than
  constrain the schema to match v1's.
- **D5 — both the Fortran delta and the decks must stay human-readable, Fortran first.**
- **D6 — acceptance bar is bit-identical simulation output**, text run vs YAML run on every
  equivalence case; echo (`.ech`) and summary files are explicitly outside D6.
- **D7 — new branch off `upstream/dev`**, cherry-picking only the parser, its unit tests,
  the harness skeleton and the docs skeleton from v1; v1 stays as a reference oracle, not a
  base to rebase.
- **D8 — the equivalence converter becomes generic**, driven by the reader itself through
  record mode (§4.9), replacing the one-off per-module `yamlDeckConverter.py`.
- **Rev-6 decision (lead developer, 2026-09-15, spec header and §4.10):** modernize every legacy
  reader first, as its own YAML-free PR stack, then land YAML uniformly including the
  `.fst`. Rejected alternative (rev 5's order): landing a narrower Y1 slice of YAML on just
  two modules before modernizing the rest — rev 6 moves the Y1 spike before any
  modernization investment specifically so the mechanism is proven before the ~1,100-site
  modernization stack is spent (spec §7, "Order rationale").
- **Architectural second-opinion decisions, applied in rev 6 (spec §11, "Rev 6" column):**
  keep the seam as the design's centre (alternatives recreate v1 or the schema problem);
  make `NWTC_InputSource` a dedicated module rather than moving `Parse*` itself; use a plain
  attachment table instead of a general-purpose arena, and a dense per-cursor slot array
  instead of a general slot map; drop the per-process salt since handles are process-local;
  have the record-mode recorder emit `!raw` arrays first and canonicalize later, not in one
  step; and split the work into smaller first increments (M0 spike, M1 modernization stack,
  Y0 seam, Y1 slice) rather than one large Y1.
- **Parser build-vs-buy, flagged as still open (spec §10.3, workspace brief "Decisions we
  need from the leads" item 5):** the brief recommends a native ~2,500-line YAML parser
  over a C library dependency, for licence terms, `file:line` provenance and `!include`
  support; this is left for the leads to confirm or override.

## Changes by file
This branch is document-only; nothing in it is source code.

| File | +/- | What it is |
|---|---|---|
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md` | +696 | The design spec itself, rev 5 through rev 6 (sections 1-11 plus Appendix A glossary). |
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r1.md` | +96 | Round-1 adversarial review findings against an earlier revision. |
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r2.md` | +125 | Round-2 review; raises the blocker-level findings (`INTENT(IN)` seam, quoting, recorder duplicates, list-directed model, AeroDyn tail, copied attachments, repeated labels) answered in spec §4. |
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r3.md` | +130 | Round-3 review; raises staged-row visibility, universal cleanup path, `!raw` grammar gaps, and the budget heuristic. |
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r4.md` | +62 | Round-4 review against rev 4; verdict "sound with changes"; three findings (scalar-broadcast wording in §4.7, staged-slot semantics for direct-buffer helpers, AeroDisk row echo) with a status table closing all round-1 through round-3 findings. |
| `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-architecture-opinion.md` | +73 | Independent architectural second opinion requested after round 4; confirms the seam as the right design centre and recommends the smaller-increment phase order rev 6 adopts. |

### `2026-09-15-yaml-input-v2-design.md`
Eleven numbered sections plus a glossary (file's own `##` headings):
§1 Problem (the v1 line-count table and drift history); §2 Decisions taken in the interview
(D1-D8, see Design decisions); §3 Facts the design rests on, measured on `upstream/dev`
(the `ReadVar`/`ParseVar` split by module, the direct-`%Lines`-access classification table
A/B/C/D/E/rewind, retry and repeated-label patterns, AeroDyn's tail walk); §4 Architecture
(4.1 seam and arena, 4.2 attachment/handle/generation, 4.3 module DAG, 4.4 `Yaml_Open` and
the line budget, 4.5 slot state machine, 4.6 record construction per `Parse*` kind, 4.7
lookup/schema contract, 4.8 read-ahead helpers, 4.9 record mode, 4.10 reader modernization
scope, 4.11 funnel/opener lifecycle rule, 4.12 custom-walker and second-order-file
exclusions, 4.13 harness, 4.14 developer-documentation requirement); §5 delta estimate
(v1's 32,364 lines vs v2's ≈9,400, by bucket); §6 testing (unit, registry-boundary,
opener-lifecycle, equivalence); §7 phases and gates (M0, Y1, M1, Y0, Y2, Y3, with the Y1
stop rule); §8 risks and mitigations; §9 non-goals; §10 open questions for the plan stage;
§11 a traceability table mapping every Codex review finding (R1-R4) to the spec section
that answers it; Appendix A, an 18-term glossary (node, provenance, arena, handle,
generation, attachment, slot, staged, seam, record, materialize, scope, key index, record
mode, budget, high-water mark) that the design requires to ship verbatim in the developer
internals page (§4.14).

### `2026-09-15-yaml-input-v2-codex-review-r1.md` through `r4.md`
Each file is one independently generated (Codex, gpt-5.6-sol) adversarial pass against the
spec revision current at that round, with numbered findings tagged `[BLOCKER]`, `[MAJOR]`
or `[MINOR]`, each citing a `path:line` in the spec and, where relevant, in the Fortran
source it describes (for example round 4 cites `StrucCtrl.f90:2226`, `AeroDisk_IO.f90:417`,
`NWTC_Base.f90:43`). Round 4 additionally carries a status table reclassifying every
earlier-round finding as CLOSED or PARTIALLY CLOSED against the then-current revision.

### `2026-09-15-yaml-input-v2-codex-architecture-opinion.md`
A single second-opinion pass, requested after round 4 closed, that evaluates the design's
overall shape rather than line-level findings; its recommendations (seam as centre,
dedicated backend module, plain attachment table, dense slot array, no per-process salt,
staged `!raw`-first record mode, smaller increments) are each mapped to the rev-6 spec
section that applies them (spec §11, "Architectural second opinion" table).

## Interface changes
None (documentation only). The spec proposes interface changes for a future implementation
branch, not for this branch:
- Two new `FileInfoType` registry fields, `YamlHandle` and `YamlRoot`, default 0 (spec
  §4.2) — not yet in `Registry_NWTC_Library.txt`.
- A new public seam call, `GetRecord`, and new helpers `TableHeader`, `StageTableRow`,
  `GetTableRow`, `CheckTableRows`, `RawRecord`, `HasKey`, `Yaml_Open`, `Yaml_Attach`,
  `Yaml_PushScope`, `Yaml_PopScope`, `Yaml_Close` (spec §4.1, §4.2, §4.7, §4.8) — none exist
  on `upstream/dev` yet.
- No signature change to any existing `Parse*` routine or to any reader that calls them
  (spec §4.1, §7 Y1 gate: "zero signature changes").
- Deck format: a new `.fst.yaml` / module-level YAML format, with `input_files:` entries as
  a path or inline mapping, and a new `!raw` tag in the YAML grammar (spec §4.6, §4.11) —
  proposed, not implemented.
- Migration: record mode (running a text deck with recording on) is the proposed
  text-to-YAML migration tool, replacing the per-module `yamlDeckConverter.py` (spec §4.9,
  D8).

## Results
Design only — no code to measure. The brief estimates the YAML feature itself (PR 4) at
about 9,400 lines (about 5,200 Fortran, about 900 Python harness, about 2,000 tests, about
1,200 docs), versus 32,364 lines for the superseded v1 branch (source: `docs/yaml-v2-pr-breakdown.md`, a workspace document not in-branch).
- Spec §5 gives the same total from the in-branch spec itself: per-module YAML readers
  drop from 16,272 lines to 0; the parser plus arena/attachment/slots/scopes/index/
  recorder/high-water-mark code is estimated at about 3,600 lines (versus 2,523 for v1's
  parser alone); the `NWTC_IO` seam refactor and helpers are estimated at about 900 lines;
  reader edits across all modules are about 330 changed lines with no signature changes;
  glue is about 350 lines (versus v1's 1,488); the test-side converter drops from 5,064
  lines to 0; harness and CTest are about 900 lines; unit tests about 2,300; docs about
  1,200 (spec §5 table).
- Codex review outcome: rounds 1-3 found blocker- and major-level defects that were fixed
  in later revisions; round 4's verdict on rev 4 is "sound with changes," and its three
  remaining findings are closed in rev 5/rev 6 (spec §11; `...-codex-review-r4.md` status
  table).
- Architectural second opinion: confirms the seam as the right design centre and leads to
  the rev-6 phase order (spec §11, "Architectural second opinion" row).

## Testing
Not applicable — the branch contains only design documents, no code or tests. The spec
itself specifies the testing plan for a future implementation branch (spec §6): text-suite
bit-identical gates at every M1 commit, a unit suite covering the parser, slot state
machine, scopes, and `Parse*` character/array edge cases, registry pack/unpack boundary
tests, opener-lifecycle tests with an asserted zero live-attachment count, and an
equivalence target of at least v1's 84 r-test cases minus the MoorDyn cases excluded from
YAML (spec §6, §9 non-goals). None of this has been executed; it is a plan, not a result.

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
- Other spec-stated non-goals (spec §9): second-order files in YAML, count elision
  (`NJoints` stays in the deck, validated against the table length), `openfast_io` changes,
  and any physics or numerics change.
- The spec names a conditional trigger to revisit the whole design: "This design changes if
  Y1 fails its criterion (before any modernization is spent), or if the measured Y2 delta
  exceeds twice the §5 estimate" (spec §11, closing paragraph).
- Open questions explicitly deferred to the plan stage (spec §10): whether upstream wants
  the M0 spike as an independent PR first; the flag spelling for record mode on drivers
  without a CLI parser; a prior revision misnamed the registry file
  (`Registry_NWTC_Library.txt` is the correct name).

## Commits
| SHA | Subject | What it does |
|---|---|---|
| `51cd3a771` | docs: YAML input v2 design spec (arena-materialized parse layer), rev 5 | Introduces the seam/arena design at rev 5, after rounds 1-3 of review. |
| `e7665b64f` | docs(yaml-v2 spec): developer internals page as PR deliverable; glossary; line breakdown | Adds the §4.14 developer-documentation requirement, the Appendix A glossary, and the §5 line-count table. |
| `2d7424bfb` | docs(yaml-v2): archive Codex architectural second opinion (simplification) | Commits the independent second-opinion review requested after round 4. |
| `02a1219dc` | docs(yaml-v2 spec): rev 6 — modernize all readers first, NWTC_InputSource boundary, named cuts | Reorders phases so reader modernization precedes YAML; names `NWTC_InputSource` as the backend module; applies the second opinion's "named cuts" (no salt, dense slots, `!raw`-first recorder). |
| `481d381f8` | docs(yaml-v2 spec): rev 6 consistency edits; Y1 spike moved before M1 so modernization is only spent on a proven mechanism | Final rev-6 consistency pass; moves the Y1 spike ahead of the M1 modernization stack in the phase order. |

## References
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md` (spec, rev 6)
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r1.md` through `r4.md`
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-architecture-opinion.md`
- Local brief: `docs/yaml-v2-pr-breakdown.md` (PR sequence brief for lead developers)
- Related branch: `f/yaml-input` (v1, superseded, not to be opened as a PR)

---

## Glossary
- **D1–D8** — the eight design-interview decisions recorded in spec §2: D1 rework the Fortran delta, not the deck format; D2 rework before any PR; D3 allowed levers (YAML-aware parse layer plus reader modernization); D4 negotiable deck schema; D5 both Fortran and decks stay human-readable, Fortran first; D6 bit-identical simulation output is the acceptance bar; D7 new branch off `upstream/dev`, v1 kept only as a reference oracle; D8 the equivalence converter becomes generic, driven by record mode.
- **M0** — the throwaway architecture spike phase, run before any modernization work.
- **M1** — the reader-modernization commit stack (about 1,100 `ReadVar`/`ReadAry` call sites converted to `FileInfoType`/`Parse*`), done before any YAML code lands.
- **R1–R4** — the four rounds of adversarial Codex design review against the spec; §11 maps every round's findings to the spec section that answers them.
- **Y0** — the text-only seam phase (landing the `GetRecord` seam with no YAML format yet).
- **Y1** — the narrow native-YAML slice phase (originally two modules), moved ahead of M1 in rev 6 so the seam mechanism is proven first.
- **Y2** — the phase whose measured line-count delta is checked against twice the spec §5 estimate as a design-revisit trigger.
- **Y3** — a later phase named in the §7 phase list; its scope is not further described in the sources read.
