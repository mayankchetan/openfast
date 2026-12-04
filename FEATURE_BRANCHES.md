# Feature branches on mayankchetan/openfast

This file is a record of 12 feature branches pushed to the `mayankchetan/openfast` fork on 2026-12-04. For each branch it gives the goal, approach, results, testing, and caveats, plus the commit list and SHAs. Sources are the git history, in-branch documents, and the author's local working notes. Any claim that only local notes support carries a label to that effect. This is a snapshot dated 2026-12-04; branch tips can move after this date.

## Index

| Branch | Topic | Tip | Base | Commits | Status |
|---|---|---|---|---|---|
| [`f/twr-modal`](#ftwr-modal) | ElastoDyn N-mode tower FE eigensolve | `39675cbef` | `f5a01662c` | 28 | Final review ready; not yet merged upstream |
| [`f/twr-tor`](#ftwr-tor) | ElastoDyn tower torsion DOF + fixed-length input | `e3241c0da` | `f5a01662c` | 37 | Final review ready; not yet merged upstream |
| [`f/subdyn-buckling`](#fsubdyn-buckling) | SubDyn member buckling check | `96b6143f1` | `12fa3fc67` | 8 | Rebased and re-verified; ready for sign-off |
| [`f/ua-verification`](#fua-verification) | UnsteadyAero equation-by-equation audit | `f5a01662c` | `f5a01662c` | 0 | Research audit; no code change on this branch |
| [`f/ua-dll-modellib`](#fua-dll-modellib) | UA_Mod=9 user-DLL interface + reference model library | `c7be56e89` | `f5a01662c` | 32 | Feature complete; regression gates passing |
| [`f/yaml-input-v2`](#fyaml-input-v2) | YAML input design spec, rev 6 | `481d381f8` | `336fdc411` | 5 | Design spec; awaiting lead-developer review |
| [`f/openfast-io-split`](#fopenfast-io-split) | openfast_io reader/writer per-module split + fixes | `516e42de1` | `1991c9c4d` | 7 | Ready for review; not yet opened as a PR |
| [`arch/application-exploration`](#archapplication-exploration) | Generalized-OpenFAST application catalog | `5ddec4d23` | `2895884d2` | 2 | Research report; not for merge |
| [`arch/composability-study`](#archcomposability-study) | Glue-code architecture roadblock register (R1-R9) | `d35bf2950` | `2895884d2` | 1 | Research report; not for merge |
| [`feat/multibody-phase0`](#featmultibody-phase0) | Multibody dynamics Phase 0 feasibility study | `988a4c0b4` | `2895884d2` | 1 | Research report; Phase 1 gated |
| [`postCommands`](#postcommands) | Post-run completion hook | `69d33f190` | `c3183caa1` | 1 | Draft; single commit, not yet a PR |
| [`tc-bd-rotstates`](#tc-bd-rotstates) | BeamDyn root/hub rotating states (tight coupling) | `726db36a8` | `96fa5e615` | 2 | Review-ready; not yet opened as a PR |

## Group: Tower

### `f/twr-modal`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/twr-modal` |
| Tip SHA | `39675cbef3da8c69a149dba88bcfeb8a78d852f9` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 28 |
| Last commit | 2026-07-18 |
| Files changed | 7 files changed, 4465 insertions(+), 1138 deletions(-) (`modules/elastodyn/src/*`, `modules/openfast-library/src/FAST_AeroMap.f90`, `docs/`) |
| Related PR / issue | None |
| Status | Final review ready; not yet merged upstream |

#### Goal
ElastoDyn's tower model used a fixed 2+2 polynomial-mode scheme with no torsion DOF.
This branch adds an internal finite-element (FE) eigensolve path (`TwrShapeMod=modal`).
It lets ElastoDyn use N fore-aft/side-side tower modes derived from the tower table,
while keeping the legacy 2+2 polynomial path byte-compatible.

#### Approach
- Adds a runtime tower DOF map (`SetTowerDOFMap`) that replaces fixed `PARAMETER`
  DOF constants. The solver then loops over a variable mode count instead of a
  hard-coded 2+2 layout (commits `d07a6ff40`, `211be11f1`).
- Sizes tower shape/axial-reduction/modal arrays by mode count. It loops tower
  rotations, positions, partial velocities, velocities, and `AugMat` rows over
  N modes (`e0013700e`, `40a54ee12`, `9e038582b`).
- Adds tower-file detection of `TwrShapeMod` (legacy vs. modal) and modal-path
  input parsing, keeping the legacy file byte-compatible (`1e9c76ac6`, `8b368c8a2`).
- Adds a planar Euler-Bernoulli tower element and cantilever assembly. It also adds
  RNA tip mass/inertia assembly used by the eigensolve (`bf18817e0`, `1044e88ed`).
- Implements the modal-path mode-count guard/retarget, FE eigensolve, and mode
  tabulation (`1246b1ee6`). It also implements guard retargets for items 2, 4, 5,
  6, 7, and 9: partial-velocity DOF lists (`p%PH`/`p%PM`), the tuner/damping input
  branch, DOF-enable, `Perturb`, `TwrModeOrd`, and a coupled-damping/delivered-zeta
  gate (`d2e5cddab`).
- Calibrates modal-path damping against the with-tip frequency rather than the
  legacy no-tip frequency, per a documented design decision (local note
  tower-model-options.md, "B.5 damping decision").
- A series of fix-rounds close out-of-bounds DOF reads, MAC-pairing gaps, and
  generalize the `p%PH`/`p%PM` lists for modes 3+ (`9a233c2b9`, `5b7b818fb`,
  `471d4024c`). Two final-review fixes follow: a fatal bound on
  `TwFAModes`/`TwSSModes` vs. `2*TwrNodes` in `ValidateTowerData`, and an
  absolute-tolerance branch in the delivered-zeta gate for `zeta_r=0`
  (`39675cbef`).
- Branches from `f/twr-nmodes` (see Caveats). Commits `d07a6ff40`..`a43e79342` are the
  shared N-mode-refactor commits common to both branches.

#### Results
- The modal-path eigensolve matches the finite-element truth tabulated in the
  oracle (commit `3caa5d01d` refreshes `TwrTipInertia` citations post
  alignment). No numeric result is recorded in the commit series itself.
- The legacy path is bit-identical to pre-branch behavior, per a final-commit
  verification note (below).

#### Testing
- Final commit `39675cbef` records: a clean rebuild per the branch's own
  build recipe, a 13/13 bit-exact legacy gate (both final fixes are
  modal-path-only), a negative test (`TwFAModes=50`/`TwrNodes=20` fatal-aborts
  with the new message), a positive `TwFADmpM(1)=0` init/run test, and a
  positive-control run of a standard 5MW modal (3+3) fixture (source: commit
  message, `git show -s 39675cbef`).
- Earlier commits report additional gates, for example a "Task 7: verification
  ladder" closeout (`c8bc1f5d1`). No numeric pass/fail counts beyond what
  is quoted above are present in the commit messages read for this section.

#### Caveats and open items
- `f/twr-nmodes` is an ancestor of `f/twr-modal` (confirmed by
  `git merge-base --is-ancestor f/twr-nmodes f/twr-modal`). `f/twr-modal`
  starts from the N-mode DOF-map refactor committed on `f/twr-nmodes`
  (shared commits `d07a6ff40`..`a43e79342`) and adds the FE eigensolve on
  top.
- `f/twr-tor` (tower torsion) branches from this tip (`39675cbef`) and adds
  9 further commits — see that section.
- Local notes (tower-model-options.md) record two still-open decisions by the
  branch author at this stage. One is the N=6 delivered-zeta threshold
  policy. The other is whether an upstream-issue report is warranted for
  discarded init-time framework warnings (I-2). Git shows no later commit
  resolving these on this branch; status is per notes only.
- Pushed to the fork on 2026-12-04; earlier local notes (as of 2026-07-18)
  record it as unpushed.

#### Commits
| SHA | Subject |
|---|---|
| `d07a6ff40` | refactor(ED): add runtime tower DOF map (SetTowerDOFMap), values identical to legacy constants |
| `211be11f1` | refactor(ED): retire non-tower DOF PARAMETER constants in favor of runtime DOF map |
| `e0013700e` | refactor(ED): size tower shape/AxRed/modal arrays by mode count; loop init integrals |
| `40a54ee12` | refactor(ED): loop tower rotations and positions over N modes (order-preserving) |
| `9e038582b` | refactor(ED): loop tower partial velocities, velocities, and AugMat rows over N modes |
| `cca38951c` | refactor(ED): map-driven outputs and linearization vars; delete tower DOF constants |
| `6cf90fbe3` | docs(ED): A1 N-mode refactor notes |
| `a43e79342` | refactor(ED): guard tower mode counts at 2+2; mark TwrAxRedDisp pure; notes fixes |
| `1e9c76ac6` | feat(ED): tower-file TwrShapeMod detection + modal input parsing (legacy byte-compatible) |
| `8b368c8a2` | fix(ED): preserve legacy tower-file echo across TwrShapeMod peek |
| `bf18817e0` | feat(ED): planar EB tower element + cantilever assembly (init-time, unused) |
| `1044e88ed` | feat(ED): RNA tip mass/inertia assembly for tower eigensolve |
| `3caa5d01d` | docs(ED): refresh TwrTipInertia citations post oracle alignment |
| `1246b1ee6` | feat(ED): modal-path tower mode counts + guard retarget (item 1); TwrModalShapes FE eigensolve/tabulate (items 3, 8a) |
| `d2e5cddab` | feat(ED): modal-path guard retarget items 2/4/5/6/7/9 -- PH/PM, tuner/damping input branch, DOF-enable, Perturb, TwrModeOrd, coupled damping+delivered-zeta gate |
| `5e327c95b` | fix(ED): TwrModePerturbFact -- exact legacy literals for modes 1/2 |
| `ee39c28ad` | docs(ED): item-9 coupled tower damping notes + changelog |
| `471d4024c` | fix(ED): enrich modal-path MTFA/MTSS+KEff metric, fix item-9 eigen-pairing (fix-round 2, Finding B) |
| `c063ccf1b` | docs(ED): amend twr-modal-notes.md with fix-round 2 enriched-metric + gate-pairing fix, record open N>=3 runtime NaN finding |
| `5b7b818fb` | fix(ED): generalize p%PH/p%PM partial-velocity DOF lists to modal-path modes 3+ (fix-round 3) |
| `9a233c2b9` | fix(ED): guard out-of-bounds DOF_TFA(2)/DOF_TSS(2) reads (re-review C1), flag silent MAC-pairing skip (re-review M1) |
| `87502c67d` | docs(ED): supersede stale item-9 numbers (re-review M2), note PH/PM block-append deviation (re-review I2) |
| `afa16509a` | fix(ED): guard Init_ContStates' unconditional 2-element TwFADOF/TwSSDOF repack (re-review I1/C1-sweep, found by -fcheck=bounds) |
| `af0e281bf` | fix(ED): skip TwrModalDampingAndChecks entirely for a 0-mode direction (re-review I1, found by -fcheck=bounds) |
| `12c731836` | feat(ED): Task 6 -- modal-path summary-file reporting + mesh-resolution warning |
| `c8bc1f5d1` | Task 7: verification ladder + closeout for the modal tower path |
| `8b76a04c7` | docs(ED): quantitative Gate-2b damping reconciliation (Task-7 review adjudication B) |
| `39675cbef` | fix(ED): final-review C-1/I-1 -- modal mode-count bound + zeta=0 gate |

#### References
- `docs/twr-modal-notes.md` (in branch)
- `docs/a1-nmode-refactor-notes.md` (in branch)
- Related branch: `f/twr-nmodes` (ancestor, see Caveats)
- Related branch: `f/twr-tor` (built on this tip, see next section)

---

### `f/twr-tor`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/twr-tor` |
| Tip SHA | `e3241c0dac02463ca51a128cc9bc5af1a4e2c4fb` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 37 |
| Last commit | 2026-08-11 |
| Files changed | 7 files changed, 5020 insertions(+), 1174 deletions(-) (`modules/elastodyn/src/*`, `modules/openfast-library/src/FAST_AeroMap.f90`, `docs/`) |
| Related PR / issue | None |
| Status | Final review ready; not yet merged upstream |

#### Goal
Extends the N-mode tower work with a torsion degree of freedom (DOF). It also reworks the
tower input block into a fixed-length format. ElastoDyn tower decks then carry
torsion data (mode count, shape, damping) without legacy/modal string-mode
branching.

#### Approach
- Branches from `f/twr-modal` at `39675cbef` (confirmed: `f/twr-modal` is an
  ancestor of `f/twr-tor`; `git merge-base --is-ancestor f/twr-modal f/twr-tor`
  succeeds) and adds 9 commits.
- Adds torsion DOF wiring, properties, and the `TTDspTor` initial condition
  (`a6475b8f0`). It adds a torsion eigensolve plus tip polar inertia `Izz` at a
  1e-6 gate (`3c171c457`). It adds runtime torsion terms: coordinate-system twist,
  `PAngVel` rows, polar inertia, `KTTor`/`CTTor` matrix rows, and linearization
  states (`c4791faba`). It adds torsion matrices with tip-coupled damping and a
  fatal delivered-zeta check in the `.sum` file (`48c02997c`). It adds output
  channel activation for `TTDspTwst`/`YawBrRDzt` (tip twist) (`684a24a86`).
- Reworks the tower input block to a fixed-length format: `TwrShapeMod`
  becomes an integer switch (1=legacy, 2=modal, replacing strings);
  `TwFAModes`/`TwSSModes`/`TwTorModes` lines are always present; damping and
  tuner values merge into one line each; `*M`-suffixed legacy array names
  are deleted; `TTDspTor` moves to the primary ElastoDyn file after
  `TTDspSS` (`d5a2cd879`). This is a deliberate hard break. Old decks fail to
  parse and need conversion (commit message, `git show -s d5a2cd879`).
- After `d5a2cd879`, one more commit (`e3241c0da`, the tip) changes the
  legacy path to overwrite `TwFAModes`/`TwSSModes`/`TwTorModes` with the
  effective legacy values (2/2/0) at read time, instead of fatally rejecting
  non-default values. This is needed because the fixed-length format requires
  the lines to exist even when ignored.
- `f501db8cc` and `54f3f1189` are documentation-only commits. They record the
  torsion verification ladder, a gate-3d tolerance rationale, and a noted
  deviation (T2) found during final review.

#### Results
- Torsion mode 1 frequency and tip-inertia convention are documented as an
  open calibration question in local notes (tower-model-options.md):
  compiled torsion mode 1 = 1.304 Hz (0.986% vs. a 1.3218 Hz calibration
  pair). This gap is attributed to a 1.36% difference between a report
  appendix's default tip `Izz` (2.61e6 kg·m², nacelle-only) and the spec
  formula's value (2.466e7 kg·m², including rotor and transport terms). It
  is not present in the commit messages themselves; it is cited here as
  local-notes-only, not git-verified.
- No other numeric results are recorded in the commit messages read for
  this section.

#### Testing
- Commit `e3241c0da` (tip) records: legacy gate 13/13 bit-identical,
  5MW_modal bending bit-identical, and a legacy deck edited to mode counts
  9/9/3 running bit-identical to baseline (source: commit message).
- Commit `d5a2cd879` records a "ladder re-run green" after the input-format
  rework: legacy 13/13 bit-identical, bending-only bit-identical, and
  several named gates unchanged from pre-rework numbers (source: commit
  message; exact gate names/tolerances are in that commit's long body, not
  reproduced in full here).
- Local notes describe a broader final-review pass (0 Critical findings,
  2 Important harness/doc fixes applied, scoped re-review clean) at an
  earlier tip (`f501db8cc`). This is a local-notes claim, not confirmed
  against a commit message in this task.

#### Caveats and open items
- Relationship to `f/twr-nmodes`: that branch is also an ancestor of
  `f/twr-tor` (via `f/twr-modal`). No separate direct relationship exists
  beyond the shared ancestry already noted on `f/twr-modal`.
- The hard-break input format change means pre-branch tower decks do not
  parse. Local notes record a conversion tool
  (`a1-golden/tools/convert_fixed_format.py`) used on affected test decks.
  This tool is not part of the branch diff reviewed here; it lives in a
  separate local working-notes tree, not the OpenFAST repo.
- Local notes record an open tip-inertia ("TipIzz") corrigendum against an
  earlier report appendix. They also record an unresolved "gate-3d"
  tolerance-wording issue flagged for the branch author to amend. Git shows
  a documentation commit (`f501db8cc`) that addresses the tolerance
  rationale, but no later commit closes the corrigendum itself.
- Local notes also record an operating constraint not in any commit
  message: with `TwTorModes>0` plus yaw DOF and a servo spring, a real
  ~19 Hz mode appears. It requires a timestep at or below a quarter of the
  stock value. This is flagged as local-notes-only.
- `f/twr-nmodes` exists in this clone alongside `f/twr-modal` and
  `f/twr-tor`. No fourth related branch was found in `git branch -a`.

#### Commits
Base is shared with `f/twr-modal` (28 commits, `d07a6ff40`..`39675cbef`, listed
in that section). Commits added on top of `f/twr-modal`'s tip:

| SHA | Subject |
|---|---|
| `a6475b8f0` | feat(ED): A2 wiring -- torsion DOF block, properties, TTDspTor IC |
| `3c171c457` | feat(ED): A2 torsion eigensolve + tip Izz (gate 3c 1e-6) |
| `c4791faba` | feat(ED): A2 runtime torsion -- coordsys twist, PAngVel rows, polar inertia, KTTor/CTTor rows, lin states |
| `48c02997c` | feat(ED): A2 torsion matrices + with-tip coupled damping + .sum (delivered-zeta fatal) |
| `684a24a86` | feat(ED): A2 torsion output -- activate TTDspTwst/YawBrRDzt (tip twist) |
| `54f3f1189` | docs(ED): A2 torsion verification ladder + notes + handover |
| `f501db8cc` | docs(ED): record gate-3d tolerance rationale + T2 deviation (final review) |
| `d5a2cd879` | feat(ED): fixed-length tower input format -- integer TwrShapeMod, merged damping/tuner arrays, TTDspTor to primary file |
| `e3241c0da` | feat(ED): ignore tower mode-count inputs on the legacy path |

#### References
- `docs/twr-modal-notes.md` (in branch; extended relative to `f/twr-modal`'s
  version, 675 vs. 474 lines per `git diff --stat`)
- `docs/a1-nmode-refactor-notes.md` (in branch, shared with `f/twr-modal`)
- Related branch: `f/twr-modal` (parent, see previous section)
- Related branch: `f/twr-nmodes` (shared ancestor via `f/twr-modal`)

## Group: SubDyn

### `f/subdyn-buckling`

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

#### Goal
SubDyn has no check for member buckling under axial compression. This branch
adds an optional Euler buckling check: per-member capacity at init, a
per-call utilization ratio, warning/stop latches, and output channels, so a
SubDyn user can screen for member buckling without a separate tool.

#### Approach
- New module `modules/subdyn/src/SD_Buckling.f90`: pure `NWTC_Library`-only
  kernels for Euler capacity, model dispatch, weak-axis `EI` minimum, element
  axial force, member utilization, and the accepted-state warning latch
  (`b160dcd30`).
- Four new optional input lines (`BuckModel`, `BuckWarnU`, `BuckStopU`,
  `BuckK`) are keyword-sniffed after `OutAll`, like the existing `OutCBModes`
  pattern, so decks without the lines are unaffected (`3103d6848`).
- `SD_BuckInit` builds one table row per member (element range, MemberID,
  Pcr) from FE element properties at init. Members containing any non-beam
  element (rigid link, cable, spring) are excluded (`Pcr = 0`) (`c360b3b82`).
- `SD_BuckCalc` computes element axial force and member utilization
  `U = P/Pcr` on every `CalcOutput` call when `BuckModel > 0`. It adds
  `BuckUMax`, `BuckUMem`, and per-member-output `M<a>BuckU` channels, sized
  by `NumBuckOuts` (0 when the check is off) (`3ed0a4fe8`).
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
- Final-review fixes (tip, `96b6143f1`): native `.SD.out` opens only when
  `NumOuts > 0` or Buck columns exist (restores base suppression when only
  `OutAll` is set); `SD_BuckLatch` treats a call that goes back in time as
  non-accepted, same as a perturbed call; the `BuckModel` sniff skips blank
  records; `openfast_io` drops stale buckling keys from decks that have no
  buckling lines.

#### Results
- Not recorded as physics/numeric results in the commit messages. This is a
  mechanism/screening check (utilization ratio), not a new physics solve.

#### Testing
- Local notes (subdyn-buckling-pr1.md) record: rebased onto dev `12fa3fc67`
  and re-verified 2026-11-11, "all gates re-run green vs new
  `data/baseline-12fa3fc67/` (compare_exact 34/34)", and a Codex (`gpt-6-astra`)
  final review with findings addressed. These are local-notes claims about
  a run outside this git repo (a separate evidence/data tree), not
  independently verifiable from the commit history alone.
- In-repo analytic unit tests: `modules/subdyn/tests/subdyn_utest.F90`
  (+33 lines) and a new `modules/subdyn/tests/test_SD_Buckling.F90`
  (544 lines) added by `b160dcd30`. They cover closed-form Euler capacity,
  scaling, kinematic limits, the latch sequence, and agreement with
  `ElemK_Beam` (source: commit message).
- A new regression case is referenced by commit `3ed0a4fe8` ("Adds the
  SD_BuckEulerColumn regression case") via an `r-test` submodule bump. The
  `reg_tests/r-test` pointer in this branch moved from `dfb039d20` to
  `1aa404870` (confirmed: `git diff 12fa3fc67 f/subdyn-buckling --
  reg_tests/r-test`). The r-test branch's own commits are not inspectable
  from this clone.
- No test platform (OS/compiler) is recorded in any commit message.

#### Caveats and open items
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

#### Commits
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

#### References
- `docs/source/user/subdyn/input_files.rst`, `output_files.rst`, `theory.rst`,
  `appendixD.rst`, `docs/source/user/api_change.rst` (in branch)
- Related branch: `f/subdyn-buckling-pre-rebase-20261111` (pre-rebase backup)
- Related branch: `f/subdyn-global-buckling` (older, separate fork branch —
  not inspected, see Caveats)
- `reg_tests/r-test` submodule bump to `1aa404870` (new SD_BuckEulerColumn case)

## Group: Unsteady aerodynamics

### `f/ua-verification`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/ua-verification` |
| Tip SHA | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25; tip equals base — see Caveats) |
| Commits on top of base | 0 |
| Last commit | 2026-06-25 |
| Files changed | None — branch tip is an ancestor of `upstream/dev`, not a divergent commit |
| Related PR / issue | None |
| Status | Research audit — findings recorded outside the git history, not as commits on this branch |

#### Goal
The branch marks the starting point for an UnsteadyAero (UA) verification study: an equation-by-equation
audit of UA models (`UA_Mod` 2-8) against the publications that define them. The goal is to confirm the
code matches theory and to find latent bugs before further UA work.

#### Approach
- `git log` shows the branch tip, `f5a01662c`, sits on `upstream/dev` with no additional commits. The audit
  itself produced no code changes on this branch; it was carried out as a review exercise against the
  checked-out source at that commit.
- The follow-on UA-DLL work (`f/ua-dll`, `f/ua-dll-modellib`) branches from this same commit, so this SHA is
  the shared ancestor for the whole UA branch family.

#### Results
Not recorded in git (no diff to cite). Per the local study note for this session (auto-memory
note `ua-verification-study`, not part of the git history and not independently verifiable from this repo):
- One confirmed bug, labelled B1, in the González `Cn_q_circ` term (only when `UAMod=2` and
  `ShedEffect=true`): a missing `Cn_alpha/2` factor.
- Three documentation errors identified where the code was judged correct and the docs wrong (Beddoes-Vertol
  (BV) `delta` formula, BV `Cl_dyn` missing factor, and a report equation typo).
- A stability-bound finding for the RK4 integrator (`IntegrationMethod` 4/5), and a note that the Øye time
  constant default differs from the documented recommendation.

#### Testing
Not recorded. No test runs, driver cases, or gate results are present in this branch's git history.

#### Caveats and open items
- This branch carries **no unique commits**. `git merge-base f/ua-verification upstream/dev` returns the
  branch tip itself, and `git merge-base --is-ancestor` confirms the tip is already in `upstream/dev`'s
  history. A reviewer checking out this branch sees plain upstream `dev` as of 2026-06-25, not a diff.
- All audit findings therefore live outside this branch, in local working notes, not in this
  repository. They are not verifiable from the fork alone. Readers who need the findings should ask the
  branch owner for the audit report rather than expect it in `git log`/`git diff`.
- This branch is the common ancestor point for `f/ua-dll` and `f/ua-dll-modellib` (see below). It functions
  as a bookmark/starting commit for that follow-on work rather than as a deliverable itself.

#### Commits
No commits beyond the merge-base with `upstream/dev`.

#### References
- Related branches: `f/ua-dll` (built on this commit), `f/ua-dll-modellib` (built on `f/ua-dll`).

---

### `f/ua-dll-modellib`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/ua-dll-modellib` |
| Tip SHA | `c7be56e89302b0009d5b4defcc18297d91bfb1f9` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 32 (17 inherited from `f/ua-dll` + 15 added on this branch) |
| Last commit | 2026-07-21 |
| Files changed | 41 files changed, 6855 insertions(+), 77 deletions(-) |
| Related PR / issue | None |
| Status | Feature complete, all regression gates passing; not yet opened as a pull request |

#### Goal
Adds `UA_Mod=9`, a C-ABI (application binary interface) user-pluggable interface for the UnsteadyAero (UA)
closure model in AeroDyn. A user can then supply their own UA model as a shared library (DLL), instead
of using a built-in model. This branch extends the base interface (built on `f/ua-dll`). It adds a model
library of reference DLL implementations covering the other built-in UA models, plus an equivalence study.

#### Approach
- Core DLL binding lives in `modules/aerodyn/src` (10 files changed): a `UA_Dll` module handling load,
  init, update, output, pack/unpack (checkpoint/restart), and end; registry support for `B1Ki`/`C_PTR` field
  types (`modules/openfast-registry/src`); and routing of `UpdateStates`/`CalcOutput`/`End` through the DLL
  path for `UA_Mod=9`.
- `NWTC_MAX_DLL_PROC` raised from 5 to 8 in `modules/nwtc-library/src` to make room for the UA DLL's ABI
  symbol set.
- Four new reference C DLLs, each porting one existing built-in UA model to the DLL interface, under
  `modules/aerodyn/examples/`: `ua_dll_hgm` (HGM, `UA_Mod=4`), `ua_dll_oye` (Øye, `UA_Mod=6`), `ua_dll_bv`
  (Beddoes-Vertol, `UA_Mod=7`), `ua_dll_hgmv` (`UA_Mod=5`), `ua_dll_hgmv360` (`UA_Mod=8`, partial — see
  Caveats). They share a `ua_dll_common` helper (parameter-file parsing, RK4, separation-table pipeline).
- Input-file support for `UADLLFileName`/`UADLLParamFile`. `FVW` + `UA_Mod=9` is rejected as fatal (not
  supported together).
- Documentation added in `docs/source/user/aerodyn/`: a new `ua_dll_api.rst` (709 lines, ABI reference) plus
  updates to `index.rst`, `input.rst`, and `theory_ua.rst` (including Beddoes-Vertol doc-equation fixes
  carried over from the verification audit).
- Regression support added in `reg_tests/` (`CMakeLists.txt`, `CTestList.cmake`, a new
  `compare_ua_dll.py` comparison script) and an `r-test` submodule pointer bump to
  `77b2e6c` (`v5.0.0-27-g77b2e6c`).

#### Results
Per commit messages and the branch's own fix-wave commits (`88d9e87fd`..`c7be56e89`, 7 commits, all present
in `git log`):
- `UACutout` blend logic applied to `UA_Mod=9` outputs (commit `88d9e87fd`).
- `UA_ReInit` for the DLL path restores a pristine post-init state blob rather than a bare restart
  (`8eeca1062`).
- ABI symbols exported on Windows/ELF for all 5 example DLLs (`e4e33314e`).
- Pack-size validation and context teardown added on failed restart unpack (`fe70992a1`).
- Example parser hardened for multi-pair lines and strict number validation (`15fbda2ba`).
- Pointer-lifetime contract for the DLL init header documented. A generated-copy ownership pattern is noted
  as inherited from an existing ServoDyn precedent rather than fixed (`c7be56e89`, final commit).
- A separate fix, reproducing a pre-existing whole-array `alpha_dot` quirk in the Beddoes-Vertol DLL to match
  built-in behavior, is recorded in commit `50c13f133`.

#### Testing
Git history does not contain test-run output directly (gates are run outside the repository), but the local
auto-memory note for this branch (`ua-dll-branch`, not part of this git history) reports:
- Driver sweep: 14/15 passing (one documented failure attributed to a frozen reference `hgm_dll.c`
  deep-stall gap, not the DLL interface itself).
- `ctest`: 5/5 passing.
- Acceptance checks described as bit-identical Cl/Cm between the DLL path and the corresponding built-in UA
  model, for the Øye, Beddoes-Vertol, and HGMV examples. HGMV360 (`UA_Mod=8`) is noted as only partially
  validated because the built-in model it mirrors is gated off upstream.
These test claims are not independently verifiable from git alone; cite the note, not git, for them.

#### Caveats and open items
- **Branch lineage:** `f/ua-dll-modellib` is built directly on top of `f/ua-dll` (`git merge-base
  --is-ancestor f/ua-dll f/ua-dll-modellib` confirms ancestry). It carries all 17 of `f/ua-dll`'s commits plus
  15 of its own. `f/ua-dll` itself (tip `2e006a33e6c5bdd5470631da241d2b21761b3753`) implements the core
  `UA_Mod=9` interface and is pushed to the fork as its own branch; `f/ua-dll-modellib` is the superset that
  adds the reference model library and equivalence study.
- `UA_Mod=8` (HGMV360) support is explicitly partial. The branch's own commit message for `08130bd10` and
  the test registration pattern show it is not wired into `ctest`, because the built-in model it should match
  is hard-gated upstream as "not implemented for this version."
- No pull request or GitHub issue has been opened for this branch or for `f/ua-dll`. A companion fix,
  `fix/ua-driver-initinp-dt`, exists on the fork (not covered by this section) as a candidate standalone
  driver-level fix split out of this work.
- Pushed to the fork on 2026-12-04; earlier local workspace status notes (2026-08-24) record a decision to
  keep this branch local and unpushed.
- A related finding surfaced by this work — a whole-array `xd%alpha_dot` clobber in the built-in
  Beddoes-Vertol code — is reproduced deliberately in the DLL port (commit `50c13f133`) but is a pre-existing
  upstream issue, not something this branch fixes in the built-in code path.

#### Commits
| SHA | Subject |
|---|---|
| `8613636fe` | refactor(nwtc): raise NWTC_MAX_DLL_PROC 5->8 for UA DLL interface |
| `44c863017` | feat(aerodyn): add UA user-DLL C ABI header (UA_Mod=9) |
| `f5889ac9e` | feat(registry): support B1Ki and C_PTR field types |
| `0645e3d58` | feat(aerodyn): registry fields for UA DLL (handle, ctx, blob, input file entries) |
| `836318bbd` | feat(aerodyn): UA_Dll binding module (load, init, update, output, pack/unpack, end) |
| `9a941c0b2` | feat(aerodyn): reference HGM UA DLL example (C, self-contained) |
| `da4bd0396` | fix(aerodyn): HGM DLL steady-state init + output purity + init hardening |
| `b3c7a39a4` | feat(aerodyn): accept UA_Mod=9, load+init user DLL in UA_Init |
| `d50cb637d` | feat(aerodyn): route UpdateStates/CalcOutput/End through UA DLL for UA_Mod=9 |
| `cf2e2acf5` | fix(aerodyn): use Fatal() cleanup idiom for UA_Mod=9 FVW rejection |
| `8277b472a` | feat(aerodyn): input-file entries UADLLFileName/UADLLParamFile (UA_Mod=9) |
| `42b24806c` | fix(aerodyn): correct UA DLL input docs order + parse-idiom consistency |
| `5680227ad` | test(aerodyn): UA DLL acceptance case — reference HGM DLL vs built-in UA_Mod=4 |
| `a129d9d47` | feat(aerodyn): exact UA DLL state restore across checkpoint/restart |
| `09da07538` | test(aerodyn): register ua_dll_hgm module test; bump r-test |
| `1d5d40ce1` | docs(aerodyn): UA DLL API reference, ML packaging guidance, BV doc-equation fixes |
| `2e006a33e` | fix(aerodyn): final-review fixes — pack contract, multi-table guard, Windows staging, doc/robustness polish |
| `99c589a7c` | feat(aerodyn): Oye UA DLL example + shared example helpers (UA_Mod=6 port) |
| `d8a65978d` | fix(aerodyn): portable tokenizer + order-independent UA DLL param parser |
| `4c3bae3d9` | feat(aerodyn): Boeing-Vertol UA DLL example (UA_Mod=7 port) |
| `50c13f133` | fix(aerodyn): reproduce builtin whole-array alpha_dot quirk in BV DLL |
| `0c45a70d3` | feat(aerodyn): HGMV UA DLL example (UA_Mod=5 port) |
| `08130bd10` | feat(aerodyn): HGMV360 UA DLL example (UA_Mod=8 port; partial validation) |
| `9cf1bdc23` | test(aerodyn): negative test -- UA_Mod=9 rejected under OLAF |
| `93fe19950` | fix(aerodyn): complete 3-stage Cl separation-table pipeline (deep-stall fidelity) |
| `88d9e87fd` | fix(aerodyn): apply UACutout blend to UA_Mod=9 outputs (adversarial-review HIGH) |
| `8eeca1062` | fix(aerodyn): UA_ReInit resets UA_Mod=9 DLL state via pristine post-init blob (adversarial-review HIGH) |
| `b6e740b3b` | fix(aerodyn): UA DLL examples round-trip the initialized flag in pack blobs |
| `e4e33314e` | fix(aerodyn): export UA DLL ABI symbols on Windows/ELF (adversarial-review HIGH) |
| `fe70992a1` | fix(aerodyn): validate UA DLL pack sizes; tear down ctx on failed restart unpack |
| `15fbda2ba` | fix(aerodyn): UA DLL example parser — multi-pair lines + strict number validation |
| `c7be56e89` | docs(aerodyn): UA DLL init-pointer lifetime in header; document generated-copy ownership hazard |

#### References
- Added in-branch: `docs/source/user/aerodyn/ua_dll_api.rst` (ABI reference).
- Related branch: `f/ua-dll` (base of this branch, core `UA_Mod=9` interface).
- Related branch: `f/ua-verification` (shared ancestor commit, equation audit that fed the doc fixes in
  this branch's commits `1d5d40ce1` and `50c13f133`).
- Related branch on the fork (not documented in this section): `fix/ua-driver-initinp-dt`, a standalone
  driver-level fix candidate split out of this UA-DLL work.

## Group: Input and I/O

### `f/yaml-input-v2`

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

#### Goal
A first YAML branch (now `f/yaml-input`, superseded) added 32,364 lines, 16,272 of them
in 30 hand-written `*_Yaml.f90` readers that mirror the text readers one for one. In one
month, three upstream input changes had to be mirrored by hand in that duplicate set. This
branch is a design-only redesign. It makes the existing text parse layer format-aware,
instead of writing a parallel YAML reader per module. A parameter then becomes readable
in YAML the day its `ParseVar` line exists in the text reader. No source code lands in
this branch; it holds only the specification and its reviews.

#### Approach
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

#### Results
Design only — no code to measure. The brief estimates the YAML feature itself (PR 4) at
about 9,400 lines (about 5,200 Fortran, about 900 Python harness, about 2,000 tests, about
1,200 docs), versus 32,364 lines for the superseded v1 branch (source: `docs/yaml-v2-pr-breakdown.md`, a workspace document not in-branch).

#### Testing
Not applicable — the branch contains only design documents, no code or tests.

#### Caveats and open items
- The older `f/yaml-input` (v1, 30 hand-written `*_Yaml.f90` readers) is superseded and will
  not be opened as a PR. It was not pushed in its current local state (local notes).
- This branch (v2) is a specification awaiting lead-developer sign-off. No implementation
  work (spikes M0/Y1 or PR 1 onward) has started per the local brief.
- The brief recommends a native 2,500-line YAML parser over a C library dependency, for
  licence terms, `file:line` provenance, and `!include` support. This is flagged as a
  decision the leads still need to make.
- MoorDyn is explicitly out of scope for native YAML in this design (its reader is a custom
  two-pass walker). It is referenced by path from a YAML `.fst`.

#### Commits
| SHA | Subject |
|---|---|
| `51cd3a771` | docs: YAML input v2 design spec (arena-materialized parse layer), rev 5 |
| `e7665b64f` | docs(yaml-v2 spec): developer internals page as PR deliverable; glossary; line breakdown |
| `2d7424bfb` | docs(yaml-v2): archive Codex architectural second opinion (simplification) |
| `02a1219dc` | docs(yaml-v2 spec): rev 6 — modernize all readers first, NWTC_InputSource boundary, named cuts |
| `481d381f8` | docs(yaml-v2 spec): rev 6 consistency edits; Y1 spike moved before M1 so modernization is only spent on a proven mechanism |

#### References
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-design.md` (spec, rev 6)
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-review-r1.md` through `r4.md`
- In-branch: `docs/superpowers/specs/2026-09-15-yaml-input-v2-codex-architecture-opinion.md`
- Local brief: `docs/yaml-v2-pr-breakdown.md` (PR sequence brief for lead developers)
- Related branch: `f/yaml-input` (v1, superseded, not to be opened as a PR)

---

### `f/openfast-io-split`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/openfast-io-split` |
| Tip SHA | `516e42de1b9ac1424e1473486888c3e832edeaca` |
| Base | `1991c9c4dc7be2f01337bf8424e01b5b922fb94e` (`upstream/dev` merge-base, 2026-11-18; also an ancestor of `upstream/rc-5.0.1`, 17 commits behind that branch's tip) |
| Commits on top of base | 7 |
| Last commit | 2026-11-25 |
| Files changed | 38 files changed, 8644 insertions(+), 6269 deletions(-) |
| Related PR / issue | None opened for this branch. It supersedes draft PR #3384 (source: in-branch `docs/openfast-io-split-PR_DESCRIPTION.md`: "Supersedes #3384"). Branch history shows no shared recent ancestor with PR #3384's head (`openfast_io_arch`): their merge-base is 371 commits back, near `upstream/main`, so this is a from-scratch restart, not a rebase of #3384. |
| Status | Ready for review — one PR, not yet opened |

#### Goal
`openfast_io`'s `FAST_reader.py` and `FAST_writer.py` held every OpenFAST module's read and
write code in two large files. This branch splits that code into one file per module. It
also fixes bugs, found along the way, that hung or broke reads and writes on real r-test
decks. It replaces an earlier, more invasive rewrite (PR #3384) that a review found
"over-built and under-verified" (local notes; not a git-sourced fact).

#### Approach
- Move-only split: reader and writer method bodies move into `openfast_io/io/<module>.py`
  (one file per OpenFAST module, e.g. `elastodyn.py`, `hydrodyn.py`, `moordyn.py`), with new
  `parsing.py` for shared line-parsing helpers. `InputReader_OpenFAST` and
  `InputWriter_OpenFAST` keep every original method name and signature and delegate to the
  moved functions (`d110def19`).
- Two-stage move: `222d06519` first binds `self.fst_vt` and path attributes to local names
  inside each method (no behaviour change). `d110def19` then moves the bodies out with one
  indent level removed, so the diff is close to a pure move (commit message, `d110def19`).
- One documented API change: a subclass override of a nested reader/writer (e.g.
  `read_ElastoDynBlade`) is no longer called by its parent method, because calls between
  moved functions no longer go through `self`. Calls from `execute` are unaffected
  (`d110def19` commit message).
- Five follow-on bug-fix commits, each with a regression test built from an r-test fixture:
  - `bb75055db` — WaterKin round trip: a reader/writer key mismatch (`current_Z_type` vs
    `current_Z_Type`) and a missing newline after each `CurrentMod=1` table row.
  - `2c916c0bc` — MoorDyn/NonLinearEA/AeroDyn-polar readers hung at end of file: a string
    slice comparison that was never false, and `readline_filterComments` that never
    returned at EOF.
  - `9420f0247` — three r-test glue-code decks fixed: `LinTimes` array over-read into
    comment text, a blank line misread as a HydroDyn section separator, and MoorDyn
    `WaterKin=SEASTATE` / `Rod_ID` type bugs.
  - `6ee0a8da0` — OutList and ExtPtfm readers hung at missing `END`; now raise "Premature
    EOF", matching OpenFAST's own `NWTC_IO` behaviour.
  - `516e42de1` — declares `pyyaml` as a dependency (it was imported but undeclared) and
    fixes `test_DLLs_exist` to honour `--build_dir` and fail via `pytest.fail` instead of
    `sys.exit(1)`.
- Module-driver (standalone) input files are explicitly deferred to a separate follow-up PR
  (`docs/openfast-io-split-PR_DESCRIPTION.md`).

#### Results
From the in-branch PR description (`docs/openfast-io-split-PR_DESCRIPTION.md`):
- 77 r-test glue-code decks (r-test pinned at the commit `rc-5.0.1` references): read/write
  output identical to `rc-5.0.1`, except the 3 decks the fix commits intentionally change.
- API signatures: 0 differences from the pre-split classes.
- pytest: 37 pass / 6 fail — the same pass/fail split as `rc-5.0.1`. The 6 failures are
  environment issues, and the last commit (`516e42de1`) fixes one of them
  (`test_DLLs_exist`).
- 22 new unit tests added, none needing an OpenFAST binary.

#### Testing
- Move commit (`d110def19`) checked against the unmodified package on 77 r-test glue-code
  decks: `fst_vt` dictionaries, written files (byte for byte), and `FAST_InputFileOut` are
  identical. Decks that already failed to read/write fail identically (commit message).
- Each of the five fix commits ships a regression test that fails before the fix and passes
  after it, built from an r-test or hand-built fixture (commit messages for `bb75055db`,
  `2c916c0bc`, `9420f0247`, `6ee0a8da0`).
- `516e42de1` adds a test that checks both the DISCON-DLL-present and DISCON-DLL-missing
  cases for `test_DLLs_exist` (commit message).
- Platform: not recorded in the branch; the PR description does not state OS.

#### Caveats and open items
- Not fixed, by design (`9420f0247` commit message and PR description): multi-rotor decks
  (`NRotors > 1`, not supported by `openfast_io`); two "Fake5MW" decks whose UA polar format
  needs a per-`UAMod` field list; no AeroMap mode in `openfast_io`; one r-test deck
  (`5MW_OC3Mnpl_Sld_REDWIN`) is missing a required ElastoDyn line, called out as a fault in
  the r-test deck, not in this branch.
- Standalone module-driver input files (10 drivers, ported separately to branch
  `openfast_io_arch`) are deferred to a follow-up PR; this branch adds no driver support.
- Related branch `oak/openfast-io-dev-773725f` exists on the fork remote. It is not described
  by any commit message or doc read for this task — "Not recorded" on its relationship to
  this branch.
- The PR description checklist includes an open box, "r-test branch merging required"
  (`docs/openfast-io-split-PR_DESCRIPTION.md`). An r-test-side companion may still be needed;
  this is not resolved in this branch's commits.

#### Commits
| SHA | Subject |
|---|---|
| `222d06519` | openfast_io: bind fst_vt and path attributes to locals in reader/writer methods |
| `d110def19` | openfast_io: move reader/writer method bodies into per-module files |
| `bb75055db` | openfast_io: fix WaterKin read/write round trip |
| `2c916c0bc` | openfast_io: stop MoorDyn, NonLinearEA and polar readers hanging at end of file |
| `9420f0247` | openfast_io: fix read/write failures found by the r-test glue-code decks |
| `6ee0a8da0` | openfast_io: stop OutList and ExtPtfm readers hanging at end of file |
| `516e42de1` | openfast_io: declare pyyaml, and make test_DLLs_exist honour --build_dir |

#### References
- In-branch: `docs/openfast-io-split-PR_DESCRIPTION.md`
- Local review docs: `docs/openfast-io-split-review-guide-2026-11-25.html`, `docs/openfast-io-split-review-aid-2026-11-20.html`
- Related PR: #3384 on `OpenFAST/openfast`, head branch `openfast_io_arch`. This branch's
  stated purpose is to supersede it (`docs/openfast-io-split-PR_DESCRIPTION.md`); the two
  branches do not share recent commit history.

## Group: Architecture studies

### `arch/application-exploration`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:arch/application-exploration` |
| Tip SHA | `5ddec4d235247dd5bbd688820363ca8557663b6c` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 2 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 564 insertions(+)` (new file `docs/dev/application-space-exploration.md`) |
| Related PR / issue | None |
| Status | Research report — not for merge |

#### Goal
The report asks what else a generalized OpenFAST could simulate. "Generalized" means variable module instances, user-defined coupling topology, and optional structural solvers. It builds a catalog of candidate applications outside wind turbines, and it finds the recurring capability gaps that block them.

#### Approach
- Desk study against the OpenFAST source tree (`OpenFAST/openfast` `main` at commit `2895884d2`, examined 2026-07-10). No code changes, no runs.
- Grounds the exercise in two source-verified facts. The coupling substrate (`MV_AddModule`, `FAST_InitMappings`, `TransferMesh`) is already generic. The remaining rigidity sits in three hand-maintained sites: named `FAST_TurbineType` fields, the 20 `InitMappings_*` rule builders, and the `Comp*` flag ladders.
- Builds a 30-item candidate application catalog across energy, marine, civil, aerospace, and transport. Each item gets a fit grade: A = mostly existing modules, B = existing modules plus one modification, C = needs a genuinely new capability class.
- Maps modules against 9 promising candidates, including guyed masts, transmission lines, aquaculture, floating solar, a hybrid floating-wind-plus-wave-energy system, kites, bridges, drones, and towed arrays. It then inverts the analysis into 9 recurring gaps, glossed G1 through G9. G1 is multi-instance of a module. G2 is user-defined coupling topology. G3 is a free-flight or underway vehicle frame with trim. G4 is motion-dependent bluff-body aero or hydro. G5 is contact and joints. G6 is membrane, net, or fabric structures. G7 is a generic power-take-off (PTO) or actuator element. G8 is a static equilibrium or trim solve. G9 is plate, shell, or solid structures.
- Produces two ranked shortlists: "least modification" (A1–A5) and "architecture stress" (B1–B5). It also adds a counterfactual §6 scenario: singletons lifted, plus a multibody dynamics (MBD) module added. It then re-scores the whole gap map and shortlist under that assumption.

#### Results
- Finding: G1 (multi-instance) and G2 (user topology) are not physics gaps. They are exactly the three hand-maintained rigidity sites identified from source. The solver and mesh-transfer layers underneath are already instance-aware and topology-agnostic (`docs/dev/application-space-exploration.md` §4, as read via `git show`).
- G3 (vehicle frame/trim) is scored as the highest-value missing module class. It blocks 10 of 30 catalog candidates, including ships, kites, drones, and towed systems.
- G4 (motion-dependent bluff-body aero) is scored as the highest-value missing *load* module. It blocks 9 candidates. The report says it needs no architectural change, just a new module in the existing pattern.
- Under the §6 counterfactual (singletons lifted + an MBD module), the two shortlists "largely merge." A hybrid floating-wind plus wave-energy converter becomes the top near-term build. Floating solar and multi-rotor eVTOL move up. Long-span bridges and wind-assisted ships do not move. Their blockers, G4 and the earth-fixed environment frame, are untouched by adding an MBD module.
- Author's self-assessed confidence: "high confidence for the mapping/solver claim, verified in source; medium for 'no hidden singleton assumptions elsewhere' — only a prototype would flush those out" (§4 reading note).

#### Testing
- No code was built, run, or tested. All claims rest on reading the pinned OpenFAST source tree (Registry files, `.f90` source) and user documentation. The report calls this "desk analysis" and states that "none has been assembled or run" (§7, Honest uncertainties).
- Cross-check gap: the report could not find the companion "Track 1" composability report at authoring time. So its architecture claims were not cross-checked against that study when first written. The composability study, authored the same day on branch `arch/composability-study`, later confirms the G1/G2 "registry-not-solver" framing and adds further blockers it had not weighted (see that branch's §8/§10).

#### Caveats and open items
- Status is explicitly "brainstorm / speculative." Every module map is a hypothesis, not a design.
- The G1/G2 "registry-not-solver" claim rests on the ModVar-era (post-rework) source in this tree. Older OpenFAST release branches do not have this substrate.
- Programmatic-interest claims (DOE/NASA/DOT sponsor fit) are stated as unverified impressions.
- The report records its own falsifier. If a prototype of a second instance of a singleton module (e.g. a second HydroDyn) hits singleton assumptions below the glue layer, that would demote the central finding to "solver rework required after all."
- Related branches: `arch/composability-study` (the architecture ground-truth report this document initially lacked, and later references as confirming/extending its gap analysis); `feat/multibody-phase0` (Phase 0 feasibility study that follows on from this document's §6 scenario).
- Pushed to the fork on 2026-12-04; earlier local notes (RUNNING_LIST.md and auto-memory) record it as unpushed as of the report date.

#### Commits
| SHA | Subject |
|---|---|
| `3300a51d6` | docs: application-space exploration for a generalized module architecture |
| `5ddec4d23` | docs: add scenario section — singletons lifted + multibody module |

#### References
- `docs/dev/application-space-exploration.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (architecture ground truth, roadblock register R1–R9).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (Phase 0 feasibility study building on this document's §6 scenario).
- Local workspace record: `RUNNING_LIST.md` row 5.

---

### `arch/composability-study`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:arch/composability-study` |
| Tip SHA | `d35bf2950e13d402da6c0fd4c601352282e30c40` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 1 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 683 insertions(+)` (new file `docs/dev/composability-study.md`) |
| Related PR / issue | None |
| Status | Research report — not for merge |

#### Goal
This is the "Track 1" composability report referenced by `arch/application-exploration`. It sets architecture ground truth for the current OpenFAST glue code. The question: how far does it permit general module composition, arbitrary instance counts, and user-defined coupling topology, and where does it resist? The answer is a ranked roadblock register.

#### Approach
- Desk study of `OpenFAST/openfast` `main` at merge commit `2895884d2` (PR #3260 from `dev`), examined 2026-07-10. No code changes or refactoring are proposed. Load-bearing claims were re-verified verbatim against source by the report's own author (§12 lists the specific verifications, e.g. zero `z_op`/`%z(` references in `FAST_Solver.f90`, grep-verified).
- Maps the legacy Jonkman/Sprague glue vocabulary onto the current "generalized glue." The legacy terms are Option 1, Option 2, `Transfer_ED_to_HD`, and tight coupling (TC). The current machinery is a module-variable (ModVar) registry (`MV_AddModule`, `ModVar.f90`), a generic mapping engine (`FAST_InitMappings`/`TransferMesh`, `FAST_Mapping.f90`), and a generalized-α tight-coupling solver (`FAST_Solver.f90`).
- Walks the architecture by question. Q1 covers module registry/instantiation (§3). Q2 covers coupling topology (§4). Q3 covers ElastoDyn (ED) centrality (§5). Q4 covers state/solver assumptions (§6). Q5 covers in-tree and ecosystem precedents (§7).
- Produces a ranked roadblock register, glossed R1 through R9. R1 is ED platform-reference monopoly. R2 is tight-coupling state-form rigidity. R3 is mandatory turbine shape. R4 is hardcoded connection rules. R5 is named singleton slots. R6 is solver-group/schedule hardcoding. R7 is turbine-vocabulary scalar couplings. R8 is per-module dispatch ladders. R9 is unverified module-internal instance safety. Each entry is classed as interface-design, registry/front-end, or solver work.
- §9 gives a "what a minimal generalization would touch" inventory at file/line level, without proposing a design. §10 checks the code against the framework's own published generality claims. §11 lists open questions for module owners.

#### Results
- Core finding: "the split is clean: execution is generic, topology is hardcoded" (Executive summary item 2). The mapping engine, mesh-transfer primitives, solver loops, and Jacobian assembly would honor an arbitrary connection graph unchanged. But which connections, instances, and solver-group memberships exist are literals in a small number of hand-maintained sites.
- ElastoDyn is assessed as a genuine architectural roadblock, not a convention. `CompElast` has no "None" option. ED's `PlatformPtMesh` is the sole motion-boundary/load-summation node even when SubDyn is present, verified: `ED_y_PlatformPtMesh → SD_u_TPMesh`, `FAST_Mapping.f90:1957-1962`. About 40 turbine-shaped scalar signals flow through ED. The tight-coupling loop contains ED-specific state surgery.
- Tight coupling (TC) is a closed whitelist {ED, BD, SD, ExtPtfm}. The solver assumes second-order displacement/velocity state pairs only, and silently drops any other derivative order (`TransferXtoQ`/`TransferQtoX`, `FAST_Solver.f90:2183-2215`, verified verbatim). Constraint states (z) never enter the glue solve; zero references, grep-verified. Only 12 of 20 modules implement the four Jacobian routines needed for TC/linearization.
- Multi-instance is "further along than commonly assumed." Current `main` supports N rotors per turbine (`NRotors`, `FAST_Subs.f90:2856`): N complete ElastoDyn+AeroDyn+ServoDyn stacks on one mandatory SubDyn, plus BeamDyn per blade and IceDyn per leg (up to 4). This capability is applied selectively, not generally.
- Net verdict: generalizing composition is mostly a registry/front-end problem, layered on an already-generic numerical substrate. The exception is the tight-coupling tier (R2) and the ED hub role (R1/R3/half of R7), where real interface and solver design work exists. This confirms and sharpens the companion `arch/application-exploration` document's G1/G2 framing. It adds R1, R2, and R7 as blockers that document had not weighted.

#### Testing
- No code changes, no runs, no dynamic analysis. "Everything here is static source reading" (§12). All findings are source citations (file:line) to the pinned commit. A subset of load-bearing claims was explicitly re-verified verbatim by the report's author, listed in §12, for example the `iModTC/iModOpt1/iModOpt2/iModPost` pack lists, `CompElast` fatal validation, the `MV_AddModule` dt-divisor check, and the 20 `InitMappings_*` definitions by grep count.
- Multi-rotor (`NRotors > 1`) runtime maturity is explicitly flagged as unestablished: "no run was performed and the r-test submodule is absent from this worktree" (§12).

#### Caveats and open items
- Status: "findings only." No code changes or refactoring proposals are made. §9 describes what would be touched, not how to change it.
- Open question flagged for NLR module owners: is tight-coupling (`ModCoupling` tight mode) release-supported, default, or experimental in the 5.x line? This is unresolved in this report (§11 item 3).
- R9 (module-internal instance safety — static DLL state, `SAVE`d module state, output-channel namespace collisions) is explicitly unaudited beyond interface-shape inference. The report calls this the item most likely to overturn its "registry-not-solver" verdict if a prototype hits it.
- Related/dependent branches: `arch/application-exploration` (companion document whose G1/G2 gap framing this study cross-checks and extends); `feat/multibody-phase0` (treats this report's roadblock register R1–R9 as ground truth for a Phase 0 feasibility decision).
- Pushed to the fork on 2026-12-04; earlier local notes (RUNNING_LIST.md and auto-memory) record it as unpushed at report time.

#### Commits
| SHA | Subject |
|---|---|
| `d35bf2950` | docs: composability study — glue-code architecture map and roadblock register |

#### References
- `docs/dev/composability-study.md` (this branch, the report itself).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (companion gap-analysis document; this study supplies the architecture ground truth it was missing).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (consumes this report's R1–R9 roadblock register as an input).
- Local workspace record: `RUNNING_LIST.md` row 6.

---

### `feat/multibody-phase0`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:feat/multibody-phase0` |
| Tip SHA | `988a4c0b4123f85d07afe04b9468d13f5fe49ab5` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 1 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 566 insertions(+)` (new file `docs/dev/multibody-phase0.md`) |
| Related PR / issue | None |
| Status | Research report — Phase 1 implementation gated on direction decision |

#### Goal
This is a Phase 0 feasibility study on general multibody dynamics (MBD) for OpenFAST. It compares two remedies: coupling Project Chrono in as an optional structural module (Option A), versus multiple coupled SubDyn instances welded together (Option B). Both options are scored against the roadblock register from `arch/composability-study`. The report recommends a Phase 1 scope.

#### Approach
- Desk study only, cut from the same pinned commit (`2895884d2`) as the composability study. All file citations across the two reports refer to one tree. The report treats that report's roadblock register (R1–R9) as ground truth.
- Scores Option A (Chrono as an in-glue module) against R1–R9. It finds Option A is tight-coupling-inadmissible (R2), because Chrono owns its own implicit integrator and constraint solver with no glue-compatible state form. It traces three viable Fortran/C++ interop mechanisms already in-tree: Registry `-ccode` BIND(C) types, runtime `dlopen` shims as used by `BladedInterface.f90`, and CMake `option()` gating. Chrono itself has no stable C API, so the hand-written C shim becomes the maintenance burden.
- Scores Option B (N coupled SubDyn instances) against the same register. It audits SubDyn source directly (`SubDyn.f90`, `SD_FEM.f90`, `SubDyn_Registry.txt`) and finds it has no mutable module-level `SAVE`/`COMMON` state. SubDyn already implements all four Jacobian routines needed for tight coupling. An inter-instance "weld" via the existing mesh-mapping helpers would be wiring-only, solved implicitly inside the monolithic tight-coupling Newton solve, with no loose-coupling stability limit at the joint.
- Identifies the key limitation of Option B. SubDyn's internal joints (pin/universal/ball) are enforced by a constant elimination matrix, built once at init from undeflected geometry, so only small relative rotations are supported. Also, no per-DOF/per-axis transfer mask exists anywhere in the mesh-mapping layer, so inter-instance joints can only transfer full 6-DOF motion today.
- Produces a side-by-side table (§4), a validation strategy per option (§5), and a recommendation (§6) with a proposed Phase 1 scope for Option B (§7).

#### Results
- Recommendation: "both-for-different-regimes, B first." Phase 1 implements two welded SubDyn instances under tight coupling. In parallel, the report recommends adding a SubDyn C-binding, the one major OpenFAST module currently without one, to serve the Chrono-external composition pattern already used by HydroChrono/WEC-Sim/QBlade. It recommends deferring Chrono-as-in-glue-module until a contact/large-articulation application needs it, and either the corrector re-entrancy question or the inter-instance joint design is resolved.
- Finding: neither option displaces ElastoDyn, or resolves R1 (platform-frame monopoly) or R3 (mandatory turbine shape). Both options attach below ED's platform mesh, exactly as SubDyn does today.
- Finding: Option B is "substantially closer than assumed." It is verified in source to have genuine rigid-body continuous states (`qR`, `qRdot`) plus Craig-Bampton elasticity, all four Jacobian routines, and no re-entrancy hazard, a clean `SAVE`/`COMMON` audit of `modules/subdyn/src`.
- Finding: Option A as an in-glue module is "loose-only and re-entrancy-hazardous." Chrono enters only as a loose (Option-2) module. This surrenders the stiff-coupling robustness (joints/contact/PTOs) that motivates using a multibody engine in the first place. The report cites HydroChrono's authors reporting the same loose-coupling pain.
- Proposed Phase 1 scope (Option B): lift the R5 (named singleton slot) restriction for SubDyn, following the BeamDyn-per-blade/IceDyn-per-leg precedent. Add one new weld-only mapping arm. Run under tight coupling. Validate via split-superelement parity against a monolithic SubDyn model, plus the existing regression suite. The scope explicitly excludes non-rigid inter-instance joints, HydroDyn/mooring attachment to secondary instances, and multi-instance linearization.

#### Testing
- No code changes, no runs; explicitly "Desk study, no code changes, no runs" (§1, Method). Evidence is from directed source surveys, a focused glue-code coupling-path trace, and web research on Chrono/HydroChrono (cited with URLs/DOIs in the References section).
- §8 (Verification notes) lists specific claims the report's author re-verified verbatim against the pinned worktree, beyond what the composability study already verified. Examples: the `JointElimination`/`DirectElimination` matrix definitions and their single init-time call site; SubDyn's instance-1 `MV_AddModule` call; and an explicit "refutation attempt" on the implicit-coupling claim via `SetVarSolveFlags` — result: "attempt failed, claim confirmed."
- §8 also records disconfirming searches performed, and their results. No `SAVE`/`COMMON` hits were found in SubDyn source beyond two never-written validation arrays. No per-DOF/axis mask was found anywhere in the mesh-mapping layer. No stable Chrono C API was found. No prior Chrono-inside-OpenFAST coupling was found in the literature search.
- Validation anchors are named for a future Phase 1, but not yet run: `5MW_OC4Jckt_DLL_WTurb_WavesIrr_MGrowth`, `5MW_OC3Mnpl_*`, the SubDyn driver suite, and `5MW_OC4Jckt_ExtPtfm` (all `reg_tests/CTestList.cmake`). The report notes the r-test submodule is not populated in this worktree, so Phase 1 must check it out first.

#### Caveats and open items
- Status: "Phase 0 feasibility findings + recommendation... Gated — no implementation in this phase." Phase 1 work has not started.
- Inherits an open question from the composability study, unreduced: the release-support/maturity status of the tight-coupling (`ModCoupling` tight) mode is unestablished. The report names this "Phase 1's first risk to retire."
- Chrono re-entrancy cost for Option A is explicitly "inferred from API shape and the OrcaFlex analogy, not prototyped." The report says it needs a prototype answer before any in-glue Chrono module is credible.
- The report lists explicit conditions under which its own recommendation changes (§8, "This recommendation changes if..."): Phase 1's SubDyn instancing work hitting unexpected module-internal blockers; the tight-coupling mode proving unsupported for multi-instance SubDyn; the glue gaining constraint-unknown (differential-algebraic equation, DAE) support; or Chrono shipping a stable C API or FMI-3 co-simulation profile.
- Related branches: `arch/composability-study` (roadblock register R1–R9 treated as ground truth, explicitly stated as uncontradicted by this report's own findings); `arch/application-exploration` (G1–G9 gap map and §6.4 scenario, cited as context).
- Pushed to the fork on 2026-12-04; earlier local notes record this branch as unpushed, recommending welded SubDyn instances first and Chrono-as-module deferred. This is consistent with the branch content read here.

#### Commits
| SHA | Subject |
|---|---|
| `988a4c0b4` | docs: Phase 0 multibody feasibility — Chrono module vs coupled SubDyn instances |

#### References
- `docs/dev/multibody-phase0.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (roadblock register R1–R9, treated as ground truth input).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (gap map G1–G9 and §6.4 scenario, cited as context).
- Local workspace record: `RUNNING_LIST.md` row 7.

## Group: Tight coupling (2025)

### `postCommands`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:postCommands` |
| Tip SHA | `69d33f190f2b5a420ad7968eba2f81d4ae9b196c` |
| Base | `c3183caa15f957a189368431abce4cdae0ad8c97` (merge-base with both `origin/dev-tc` and `origin/dev`, identical commit, 2025-07-10) |
| Commits on top of base | 1 |
| Last commit | 2025-08-07 |
| Files changed | 7 files changed, 151 insertions(+) |
| Related PR / issue | None |
| Status | Draft — single-commit addition, not yet opened as a PR |

#### Goal
A simulation run has no way to notify an external process when it finishes. This branch adds a
post-completion hook so a run can call a user-supplied command on success or failure. It helps users
chain jobs or trigger notifications without wrapping OpenFAST in a shell script.

#### Approach
- Adds `PostHookType` to `modules/nwtc-library/src/NWTC_Library_Types.f90`: a `HasPostHooks` flag plus
  `SuccessHook` and `FailureHook` command strings, with copy/pack/unpack routines generated through the
  registry (`Registry_NWTC_Library.txt`, `Registry_NWTC_Library_base.txt`).
- Adds `ExecutePostCompletionHook` to `modules/nwtc-library/src/NWTC_IO.f90`. It selects the success or
  failure hook, skips if empty, and runs it with the Fortran `SYSTEM` intrinsic.
- Wires the new type into `modules/openfast-library/src/FAST_Registry.txt` and
  `modules/openfast-library/src/FAST_Types.f90`, and calls the hook from
  `modules/openfast-library/src/FAST_Subs.f90` (the single commit touches all seven files together).

#### Results
Not recorded. The commit adds the mechanism; no run log or benchmark is present in the branch or local
notes.

#### Testing
Not recorded. The commit does not add or modify any test files.

#### Caveats and open items
- Single commit on top of `dev-tc`; no PR exists yet for review.
- `SYSTEM` is a GNU/Intel Fortran extension, not standard Fortran. A reviewer should check portability
  across the compilers OpenFAST supports.
- The hook command string is read from input without documented sanitization. A reviewer should check
  for shell-injection risk if the hook string can come from an untrusted deck.
- No field in the input-file reader is shown changing in this diff, so how `PostHookType` gets populated
  from user input is not covered by this commit. Check the rest of `dev-tc` or a follow-up commit.

#### Commits
| SHA | Subject |
|---|---|
| `69d33f190` | added post-completion hook for fail and success |

#### References
- No in-branch docs reference this feature (not found under `docs/` in the diff).
- No local workspace or memory entry found for `postCommands` or "post-completion hook."

---

### `tc-bd-rotstates`

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:tc-bd-rotstates` |
| Tip SHA | `726db36a85d5edbea85aba857d81d360afc40933` |
| Base | `96fa5e615dec838352773912378de6d1519a642f` (merge-base with upstream `dev-tc`/`dev` via the `deslaughter`/openfast remote, same commit for both, 2025-07-08) |
| Commits on top of base | 2 |
| Last commit | 2025-07-11 |
| Related PR / issue | None recorded in-branch (merge commit at the base references PR #3 in the `deslaughter`/openfast fork, "Multiple prescribed force timeseries files for BStC," already landed before the two new commits) |
| Files changed | 2 files changed, 402 insertions(+), 4 deletions(-) |
| Status | Pushed to fork 2026-12-04; small, self-contained addition on top of `dev-tc`; looks review-ready, but not opened as a PR |

#### Goal
BeamDyn's linearized/rotating states are hard to compare against other modules because they live in
BeamDyn's own rotating reference frame. This branch adds optional root- and hub-based rotating states
so results can be compared more directly across modules, and it fixes a state-indexing bug uncovered
while doing that comparison work.

#### Approach
- `modules/beamdyn/src/BeamDyn.f90` (commit `726db36a8`, +399/-1): adds the root- and hub-based rotating
  state computation described in the commit title, "for easier comparisons."
- `modules/openfast-library/src/FAST_ModGlue.f90` (commit `26dacdb37`, +3/-3): fixes incorrect state
  variable indexing in the linearization file, found as a prerequisite/side-effect of the BD state work.
- The branch sits directly on top of the tight-coupling `dev-tc` line. Past that point it already carries
  `dev-tc`'s separate BStC multi-timeseries change (merge commit at the base), and it inherits the rest of
  `dev-tc`'s tight-coupling content. This section documents only the 2 commits added on top.

#### Results
Not recorded. No benchmark numbers or comparison plots are present in the branch or local notes.

#### Testing
Not recorded. Neither commit adds or modifies a test file.

#### Caveats and open items
- 2026-12-04 fork update: the fork's `tc-bd-rotstates` moved from `f20d71c6a` to `726db36a8`,
  3 commits newly pushed: `96fa5e615` (merge of PR #3, "Multiple prescribed force timeseries files for
  BStC"; this is the previous tip's content being folded back in, not new work), `26dacdb37` (indexing
  fix), and `726db36a8` (root/hub rotating states). Only the last two represent new functional change;
  the merge-base calculation above already accounts for the merge commit.
- A related, differently-named branch exists on the same fork: `tc-bd-rotstates-hubRef`. It is not in
  scope here. A reviewer should check whether it supersedes or duplicates this work.
- A separate, unrelated BeamDyn rotating-states effort is tracked in local auto-memory under
  `bd-linearization-tower-freq` (branch `f/bd-rotstates-framefix`, PR #3400, base `rc-5.0.1`). That work
  fixes a linearization-frame bug in `BD_JacRotFrame`. It is a different branch from a different base and
  should not be confused with `tc-bd-rotstates`.
- Commit authorship is `deslaughter`, differing from the fork owner. This is upstream `dev-tc`
  collaboration content carried onto the fork, not work by the branch author.

#### Commits
| SHA | Subject |
|---|---|
| `726db36a8` | Added Root and Hub based rotating states to BD for easier comparisons |
| `26dacdb37` | Fix incorrect state variable indexing in linearization file |

#### References
- Local auto-memory: `bd-linearization-tower-freq` note describes a related but distinct BD
  rotating-states linearization fix (PR #3400, branch `f/bd-rotstates-framefix`); see Caveats.
- No in-branch docs reference this feature. No local workspace record found for `tc-bd-rotstates`.

## Mirror update (not a feature branch)

`rc-4.0.5` is not a feature branch; it is a mirror of upstream `OpenFAST/openfast:rc-4.0.5`. On 2026-12-04,
the fork's `rc-4.0.5` moved fast-forward from `00fde5620` to `407e7b4d68241f6608ff26721ba20424893bd1d8`.
The new tip equals upstream `OpenFAST/openfast:rc-4.0.5`. It holds no fork-specific commits.

## Not in this record

The following branches existed at the time of this snapshot but were not pushed to the fork on
2026-12-04, so they are not documented here:
- Local backup branches (`backup/*`, `f/subdyn-buckling-pre-rebase-20261111`).
- Curriculum seed branches (`wip/*-seed`).
- `f/yaml-input` (v1, superseded by `f/yaml-input-v2`). Its local and fork copies had diverged.

## Glossary

- **UA** — UnsteadyAero, the AeroDyn module that models dynamic-stall aerodynamic loads.
- **UA_Mod** — the UnsteadyAero model-selection input; its integer values pick a closure model (2–9).
- **TC** — tight coupling, the OpenFAST solver mode that solves several modules' states together in one implicit Newton iteration.
- **ED** — ElastoDyn, OpenFAST's built-in structural-dynamics module for the tower, blades, and drivetrain.
- **BD** — BeamDyn, OpenFAST's finite-element beam module, used for blades.
- **SD** — SubDyn, OpenFAST's finite-element module for substructures (e.g. jackets, monopiles).
- **MBD** — multibody dynamics; also used for "Multibody" as a topic label.
- **DOF** — degree of freedom, an independent coordinate in the structural model.
- **FE** — finite element, the numerical method used for the tower and SubDyn structural models.
- **ABI** — application binary interface; here, the C calling convention used by the UA DLL interface.
- **DLL** — dynamic-link library (or shared object), a plug-in loaded at runtime.
- **PTO** — power take-off, a generic actuator/generator element referenced in the application-exploration gap map.
- **DAE** — differential-algebraic equation; a solver that supports constraint (algebraic) states as well as ordinary differential states.
- **RK4** — fourth-order Runge-Kutta, a numerical time-integration scheme.
- **BV** — Beddoes-Vertol, one of the built-in UnsteadyAero dynamic-stall models.
- **HGM**, **HGMV**, **HGMV360** — variants of the Hansen-Gaunaa-Madsen UnsteadyAero dynamic-stall model (`UA_Mod` 4, 5, 8).
- **B1** — the UA-verification study's label for one confirmed bug (a missing `Cn_alpha/2` factor in the González `Cn_q_circ` term).
- **G1–G9** — the nine recurring capability gaps found by the `arch/application-exploration` report (multi-instance, user coupling topology, vehicle frame/trim, motion-dependent bluff-body loads, contact/joints, membrane/fabric structures, generic PTO, static trim solve, plate/shell/solid structures).
- **R1–R9** — the nine roadblocks found by the `arch/composability-study` report (ED platform-reference monopoly, tight-coupling state-form rigidity, mandatory turbine shape, hardcoded connection rules, named singleton slots, solver-group/schedule hardcoding, turbine-vocabulary scalar couplings, per-module dispatch ladders, unverified module-internal instance safety).
- **A1–A5 / B1–B5** — the `arch/application-exploration` report's two ranked shortlists ("least modification" and "architecture stress"); this B1–B5 list is unrelated to the UA bug also labelled B1.
- **C-1, I-1, I-2, M1, M2, T2** — fix/finding codes used in the `f/twr-modal` and `f/twr-tor` final-review and re-review passes (Critical, Important, Minor, and Torsion finding numbers respectively).
- **gate-3c, gate-3d, Gate-2b** — named numerical-tolerance checks in the tower-torsion verification ladder.
- **ModVar** — OpenFAST's module-variable registry substrate (`MV_AddModule`, `ModVar.f90`) that the architecture-study branches cite as already generic.
- **STE** — Simplified Technical English, the writing style rule applied to this file's prose.
