# Codex adversarial review of yaml-input-v2 spec (round 2, gpt-5.6-sol, 2026-09-15, against rev 2)

## Round-2 findings

1. **[blocker] §4.1/§4.4 — Lazy materialization cannot mutate the current `INTENT(IN)` `FileInfoType`.**

   Materialization must write and sometimes reallocate `FileInfo%Lines`, `%FileLine`, and `%FileIndx` ([spec §4.4:150-166](2026-09-15-yaml-input-v2-design.md:150)). Every current parse implementation declares `FileInfo` `INTENT(IN)`, for example [NWTC_IO.f90:2979](modules/nwtc-library/src/NWTC_IO.f90:2979), [NWTC_IO.f90:3113](modules/nwtc-library/src/NWTC_IO.f90:3113), and [NWTC_IO.f90:3177](modules/nwtc-library/src/NWTC_IO.f90:3177). Their callers also commonly receive it as `INTENT(IN)`, including HydroDyn [HydroDyn_Input.f90:73](modules/hydrodyn/src/HydroDyn_Input.f90:73), AeroDyn [AeroDyn_IO.f90:707](modules/aerodyn/src/AeroDyn_IO.f90:707), and AeroDisk [AeroDisk_IO.f90:45](modules/aerodisk/src/AeroDisk_IO.f90:45).

   Changing only `NWTC_IO` is insufficient: passing a reader’s `INTENT(IN)` dummy to an `INTENT(INOUT)` parser is prohibited. The mutation contract therefore propagates through reader and helper interfaces, invalidating the claimed ≈250 reader-line scope.

   **Exact spec change:** State that every materializing parser/helper and every enclosing reader receiving the same object changes to `INTENT(INOUT)`. Add this signature inventory to §5 and make S1 report all propagated edits and compiler failures, not just class-B insertions.

2. **[blocker] §4.4/§4.9 — The proposed double-quote reconstruction does not work for ordinary `ParseChVar`.**

   `GetWords` defaults `IgnoreQuotesLoc` to true [NWTC_IO.f90:2061-2066](modules/nwtc-library/src/NWTC_IO.f90:2061). In that mode quotes are separators, not grouping delimiters [NWTC_IO.f90:2086-2099](modules/nwtc-library/src/NWTC_IO.f90:2086). Commas, semicolons, spaces, and tabs are preserved inside quotes only when `IgnoreQuotes=false` [NWTC_IO.f90:2101-2113](modules/nwtc-library/src/NWTC_IO.f90:2101).

   `ParseChVar` sets `IgnoreQuotes=false` only when `IsPath=.true.`; absent or false `IsPath`, it deliberately ignores quotes [NWTC_IO.f90:3006-3011](modules/nwtc-library/src/NWTC_IO.f90:3006). Thus materializing `"a,b" Label` produces words `a` and `b`, not `a,b` and `Label`. Embedded quotes have no escaping mechanism either.

   **Exact spec change:** Replace the universal re-quoting rule with parser-specific reconstruction. Either give YAML-mode `ParseChVar` a typed path that bypasses `GetWords`, or change `GetWords` quoting semantics in a prior YAML-free change with full text-regression coverage. S3 must separately test `IsPath` absent, false, and true.

3. **[blocker] §4.9 — Record mode emits duplicate mapping keys that `Yaml_Open` then rejects.**

   The spec says every parse-layer call appends an entry [spec §4.9:265-277](2026-09-15-yaml-input-v2-design.md:265), while every duplicate normalized key is fatal [spec §4.6:193-198](2026-09-15-yaml-input-v2-design.md:193).

   Concrete duplicate-producing paths include:

   - Echo rereads the same record, e.g. AeroDyn [AeroDyn_IO.f90:763-778](modules/aerodyn/src/AeroDyn_IO.f90:763).
   - Every non-default `Parse*VarWDefault` calls `ParseVar` twice, e.g. [NWTC_IO.f90:3267-3275](modules/nwtc-library/src/NWTC_IO.f90:3267).
   - A table invokes `TableRow` repeatedly with the same table key.
   - Repeated scalar labels occur in real loops, as in finding 8.

   Used-node idempotence in YAML mode does nothing for recording a text deck.

   **Exact spec change:** Define recorder aggregation: same-cursor replay is suppressed; table calls accumulate into one `rows:` sequence; scoped repeats accumulate under their sequence element; incompatible repeated scalar values are fatal. S3 must first reopen the emitted YAML and require zero duplicate-key errors before running it.

4. **[blocker] §4.9 — The recorder’s “N words consumed” model is not the model used by `ParseAry` or raw tables.**

   `ParseAry` performs a list-directed `READ` directly from the entire record [NWTC_IO.f90:3135-3137](modules/nwtc-library/src/NWTC_IO.f90:3135); it does not consume N `GetWords` tokens. The same is true for integer and logical arrays [NWTC_IO.f90:3321](modules/nwtc-library/src/NWTC_IO.f90:3321), [NWTC_IO.f90:3636](modules/nwtc-library/src/NWTC_IO.f90:3636), and AeroDisk rows [AeroDisk_IO.f90:414-428](modules/aerodisk/src/AeroDisk_IO.f90:414).

   List-directed syntax includes repeat counts, null fields, quoted character fields, slash termination, and record boundaries. `GetWords` destroys consecutive-delimiter/null information. The spec is internally contradictory: it records table “words” [spec:271-274](2026-09-15-yaml-input-v2-design.md:271), then claims custom rows are recorded verbatim [spec:292-293](2026-09-15-yaml-input-v2-design.md:292). The S3 test list also dropped round-1’s null-value and repeat-count cases.

   **Exact spec change:** Record exact raw internal-read buffers plus record boundaries for `ParseAry`, `ParseAryRecords`, and `TableRow`, or define a typed canonicalization proven equivalent for every supported list-directed construct. Restore tests for `3*value`, consecutive commas/nulls, slash, quoted character arrays, and multiline boundaries.

5. **[blocker] §4.5/§10 — The four helpers still do not cover AeroDyn’s advanced-options remainder walk.**

   AeroDyn first performs a “five more lines” length test [AeroDyn_IO.f90:1323-1330](modules/aerodyn/src/AeroDyn_IO.f90:1323), then walks from `CurLine` through `size(Lines)` and dispatches by searching raw text [AeroDyn_IO.f90:1363-1388](modules/aerodyn/src/AeroDyn_IO.f90:1363). In YAML mode `size(Lines)` is the blank-line allocation budget [spec:163-167](2026-09-15-yaml-input-v2-design.md:163), so the loop scans arbitrary blank capacity.

   A single `HasMoreData(Key)` call cannot provide an iterable raw remainder. The spec leaves this as an open question [spec:422-423](2026-09-15-yaml-input-v2-design.md:422), despite P1 purporting to enable AeroDyn.

   **Exact spec change:** Resolve this before approval. Prefer explicit optional keyed `ParseVar` calls for `SectAvg`, `SA_PsiBwd`, `SA_PsiFwd`, and `SA_nPerSec`, with presence queries that distinguish absent from malformed. Otherwise add a deterministic YAML-record iterator. Add an AeroDyn-tail spike/test; HydroDyn S1 cannot validate this path.

6. **[major] §4.4 — Blank records with `FileIndx=0` make missed materialization an out-of-bounds error path.**

   The blank budget explicitly initializes `FileIndx=0` [spec:163-165](2026-09-15-yaml-input-v2-design.md:163). Existing error paths index `FileList(FileIndx(LineNum))` without validation, including [NWTC_IO.f90:3012-3022](modules/nwtc-library/src/NWTC_IO.f90:3012), [NWTC_IO.f90:3137-3142](modules/nwtc-library/src/NWTC_IO.f90:3137), and [NWTC_IO.f90:3203-3215](modules/nwtc-library/src/NWTC_IO.f90:3203). Plain `ProcessComFile` defensively initializes every entry to file index 1 [NWTC_IO.f90:4312-4314](modules/nwtc-library/src/NWTC_IO.f90:4312).

   **Exact spec change:** Initialize every allocated YAML record with a valid root-file index, using `FileLine=0` for synthetic blanks. Require materialization failures to return before the unchanged parser touches the record. Add bounds-check-enabled tests for missing keys at blank, header, table, and post-growth positions.

7. **[blocker] §4.2 — Arena ownership removes refcounts but copied attachment semantics remain incoherent.**

   The spec says a copied `FileInfoType` shares an attachment “read-only,” yet that attachment owns the mutable scope stack and materialization bookkeeping [spec:120-129](2026-09-15-yaml-input-v2-design.md:120). The generated copy deep-copies `Lines`, `FileLine`, and `FileIndx` [NWTC_Library_Types.f90:423-471](modules/nwtc-library/src/NWTC_Library_Types.f90:423). Consequently, two copies have separate materialized records but share the state used to decide what has already been materialized and which scope is active.

   Pack/unpack also serializes every registered scalar [NWTC_Library_Types.f90:496-523](modules/nwtc-library/src/NWTC_Library_Types.f90:496). A generation counter does not by itself guarantee that a serialized handle is stale in a new process or after arena-slot reuse.

   **Exact spec change:** Declare YAML-bearing `FileInfoType` values noncopyable for parsing and require handles to be zero before registry copy/pack, or introduce an explicit clone API that creates a new attachment and copies scope state. Unpack must set handles to zero rather than deserialize them. Add a test where both source and copied values attempt materialization and nested scopes.

8. **[blocker] §4.6 — “One label, one value” is false for supported text readers.**

   StrucCtrl reads `PrescribedForcesFile` once, then repeats the same exact label for additional mesh points [StrucCtrl.f90:2222-2235](modules/servodyn/src/StrucCtrl.f90:2222). These are not branch-exclusive; multiple records may be consumed in one successful run. A flat YAML mapping cannot represent them without duplicate keys, and the recorder would emit a deck rejected at open.

   Similar repeated logical records occur as table-row labels such as `Coordinates`; those work only if explicitly aggregated through `TableRow`. Therefore the mitigation claiming that text has the same one-label-one-value rule [spec:401-404](2026-09-15-yaml-input-v2-design.md:401) is factually wrong.

   **Exact spec change:** Inventory all labels consumed more than once on a single control-flow path. Represent repeated scalars as sequences and add a scoped/indexed scalar helper, or modernize each such loop to a character-array parse. Define the single-entry broadcast fallback used by StrucCtrl.

9. **[major] §4.1/§4.4 — Materialization needs transactional, label-aware slot semantics.**

   Readers deliberately retry the same cursor:

   - AeroDyn probes optional `ProjMod`, swallows failure, then parses `BasicHAWTFormat` at the same cursor [AeroDyn_Driver_Subs.f90:1064-1075](modules/aerodyn/src/AeroDyn_Driver_Subs.f90:1064).
   - SeaState retries `WaveMod` with a different destination type [SeaState_Input.f90:146-155](modules/seastate/src/SeaState_Input.f90:146).
   - StrucCtrl retries `StC_CChan` as a scalar after an array read fails [StrucCtrl.f90:2125-2131](modules/servodyn/src/StrucCtrl.f90:2125).

   Blindly overwriting an occupied slot with the second label would let malformed YAML pass where text fails. Poisoning the slot after a missing optional key would prevent the legitimate second parse.

   **Exact spec change:** Define three slot states: empty, successfully materialized with normalized label/node, and synthetic. A failed lookup performs no mutation; the same label is idempotent; a different label never overwrites a successfully materialized record and must let the unchanged parser report the mismatch. Add all three retry patterns to §6.

10. **[major] §4.6/§4.8 — Scope and arena cleanup is asserted, not made structurally reliable.**

   The spec says every exit pops scopes [spec:205-212](2026-09-15-yaml-input-v2-design.md:205), but scoped readers contain many immediate `if (Failed()) return` paths. AeroDyn driver’s cleanup currently destroys `FileInfo_In` but knows nothing about scope unwinding or `Yaml_Close` [AeroDyn_Driver_Subs.f90:1334-1360](modules/aerodyn/src/AeroDyn_Driver_Subs.f90:1334). Other funnels likewise return immediately after parse failures, e.g. AeroDisk [AeroDisk.f90:98-114](modules/aerodisk/src/AeroDisk.f90:98).

   **Exact spec change:** Add `Yaml_UnwindScopes(FI)` and `Yaml_Close` to the single cleanup path of every opener; forbid direct returns after a push unless they invoke that cleanup. Successful loop iterations still pop explicitly. Tests must inject an error after every push location, not just one synthetic early return.

11. **[major] §4.5 — Helpers that can fail have no error-return contract.**

   `TableHeader`, `TableRow`, and `RawRecord` can encounter missing keys, wrong node kinds, malformed rows, and count mismatches, yet their displayed signatures omit `ErrStat` and `ErrMsg` [spec:171-178](2026-09-15-yaml-input-v2-design.md:171). This matters particularly for HydroDyn’s members table: once a row is materialized, its existing long/short retry is sound [HydroDyn_Input.f90:934-964](modules/hydrodyn/src/HydroDyn_Input.f90:934), but materialization itself can fail before that retry.

   **Exact spec change:** Give all materializing helpers `ErrStat, ErrMsg`; require callers to invoke their normal `Failed()` path immediately. Define `HasMoreData` as either a pure logical query with a separate error channel or a subroutine returning both presence and error.

## Round-1 finding status

| R1 | Status | Evidence |
|---:|---|---|
| 1 | **PARTIALLY CLOSED** | Lazy ordered materialization and helper classes address direct access conceptually, but `INTENT(IN)` makes mutation uncompilable, and AeroDyn’s remainder walker remains unresolved. |
| 2 | **PARTIALLY CLOSED** | Cursor rewind can reuse a persistent record, but same-slot semantics are unspecified and text-mode recording still records both `ParseVar` calls. |
| 3 | **PARTIALLY CLOSED** | §4.7 acknowledges semantic tightening and adds `ParseAryRecords`/`RawRecord`; propagated intent changes and repeated-label/`ReadAryLines` normalization remain uninventoried. |
| 4 | **PARTIALLY CLOSED** | `TableRow` now supplies expected counts and preserves HydroDyn’s long/short retry; helper errors, recorder fidelity, and several custom header/row contracts remain incomplete. |
| 5 | **OPEN** | Empirical verification is appropriate, but the claimed reconstruction is disproved by actual `GetWords` behavior and by list-directed `ParseAry`/table semantics. |
| 6 | **PARTIALLY CLOSED** | Removing refcounting is correct. Shared mutable attachments, deep-copied line arrays, and serialized handles are still unsound. |
| 7 | **PARTIALLY CLOSED** | Duplicate-at-open removes lookup ambiguity, but it rejects legitimate repeated labels and decks emitted by the proposed recorder. |
| 8 | **PARTIALLY CLOSED** | Attachment-local scopes, errors, and label rewriting are specified; copy interference and guaranteed unwind on real early returns are not. |
| 9 | **CLOSED** | The DAG, local string helpers, module rename, CMake/project integration, and no generated callbacks are explicitly stated. |
| 10 | **CLOSED** | D6 now excludes echo identity; unchanged numeric/logical echo formatting does run after materialization. Character lexemes remain subject to finding 2, but the echo contract itself is no longer overclaimed. |
| 11 | **CLOSED** | MoorDyn is explicitly text-only before implementation phases; it is no longer a late architectural decision. |
| 12 | **PARTIALLY CLOSED** | The three spikes are moved before P0 and estimates are labeled unmeasured, but S1/S3 omit the intent cascade, AeroDyn tail, duplicate recorder output, and full list-directed cases. |

Two prompted cases are not independently broken: HydroDyn’s members-table retry will work once `TableRow` successfully materializes the row, and `ParseAry` with `N=1` can consume a scalar because its list-directed read takes the first value and ignores the trailing label. Neither rescues the broader materialization and recorder problems above.

## Verdict: unsound

The three findings that matter most are:

1. Lazy materialization cannot be implemented through the current `INTENT(IN)` parser and reader interfaces without a much larger propagated API change.
2. The lossless-lexeme claim is false for both `GetWords` character parsing and list-directed array/table parsing.
3. Record mode and legitimate repeated-label readers produce duplicate keys that the proposed schema rejects at open.

[exited with code 0]
