# `f/subdyn-buckling`

Topic group: SubDyn. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/subdyn-buckling` |
| Tip SHA | `96b6143f1723fd9a973c0da04a5cda0315dccd1c` |
| Base | `12fa3fc671502a40f1071d323c4dbfb522e29b3f` (`origin/dev` merge-base, 2026-11-06) |
| Commits on top of base | 8 |
| Last commit | 2026-11-11 |
| Files changed | 20 files changed, 1722 insertions(+), 25 deletions(-) (`modules/subdyn/src/`, `modules/subdyn/tests/`, `openfast_io/`, `docs/source/user/subdyn/`, `reg_tests/`) |
| Related PR / issue | None |
| Status | Rebased and re-verified 2026-11-11; ready for sign-off; not yet opened as a PR |

## Goal
SubDyn has no check for member buckling under axial compression. This branch
adds an optional Euler buckling check: per-member capacity at init, a
per-call utilization ratio, warning/stop latches, and output channels. A
SubDyn user can then screen for member buckling without a separate tool.

## Background
At base `12fa3fc67`, SubDyn computes member end forces (`M<a>N<b>` channels,
`output_files.rst`) but has no capacity check against them: a user must
export loads and run a separate buckling calculation by hand. `OutSwtch`
followed `OutAll` directly in the input-file read order (`SubDyn.f90` read
block before `CALL ReadIVar(..., p%OutSwtch, ...)`), with no optional line
between them. The glue-code `WriteOutput` variable is registered with
`Num=p%NumOuts` (`SubDyn.f90:760`, unchanged by this branch), excluding the
`OutAll` block from the linearization variable count; the main OpenFAST
output file still receives the full `SD%y%WriteOutput` array by value
(`modules/openfast-library/src/FAST_Subs.f90:5426`, `WriteOutputToFile` ->
`WrOutputLine`), which already carried `OutAll` columns at base and now
carries the Buck columns too (see Caveats for a conflicting local note on
this point).

## Approach
- Formulation: textbook Euler elastic buckling, not a design-standard check
  (no AISC 360, ASCE 10, or DNV-RP-C202 knock-down factors — stated directly
  in `theory.rst`). For a prismatic member, `Pcr = pi^2 * EImin / (K*L)^2`
  (`SD_Buckling.f90:79`, `theory.rst` eq. `buck_Pcr`).
- Effective length: `L` is the sum of the member's element lengths at init
  (`SubDyn.f90` `SD_BuckInit`, summing `p%ElemProps(ie)%Length`). `K` is a
  single user input, `BuckK`, applied uniformly to every member. It is not
  derived from the model's actual end conditions (`theory.rst`).
- `EImin` is the governing (weakest) bending stiffness over the member's
  elements: `EImin = min_e( E_e * min(Ixx_e, Iyy_e) )`
  (`SD_Buckling.f90:57-69`, function `SD_BuckEIMin`), which picks up
  weak-axis bending on a given element and a tapered/non-uniform member
  (the governing element need not be the first or last).
- Axial load source: the constant-strain axial force of each 2-node beam
  element, `N = (E*A/Le) * dot(ez, u2-u1)` (`SD_Buckling.f90:112-123`,
  `SD_BuckAxialForce`), computed every `SD_CalcOutput` call from
  `m%U_full_elast` and the element's local-z axial direction cosine
  (`SubDyn.f90`, `SD_BuckCalc`). This is the model's own displacement
  solution, not an input load. `theory.rst` documents two approximations it
  carries over. First, a distributed axial load along the member
  (self-weight, hydro) is underestimated at the element ends by about
  `w*Le/2`; the docs recommend `NDiv >= 4` for members under significant
  distributed axial load. Second, a rigid-body rotation of an otherwise
  unstrained element produces a spurious second-order force
  `N = -EA(1-cos(theta))`; large point loads or moments not lumped at
  joints should use `SttcSolve` or enough Craig-Bampton modes to keep
  element rotations small.
- Member utilization `U = P/Pcr`, `P = max(0, max_e(-N_e))` (largest
  compressive force among the member's elements; tension is excluded)
  (`SD_Buckling.f90:130-144`, `SD_BuckMemberU`). `Pcr <= 0` (an excluded,
  non-beam member, or `BuckModel = 0`) returns `U = 0` with no division.
- New module `modules/subdyn/src/SD_Buckling.f90`: pure `NWTC_Library`-only
  kernels for Euler capacity, model dispatch, weak-axis `EI` minimum, element
  axial force, member utilization, and the accepted-state warning latch
  (`b160dcd30`). It depends only on `NWTC_Library`, never on `SubDyn_Types`,
  so it is unit-testable with purely analytic inputs (module header,
  `SD_Buckling.f90:18-25`).
- Four new optional input lines (`BuckModel`, `BuckWarnU`, `BuckStopU`,
  `BuckK`) are keyword-sniffed after `OutAll`, like the existing `OutCBModes`
  pattern, so decks without the lines are unaffected (`3103d6848`).
- `SD_BuckInit` builds one table row per member (element range, MemberID,
  Pcr) from FE element properties at init, called from `SD_Init` after
  `SetElementProperties` and before `SD_Discrt`/`OutSummary`
  (`SubDyn.f90:311-313`). Members containing any non-beam element (rigid
  link, cable, spring) are excluded (`Pcr = 0`) (`c360b3b82`).
- `SD_BuckCalc` computes element axial force and member utilization
  `U = P/Pcr` on every `CalcOutput` call when `BuckModel > 0`, called right
  after `GetUFulls` (`SubDyn.f90:1009`). It adds `BuckUMax`, `BuckUMem`, and
  per-member-output `M<a>BuckU` channels, sized by `NumBuckOuts` (0 when the
  check is off) (`3ed0a4fe8`). The Buck channels are written directly from
  `m%BuckU` into `y%WriteOutput`, bypassing `m%AllOuts`/`SDOut_MapOutputs`
  (`SubDyn_Output.f90` comment at the `OutParam` fill), because
  `SDOut_MapOutputs` clears `m%AllOuts` on every call.
- Warnings (once per member) and an optional fatal stop are evaluated one
  step late, from the last *accepted* time sample, via `SD_BuckLatch`. Calls
  from the Jacobian routines are excluded via `m%InPerturb`, so
  linearization perturbations don't trigger the latch (`97633f175`).
- `openfast_io` (`FAST_reader.py`, `FAST_writer.py`) reads/writes the four
  optional lines, sniffing `BUCKMODEL` after `OutAll`, round-tripping decks
  without the lines unchanged (`5c9f1f43a`).
- Documentation added across `docs/source/user/subdyn/{input_files,
  output_files,theory,appendixD}.rst` and `docs/source/user/api_change.rst`
  (`2877f5956`).
- Final-review fixes (tip, `96b6143f1`), four items. Native `.SD.out` opens
  only when `NumOuts > 0` or Buck columns exist (restores base suppression
  when only `OutAll` is set). `SD_BuckLatch` treats a call that goes back
  in time as non-accepted, same as a perturbed call. The `BuckModel` sniff
  skips blank records. `openfast_io` drops stale buckling keys from decks
  that have no buckling lines.

## Design decisions
- Euler elastic model only, dispatched through a `SELECT CASE(BuckModel)` in
  `SD_BuckCapacity` (`SD_Buckling.f90:87-101`): any value other than 1
  (including unimplemented future models) returns `Pcr = 0`, so a later
  model only adds one `CASE` branch plus its own inputs. A full
  design-standard check (knock-down factors, interaction with bending) was
  rejected as out of scope. `theory.rst` states this is "a screening
  estimate, not a substitute for a structural buckling code check."
- `SD_Buckling.f90` kernels take only `NWTC_Library` types, never
  `SubDyn_Types` (module header, `SD_Buckling.f90:18-25`): the formulas are
  analytically unit-testable without building the full SubDyn FEM model.
  `SubDyn.f90`/`SD_FEM.f90`/`SubDyn_Output.f90` call these kernels and must
  not re-implement the formulas (same header comment).
- Default-off via optional-line keyword sniffing, matching the existing
  `OutCBModes` precedent, rather than a new required input block: a deck
  written before this branch parses identically after it (`3103d6848`,
  `api_change.rst`). The four lines are required to appear together or not
  at all; there is no partial form.
- The warn/stop latch evaluates only *accepted* time samples, one step late
  (`SD_BuckLatch`, `SD_Buckling.f90:146-257`): a Jacobian finite-difference
  perturbation (`m%InPerturb`) and a mode-shape-visualization operating
  point earlier than the last accepted time are both pure no-ops, so they
  cannot corrupt the latch state or trigger a spurious warning (fix round 2,
  commit `97633f175` plus follow-up fixes folded into the tip commit
  `96b6143f1`, per the module's detailed header comment). The alternative
  — evaluating every call, including perturbed ones — was rejected because
  it would fire warnings from finite-difference perturbations that are not
  real simulation states.
- `SD_End`'s final check is warn-only, never fatal, so it cannot abort the
  cleanup path itself (`SubDyn.f90`, `SD_End` comment block); it is skipped
  entirely when `InitInput%Linearize` was requested
  (`p%BuckSkipFinalChk`, `SubDyn.f90:493-497`), because the mode-shape-VTK
  path can corrupt `m%BuckUAcc` with a non-accepted sample before `SD_End`
  runs.
- Native `.SD.out` opens when `NumOuts > 0` OR `NumBuckOuts > 0`
  (`SubDyn_Output.f90` `SDOut_OpenOutput`), a deliberate override of the
  base rule ("`OutAll` alone never creates the file") so a user who turns on
  only the buckling check without any other output still gets the Buck
  columns written somewhere; the fix commit (`96b6143f1`) restores the base
  suppression behavior for the case where only `OutAll` is set and the
  buckling check is off.

## Changes by file
| File | +/- | What changed |
|---|---|---|
| `modules/subdyn/src/SD_Buckling.f90` | +259/-0 (new) | Pure kernels: `SD_BuckEIMin`, `SD_BuckPcrEuler`, `SD_BuckCapacity`, `SD_BuckAxialForce`, `SD_BuckMemberU`, `SD_BuckLatch`. |
| `modules/subdyn/src/SubDyn.f90` | +406/-1 | `SD_BuckInit`, `SD_BuckCalc`, `SD_CalcOutput` hook + latch call, `SD_End` final check, `SD_JacobianPInput` `InPerturb` guard, input-line sniff/validation. |
| `modules/subdyn/src/SubDyn_Output.f90` | +68/-10 | `NumBuckOuts`/`iBuckOut0` sizing, `BuckUMax`/`BuckUMem`/`M<a>BuckU` `OutParam` entries, native-file open/format strings extended. |
| `modules/subdyn/src/SubDyn_Types.f90` | +206/-0 | Regenerated from `SubDyn_Registry.txt` (parameters, misc-var buckling state). |
| `modules/subdyn/src/SubDyn_Registry.txt` | +20/-0 | New parameters (`BuckModel`, `BuckWarnU`, `BuckStopU`, `BuckK`, the per-member table, `NumBuckOuts`, `iBuckOut0`, `BuckOutMem`, `BuckSkipFinalChk`) and misc-vars (`BuckU`, `BuckN`, `BuckWarned`, `BuckUAcc`, `BuckHaveAcc`, `BuckLastT`, `InPerturb`). |
| `modules/subdyn/src/SubDyn_Driver.f90` | +5/-0 (per `git diff --stat`) | Not inspected in detail; stat only. |
| `modules/subdyn/CMakeLists.txt` | +1/-0 | Adds `SD_Buckling.f90` to `subdynlib`. |
| `modules/subdyn/tests/subdyn_utest.F90` | +33/-0 (new) | `testdrive`-based unit-test driver for SubDyn, registers the `SD_Buckling` suite. |
| `modules/subdyn/tests/test_SD_Buckling.F90` | +544/-0 (new) | 13 analytic unit tests for the kernels (list under Testing). |
| `openfast_io/openfast_io/FAST_reader.py` | +16/-0 | Sniffs `BUCKMODEL` after `OutAll`; reads the 4 lines or clears stale `Buck*` keys. |
| `openfast_io/openfast_io/FAST_writer.py` | +5/-0 | Writes the 4 lines only if `BuckModel` is present in `fst_vt['SubDyn']`. |
| `unit_tests/CMakeLists.txt` | +13/-2 | Registers the new `subdyn_utest` CTest target (SubDyn's first unit-test target). |
| `reg_tests/CTestList.cmake` | +1/-0 | Registers `sd_regression("SD_BuckEulerColumn" "subdyn;offshore")`. |
| `reg_tests/r-test` | submodule pointer | `dfb039d20` -> `1aa404870` (adds the `SD_BuckEulerColumn` case). |
| `docs/source/user/subdyn/{input_files,output_files,theory,appendixD}.rst`, `docs/source/user/api_change.rst` | +159/-0 | New input/output/theory sections, API-change entry (detailed under Interface changes). |
| `vs-build/modules/SubDyn.vfproj` | +1/-0 | Visual-Studio project file lists the new source. |

### `SD_Buckling.f90`
Six pure functions/subroutines, all `NWTC_Library`-only (`SD_Buckling.f90:26-45`):
`SD_BuckEIMin(E, Ixx, Iyy)` (:57), `SD_BuckPcrEuler(EImin, L, K)` (:73),
`SD_BuckCapacity(BuckModel, EImin, L, K)` (:87, the model dispatch),
`SD_BuckAxialForce(E, A, Le, ez, u1, u2)` (:112), `SD_BuckMemberU(N, Pcr)`
(:130), and `SD_BuckLatch(...)` (:202, the warn/stop state machine, with a
59-line header comment documenting every branch of its semantics).

### `SubDyn.f90`
`SD_BuckInit` (new, after `:528`): builds `p%BuckElem1/BuckElemN/BuckMemID/
BuckPcr` (one row per member) and `p%BuckOutMem` (member-output -> table-row
map), excluding non-beam members and printing one combined info line naming
any excluded member that is also in the member-output list.
`SD_BuckCalc` (new, after `SD_BuckInit`): fills `m%BuckU` from
`m%U_full_elast` and `p%ElemsDOF` (not `p%NodesDOF`, since a joint can carry
more than 6 DOFs).
`SD_CalcOutput` (modified, `:989` on): calls `SD_BuckCalc` then
`SD_BuckLatch` right after `GetUFulls`, snapshots `m%BuckUAcc`/`m%BuckLastT`
before the latch call for the warning message, issues `WrScr` warnings and
an `ErrID_Fatal` `SetErrStat`/`RETURN` on stop; later fills
`y%WriteOutput(p%iBuckOut0+1:...)` and conditionally copies into
`m%SDWrOutput` guarded by the same `BuckNonAccepted` logical used for the
latch call.
`SD_End` (modified): a warn-only final check using a synthetic
`t = m%BuckLastT + 1` to force `SD_BuckLatch`'s `t > LastT` gate, skipped
when `p%BuckSkipFinalChk`.
`SD_JacobianPInput` (modified): saves/restores `m%InPerturb` around the
whole routine (not just the +/- perturbations), including on every
`Failed()` error-return path, so a nested Jacobian call cannot clear an
outer caller's guard early.
Input parsing (`:1884` on): manual blank-skipping record read, uppercase
compare for `BUCKMODEL`, branch to read 4 lines or default them, then
validation (`BuckModel` in {0,1}; `BuckWarnU>0`, `BuckStopU>=0`, `BuckK>0`
when on).

### `SubDyn_Output.f90`
`SDOut_Init`: computes `p%NumBuckOuts = 2 + p%NMOutputs` (0 if off) and
`p%iBuckOut0 = p%NumOuts + p%OutAllInt*p%OutAllDims`, before
`SDOut_ChkOutLst`; extends every `AllocAry`/loop bound that previously used
`p%NumOuts+p%OutAllInt*p%OutAllDims` to add `+p%NumBuckOuts`.
`SDOut_ChkOutLst`: allocates and names the Buck `OutParam` entries
(`BuckUMax`, `BuckUMem`, `M<a>BuckU`), with `Indx=0`/`SignM=0` since these
channels are filled directly, not through `m%AllOuts`.
`SDOut_OpenOutput`/`SDOut_WriteOutputNames`/`SDOut_WriteOutputUnits`/
`SDOut_WriteOutputs`: format strings and loop bounds extended by
`+p%NumBuckOuts`; the file-suppression condition changes from
`NumOuts==0` to `NumOuts==0 .AND. NumBuckOuts==0`.

## Interface changes
- New input lines (SubDyn primary input file, optional, after `OutAll`,
  all four or none): `BuckModel` (IntKi, default 0, allowed 0 or 1),
  `BuckWarnU` (ReKi, default 0.8, must be > 0 when `BuckModel>0`),
  `BuckStopU` (ReKi, default 0.0 = never, must be >= 0), `BuckK` (ReKi,
  default 1.0, must be > 0) (`input_files.rst`, `SubDyn.f90` parsing block).
- New output channels, appended after the requested/`OutAll` columns, only
  present when `BuckModel>0`: `BuckUMax` (`-`, largest member `U` over all
  checked members), `BuckUMem` (`-`, `MemberID` of that member, 0 if all
  `U=0`), and one `M<a>BuckU` (`-`) per member-output-list entry
  (`output_files.rst`, `appendixD.rst`). Not available as linearization
  outputs (`output_files.rst`; consistent with `Num=p%NumOuts` at
  `SubDyn.f90:760`, unchanged by this branch).
- Registry/API additions: parameters `BuckModel`, `BuckWarnU`, `BuckStopU`,
  `BuckK`, `NBuckMem`, `BuckElem1`, `BuckElemN`, `BuckMemID`, `BuckPcr`,
  `NumBuckOuts`, `iBuckOut0`, `BuckOutMem`, `BuckSkipFinalChk`; misc-vars
  `BuckU`, `BuckN`, `BuckWarned`, `BuckUAcc`, `BuckHaveAcc`, `BuckLastT`,
  `InPerturb` (`SubDyn_Registry.txt` diff).
- Backward compatibility: a deck without the four lines parses identically
  to base (`BuckModel=0`, no new allocations, no new channels, native-file
  suppression rule unchanged) — confirmed by the keyword-sniff design and
  the fix commit restoring exact base suppression. No migration step is
  needed for existing decks.
- `openfast_io`: `fst_vt['SubDyn']['BuckModel'/'BuckWarnU'/'BuckStopU'/
  'BuckK']` are present only when the deck being read has the lines; the
  reader removes stale keys left from a prior `read_SubDyn()` call on
  reuse, and the writer emits the lines only if `BuckModel` is present.

## Results
- Not recorded as physics/numeric results in the commit messages. This is a
  mechanism/screening check (utilization ratio), not a new physics solve.

## Testing
- Local notes (subdyn-buckling-pr1.md) record: rebased onto dev `12fa3fc67`
  and re-verified 2026-11-11, "all gates re-run green vs new
  `data/baseline-12fa3fc67/` (compare_exact 34/34)", and a Codex (`gpt-6-astra`)
  final review with findings addressed. These are local-notes claims about
  a run outside this git repo (a separate evidence/data tree), not
  independently verifiable from the commit history alone. The
  `compare_exact` gate is a byte-identical/numeric-match comparison against
  a baseline data tree kept outside this repo; its pass/fail criteria are
  not recorded in-repo.
- In-repo analytic unit tests: `modules/subdyn/tests/subdyn_utest.F90`
  (+33 lines, new `testdrive` driver) and a new
  `modules/subdyn/tests/test_SD_Buckling.F90` (544 lines) added by
  `b160dcd30`. 13 named tests: `test_pcr_euler_cases`, `test_pcr_scaling`,
  `test_capacity_dispatch`, `test_axial_inclined`,
  `test_axial_rigid_translation`, `test_axial_transverse`,
  `test_axial_finite_rotation`, `test_member_u`,
  `test_weak_axis_and_taper`, `test_latch_sequence`,
  `test_latch_repeated_t`, `test_latch_last_call_at_t_wins`,
  `test_latch_time_regression`, `test_axial_matches_ElemK_Beam`
  (`test_SD_Buckling.F90:39-52`). They cover closed-form Euler capacity,
  scaling, kinematic limits, the latch sequence, and agreement with
  `ElemK_Beam` (source: commit message and test names). The new
  `subdyn_utest` target is registered in `unit_tests/CMakeLists.txt` and
  added to the `build_unit_tests` custom target — the first SubDyn entry
  there.
- A new regression case, `SD_BuckEulerColumn`, is referenced by commit
  `3ed0a4fe8` ("Adds the SD_BuckEulerColumn regression case") via an
  `r-test` submodule bump, and registered as
  `sd_regression("SD_BuckEulerColumn" "subdyn;offshore")`
  (`reg_tests/CTestList.cmake`). The `reg_tests/r-test` pointer in this
  branch moved from `dfb039d20` to `1aa404870` (confirmed:
  `git diff 12fa3fc67 f/subdyn-buckling -- reg_tests/r-test`). The case
  (`reg_tests/r-test/modules/subdyn/SD_BuckEulerColumn/`) is a 2-joint,
  1-member cantilever column (fixed base, free top, both ends locked except
  the free top joint's translational/rotational DOFs) with the 4 buckling
  lines set (`BuckModel=1`, `BuckWarnU=0.8`, `BuckStopU=0`, `BuckK=2.0` —
  matching the worked example quoted in `input_files.rst`). The r-test
  branch's own commits are not inspectable from this clone.
- No test platform (OS/compiler) is recorded in any commit message.
- "Command not recorded": no exact build/ctest invocation is captured
  in-repo for either the unit tests or the regression case.

## Caveats and open items
- Local notes record two pre-existing bugs found but left unfixed, by
  direction of the branch author: checkpoint restore does not reopen
  SubDyn's native `.SD.out` under `-VTKLin` with `OutSwtch` 1/3; and
  base-channel `SDWrOutput`/`LastOutTime` buffering on non-accepted calls.
  Neither fix is visible in this branch's diff; both are left for later by
  design.
- Local notes record one residual: a mode-shape operating point exactly at
  the last accepted time can change the stored `Buck` `UAcc` only.
- A global (eigen-)buckling follow-on (PR 2, once-factored stiffness matrix
  with warm-started subspace iteration) was discussed. The branch author
  directed that it not be built. This is discussion only; no code for it
  exists in this branch.
- `f/subdyn-buckling-pre-rebase-20261111` (tip `6bb6f6bc2`) is the pre-rebase
  backup of this same 3-commit-deep final-review tip. Its merge-base with
  `f/subdyn-buckling` is `773725f71` (an earlier `dev` tip than the current
  base `12fa3fc67`), confirming it was rebased forward.
- The fork also has an older branch `f/subdyn-global-buckling` at `d99ea7c6e`.
  It is not present in this clone, so its content and relationship to
  `f/subdyn-buckling` could not be inspected here. Treat it as a distinct,
  unreviewed branch.
- This local clone's `origin` remote tracks only `OpenFAST/openfast`, not a
  personal fork. The branch was pushed to the fork by URL on 2026-12-04.
- No docs/plans/test-log files beyond the tracked `docs/source/user/subdyn/`
  files were found under this repo's buckling worktree (same branch checked
  out, no extra untracked material).
- A local note from an earlier scoping pass (`docs/subdyn-buckling-phase1-
  refs-2026-10-29.md`, option 3b) states that OutAll-style appended columns
  "reach only SubDyn's own `.SD.out` ..., not the glue `.out`," because the
  glue `WriteOutput` variable is registered with `Num=p%NumOuts` only. This
  branch's own `output_files.rst`, however, states the Buck columns ARE
  appended to the main OpenFAST output file when SubDyn is coupled to FAST.
  Code review in this task favors the branch's doc: glue code passes the
  full `SD%y%WriteOutput` array by reference
  (`modules/openfast-library/src/FAST_Subs.f90:5426`, `WriteOutputToFile`),
  not a slice bounded by `p%NumOuts`, so `OutAll`/Buck columns do reach the
  main output file; the `Num=p%NumOuts` registration affects only the
  linearization variable set, not the main time-series file. This was not
  run to confirm; git/code wins over the stale local note per this task's
  sourcing rule, but flag it to a reviewer.
- `SubDyn_Driver.f90` (+5/-0) was not inspected beyond `git diff --stat`.

## Commits
| SHA | Subject |
|---|---|
| `3103d6848` | SD: optional buckling-check input lines (BuckModel, BuckWarnU, BuckStopU, BuckK) |
| `b160dcd30` | SD: add SD_Buckling kernel module and subdyn_utest analytic tests |
| `c360b3b82` | SD: per-member buckling table and capacity at init (SD_BuckInit) |
| `3ed0a4fe8` | SD: buckling utilization per call and Buck output channels |
| `97633f175` | SD: buckling warning/stop latch on accepted states, perturbation guard |
| `5c9f1f43a` | openfast_io: read/write optional SubDyn buckling-check lines |
| `2877f5956` | docs: SubDyn member buckling check (input, outputs, theory, API change) |
| `96b6143f1` | SD buckling: final-review fixes (default-off file, non-accepted calls, parsing, docs) |

## References
- `docs/source/user/subdyn/input_files.rst`, `output_files.rst`, `theory.rst`,
  `appendixD.rst`, `docs/source/user/api_change.rst` (in branch)
- `modules/subdyn/src/SD_Buckling.f90`, `modules/subdyn/tests/
  test_SD_Buckling.F90` (in branch)
- Related branch: `f/subdyn-buckling-pre-rebase-20261111` (pre-rebase backup)
- Related branch: `f/subdyn-global-buckling` (older, separate fork branch —
  not inspected, see Caveats)
- `reg_tests/r-test` submodule bump to `1aa404870` (new SD_BuckEulerColumn case)
- OAK workspace (local notes): `docs/subdyn-buckling-phase1-refs-2026-10-29.md`
  (least-effort implementation options), `RUNNING_LIST.md` rows #32, #33

## Glossary
- **AISC 360** — American Institute of Steel Construction's structural-steel design specification; not implemented by this branch's check (textbook Euler buckling only).
- **ASCE 10** — American Society of Civil Engineers' design standard for steel transmission towers; not implemented by this branch's check.
- **DNV-RP-C202** — a DNV recommended practice for buckling strength of shells; not implemented by this branch's check.
- **DOF** — degree of freedom, an independent coordinate in the structural model; used here for joint/element rotations.
- **EImin** — the governing (weakest) bending stiffness among a member's elements, used in the Euler capacity formula.
- **Pcr** — the critical (Euler) buckling load computed per member.
- **U** — the member utilization ratio, `U = P/Pcr`, compared against the warn/stop thresholds.
