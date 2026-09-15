# YAML input v2: arena-materialized parse layer — design spec (rev 6)

Date: 2026-09-15. Branch: `f/yaml-input-v2` (off `upstream/dev` 336fdc411).
Supersedes the architecture of `f/yaml-input` (68 commits, +32,364 / -253 lines) before any PR is opened.
Review history: four Codex (gpt-5.6-sol) adversarial rounds, archived as `…-codex-review-r1..r4.md`.
Round 4 verdict on rev 4: **sound with changes**; rev 5 applies its three normative edits (§11) and Codex
judged a further spec round not worthwhile. §11 maps every finding from all rounds.
Rev 6 (2026-09-15, after the Codex architectural second opinion `…-codex-architecture-opinion.md` and
Mayank's decision): **modernize ALL legacy readers first as its own YAML-free PR stack, then land YAML
uniformly incl. the `.fst`**; `NWTC_InputSource` boundary; named cuts (no salt, dense slots, `!raw`-first
recorder). Status: READY FOR MAYANK REVIEW, then writing-plans.

## 1. Problem

The v1 branch adds native YAML input to OpenFAST by writing one hand-maintained
`*_Yaml.f90` reader per module (30 files, 16,272 lines) that mirrors the text reader,
plus a per-module test-side converter (`yamlDeckConverter.py`, 5,064 lines). Measured
delta against `upstream/dev`:

| Bucket | Lines added |
|---|---|
| 30 `*_Yaml.f90` readers | 16,272 |
| `YamlInput.f90` parser + unit tests | 2,523 + 1,325 |
| `yamlDeckConverter.py` | 5,064 |
| Equivalence harness + CTest | 2,383 |
| Docs | 3,111 |
| Module support (registry, drivers, funnels) | 2,711 |
| Total (181 files) | 32,364 |

Consequences: (a) an upstream reviewer cannot read the delta in one sitting; (b) every
upstream input-file change must be mirrored by hand, and three drift events occurred in
one month (SeaState `CurrFile`, SubDyn `MDivSize`, AeroDyn Generalized Support) with no
automated guard; (c) the converter carries the same per-module knowledge a third time.

## 2. Decisions taken in the 2026-09-15 interview

| # | Decision |
|---|---|
| D1 | Dominant pain is the Fortran code delta; deck format and harness follow from the architecture. |
| D2 | Rework before any PR. v1 is not pushed. |
| D3 | Levers allowed: make the NWTC parse layer (ParseVar/ParseAry/FileInfoType) YAML-aware; modernize old unit-based readers to FileInfoType. Build-time code generation and a Python-only path are rejected. |
| D4 | Deck schema is negotiable; keep the spirit (sections, includes, anchors, merge keys, table syntax) where cheap. Existing example decks are regenerated. |
| D5 | Both the Fortran delta and the decks must be human-readable; Fortran first. |
| D6 | Acceptance bar stays bit-identical on simulation outputs: text run vs YAML run of every equivalence case. Echo (`.ech`) and summary files are not part of D6. |
| D7 | New branch off upstream/dev; cherry-pick the parser, its unit tests, the harness skeleton and the docs skeleton from v1. v1 stays as reference and equivalence oracle. |
| D8 | The equivalence converter becomes generic, driven by the reader itself (record mode, §4.9). |

## 3. Facts the design rests on (measured on `upstream/dev`, 2026-09-15)

**Every text read site already carries the parameter label.** Modern readers call
`ParseVar(FileInfo, LineNum, 'TMax', …)` over a `FileInfoType` (AeroDyn, AirfoilInfo,
ServoDyn, StrucCtrl, InflowWind, HydroDyn, SeaState, SED, AeroDisk, AeroDyn driver;
ElastoDyn primary is mixed). Legacy readers call `ReadVar(UnIn, Fil, Var, 'TMax', …)` on
a unit (FAST glue 113 calls, ElastoDyn 166, FAST.Farm 79, SubDyn 76, IceDyn 74, TurbSim 69,
BeamDyn 57, AeroAcoustics 41, ExtPtfm 40, FEAMooring 37, most drivers).

**How the parse routines actually work** (NWTC_IO.f90 on upstream/dev):

- All `Parse*` routines take `FileInfo` as `INTENT(IN)`, and so do the readers that
  receive it (HydroDyn_Input.f90:73, AeroDyn_IO.f90:707, AeroDisk_IO.f90:45).
- `ParseVar` (numeric, logical): `GetWords(FileInfo%Lines(LineNum), Words, 2)`,
  `ChkParseData` (label at word 1 or 2), then `READ(Words(3-NameIndx),*) Var` — a
  **single word** is read.
- `ParseChVar`: `GetWords(…, IgnoreQuotes = .not. IsPath)`; with `IgnoreQuotes` true
  (the default) quotes are separators, so a text character value can never contain a
  space, tab, comma, semicolon or quote; with `IsPath` true, quoted content is kept.
- `ParseAry` (all kinds): `READ(FileInfo%Lines(LineNum),*) Ary` — a **list-directed
  read of the whole record** (repeat counts, nulls, slash termination apply); no label
  check.
- `Parse*VarWDefault`: `ParseVar` into a string, `LineNum = LineNum - 1`, `ParseVar`
  typed again (3579-3584, 3766-3771, 3952-3957).
- Error paths index `FileInfo%FileList(FileInfo%FileIndx(LineNum))` without a bounds
  check; `ProcessComFile` initializes every `FileIndx` to 1.
- `ReadAry` may span records; `ReadAryLines` reads one labelled value per record;
  `ReadStr` keeps a whole raw record (`FTitle`).

**Modern readers are not pure `ParseVar` clients.** Classified inventory of direct
`FileInfoType` accesses over the ten phase-1 readers (315 sites):

| Class | Count | What it is | Consequence |
|---|---|---|---|
| A | ≈143 | blind `CurLine = CurLine + 1` to skip a banner | harmless: the cursor is only an index into the arena's slot map |
| D | ≈113 | `WRITE(UnEc) FileInfo%Lines(CurLine)` banner echo | harmless: `Lines` is pre-allocated blank (§4.4) |
| E | ≈10 | `%FileLine`/`%FileIndx` in error messages | degraded but safe: deck file, line 0 (§4.4) |
| C | 0 | re-read of a consumed line | none |
| B | ≈52 | read-ahead of content: table header lines (16), raw rows into a buffer (23), optional-section / end-of-data tests (8), `%NumLines` to size a data array (5) | one helper call each; the 5 sizing sites are second-order data files that stay text-only, so ≈47 sites |
| rewind | 1 | AeroDyn `CurLine = CurLine - 1` (tail-fin fallback, AeroDyn_IO.f90:1112) | slot replay (§4.5) |

**Retry-at-same-cursor patterns** (must keep working): AeroDyn driver probes optional
`ProjMod` and, on failure, parses `BasicHAWTFormat` at the same cursor
(AeroDyn_Driver_Subs.f90:1064-1075); SeaState re-parses `WaveMod` into another type
(SeaState_Input.f90:146-155); StrucCtrl retries `StC_CChan` as a scalar after an array
read fails (StrucCtrl.f90:2125-2131); every non-default `Parse*VarWDefault`.

**Labels legitimately consumed more than once on one path:** StrucCtrl reads
`PrescribedForcesFile` once and then the same label once per additional mesh point
(StrucCtrl.f90:2222-2235); `Echo` is read twice at the same cursor everywhere; AeroDyn
driver reads per-turbine/per-blade values with index-suffixed labels (`ProjMod(1)`,
`NumBlades(iWT_iB)`); FAST glue reuses `EDFile`/`BDBldFile(` across mutually exclusive
branches. Blank labels: ElastoDyn blade file (6), AeroDyn `AFNames`/`ADBlFile` (2).

**AeroDyn's tail walk** (AeroDyn_IO.f90:1323-1388): tests for five more lines, then walks
`CurLine..size(Lines)` matching raw text for optional `SectAvg`, `SA_PsiBwd`,
`SA_PsiFwd`, `SA_nPerSec`.

Other: `Conv2UC`/`GetWords` live in `NWTC_IO`; `SetErrStat`/`ErrID_*` in `NWTC_Base`;
a `YAML` writer module already exists; `FileInfoType` is registry-generated with
deep-copying copy, destroy and pack/unpack routines, and ServoDyn packs
`PassedPrimaryInputData`. HydroDyn's members table retries a shorter layout and accepts
keywords through a character-array intermediate; ElastoDyn's blade table reads its
header line to accept reordered columns; MoorDyn is a two-pass section walker.

## 4. Architecture

### 4.1 Core idea: records materialized in the arena, parse routines read through one seam

A YAML deck is parsed by `NWTC_YamlInput` into a document held by the attachment table
in `NWTC_InputSource` ("arena" in the glossary). The reader's
`FileInfoType` is **never written after `Yaml_Open`**: it carries a handle, a
pre-allocated blank `Lines` array (so direct banner echoes and increments stay in
bounds), and nothing else. Every parse call that carries a label asks the arena for the
**record** the text format would have contained for that label; the arena stores that
record in a **slot keyed by the cursor value** and returns it; the routine then runs the
unchanged text logic on the returned record. The cursor advances exactly as in text mode.

The single seam inside `NWTC_IO`: every `Parse*` routine and helper obtains its record
through

```
call GetRecord(FileInfo, LineNum, Label, Kind, Line, FileName, FileLineNo, ErrStat, ErrMsg)
```

Text mode: `Line = FileInfo%Lines(LineNum)`, provenance from the arrays — the current
behaviour with the array access moved into one function. YAML mode: the arena slot logic
of §4.5. All subsequent code (`GetWords`, `ChkParseData`, `READ`, `CheckRealVar`, echo,
`LineNum = LineNum + 1`, error messages) operates on `Line`, `FileName`, `FileLineNo`.
`FileInfo` stays `INTENT(IN)` everywhere; no reader signature changes.

Character parses are the one typed exception (§4.6): in YAML mode `ParseChVar` takes the
scalar directly instead of tokenizing a synthetic record, because the text tokenizer
cannot round-trip separators.

### 4.2 Attachment point and ownership

`FileInfoType` gains two integer components, default 0, in `Registry_NWTC_Library.txt`:

```
YamlHandle   encodes (arena slot, generation); 0 = plain text
YamlRoot     node index used as lookup root for this attachment; 0 = document root
```

- The attachment table (a plain module-level array in `NWTC_InputSource`; "arena" in
  the glossary) owns documents and attachments for the process lifetime or until the
  **opener** calls `Yaml_Close`. `YamlHandle` = table index + a generation counter that
  increments on entry reuse; every entry point validates it and reports a fatal "stale
  YAML handle" otherwise. **Handles are process-local and unsupported after restart**
  (no per-process salt: no reader dereferences a restart-unpacked handle, and the
  generation check already covers same-process reuse; a nonce can be added later if a
  real restart path ever needs it).
- Pack/unpack: the registry serializes both integers like any scalar. Same-process
  unpack while the attachment is live simply shares it, like a registry copy.
  `Yaml_Close` by the opener retires the generation, after which any surviving copy
  (packed or not) is stale and refused.
- **One active parse per attachment.** An attachment carries mutable state (slot map,
  scope stack, consumption counters). Registry copy deep-copies `Lines` and copies the
  two integers by value; the resulting copy shares the attachment. The rule that makes
  this coherent: the value that is parsed is the only value that is parsed. The
  existing funnels already obey it (InflowWind copies `PassedFileInfo` into a local and
  parses the local only). When the glue needs two parses of one subtree (multi-rotor
  with shared inline module) it calls `Yaml_Attach` twice, producing two attachments on
  one document. `Yaml_Attach` is the clone API; there is no implicit clone.
- Generated type routines never call into `NWTC_YamlInput`.

### 4.3 Module dependency DAG

```
NWTC_Base → SysSubs → NWTC_Library_Types → NWTC_YamlInput → NWTC_InputSource → NWTC_IO → modules
```

Three modules with one job each (the "dedicated input-parsing module" answer):

- `NWTC_YamlInput` (renamed from v1's `YamlInput`; the existing `YAML` module is a
  writer): YAML syntax only — tree of nodes, includes, anchors, merge keys, `!raw`,
  provenance. Uses only `NWTC_Base`, `SysSubs`, `NWTC_Library_Types`; own string helpers.
- `NWTC_InputSource` (new, small): the backend — attachment table, handles, key index,
  slots, scopes, `GetRecord`, the table/raw accessors, record mode, and the text-vs-YAML
  dispatch. This is where the behaviour lives and what a maintainer reads.
- `NWTC_IO`: unchanged public facade. The existing `Parse*` family stays here and calls
  `GetRecord` at the seam. Nothing moves out of `NWTC_IO`.

Both new sources are added to `modules/nwtc-library/CMakeLists.txt`, the `vs-build`
`.vfproj` files that list `NWTC_IO.f90`, and the pFUnit test list.

### 4.4 `Yaml_Open` and the `FileInfoType` it produces

`Yaml_Open(FileName, FileInfo, ErrStat, ErrMsg)`: parse (includes, anchors, merges),
build the key index (§4.7), create the attachment, and fill `FileInfo`:

- `FileList(1)` = deck path, `NumFiles` = 1 (+ included files).
- `Lines` allocated to a **blank budget** of records with **`FileIndx = 1`,
  `FileLine = 0`**, so any existing error path that indexes
  `FileList(FileIndx(LineNum))` stays in bounds and names the deck with line 0.
  `NumLines` = that size. The arrays are never touched again.

  Why a budget exists at all: in YAML mode the cursor is only a key into the arena's
  slot map; the arrays are indexed directly only by (i) banner-echo sites, which are
  guarded by `UnEc > 0`, (ii) class-E error messages, and (iii) any class-B site that was
  missed. `MaxFileInfoLineLen` is 8192 characters, so the budget cannot be a large blind
  number (4096 records would be 32 MB per open). Budget = scalar nodes + sequence items
  + 4 × mapping nodes + 256, overridable by `OPENFAST_YAML_LINE_BUDGET`. Two guards make
  this safe rather than hopeful: `GetRecord` and every helper report a fatal "reader
  cursor N exceeds the YAML record budget B for label L" instead of indexing out of
  range; and every equivalence run records the cursor high-water mark per attachment
  and the harness asserts it is below half the budget on every r-test case in scope
  (the largest HydroDyn/SubDyn tables included). The Y1 report includes the measured
  high-water marks. This is a measured bound with an escape hatch, not a proof; §8
  lists it as a risk.
- Class-E reader error messages that read `FileInfo%FileLine(CurLine-1)` directly
  therefore print line 0 in YAML mode; the `NWTC_IO` error paths, which go through
  `GetRecord`, print the real YAML file:line. Accepted degradation, listed in docs.

### 4.5 Slot semantics (the contract behind rewinds, retries and read-ahead)

Each attachment keeps a dense array `slots(1:budget)` indexed by the reader's cursor (the
budget of §4.4 bounds it, so no general map is needed). A slot is one of:

| State | Meaning |
|---|---|
| empty | nothing has been materialized at this cursor |
| materialized(label, node, record) | a successful lookup produced `record` here |
| staged(key, record) | a helper (`TableRow`, `TableHeader`, `RawRecord`) placed a record here for the next parse call |

`GetRecord(FI, LineNum, Label, Kind, …)` in YAML mode:

1. Slot `staged` → return the record and mark the slot `materialized(key)`. The label
   is not checked (text `ParseAry` does not check labels either; `ParseVar` after a
   staged record is not a supported pattern and is fatal if attempted).
2. Slot `materialized(label', …)` and `Label` matches `label'` (case-insensitive) →
   return the same record (this is the `Echo` re-read, `Parse*VarWDefault`, the
   SeaState `WaveMod` retype, and the AeroDyn tail-fin rewind).
3. Slot `materialized(label', …)` and `Label` differs → **no mutation, no record**;
   `GetRecord` itself returns `ErrID_Fatal` "label L requested at a record already
   materialized for L'" (file:line of both). The invariant is not delegated to
   `ChkParseData`, which accepts the label at word 1 or 2 and could be fooled by a
   stored value equal to the new label. The existing retry patterns are unaffected:
   `ProjMod` → `BasicHAWTFormat` hits rule 4 (the slot is empty after a failed probe),
   `WaveMod` and `StC_CChan` hit rule 2 (same label).
4. Slot `empty` → look `Label` up (§4.7). Not found → **no mutation**, `ErrStat` from
   the lookup (fatal for a required key; the AeroDyn driver's optional `ProjMod` probe
   swallows it as it does today, and the next parse at the same cursor finds the slot
   still empty). Found → build the record for `Kind` (§4.6), store
   `materialized(Label, node, record)`, mark the node consumed, return.

Repeated consumption of one label at **different** cursors. There is **no broadcast**.
Each node has a consumption counter and the repeat policy is fixed:

- scalar node, second distinct cursor → **no mutation**, `ErrID_Fatal` "key K already
  consumed". This reproduces the text behaviour: in text mode the second
  `PrescribedForcesFile` read fails on the following record without advancing, and
  StrucCtrl (StrucCtrl.f90:2226-2233) swallows the error and copies element 1. The
  YAML path fails the same way at the same point, so StrucCtrl needs no change and a
  deck that gives one file where several were expected behaves exactly as its text
  twin.
- sequence node under a scalar-kind request → element k at the k-th distinct cursor;
  past the end → fatal naming the key and count. This is how a deck supplies several
  `PrescribedForcesFile` values.
- sequence node under an array-kind request (`ParseAry`) → the whole sequence, once.

### 4.6 Record construction per kind, and what is bit-identical

| Kind | YAML node | Record handed to the unchanged text code |
|---|---|---|
| numeric / logical scalar (`ParseVar`) | scalar | `"<lexeme>  <Label>"`; `GetWords` yields the lexeme (numeric and logical lexemes contain no separators), `READ(word,*)` is the same statement on the same word |
| character scalar (`ParseChVar`, `ParseChVarWDefault`) | scalar | **typed path**: `Var = scalar` directly, no `GetWords`; when `UnEc > 0` the YAML branch echoes `'(1X,A15," = ",A)'` with the label and the scalar (it never touches the `Words` array the text branch fills); `ParseChVarWDefault` is unchanged and therefore keeps its `Conv2UC` + `INDEX(…,'DEFAULT') == 1` prefix rule (`defaultSuffix` still counts as default, as in text) |
| array (`ParseAry`, `ParseAryRecords`) | flow/block sequence of scalars, or a `!raw` string | sequence: items joined by single spaces, then the same list-directed `READ(record,*) Ary`; `!raw`: the string verbatim as the record |
| table row (`StageTableRow` / `GetTableRow`) | sequence of scalars, or `!raw` string | same as array; staged for the seam, and also **returned** to the reader's own row parser |

`!raw` is a new tag in the parser grammar (v1 accepts only `!include`): a `!raw`
node is a scalar that has had YAML quoting decoded exactly once and is otherwise kept
verbatim as a Fortran record. It is legal only where an array/row/record-valued
request consumes it; a scalar-kind request on a `!raw` node is fatal.
| whole record (`RawRecord`) | scalar | verbatim as the record |
| `OutList` (`ParseOutputList`) | sequence of strings | each element as one record, then `END` |

Equivalence statement. For scalars the YAML path and the text path present the same
word to the same `READ`; for character values the text path can only ever produce a
single separator-free word (or a quoted path when `IsPath`), and record mode writes
exactly that word, so the YAML path assigns the same string without tokenizing. For
arrays and rows the text path performs one list-directed read of a whole record; the
YAML path performs the same read on a record it rebuilds from items. Rebuilding is
lossless only for plain items; record mode therefore verifies it (§4.9) and otherwise
emits `!raw`. Hand-written YAML sequences are documented as list-directed items
(numbers, `T`/`F`, quoted strings); anything else is written as `!raw`. This is the
whole claim; the harness verifies it on every case (D6).

### 4.7 Lookup rule (schema contract)

- At `Yaml_Open`/`Yaml_Attach` an index of all mapping keys under the lookup root, not
  descending into sequences of mappings (those are scope targets), is built with
  case-insensitive normalization. A normalized key occurring twice in the index is fatal
  at open, naming both file:line locations. Lookup is an index hit; nested mappings are
  cosmetic sections.
- "One key, one node" is the YAML rule; it does **not** claim the text format has one
  label per value. Repeated text reads of one label map to one key whose node is either
  a scalar, consumable at one distinct cursor only, or a sequence supplying successive
  elements; a repeated scalar request follows §4.5 and is fatal without mutation.
- Missing key: fatal, naming label and file. Used tracking: a node is consumed when
  materialized; a mapping is consumed when any descendant is; at `Yaml_Close` every
  unconsumed node is a warning with file:line; an unconsumed mapping is one warning.
- Scopes: `Yaml_PushScope(FI, Key, Index, ErrStat, ErrMsg)` sets the lookup root to
  element `Index` of the sequence at `Key` and builds that element's index; fatal when
  missing, wrong kind or out of range. `Yaml_PopScope(FI)`. Scope state lives in the
  attachment. `Yaml_Close(FI)` is idempotent and unwinds any open scopes; the opener
  lifecycle rule in §4.11 guarantees it runs on every exit, so `if (Failed()) return`
  inside a scope leaks nothing; successful loop iterations pop explicitly.
- Index-suffixed labels at scoped sites (`ProjMod(1)`, `NumBlades(iWT_iB)`) are
  rewritten to plain labels inside the scope at the call site (AeroDyn driver only).
- Mutually exclusive branch reuse (`DT_Out`, `EDFile`, `WaveMod`) needs nothing.

### 4.8 Read-ahead sites: helpers with a text no-op

All helpers carry `ErrStat, ErrMsg` and callers use their normal `Failed()` path.

| Helper | Text mode | YAML mode |
|---|---|---|
| `TableHeader(FI, LineNum, TableKey, HeaderLine, ErrStat, ErrMsg)` | `HeaderLine = FI%Lines(LineNum)` | returns the `columns:` list as a header record (fatal if absent and the reader asked); slot `materialized`, `columns` node consumed immediately |
| `StageTableRow(FI, LineNum, TableKey, iRow, NRows, ErrStat, ErrMsg)` | no-op | stages row `iRow` of the sequence at `TableKey` at `LineNum` for the reader's following `ParseAry` seam call; when `iRow = 1` and `NRows` present, length ≠ `NRows` is fatal naming both |
| `GetTableRow(FI, LineNum, TableKey, iRow, NRows, RowLine, FileName, FileLineNo, ErrStat, ErrMsg)` | `RowLine = FI%Lines(LineNum)` + provenance from the arrays | **returns the row record** for readers that parse rows themselves; the slot is written `materialized` and the row node marked consumed immediately (no `staged` state, since no seam call follows); same `NRows` check as `StageTableRow` |
| `CheckTableRows(FI, TableKey, NRows, ErrStat, ErrMsg)` | no-op | fatal when the sequence at `TableKey` has a length ≠ `NRows`; called right after the count is parsed so that a deck supplying rows for a count of zero is caught even though the reader executes no row call |
| `RawRecord(FI, LineNum, Label, Line, ErrStat, ErrMsg)` (`ReadStr` twin) | `Line = FI%Lines(LineNum)`; advance | materializes the scalar at `Label` verbatim |
| `HasKey(FI, Key)` (pure logical) | `.false.` | index lookup |

Each class-B site receives one call before its existing code. Sites whose row code is a
seam call (`ParseAry`) use `StageTableRow`; sites that copy the record into a local
buffer (`Line = FileInfo_In%Lines(CurLine)` in HydroDyn's members table
HydroDyn_Input.f90:934, `read(Info%Lines(LineNo),*)` in AeroDisk_IO.f90:414, ElastoDyn's
header read) change that one assignment to `GetTableRow`/`TableHeader` and then run
their existing logic (long/short retry, character-array intermediates, reordered
columns) on the returned `RowLine`. Every content-bearing use of the row at such a site,
including its echo (`AeroDisk_IO.f90:417` parses and `:426` echoes `Info%Lines(LineNo)`),
uses `RowLine`; nothing else in the row code changes. Counts are validated at the count
site with `CheckTableRows`, so a table with zero declared rows and a non-empty sequence
in the deck is fatal.

AeroDyn's advanced-options tail walk (AeroDyn_IO.f90:1323-1388) is **left untouched in
text mode**. The reader gets a YAML branch: `if (FileInfo_In%YamlHandle /= 0)` read
`SectAvg`, `SA_PsiBwd`, `SA_PsiFwd`, `SA_nPerSec` as optional keys via
`HasKey` + `ParseVar` (about 15 lines), `else` the existing walk. Text behaviour
(five-line test, one-pass substring matching, last-duplicate-wins, unknown-line
warning) is therefore bit-for-bit what it is today; `ParseOptionalVar` is withdrawn.

Counts (`NJoints`, …) stay in the deck and are validated by `TableRow`. Count elision is
an additive follow-up.

### 4.9 Record mode (the converter)

Record mode is an arena flag (`-yaml-record <out.yaml>` on executables with a CLI;
`OPENFAST_YAML_RECORD` for module drivers). In **text** mode with recording on, each
seam call appends an entry after its normal work, and the recorder **aggregates**:

| Event | Recorded / aggregation |
|---|---|
| `ParseVar` numeric/logical | (scope, label) → the word `Words(3-NameIndx)`; a replay at the same cursor (Echo re-read, `WDefault` second pass) is suppressed; a repeat at a new cursor appends to a sequence for that key |
| `ParseChVar` | (scope, label) → the post-`GetWords` word (or quoted path content); same replay rule |
| `ParseAry` / `ParseAryRecords` | (scope, label) → the raw record; canonicalized at emission (below) |
| `TableHeader` / `TableRow` | (scope, table key) → header words / accumulated rows, one `rows:` sequence per table |
| `RawRecord` | (scope, label) → whole record |
| `ParseOutputList` | channel strings |
| `Yaml_PushScope`/`PopScope` (text no-ops) | open/close the sequence element under which the following entries nest |
| `ParseCom`, blind increments, echo | nothing |

Array/row emission, two steps. **First increment:** scalars are emitted normally and
every array/table row is emitted as `!raw "<record>"` — correct by construction, less
pretty, and it keeps the recorder small. **Second increment (canonicalization):** split
the raw record into plain items (space or comma separated; no `*`, `/`, quotes, or empty
fields); re-read both the raw record and the canonical record with the same list-directed
`READ` into the same kind and compare **bitwise**; equal → emit a flow sequence, else
keep `!raw`. Repeat counts, nulls, slash termination and quoted character arrays
therefore always round-trip. Multi-record `ReadAry` sites are converted in M1 (§4.10)
before any recording (M1 in rev 6).

Recorder self-check: after emission the recorder re-opens the emitted deck through
`Yaml_Open` and requires zero duplicate-key errors, and the harness runs the YAML deck
and compares outputs (D6). Reads that bypass the seam (raw `READ(Un,'(A)')`, MoorDyn)
are invisible to the recorder; those modules are excluded from record mode and from
YAML in v2.

### 4.10 Reader modernization (unit-based readers)

**Decision (Mayank, 2026-09-15): every legacy reader in OpenFAST is modernized first, as
its own YAML-free PR stack, before any YAML lands.** Scope: FAST glue
(`FAST_ReadPrimaryFile`, incl. its physical `REWIND` and two-pass echo read — done
first, it is the least mechanical), ElastoDyn (primary, blade, tower), BeamDyn, SubDyn,
FAST.Farm, TurbSim, IceDyn, FEAMooring, ExtPtfm, AeroAcoustics, SoilDyn, OrcaFlex, and
every module driver (SubDyn, BeamDyn, HydroDyn, InflowWind, MoorDyn driver). About
1,100 call sites in 32 files. Not in scope: MoorDyn's primary reader (custom walker,
no `ReadVar`; stays as is) and second-order data files. One branch, one commit per
reader, text suite bit-identical at every commit, offered upstream as one PR or a stack
of two or three grouped by module, their choice; FAST glue + ElastoDyn form the first
group either way. After this stack, every module reads through `FileInfoType` and the
YAML change is uniform: same seam, same helpers, same funnel edit everywhere, and the
`.fst` gets YAML in the same PR as the modules.

Converted to `ProcessComFile` + `Parse*` as stacked, YAML-free commits:

- `ReadVar` → `ParseVar`: labels now validated; documented tightening; r-test decks are
  the compliance set.
- `ReadAry` (may span records): inventory every site; one-record decks convert to
  `ParseAry`; others to `ParseAryRecords(FI, LineNum, Label, Ary, N)` (joins records
  until the list-directed read succeeds with N values).
- `ReadAryLines` → one `ParseVar` per record with the existing per-line labels.
- `ReadStr` → `RawRecord`. `ReadOutputList` → `ParseOutputList`.
- Blank-label loops become one `ParseAry` with a real label.
- Golden tests: multi-record arrays, one-value-per-record arrays, titles with spaces
  and commas, value-first records, wrong labels.
- Gate per reader: unchanged text baselines, bit-identical.

### 4.11 Funnels, glue, inline modules

```
if (IsYamlExt(InputFile)) then
   call Yaml_Open(InputFile, FileInfo, ErrStat2, ErrMsg2)
else
   call ProcessComFile(InputFile, FileInfo, ErrStat2, ErrMsg2)
end if
… existing parse routine, with §4.8 helper calls at class-B sites …
call Yaml_Close(FileInfo, ErrStat2, ErrMsg2)   ! (1) immediately after a successful parse
…
contains
   subroutine Cleanup()
      call Yaml_Close(FileInfo)                 ! (2) and from every post-open error path
```

Opener lifecycle rule: `Yaml_Close` is idempotent (second call is a no-op) and is
called (1) right after the parse routine returns successfully, before the
`FileInfoType` is destroyed, and (2) from every error path between `Yaml_Open` and (1).
The phase-1 openers do **not** all have a single cleanup that runs on success:
`ADsk_Init` (AeroDisk.f90:96-147) and `SrvD_Init` (ServoDyn.f90:163-580) return
successfully without their `Cleanup`, and `SED_Init` (SED.f90:94-147) has its
`Failed()` cleanup call commented out. The plan therefore carries a per-opener
lifecycle inventory for all ten phase-1 funnels (AeroDyn, ServoDyn, StrucCtrl,
InflowWind, HydroDyn, SeaState, SED, AeroDisk, ElastoDyn, FAST glue) stating where (1)
and (2) go, and §6 tests success, parse failure and later-init failure for each.
An attachment that is nonetheless leaked (a path the inventory missed) costs memory
until process end and loses its unused-key warnings; it cannot corrupt a run.

Passed-`FileInfoType` entry: the glue calls `Yaml_Attach(Doc, iSubtree, FileInfo)` and
passes through the existing channel; the module copies and parses the copy as today.
v1's `PassedFileIsYaml` fields and serialize-and-reparse path are dropped.
`FAST_ReadPrimaryFile` is modernized (§4.10) and then reads `.fst.yaml`; `input_files:`
entries are a path (relative to the launched deck; `!include` targets relative to the
including file) or an inline mapping; multi-rotor and farm turbine sequences use scopes.

### 4.12 Modules with custom line walkers; second-order files; echo; parser

- **MoorDyn stays text-only in v2** (path reference). v1's materializer is a documented
  follow-up adapter.
- SubDyn (2 raw sites), ExtPtfm (3), TurbSim (1) modernize with the rest; raw sites
  become `RawRecord`/`TableRow`.
- Second-order files stay text-only by path (airfoils, ED/BD blade and tower property
  files, wind/wave data, WAMIT/SS, SSI, DISCON, prescribed series).
- Echo of a YAML run: materialized records in the type-specific formats, blank lines
  for banners; excluded from D6.
- Parser kept from v1 (subset, includes, anchors, merges, provenance, hardening, 41
  tests) with the module rename, the `!raw` tag (§4.6), arena/attachment/scope/slot
  API, index build, local string helpers, no `NWTC_IO` dependency.

### 4.13 Harness and examples

`executeYamlEquivalenceCase.py` keeps its modes; conversion is one record-mode run per
text deck. Committed r-test examples are regenerated, hand-tidied, and still run in CI.

### 4.14 Developer documentation is part of the PR (user requirement, 2026-09-15)

The mechanism is easy to implement and hard to infer from the diff, so the PR ships a
developer page `docs/source/dev/yaml_input_internals.rst` that a maintainer can read
before the code. It is a first-class deliverable, written in Y2 alongside the code and
kept current in Y3, and reviewed by the same seats as the code. Required content:

1. The one-paragraph idea (§4.1) and the dependency DAG (§4.3).
2. The reader funnel before/after (text vs YAML open, unchanged parse routine, close).
3. The data model: arena, attachment, slot, node, provenance, handle (Appendix A).
4. `ParseVar` with the seam, and `GetRecord` with the slot rules, as annotated
   pseudocode (the walkthrough given in the design session, sections 4 and 5).
5. A table site before/after (`CheckTableRows`, `StageTableRow`, `GetTableRow`).
6. Record construction per kind, the typed character path, and `!raw`.
7. Scopes for loop-structured reads, with the matching deck fragment.
8. `Yaml_Close` and the opener lifecycle rule.
9. Record mode: what is logged, aggregation, canonicalization, self-check.
10. A worked trace of a four-line deck through the seam (call → slot action → record
    → cursor), in both formats.
11. "When you add an input parameter": nothing to do beyond the `ParseVar` line; when
    you add a table: the two helper calls; when you add a loop: push/pop scope.
12. Appendix A glossary, verbatim from this spec.

The user-facing `yaml_input.rst` stays separate and does not repeat internals.

## 5. Delta estimate (unmeasured until the §7 spikes report)

| Bucket | v1 | v2 estimate (rev 6) |
|---|---|---|
| Per-module YAML readers | 16,272 | 0 |
| Parser (+ `!raw`) + arena/attachment/slots/scopes/index/recorder/high-water | 2,523 | ≈ 3,600 |
| `NWTC_IO`: `GetRecord` seam refactor of `Parse*`, typed `ParseChVar` branch, helpers (`TableHeader`, `StageTableRow`, `GetTableRow`, `RawRecord`, `HasKey`), `ParseOutputList`, `ParseAryRecords` | 0 | ≈ 900 (≈300 of it is moving existing array accesses behind the seam) |
| Reader edits, all modules (after M1 every reader is modern): funnels + lifecycle (10 × ≈12, incl. success-path close in AeroDisk/SED/ServoDyn), class-B helper calls (≈47, of which ≈25 replace a direct `%Lines` read with a returned `RowLine`), AeroDyn tail YAML branch (≈15), scopes (≈6 pairs), blank labels (8), driver label rewrites (≈10) | (in readers) | ≈ 330 changed lines; **no signature changes** |
| Glue | 1,488 | ≈ 350 |
| Test-side converter | 5,064 | 0 |
| Harness + CTest | 2,383 | ≈ 900 |
| Unit tests | 1,325 | ≈ 2,300 |
| Docs (user `yaml_input.rst` ≈ 700 + developer internals page §4.14 ≈ 500) | 3,111 | ≈ 1,200 |
| **YAML feature, new lines** | **≈ 32,000** | **≈ 9,400** |

Of the ≈ 9,400, production Fortran is ≈ 5,200 (parser ≈ 2,500, arena/slots/scopes/
index/recorder ≈ 1,100, seam and helpers ≈ 900, reader edits ≈ 330, glue ≈ 350); the
rest is tests, harness and docs. Per-variable code is zero; the only repetition is the
identical 5-line YAML branch in the ≈ 20 existing kind-specialized `Parse*` routines.

Separate subtotal, not part of the YAML feature: reader modernization (M1), YAML-free,
lands first as its own PR stack — ≈ 1,100 legacy call sites rewritten across 32 files
(changed lines, not new) plus ≈ 150 new lines of text twins.

## 6. Testing

- Text suite: unchanged baselines, bit-identical after every commit (YAML branches are
  dead code in text mode; the `GetRecord` seam refactor is covered by the whole suite).
- Unit suite: parser (41 ported, plus `!raw` for repeat counts, nulls, slash, quoted
  character arrays, and `!raw` rejected under a scalar request); arena handle
  validation incl. generation counter, entry reuse, and close-retires-generation; index
  build with duplicate-key fatal; scope push/pop, two attachments on one document,
  error injected after **every** push site in the AeroDyn driver; unused-key warnings
  incl. container semantics; slot state machine: replay same label, different label at
  occupied slot is fatal from `GetRecord` including the adversarial case where the
  stored value equals the new label, failed optional lookup leaves the slot empty,
  staged then parsed; the three retry patterns of §3 and consecutive non-default
  `WDefault` reads; repeated label: scalar → fatal no-mutation on second cursor
  (StrucCtrl fallback path exercised end to end), sequence → successive elements, past
  end → fatal; `ParseAry` length mismatch and `N = 1` on a scalar;
  `TableHeader`/`StageTableRow`/`GetTableRow` with mixed types, optional trailing
  columns, keywords, reordered columns, count mismatch, and the HydroDyn long/short
  retry on a returned `RowLine`; `RawRecord`; `ParseOutputList`; AeroDyn tail YAML
  branch absent/present/partial keys; budget exhaustion error and high-water
  reporting; blank-slot error paths under `-fcheck=all`; `ParseChVar` with `IsPath`
  absent/false/true and values with spaces, commas, semicolons, quotes, slashes, with
  `UnEc > 0`; `ParseChVarWDefault` with `DEFAULT`, `defaultSuffix`, mixed-case
  non-default; recorder canonicalization and the re-open self-check.
- Registry boundary: copy, destroy, pack, unpack of a handle-bearing `FileInfoType`:
  same-process unpack while live shares the attachment; unpack after `Yaml_Close`
  reports "stale handle"; handles are documented process-local (no cross-process test).
- Opener lifecycle: for each of the ten phase-1 funnels, success, parse failure and
  later-initialization failure each leave zero live attachments (arena count asserted).
- Equivalence: every r-test case in scope, all modes, via record mode; target ≥ v1's 84
  minus MoorDyn cases; only the pre-existing `hd_NBodyMod2` pair may fail.

## 7. Phases (rev 6 order) and gates

Order rationale: the two spikes run **first**, on throwaway branches, so that the large
modernization investment is only made once the YAML mechanism is proven. Y1 needs no
modernization because HydroDyn and AeroDyn are already `FileInfoType` readers.
Modernization (M1) is also independently valuable to upstream (one reader style,
file:line error provenance, no unit juggling) and is worth landing even if YAML were to
stop after Y1; the spec says so in the M1 PR text.

| Phase | Content | Gate / deliverable |
|---|---|---|
| **M0 spike** (1–2 days, throwaway) | Convert `FAST_ReadPrimaryFile` to `FileInfoType`: measures the cost and the semantic edge cases (`REWIND`, two-pass echo, `ReadStr` title, conditional consumption, multi-record `ReadAry`) that set the pattern for every other reader. | Full text suite bit-identical; diff size and the list of needed text twins (`ParseAryRecords`, `RawRecord`, `ParseOutputList`) reported. |
| **Y1 spike** (throwaway, before M1) | Parser port + attachment table + dense slots + `!raw` + a minimal `GetRecord`; HydroDyn (direct rows, retry layouts) and AeroDyn (tail walk, rewind) under the seam via external YAML module files; text `.fst`. | `5MW_OC4Semi_WSt_WavesWN` and `5MW_Land_DLL_WTurb` module decks bit-identical text vs YAML; ≤ ≈80 edited reader lines across the two modules; zero signature changes; high-water marks reported. **Stop rule:** fail → the design is wrong; stop before M1. |
| **M1 modernization stack** | All legacy readers (§4.10 scope), one commit per reader, FAST glue + ElastoDyn first; blank-label loops labelled; text twins added; release-note entry for label validation. **No YAML, no seam.** | Text suite bit-identical at every commit; golden tests (§4.10). PR(s) to upstream, acceptance checkpoint after the first group (FAST glue + ElastoDyn) before the rest is opened. **Merged before Y0 is opened.** |
| **Y0 seam refactor** | `NWTC_InputSource` with `GetRecord` in text mode only; `Parse*` routed through it; table/raw accessors in text mode. Tiny, YAML-free, its own PR after M1. | Text suite bit-identical (after M1 this exercises the seam for every reader). |
| **Y2 YAML, uniform** | Y1 findings reimplemented on the merged M1+Y0 base: parser, attachment table, slots, scopes, `!raw`; YAML branches in `Parse*`; helpers; funnels + class-B calls in every module and driver; FAST glue `.fst` YAML incl. `input_files:` paths, inline modules, scopes; FAST.Farm; record mode (first increment: `!raw` arrays); harness on record mode; unit suite; **developer internals page (§4.14) written with the code**. One PR, or core + rest, upstream's choice. | Every r-test case in scope bit-identical in all harness modes (target ≥ v1's 84 minus MoorDyn); unit suite green; measured delta vs §5; internals page reviewed against the code. |
| **Y3 polish** | Recorder canonicalization (pretty sequences); regenerated committed r-test examples; user docs; PR text linking the internals page. | Codex + Sonnet seats clean; `quality-bar-code`; `quality-bar-deliverables` on both doc pages. |

Spikes M0 and Y1 replace rev 5's S1–S3: S2 became M0, S1 became Y1, and the recorder
round trip (old S3) is a Y2 task because the first-increment recorder is small. Y0 and
Y1 are not redundant: Y0 proves text-mode seam equivalence on every reader; Y1 proves
attachment, slot replay, `!raw`, retry and direct-row behaviour in YAML mode.

First user-visible feature: after Y2, a complete OpenFAST model, `.fst` included, can be
YAML. There is no interim "modules only" release.

## 8. Risks and mitigations

| Risk | Mitigation |
|---|---|
| A class-B pattern not covered by the helpers. | Y1 on the two worst readers; classification lists every site; a new pattern gets a helper or a fatal "not supported in YAML". |
| Budget exhaustion by an unusual reader path (the budget is measured, not proven). | Fatal with label and numbers named, never out-of-bounds; per-run high-water assertion at < 50 % on every r-test case; `OPENFAST_YAML_LINE_BUDGET` override; `NumLines` is never used for end-of-data in YAML mode. |
| An opener path missed by the lifecycle inventory leaks an attachment. | Memory until process end and lost unused-key warnings only; arena live-count asserted in the lifecycle tests. |
| Duplicate-key-at-open rejects a deck a user considers valid. | Error names both locations; repeated reads are expressed as one key with a sequence value. |
| Modernization changes legacy semantics (label validation, multi-record arrays). | M0 spike sets the pattern; per-reader bit-identical gate at every commit; golden tests; release note. |
| M1 is large (≈1,100 sites, 32 files) and could stall in upstream review, delaying YAML. | One commit per reader; offered as 1–3 PRs by module group; FAST glue + ElastoDyn first so the highest-value readers land even if the tail waits. |
| Two `FileInfoType` copies parsed through one attachment. | Documented rule, `Yaml_Attach` for a second parse; test of interleaved parses on two attachments. |
| Recorder misses reads outside the seam. | Self-check re-open + harness; MoorDyn excluded. |
| Upstream prefers counts elided. | Additive follow-up. |

## 9. Non-goals

MoorDyn in YAML; second-order files in YAML; count elision; `openfast_io` changes;
any physics or numerics change.

## 10. Open questions for the plan stage

1. Whether upstream wants P0 as an independent PR first (recommended: yes).
2. Flag spelling for record mode on drivers without a CLI parser.
3. Registry file is `Registry_NWTC_Library.txt` (rev 3 named it wrongly).

## 11. Codex findings and where this revision answers them

Round 1 (rev 1 → rev 2 → rev 3):

| R1 | Answer in rev 3 |
|---|---|
| 1 direct `%Lines` access | §3 classification; §4.1 seam + arena slots; §4.8 helpers incl. AeroDyn tail; S1 covers AeroDyn too |
| 2 `WDefault` rewind | §4.5 rule 2 (replay); §4.9 replay suppression; test |
| 3 modernization semantics | §4.10 |
| 4 tables / counts | §4.8 `TableRow` stages a text-shaped row; `NRows`; errors |
| 5 bit-identical claim | §4.6 per-kind statement; §4.9 verified canonicalization with `!raw` fallback |
| 6 refcount / registry | §4.2 arena, salted generation, one-active-parse rule, `Yaml_Attach` as clone |
| 7 recursive lookup | §4.7 index at open |
| 8 scopes | §4.7 attachment-local, errors, `Yaml_Close` unwinds from the single cleanup path |
| 9 DAG | §4.3 |
| 10 echo | D6, §4.12 |
| 11 MoorDyn | §4.12 |
| 12 estimates/gates | §5, §7 with stop rule |

Round 2:

| R2 | Answer in rev 3 |
|---|---|
| 1 blocker `INTENT(IN)` | §4.1: records live in the arena; `GetRecord` seam; `FileInfo` never written after open; zero signature changes (S1 criterion) |
| 2 blocker `GetWords` quoting | §4.6: typed `ParseChVar` path, no re-quoting rule; `IsPath` absent/false/true tests |
| 3 blocker recorder duplicates | §4.9 aggregation (replay suppression, table accumulation, scoped nesting, repeated label → sequence) + re-open self-check |
| 4 blocker list-directed model | §4.6/§4.9: whole-record `READ` retained; bitwise-verified canonicalization else `!raw`; repeat/null/slash/quoted tests restored |
| 5 blocker AeroDyn tail | §4.8 `ParseOptionalVar` in both modes; S1 includes AeroDyn |
| 6 major `FileIndx = 0` | §4.4: `FileIndx = 1`, `FileLine = 0`; failed lookup returns before parsing; bounds-checked tests |
| 7 blocker copied attachments | §4.2 one-active-parse rule; `Yaml_Attach` clone; salted generation; unpack safety |
| 8 blocker repeated labels | §4.5 consumption counters (scalar once / sequence elements, no broadcast since rev 4); §4.7 wording corrected |
| 9 major slot semantics | §4.5 three-state slot machine with no-mutation rules |
| 10 major cleanup | §4.7/§4.11 `Yaml_Close` from the existing `Cleanup()`; error injected after every push site |
| 11 major helper errors | §4.8 all helpers carry `ErrStat, ErrMsg`; `HasKey` pure |

Round 3:

| R3 | Answer in rev 4 |
|---|---|
| 1 blocker staged rows invisible to direct-buffer readers | §4.8 `StageTableRow` + `GetTableRow` returning `RowLine`; direct `%Lines` reads at those ≈25 sites become the returned buffer; S1 criterion |
| 2 blocker no universal cleanup path | §4.11 idempotent `Yaml_Close` after success and on every error path; per-opener inventory naming AeroDisk/SED/ServoDyn; lifecycle tests with arena live-count |
| 3 major different-label slot rule | §4.5 rule 3: `GetRecord` itself returns fatal, no record |
| 4 major broadcast | §4.5: no broadcast; scalar repeat is a no-mutation fatal that StrucCtrl already swallows; sequence → elements |
| 5 blocker `!raw` unsupported | §4.6 and §4.12: `!raw` added to the grammar with placement rules and tests |
| 6 major `ParseOptionalVar` text regression | §4.8: text tail walk untouched, YAML-only keyed branch inside AeroDyn |
| 7 major pack/unpack staleness claim | §4.2: same-process live unpack is valid sharing; stale only after close or new process; tests adjusted |
| 8 major budget heuristic | §4.4: modest budget (8192-char records), fatal never out-of-bounds, per-run high-water assertion, override; listed as risk |
| 9 minor typed char echo / `WDefault` | §4.6: explicit echo format, `WDefault` prefix rule retained, tests |

Round 4 (verdict: sound with changes; all round-3 items closed except the three below):

| R4 | Answer in rev 5 |
|---|---|
| 1 major §4.7 still said "broadcast" | §4.7 sentence replaced; §4.5 is the only rule |
| 2 minor direct-buffer helpers left slots staged | §4.8: `GetTableRow` and `TableHeader` materialize and consume immediately; `staged` reserved for `StageTableRow` |
| 3 minor AeroDisk row echo reads blank array; zero-row count gap (R1-4) | §4.8: echo uses `RowLine`; `CheckTableRows` at the count site |

Architectural second opinion (Codex, `…-codex-architecture-opinion.md`) and rev 6:

| Opinion item | Rev 6 |
|---|---|
| Seam is the right centre; alternatives recreate v1 or the schema problem | kept |
| Dedicated module as an internal boundary, not a move of `Parse*` | §4.3 `NWTC_InputSource` |
| Arena → plain attachment table; general slot map → dense array | §4.2, §4.5 |
| Drop per-process salt; handles process-local | §4.2 |
| Record mode: `!raw` arrays first, canonicalize later | §4.9, Y2/Y3 |
| Smaller first increments | §7: M0 spike, M1 stack, Y0 seam, Y1 slice; Mayank chose to modernize ALL readers before YAML so the `.fst` ships with the modules |

This design changes if Y1 fails its criterion (before any modernization is spent), or if
the measured Y2 delta exceeds twice the §5 estimate.

## Appendix A. Glossary (ships verbatim in the developer internals page, §4.14)

| Term | Meaning in this design |
|---|---|
| Node | One item of the parsed YAML tree: a key with a scalar value, a mapping (group of keys), or a sequence (list). Stored in an array with parent/child links. |
| Provenance | The file and line a node came from, stored on the node so errors can name `file:line`. The text path keeps the same information in `FileInfoType%FileList`/`FileLine`. |
| Walk mappings | The index-building pass at open: visit every mapping node from the lookup root down, record each key; do not descend into sequences of mappings, which are scope targets. |
| Arena | The module-level attachment table inside `NWTC_InputSource` that owns all parsed documents and attachments for the process lifetime. Readers borrow by handle, never own the tree. |
| Handle | The integer in `FileInfoType%YamlHandle` that identifies one attachment in the arena. 0 means plain text. An integer rather than a pointer so registry copy/pack routines stay valid. |
| Generation | Protection against using a handle after its table entry is gone: the handle encodes a table index plus a counter that changes on every reuse. A stale handle is refused with a clear error. Handles are process-local (no cross-process salt, rev 6). |
| Attachment | One reader's view of one document: root node, key index, slot table, scope stack, consumption counters, high-water mark. Several attachments may share one document. |
| Slot | One entry of the attachment's dense per-cursor array (size = budget). The reader's integer cursor is the index; the slot remembers which record was synthesized there and under which label. States: empty, materialized, staged. |
| Staged | Slot state meaning a table helper has placed a row here for the next parse call to consume without a key lookup. |
| Seam | The single point in each existing parse routine where the record is fetched (`GetRecord`), replacing the inline `FileInfo%Lines(LineNum)` access. Text mode reads the arrays; YAML mode reads the arena. Everything after the seam is unchanged code. |
| Record | One line of text in the shape the text reader expects (`0.0125  DT`), built from a node so unchanged text code can parse it. |
| Materialize | Build a record from a node and store it in the slot at the current cursor. |
| Scope | A temporary change of lookup root to one element of a sequence, so a loop over turbines reads `NumBlades` from `turbines[i]`. |
| Key index | The case-insensitive map from normalized key to node built at open; duplicate keys are fatal at open. |
| Record mode | Running a text deck with logging on so the reader itself emits the equivalent YAML deck; replaces the per-module converter. |
| Budget | The number of blank records pre-allocated in `FileInfoType%Lines` in YAML mode so the reader's direct banner echoes and increments stay in bounds; measured, with a fatal on overrun. |
| High-water mark | The largest cursor value an attachment saw; asserted below half the budget on every equivalence run. |
