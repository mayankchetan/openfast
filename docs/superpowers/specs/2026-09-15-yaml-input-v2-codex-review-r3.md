# Codex adversarial review of yaml-input-v2 spec (round 3, gpt-5.6-sol, 2026-09-15, against rev 3)

## New revision-3 findings

1. **[BLOCKER] §4.1/§4.5/§4.8 — Arena staging cannot feed readers that access `%Lines` directly.**

   `TableRow` has no returned row buffer; it only stages a record in the arena ([design.md:277](2026-09-15-yaml-input-v2-design.md:277)). That staged record becomes visible only through `GetRecord`, but revision 3 explicitly leaves existing `read(Line,*)` and similar code unchanged ([design.md:282](2026-09-15-yaml-input-v2-design.md:282)).

   HydroDyn instead copies the blank backing array directly and performs both long and short reads from it ([HydroDyn_Input.f90:934](modules/hydrodyn/src/HydroDyn_Input.f90:934)). AeroDisk likewise reads `Info%Lines(LineNo)` directly ([AeroDisk_IO.f90:414](modules/aerodisk/src/AeroDisk_IO.f90:414)). Since revision 3 promises never to write those arrays ([design.md:112](2026-09-15-yaml-input-v2-design.md:112)), both readers receive blanks.

   **Exact spec change:** Split the helper into:

   - `StageTableRow(...)` for a subsequent `ParseAry` seam call.
   - `GetTableRow(..., RowLine, FileName, FileLineNo, ...)` for custom readers.

   Require HydroDyn, AeroDisk, keyword/mixed-row readers, and every direct-row site to consume `RowLine`, not `FI%Lines(LineNum)`. Update S1 to require these direct-buffer paths.

2. **[BLOCKER] §4.7/§4.11 — Not every phase-1 opener has a cleanup path that runs on every exit.**

   The “already exists in every funnel” statement is false ([design.md:339](2026-09-15-yaml-input-v2-design.md:339)).

   Concrete counterexamples:

   - `ADsk_Init` opens/copies its `FileInfoType` at [AeroDisk.f90:96](modules/aerodisk/src/AeroDisk.f90:96), but reaches `contains` after successful initialization without calling `Cleanup` ([AeroDisk.f90:147](modules/aerodisk/src/AeroDisk.f90:147)). Its cleanup runs only through failed calls.
   - `SED_Init` opens/copies at [SED.f90:94](modules/simple-elastodyn/src/SED.f90:94), has no successful cleanup, and its `Failed()` cleanup call is commented out ([SED.f90:147](modules/simple-elastodyn/src/SED.f90:147)).
   - `SrvD_Init` opens/copies at [ServoDyn.f90:163](modules/servodyn/src/ServoDyn.f90:163), then returns successfully at [ServoDyn.f90:580](modules/servodyn/src/ServoDyn.f90:580) without calling the cleanup used by `Failed()`.

   AeroDyn, StrucCtrl, InflowWind, HydroDyn, SeaState, ElastoDyn primary, FAST primary, and the AeroDyn driver do have success/error cleanup patterns, though they still need `Yaml_Close` ordering verified.

   **Exact spec change:** Replace “one added line” with a per-opener lifecycle inventory. Require an idempotent close helper, called immediately after successful parsing and from every post-open error path, with `Yaml_Close` before destroying the `FileInfoType`. Add success, parse-failure, and later-initialization-failure tests for all ten P1 funnels.

3. **[MAJOR] §4.5 — Different-label slot rule does not guarantee a label mismatch.**

   Rule 3 returns the old synthetic record and relies on `ChkParseData` to reject the new label ([design.md:208](2026-09-15-yaml-input-v2-design.md:208)). But `ChkParseData` accepts the expected label in word 1 **or** word 2 ([NWTC_IO.f90:1212](modules/nwtc-library/src/NWTC_IO.f90:1212)).

   For a stored record `"B A"`, retrying with expected label `B` is accepted as label-first; the parser then treats `A` as the value. It may fail conversion for some current retries, but the stated generic invariant—“malformed decks cannot pass”—is false, particularly for character destinations or labels that are valid lexemes for the second type.

   **Exact spec change:** On an occupied slot with a different normalized label, `GetRecord` itself must return a fatal mismatch and no record. Do not delegate this invariant to `ChkParseData`. Test the adversarial record where the old value equals the new expected label.

4. **[MAJOR] §4.5/§4.7 — Universal scalar broadcast hides missing sequence elements and changes cursor consumption.**

   Revision 3 makes every scalar reusable at every distinct cursor ([design.md:218](2026-09-15-yaml-input-v2-design.md:218)). That is broader than the StrucCtrl compatibility case.

   In text mode, absent additional `PrescribedForcesFile` records cause `ParseVar` to fail without advancing; StrucCtrl then copies element 1 and retries the same following record for later mesh points ([StrucCtrl.f90:2226](modules/servodyn/src/StrucCtrl.f90:2226)). YAML scalar broadcast instead makes every call succeed and advance. Thus “cursor advances exactly as in text mode” is false, and an accidentally scalar value is silently accepted anywhere a genuine sequence was required.

   **Exact spec change:** Remove global broadcast. Add an explicit repeat policy to lookup calls: `REPEAT_FORBIDDEN`, `REPEAT_SEQUENCE`, or `REPEAT_BROADCAST`. Modernize the StrucCtrl site to one sequence-aware helper that fills the array from either a scalar or sequence while consuming one logical cursor position. All uninventoried repeated labels default to forbidden.

5. **[BLOCKER] §4.6/§4.9/§4.12 — The retained parser rejects the required `!raw` representation.**

   Arrays and rows depend on `!raw` for repeat counts, nulls, slash termination, and quoted character arrays ([design.md:230](2026-09-15-yaml-input-v2-design.md:230), [design.md:309](2026-09-15-yaml-input-v2-design.md:309)). Yet the parser being ported from `f/yaml-input` accepts only `!include`; `SetScalar` rejects every other tag as unknown (`f/yaml-input:modules/nwtc-library/src/YamlInput.f90:2186-2194`).

   Therefore the recorder’s required fallback output cannot pass its own reopen self-check.

   **Exact spec change:** Add `!raw` to the parser grammar and node model. Specify that it is legal only where a record-valued helper expects it, decodes YAML quoting exactly once, preserves the resulting Fortran record verbatim, and is rejected as an ordinary typed scalar. Add direct parser/reopen tests for all four fallback constructs.

6. **[MAJOR] §4.8/P0 — `ParseOptionalVar` is not a behavior-preserving text twin of AeroDyn’s tail walk.**

   Current behavior:

   - Requires “five more lines” before attempting the section ([AeroDyn_IO.f90:1323](modules/aerodyn/src/AeroDyn_IO.f90:1323)).
   - Ignores the tail when `CurLine >= size(Lines)` ([AeroDyn_IO.f90:1363](modules/aerodyn/src/AeroDyn_IO.f90:1363)).
   - Walks the remainder once, accepts arbitrary order, uses substring matching with `index(...) > 1`, allows later duplicates to overwrite earlier values, and warns for unknown records ([AeroDyn_IO.f90:1367](modules/aerodyn/src/AeroDyn_IO.f90:1367)).

   Four independent label scans do not automatically preserve those semantics. Revision 3 nevertheless installs them in text mode and places that refactor in P0, whose gate demands unchanged text behavior.

   **Exact spec change:** Either leave the text tail walk untouched and use keyed optional parsing only in YAML mode, or define one `ParseAeroDynAdvancedOptions` text helper that reproduces the existing one-pass behavior exactly. Add golden tests for ordering, duplicate labels, unknown lines, substring labels, exactly one remaining line, and fewer than five remaining lines.

7. **[MAJOR] §4.2/§6 — Salted handles do not make same-process unpacked copies stale.**

   Registry pack/unpack serializes registered scalar components ([NWTC_Library_Types.f90:496](modules/nwtc-library/src/NWTC_Library_Types.f90:496)). Adding `YamlHandle` and `YamlRoot` normally makes their integer values round-trip unchanged. If packing and unpacking occur while the arena entry is still live in the same process, the salt and generation also remain unchanged, so lookup succeeds. That contradicts the required test that an unpacked copy reports a stale handle ([design.md:413](2026-09-15-yaml-input-v2-design.md:413)).

   **Exact spec change:** Mark both fields transient/non-packable in the registry and force them to zero on unpack, or reject packing any `FileInfoType` with a nonzero YAML handle. Test both same-process pack/unpack while live and restart-style unpack after arena teardown.

8. **[MAJOR] §4.4 — The fixed blank-record budget is not derived from cursor behavior.**

   The formula supplies only `3 × mapping nodes + 32` records beyond scalar/sequence-node counts ([design.md:178](2026-09-15-yaml-input-v2-design.md:178)). Cosmetic sections may be flattened, however, so mapping count is unrelated to the reader’s blind cursor increments. HydroDyn alone contains 53 syntactic `CurLine = CurLine + 1` sites, including repeated header increments such as [HydroDyn_Input.f90:361](modules/hydrodyn/src/HydroDyn_Input.f90:361) and [HydroDyn_Input.f90:912](modules/hydrodyn/src/HydroDyn_Input.f90:912). `!raw` values also reduce node-count “slack.”

   No invariant proves that all accepted flat decks fit. One S1 deck is not a bound over conditional branches and table sizes.

   **Exact spec change:** Replace the heuristic with an audited cursor-high-water formula per supported reader, parameterized by table/count values, or add a pre-parse `Yaml_Reserve(FileInfo, RequiredCursorBudget)` performed while mutation is still legal. Test maximum-cursor branch combinations and flat mappings composed entirely of scalar/`!raw` nodes.

9. **[MINOR] §4.1/§4.6/§4.12 — Typed character parsing leaves YAML echo formatting undefined.**

   Current `ParseChVar` echoes `Words` after tokenization ([NWTC_IO.f90:3028](modules/nwtc-library/src/NWTC_IO.f90:3028)). The typed YAML branch skips `GetWords`, so those variables are unavailable unless separately initialized. D6 excludes echo identity, but an echo-enabled YAML run must still produce deterministic output.

   `ParseChVarWDefault` also performs uppercase conversion and prefix-based `DEFAULT` detection, not a simple equality comparison ([NWTC_IO.f90:3080](modules/nwtc-library/src/NWTC_IO.f90:3080)).

   **Exact spec change:** Define a dedicated YAML character echo format that never reads uninitialized `Words`, and state explicitly that `ParseChVarWDefault` retains the existing uppercase/prefix behavior. Test `DEFAULT`, `defaultSuffix`, mixed-case non-default values, and `UnEc > 0`.

The numeric-lexeme probe did not expose another break: the v1 parser stores unquoted plain scalars verbatim, so `1.0d0`, `.TRUE.`, `1e5`, leading `+`, and even invalid Fortran lexemes such as `0x` reach the Fortran reader unchanged. Likewise, `IsPath` does not itself rewrite paths; callers still perform relative-path rewriting after parsing, e.g. [AeroDyn_IO.f90:846](modules/aerodyn/src/AeroDyn_IO.f90:846). The ordinary text-mode `GetRecord` seam can be behavior-neutral if it preserves exact buffer length, bounds checks, and provenance; the specified `ParseOptionalVar` rewrite is the demonstrated text-mode regression risk.

## Prior-finding status

| Prior | Status | Revision-3 evidence |
|---|---|---|
| R1-1 direct `%Lines` access | **PARTIALLY CLOSED** | Arena storage fixes `INTENT(IN)`, and helpers cover headers/raw records conceptually, but `TableRow` cannot supply direct row consumers (new finding 1), and the fixed blank budget remains unproven. |
| R1-2 `WDefault` rewind | **CLOSED** | Same-label slot replay and recorder replay suppression cover the two-pass implementation. |
| R1-3 modernization semantics | **CLOSED** | `ParseAryRecords`, per-record `ParseVar`, `RawRecord`, documented label tightening, and the requested golden tests are specified. |
| R1-4 real table contracts | **PARTIALLY CLOSED** | Mixed/raw rows, counts, optional columns, keywords, and reordered columns are acknowledged, but direct row delivery is nonfunctional. |
| R1-5 bit-identical recorder claim | **PARTIALLY CLOSED** | Typed characters and bitwise-checked whole-record canonicalization are sound directions; required `!raw` input is rejected by the retained parser. |
| R1-6 ownership/registry | **PARTIALLY CLOSED** | Arena ownership and explicit attachments fix refcounting, but pack/unpack staleness is still false in-process. |
| R1-7 recursive lookup | **CLOSED** | Index-at-open, normalized duplicate rejection, and container used/unused semantics are explicit. |
| R1-8 scopes | **PARTIALLY CLOSED** | Attachment-local scopes and label rewriting are defined; the claimed universal cleanup structure does not exist. |
| R1-9 DAG/build integration | **CLOSED** | DAG and no generated callback are explicit. The stated registry filename is inaccurate—the real source is `Registry_NWTC_Library.txt`—but this is an implementation typo rather than the original dependency defect. |
| R1-10 echo contract | **PARTIALLY CLOSED** | Echo identity is correctly excluded from D6, but typed-character echo remains undefined. |
| R1-11 MoorDyn | **CLOSED** | Explicitly text-only for v2. |
| R1-12 estimates/gates | **PARTIALLY CLOSED** | Spikes and stop rules are much better, but funnel lifecycle work, direct-row edits, budget proof, and `!raw` parser work are absent from the estimate/gates. |
| R2-1 `INTENT(IN)` blocker | **CLOSED** | Records now live in the arena; `FileInfoType` need not be mutated during parsing. |
| R2-2 character quoting | **CLOSED** | Typed YAML `ParseChVar` bypasses `GetWords`; path rewriting remains in existing callers. |
| R2-3 recorder duplicate keys | **CLOSED** | Same-cursor suppression, repeated-label sequences, table accumulation, scoped nesting, and reopen self-check are specified. |
| R2-4 list-directed arrays/rows | **PARTIALLY CLOSED** | Whole-record reads and bitwise canonicalization solve the model mismatch, but the fallback representation lacks parser support. |
| R2-5 AeroDyn tail | **PARTIALLY CLOSED** | Explicit optional keys replace the blank-arena walk in YAML, but applying the helper in text mode does not preserve current behavior. |
| R2-6 `FileIndx=0` | **CLOSED** | Every blank record now uses `FileIndx=1`, `FileLine=0`, with bounds-check tests. |
| R2-7 copied attachments | **PARTIALLY CLOSED** | One-active-parse and explicit `Yaml_Attach` resolve normal funnel copies; same-process pack/unpack and close ownership remain incomplete. |
| R2-8 repeated labels | **PARTIALLY CLOSED** | Sequences represent genuine repeats, but universal scalar broadcast is over-broad and changes cursor behavior. |
| R2-9 transactional slots | **PARTIALLY CLOSED** | Empty/materialized/staged states and no-mutation failure are defined; different-label rejection is not actually guaranteed by `ChkParseData`. |
| R2-10 cleanup | **PARTIALLY CLOSED** | `Yaml_Close` can unwind scopes, but several real P1 openers do not execute their cleanup on success, and SED does not execute it on failure. |
| R2-11 helper errors | **CLOSED** | Materializing helpers carry `ErrStat/ErrMsg`; `HasKey` is separated as a logical query. |

## Verdict

**Unsound as written.**

The three findings that matter most are:

1. `TableRow` stages data that HydroDyn and AeroDisk cannot access, so the headline S1 readers still read blank records.
2. The lifecycle premise is false in three phase-1 funnels, causing live attachments, missed unused-key checks, and leaked arena state.
3. Slot mismatch and universal broadcast semantics can accept malformed YAML despite the design’s text-equivalence claim.

[exited with code 0]
