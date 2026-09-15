# Codex adversarial review of yaml-input-v2 spec (round 4, gpt-5.6-sol, 2026-09-15, against rev 4) — verdict: sound with changes

## New Revision-4 findings

1. **[MAJOR] §4.7 — The schema contract still permits scalar broadcast, contradicting the revised slot contract.**

   Section 4.5 unambiguously says “There is no broadcast”; a scalar consumed at a second cursor produces a fatal error, matching StrucCtrl’s fallback behavior ([design:237](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:237), [StrucCtrl.f90:2226](modules/servodyn/src/StrucCtrl.f90:2226)). But §4.7 still says repeated reads map to “either a scalar (broadcast) or a sequence” ([design:286](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:286)). Implementers could reasonably follow either rule.

   **Exact spec change:** Replace §4.7’s parenthetical with: “a scalar, consumable at one distinct cursor only, or a sequence supplying successive elements; a repeated scalar request follows §4.5 and is fatal without mutation.”

2. **[MINOR] §4.5/§4.8 — Direct-buffer helpers inherit staged-slot semantics even though no seam call follows them.**

   A staged slot becomes materialized only when a subsequent `GetRecord` consumes it ([design:208](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:208), [design:218](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:218)). `GetTableRow`, however, is defined as “as `StageTableRow`” while direct readers consume the returned buffer and increment their cursor without calling `GetRecord` ([design:306](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:306), [HydroDyn_Input.f90:934](modules/hydrodyn/src/HydroDyn_Input.f90:934), [AeroDisk_IO.f90:416](modules/aerodisk/src/AeroDisk_IO.f90:416)). Under the written state machine, those slots remain staged and their nodes are not clearly consumed, potentially producing false unused-key warnings.

   **Exact spec change:** State that `GetTableRow` and direct-return `TableHeader` materialize and mark their node consumed immediately and do not leave a staged slot. Reserve `staged` exclusively for helpers whose next operation is a seam call.

3. **[MINOR] §4.8/§4.12 — AeroDisk’s YAML row echo would still read the blank backing array.**

   Revision 4 correctly requires AeroDisk’s row parser to use `RowLine`, but says nothing else in the row code changes ([design:314](docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md:314)). AeroDisk currently both parses and echoes `Info%Lines(LineNo)` ([AeroDisk_IO.f90:417](modules/aerodisk/src/AeroDisk_IO.f90:417), [AeroDisk_IO.f90:426](modules/aerodisk/src/AeroDisk_IO.f90:426)). The latter remains blank in YAML mode, contradicting §4.12’s semantic-echo promise. This does not affect D6 simulation equivalence.

   **Exact spec change:** Require every content-bearing use of a direct row—including echo—to use `RowLine`; explicitly name AeroDisk’s parse and echo references.

## Status table

| Finding | Status | Revision-4 evidence |
|---|---|---|
| R3-1 staged rows invisible | **CLOSED** | `GetTableRow` returns `RowLine`, and the affected direct reads are explicitly replaced. The remaining staged-state ambiguity is narrower and reported above. |
| R3-2 opener cleanup | **CLOSED** | §4.11 specifies idempotent close after successful parsing and on every post-open error path, explicitly naming AeroDisk, SED, and ServoDyn. This matches the missing paths visible at [AeroDisk.f90:96](modules/aerodisk/src/AeroDisk.f90:96), [SED.f90:94](modules/simple-elastodyn/src/SED.f90:94), and [ServoDyn.f90:163](modules/servodyn/src/ServoDyn.f90:163). |
| R3-3 different-label slot | **CLOSED** | §4.5 rule 3 now returns fatal directly from `GetRecord`, avoiding `ChkParseData`’s word-1-or-2 acceptance at [NWTC_IO.f90:1212](modules/nwtc-library/src/NWTC_IO.f90:1212). |
| R3-4 universal broadcast | **PARTIALLY CLOSED** | §4.5 removes broadcast and correctly models StrucCtrl, but §4.7 still explicitly says “scalar (broadcast).” |
| R3-5 missing `!raw` grammar | **CLOSED** | §4.6 adds the tag, decoding rule, placement restriction, scalar-request rejection, and reopen/parser tests. |
| R3-6 AeroDyn tail regression | **CLOSED** | §4.8 leaves the current text walk at [AeroDyn_IO.f90:1323](modules/aerodyn/src/AeroDyn_IO.f90:1323) untouched and adds a YAML-only keyed branch. |
| R3-7 pack/unpack staleness | **CLOSED** | §4.2 now correctly permits same-process live sharing and requires staleness only after close or across process salt; tests cover all three cases. Generated routines do serialize ordinary registered scalars, as shown by [NWTC_Library_Types.f90:496](modules/nwtc-library/src/NWTC_Library_Types.f90:496). |
| R3-8 cursor budget | **CLOSED** | The design no longer presents the heuristic as a proof: it supplies guarded bounds, fatal exhaustion, per-run high-water assertions, a user override, and an explicit risk. `MaxFileInfoLineLen=8192` is confirmed at [NWTC_Base.f90:43](modules/nwtc-library/src/NWTC_Base.f90:43). |
| R3-9 character echo/WDefault | **CLOSED** | §4.6 defines a YAML-specific echo that does not access `Words` and preserves the existing uppercase/prefix behavior at [NWTC_IO.f90:3080](modules/nwtc-library/src/NWTC_IO.f90:3080). |
| R1-1 direct `%Lines` access | **CLOSED** | Returned buffers now cover direct row/header consumers; AeroDyn receives its separate YAML-only tail branch. |
| R1-4 real table contracts | **PARTIALLY CLOSED** | Mixed rows, keywords, optional columns, reordered headers, provenance, and returned buffers are covered. However, validation only on `iRow=1` cannot detect a nonempty YAML table when the text count is zero because the reader executes no row call. |
| R1-5 recorder equivalence | **CLOSED** | Whole-record canonicalization plus supported `!raw` fallback and reopen checking closes the representation gap. |
| R1-6 ownership/registry | **CLOSED** | Sharing, explicit cloning, close retirement, same-process unpack, and restart behavior are now coherent with the generated copy/pack model at [NWTC_Library_Types.f90:412](modules/nwtc-library/src/NWTC_Library_Types.f90:412). |
| R1-8 scopes/lifetime | **CLOSED** | Attachment-local scopes, unwind-on-close, per-opener close placement, and failure-injection tests are specified. |
| R1-10 echo contract | **PARTIALLY CLOSED** | Typed-character echo is defined, but AeroDisk’s direct row echo remains pointed at the blank backing array under the stated edit rule. |
| R1-12 estimates/gates | **CLOSED** | The delta now includes row-buffer edits, lifecycle work, `!raw`, the tail branch, high-water instrumentation, and pre-P0 spikes with stop criteria. |
| R2-4 list-directed arrays/rows | **CLOSED** | The exact-record fallback is now accepted by the parser and tested for repeat counts, nulls, slash termination, and quoted arrays. |
| R2-5 AeroDyn tail | **CLOSED** | Text behavior remains intact; YAML uses explicit optional keys. |
| R2-7 copied attachments | **CLOSED** | One-active-parse, explicit `Yaml_Attach`, live sharing, and close-retired stale copies are stated and tested. |
| R2-8 repeated labels | **PARTIALLY CLOSED** | The operative §4.5 algorithm is correct, but the contradictory broadcast sentence in §4.7 must be removed. |
| R2-9 transactional slots | **CLOSED** | Failed lookup is non-mutating, same-label replay is supported, and different-label reuse is fatal in `GetRecord`. |
| R2-10 cleanup | **CLOSED** | The false universal-cleanup premise was replaced by a concrete inventory and three-path lifecycle tests for every phase-1 opener. |

## Verdict

**Sound with changes.**

The three matters that deserve attention before the implementation plan are:

1. Remove the remaining scalar-broadcast sentence; it conflicts with a central malformed-input invariant.
2. Define direct-buffer helpers as immediately materialized/consumed, not indefinitely staged.
3. Close the zero-row table-count gap, preferably with a table-level validation call that executes even when `NRows=0`.

A further full adversarial spec round is not worthwhile: make these narrow normative edits, then move the remaining mechanics and inventory details into the implementation plan and S1/S3 spikes.

[exited with code 0]
