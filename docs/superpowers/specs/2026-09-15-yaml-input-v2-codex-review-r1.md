# Codex adversarial review of yaml-input-v2 spec (round 1, gpt-5.6-sol, 2026-09-15)

1. **[blocker] §4.2/§4.6 — `FileInfoType` is not an opaque parse source, so the proposed hook cannot run existing readers unchanged.** The spec says YAML parsing leaves `LineNum` untouched and requires only funnel/table/scope edits ([spec:107]docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:107)). Real readers directly consume the representation:

   - AeroDyn writes and advances section lines itself ([AeroDyn_IO.f90:851]modules/aerodyn/src/AeroDyn_IO.f90:851)), tests `%NumLines` ([AeroDyn_IO.f90:1326]modules/aerodyn/src/AeroDyn_IO.f90:1326)), reads raw `%Lines` ([AeroDyn_IO.f90:1344]modules/aerodyn/src/AeroDyn_IO.f90:1344)), and walks the remainder by line number ([AeroDyn_IO.f90:1364]modules/aerodyn/src/AeroDyn_IO.f90:1364)).
   - HydroDyn repeatedly indexes section/table headers and increments `CurLine` itself ([HydroDyn_Input.f90:378]modules/hydrodyn/src/HydroDyn_Input.f90:378), [HydroDyn_Input.f90:386]modules/hydrodyn/src/HydroDyn_Input.f90:386)).
   - ElastoDyn derives table schemas from raw header lines ([ElastoDyn_IO.f90:1844]modules/elastodyn/src/ElastoDyn_IO.f90:1844)).

   A YAML `FileInfoType` with only a handle cannot satisfy any of these operations. Leaving `LineNum` fixed also makes the remaining direct increments meaningless.

   **Exact spec change:** Replace “existing parse routine, unchanged” with one of two explicit architectures: either (a) `Yaml_Open` materializes a complete virtual ordered `FileInfoType` compatible with every `%Lines/%NumLines/%FileLine` access, or (b) all direct representation access is migrated to new cursor/header/table/remainder APIs. Inventory every direct access per reader and include it in phases and estimates. Do not approve the keyed-hook architecture until one path is chosen.

2. **[blocker] §4.2 — `ParseVarWDefault` is immediately broken by “leave `LineNum` untouched.”** Numeric and logical default routines first parse the value as character, then rewind and parse it again:

   - Integer: [NWTC_IO.f90:3579]modules/nwtc-library/src/NWTC_IO.f90:3579), decrement at [NWTC_IO.f90:3584]modules/nwtc-library/src/NWTC_IO.f90:3584).
   - Logical: [NWTC_IO.f90:3766]modules/nwtc-library/src/NWTC_IO.f90:3766), decrement at [NWTC_IO.f90:3771]modules/nwtc-library/src/NWTC_IO.f90:3771).
   - Real: [NWTC_IO.f90:3952]modules/nwtc-library/src/NWTC_IO.f90:3952), decrement at [NWTC_IO.f90:3957]modules/nwtc-library/src/NWTC_IO.f90:3957).

   In YAML mode each non-default value decrements an otherwise unchanged cursor. The same key is also marked/recorded twice and may be echoed twice.

   **Exact spec change:** Require YAML-specific branches in every `Parse*VarWDefault` implementation that perform one lookup, compare the scalar to `DEFAULT`, and convert once without cursor arithmetic. Specify exactly-once used marking, recording, and echo emission. Add tests with several consecutive non-default `ParseVarWDefault` calls, not merely one `default` case.

3. **[major] §4.5 — Unit-reader modernization is not mechanical or semantics-preserving.** The old and new APIs consume fundamentally different records:

   - `ReadVar` reads only the first list-directed value and does not validate the supplied label ([NWTC_IO.f90:4902]modules/nwtc-library/src/NWTC_IO.f90:4902)); `ParseVar` tokenizes and requires the expected label ([NWTC_IO.f90:3011]modules/nwtc-library/src/NWTC_IO.f90:3011)).
   - `ReadAry` explicitly permits one list-directed read to continue across records ([NWTC_IO.f90:5965]modules/nwtc-library/src/NWTC_IO.f90:5965)); `ParseAry` reads exactly one stored line ([NWTC_IO.f90:3136]modules/nwtc-library/src/NWTC_IO.f90:3136)).
   - `ReadAryLines` intentionally reads one element per record ([NWTC_IO.f90:6276]modules/nwtc-library/src/NWTC_IO.f90:6276)); ElastoDyn depends on it for blade arrays ([ElastoDyn_IO.f90:2823]modules/elastodyn/src/ElastoDyn_IO.f90:2823)).
   - `ReadStr` preserves an entire raw record ([NWTC_IO.f90:6583]modules/nwtc-library/src/NWTC_IO.f90:6583)); FAST uses it for `FTitle` ([FAST_Subs.f90:2776]modules/openfast-library/src/FAST_Subs.f90:2776)).

   **Exact spec change:** Add `ParseAryRecords`, `ParseAryLines`, and `ParseRawLine` compatibility APIs—or explicitly normalize those call sites with documented behavior changes. P0 must include golden tests for multiline arrays, one-value-per-line arrays, titles containing spaces/commas, value-first records, and deliberately wrong labels accepted by legacy `ReadVar`.

4. **[blocker] §4.4 — `ParseTableRow` cannot represent the real tables, and the proposed count check has no inputs from which to work.** HydroDyn’s members table mixes integers, reals, logicals, and optional trailing columns, retrying a shorter layout on failure ([HydroDyn_Input.f90:934]modules/hydrodyn/src/HydroDyn_Input.f90:934), [HydroDyn_Input.f90:946]modules/hydrodyn/src/HydroDyn_Input.f90:946)). Other HydroDyn tables accept keywords among numeric entries through a character-array intermediate ([HydroDyn_Input.f90:1278]modules/hydrodyn/src/HydroDyn_Input.f90:1278), [HydroDyn_Input.f90:1311]modules/hydrodyn/src/HydroDyn_Input.f90:1311)). ElastoDyn permits reordered table columns ([ElastoDyn_IO.f90:1847]modules/elastodyn/src/ElastoDyn_IO.f90:1847)).

   Further, `ParseTableRow(FI,...,iRow,Ary,N,...)` receives neither the count value nor count-key name, so it cannot raise the promised table/count mismatch. `Yaml_TableRows` merely exposes a length and forces per-reader comparison. The shown signature also omits the later-mentioned `Columns` argument.

   **Exact spec change:** Define separate homogeneous-row and raw/mixed-row APIs. Pass `ExpectedRows` or a count-key association explicitly and define optional-column/default behavior. Resolve the `Columns` signature. Inventory every mixed/keyword/reordered table before estimating “one line per site.”

5. **[blocker] §4.10 — “bit-identical by construction” is false for the proposed recorder.** The two paths do not necessarily feed the same character sequence into the same Fortran read:

   - `ParseChVar` does not use list-directed input; it uses `GetWords`, whose separators include commas, semicolons, spaces, tabs, and quotes ([NWTC_IO.f90:2034]modules/nwtc-library/src/NWTC_IO.f90:2034), [NWTC_IO.f90:2086]modules/nwtc-library/src/NWTC_IO.f90:2086)).
   - Its quote handling changes with `IsPath` ([NWTC_IO.f90:3006]modules/nwtc-library/src/NWTC_IO.f90:3006)).
   - A text `ReadAry` may span records, whereas YAML sequences erase those record boundaries.
   - A YAML parser necessarily removes YAML quoting/escaping. Passing the resulting scalar `a,b`, `a/b`, or a string containing quotes back through list-directed input is not equivalent to passing the original Fortran literal. `/` terminates list-directed input; commas delimit values.
   - `ReadAryLines` and raw `ReadStr` have record-sensitive behavior the hook does not observe.

   **Exact spec change:** Delete “by construction.” Specify a lossless token model containing raw Fortran lexemes and record boundaries, plus an unambiguous YAML escaping rule that reconstructs the exact internal-read buffer. Alternatively record typed values and call the exact same downstream conversion routines, then describe equivalence as empirically verified. Add adversarial round trips for quoted spaces, commas, slashes, embedded quotes, logical spellings, `DEFAULT`, null values, repeat counts, multiline arrays, and `ReadAryLines`.

6. **[blocker] §4.1/§8 — Reference counting cannot be made correct by copying two integers.** `FileInfoType` is registry-generated ([NWTC_Library_Types.f90:1]modules/nwtc-library/src/NWTC_Library_Types.f90:1)). Its copy routine performs ordinary component copies ([NWTC_Library_Types.f90:412]modules/nwtc-library/src/NWTC_Library_Types.f90:412)); its destroy routine only deallocates arrays ([NWTC_Library_Types.f90:475]modules/nwtc-library/src/NWTC_Library_Types.f90:475)); pack/unpack serializes every registered scalar/component ([NWTC_Library_Types.f90:496]modules/nwtc-library/src/NWTC_Library_Types.f90:496)). These operations are exercised transitively—for example ServoDyn copies and packs `PassedPrimaryInputData` ([ServoDyn_Types.f90:733]modules/servodyn/src/ServoDyn_Types.f90:733), [ServoDyn_Types.f90:821]modules/servodyn/src/ServoDyn_Types.f90:821)).

   Copying a handle without acquiring it makes the count wrong; intrinsic assignment is also unobservable. Packing a process-local pool index creates a dangling handle after restart/unpack. Making generated type routines call `Yaml_Acquire/Release` would create the dependency cycle the design is trying to avoid: `YamlInput` needs `NWTC_Library_Types`, while the types module would need `YamlInput`.

   Marking a key used through an `intent(in)` `FileInfo` is legal only because the pool is global, but that does not solve ownership.

   **Exact spec change:** Remove reference-counted ownership from `FileInfoType`. Use an arena with explicit run/document lifetime, or make `YamlHandle` an attachment handle owned and closed exclusively by a non-registry wrapper. Declare YAML handles non-packable and guarantee they are zero before registry pack/copy boundaries. Document intrinsic-assignment behavior and add restart/copy/destroy tests.

7. **[major] §4.3 — Recursive “cosmetic section” lookup creates a nonlocal and unstable schema.** A parameter’s meaning depends on every descendant mapping under the root, not its declared section. Adding an unrelated subtree can turn a previously valid lookup into an ambiguity. Flattening and regrouping are therefore not semantics-preserving in the presence of common labels. Container keys also have no defined used/unused status: either every cosmetic section itself warns as unused, or consuming it can mask misspelled descendants.

   This is especially dangerous because current parsing order supplies context that recursive lookup discards. `ChkParseData` validates the expected label only at the current record ([NWTC_IO.f90:1212]modules/nwtc-library/src/NWTC_IO.f90:1212)); it does not perform a document-wide search.

   **Exact spec change:** Make default lookup direct-child-only. If cosmetic sections are required, define an explicit ordered set of accepted section paths or build a schema index during `Yaml_Open` and reject all duplicate normalized labels before parsing. Define whether container keys count as consumed and ensure an unknown descendant always warns.

8. **[major] §4.3 — Scope semantics and API error handling are underspecified and do not match current labels.** The AeroDyn driver currently constructs indexed labels such as `ProjMod(1)` and `BasicHAWTFormat(1)` ([AeroDyn_Driver_Subs.f90:1064]modules/aerodyn/src/AeroDyn_Driver_Subs.f90:1064)), then constructs nested turbine/blade labels such as `(iWT_iB)` ([AeroDyn_Driver_Subs.f90:1144]modules/aerodyn/src/AeroDyn_Driver_Subs.f90:1144)). Merely pushing a `turbines[i]` scope leaves the lookup asking for `numBlades(1)`, not `numBlades`.

   `Yaml_PushScope` has no `ErrStat/ErrMsg`, despite missing keys, wrong node kinds, and out-of-range indices being fatal conditions. The spec does not say whether scope state belongs to the document, root attachment, or call stack; document-global scope state is unsafe when one document has multiple attachments or concurrent parses. Early returns can also skip `PopScope`.

   **Exact spec change:** Define attachment-local scope state, nested turbine/blade schemas, normalized labels inside each scope, fatal-return signatures, and cleanup semantics. Either remove index suffixes at scoped call sites or document them as literal YAML keys. Add interleaved-attachment and early-return tests.

9. **[major] §4.1/§6 — The dependency and build integration are not actually closed.** `SetErrStat` and error constants are indeed available below `NWTC_IO` ([NWTC_Base.f90:50]modules/nwtc-library/src/NWTC_Base.f90:50), [NWTC_Base.f90:92]modules/nwtc-library/src/NWTC_Base.f90:92)), but `Conv2UC` and `GetWords` live in `NWTC_IO` ([NWTC_IO.f90:1439]modules/nwtc-library/src/NWTC_IO.f90:1439), [NWTC_IO.f90:2038]modules/nwtc-library/src/NWTC_IO.f90:2038)). The current CMake source list contains no `YamlInput.f90` ([CMakeLists.txt:67]modules/nwtc-library/CMakeLists.txt:67)). There is also an existing module named `YAML` that depends on `NWTC_IO` ([YAML.f90:20]modules/nwtc-library/src/YAML.f90:20)); this is not itself a cycle, but it makes naming and dependency documentation important.

   **Exact spec change:** Replace the open question with an explicit DAG: `NWTC_Base → SysSubs → NWTC_Library_Types → YamlInput → NWTC_IO`, require local parser string helpers, forbid callbacks from generated types into `YamlInput`, and list every CMake/make/project file that must include the new source.

10. **[major] §4.2/§4.6 — Echo behavior is neither preserved nor safely replaced.** Existing echo files contain original headers and section/table lines, often with module-specific annotations ([HydroDyn_Input.f90:386]modules/hydrodyn/src/HydroDyn_Input.f90:386), [AeroDyn_IO.f90:770]modules/aerodyn/src/AeroDyn_IO.f90:770)). Scalar echo formats are type-specific, not simply `Label = value` ([NWTC_IO.f90:74]modules/nwtc-library/src/NWTC_IO.f90:74), [NWTC_IO.f90:3904]modules/nwtc-library/src/NWTC_IO.f90:3904)). YAML has no corresponding ordered comment records.

   **Exact spec change:** State that YAML echo is a new canonical semantic echo and exclude `.ech` byte identity from D6, or define a materialized virtual-line representation that reproduces legacy echo behavior. Remove the vague `Label = value` promise until exact per-type formatting and section handling are specified.

11. **[major] §4.9/§7 — MoorDyn is an unresolved alternate architecture deferred too late.** MoorDyn is a two-pass section parser: the first pass discovers section sizes by scanning headers and boundaries ([MoorDyn.f90:298]modules/moordyn/src/MoorDyn.f90:298), [MoorDyn.f90:319]modules/moordyn/src/MoorDyn.f90:319)); the second reparses variable-shape, mixed-type rows ([MoorDyn.f90:666]modules/moordyn/src/MoorDyn.f90:666), [MoorDyn.f90:700]modules/moordyn/src/MoorDyn.f90:700)). `ParseTableRow` is nowhere near a replacement for this behavior.

   Choosing keyed modernization versus YAML-to-text materialization in P3 means a foundational exception is decided after the architecture and estimates have already been accepted.

   **Exact spec change:** Move the MoorDyn spike before P1/design approval. Select and specify the solution now. If materialization wins, define it as a supported architectural adapter, its schema, provenance, recorder behavior, and limitations—not an emergency exception.

12. **[major] §5/§6 — The delta and phase gates exclude known mandatory work.** The ≈400-reader-line estimate ([spec:276]docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:276)) accounts for funnels/tables/scopes but not the pervasive direct `%Lines` accesses, WDefault rewrites, multiline compatibility APIs, mixed tables, raw tail walkers, scope label normalization, lifecycle boundaries, or recorder lexer. FAST primary alone spans a large unit-reader conversion with rewind, `ReadStr`, conditional record consumption, arrays, and cleanup ([FAST_Subs.f90:2715]modules/openfast-library/src/FAST_Subs.f90:2715), [FAST_Subs.f90:2765]modules/openfast-library/src/FAST_Subs.f90:2765), [FAST_Subs.f90:3383]modules/openfast-library/src/FAST_Subs.f90:3383)). A static scan finds roughly 1,100 legacy read calls across 32 source files and 160 direct `%Lines` accesses in the nominal P1 modern readers.

   The proposed tests also contain no adversarial coverage for cursor mutation, direct-line access, multiline reads, raw strings, copy/pack/restart, nested scopes, or mixed tables.

   **Exact spec change:** Replace §5 estimates after completing three measured spikes: one direct-line-heavy reader (HydroDyn), FAST primary modernization, and the lossless recorder. Add explicit phase gates for all listed edge cases. The current “stop only if P1 exceeds twice the estimate” ([spec:339]docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:339)) is too late to validate the design.

**Verdict: unsound.**

The three findings that matter most are:

1. The hook does not cover the readers’ direct dependence on ordered `%Lines` and cursor state.
2. The recorder cannot claim bit identity without a lossless Fortran-lexeme and record-boundary model.
3. Reference-counted YAML ownership is incompatible with registry-generated value copying and packing as currently specified.

[exited with code 0]
