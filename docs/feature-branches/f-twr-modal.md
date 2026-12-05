# `f/twr-modal`

Topic group: Tower. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Goal
ElastoDyn's tower model used a fixed 2+2 polynomial-mode scheme with no torsion DOF.
This branch adds an internal finite-element (FE) eigensolve path (`TwrShapeMod=modal`).
It lets ElastoDyn use N fore-aft/side-side tower modes derived from the tower table,
while keeping the legacy 2+2 polynomial path byte-compatible.

## Approach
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

## Results
- The modal-path eigensolve matches the finite-element truth tabulated in the
  oracle (commit `3caa5d01d` refreshes `TwrTipInertia` citations post
  alignment). No numeric result is recorded in the commit series itself.
- The legacy path is bit-identical to pre-branch behavior, per a final-commit
  verification note (below).

## Testing
- Final commit `39675cbef` records: a clean rebuild per the branch's own
  build recipe, a 13/13 bit-exact legacy gate (both final fixes are
  modal-path-only), a negative test (`TwFAModes=50`/`TwrNodes=20` fatal-aborts
  with the new message), a positive `TwFADmpM(1)=0` init/run test, and a
  positive-control run of a standard 5MW modal (3+3) fixture (source: commit
  message, `git show -s 39675cbef`).
- Earlier commits report additional gates, for example a "Task 7: verification
  ladder" closeout (`c8bc1f5d1`). No numeric pass/fail counts beyond what
  is quoted above are present in the commit messages read for this section.

## Caveats and open items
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

## Commits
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

## References
- `docs/twr-modal-notes.md` (in branch)
- `docs/a1-nmode-refactor-notes.md` (in branch)
- Related branch: `f/twr-nmodes` (ancestor, see Caveats)
- Related branch: `f/twr-tor` (built on this tip, see next section)

---
