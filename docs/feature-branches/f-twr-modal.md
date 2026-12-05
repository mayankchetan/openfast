# `f/twr-modal`

Topic group: Tower. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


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

## Background
At the base SHA, the legacy tower model is fixed at exactly 2 fore-aft and 2
side-to-side polynomial modes, no torsion. `ElastoDyn_IO.f90`'s tower-file reader
parses `TwFAM1Sh`/`TwFAM2Sh`/`TwSSM1Sh`/`TwSSM2Sh` mode-shape polynomial
coefficients from the input file; `ElastoDyn.f90` carries the tower mode count as
compile-time `PARAMETER` constants (`DOF_TFA1`, `DOF_TSS1`, `DOF_TFA2`, `DOF_TSS2`)
and every tower integral, Kane kinematics sum, and damping calibration is hand-unrolled
over exactly those 2+2 terms. Mode shapes are never solved for; they are read directly
from the input file as polynomial coefficients and evaluated by `SHP()`.

The ancestor branch `f/twr-nmodes` (base-SHA to `a43e7934289eaed2b2b2fc997e46cdedfaa3f4b1`,
6 commits) removes the 2+2 hard limit but keeps the legacy polynomial mode-shape
source: it replaces the compile-time DOF constants with a runtime DOF map
(`SetTowerDOFMap`), generalizes every tower array/loop/sum to an N-mode count, and
fixes an `-ffp-contract=fast` bit-exactness gap found while converting hand-unrolled
Kane-kinematics sums to `DO`-loops (gate regime moved to `-ffp-contract=off`,
`docs/a1-nmode-refactor-notes.md`, commit `40a54ee12`). At N=2 every one of its
changes is proven bit-identical to legacy across the branch's 7-case gate
(`docs/a1-nmode-refactor-notes.md`, intro). `f/twr-modal` starts from that tip and
adds the actual eigensolve: a mode count above 2 on `f/twr-nmodes` alone still has
no way to produce a 3rd mode shape, since the input file only ever supplies 2
polynomial coefficient sets per direction.

## Approach
- Adds a runtime tower DOF map (`SetTowerDOFMap`) that replaces fixed `PARAMETER`
  DOF constants. The solver then loops over a variable mode count instead of a
  hard-coded 2+2 layout (commits `d07a6ff40`, `211be11f1`, both on `f/twr-nmodes`).
- Sizes tower shape/axial-reduction/modal arrays by mode count. It loops tower
  rotations, positions, partial velocities, velocities, and `AugMat` rows over
  N modes (`e0013700e`, `40a54ee12`, `9e038582b`, all on `f/twr-nmodes`).
- Adds tower-file detection of `TwrShapeMod` (legacy vs. modal) and modal-path
  input parsing, keeping the legacy file byte-compatible (`1e9c76ac6`, `8b368c8a2`).
  Detection peeks the tower file's 3rd line with `ReadStr` and tokenizes it
  (`GetWords`); a line matching `legacy`/`0` or `modal`/`1` plus the token
  `TWRSHAPEMOD` selects the modal path, anything else is treated as the legacy
  file's ordinary heading comment and discarded exactly as before
  (`ElastoDyn_IO.f90:2093-2143` at the tip). A legacy tower file needs no new
  line and parses unchanged.
- Adds a planar Euler-Bernoulli (EB) tower element and cantilever assembly. It also
  adds RNA (rotor-nacelle assembly) tip mass/inertia used by the eigensolve
  (`bf18817e0`, `1044e88ed`).
- Implements the modal-path mode-count guard/retarget, FE eigensolve, and mode
  tabulation (`1246b1ee6`). It also implements guard retargets for items 2, 4, 5,
  6, 7, and 9: partial-velocity DOF lists (`p%PH`/`p%PM`), the tuner/damping input
  branch, DOF-enable, `Perturb`, `TwrModeOrd`, and a coupled-damping/delivered-zeta
  gate (`d2e5cddab`).
- Calibrates modal-path damping against the with-tip frequency rather than the
  legacy no-tip frequency, by building a coupled N-mode damping matrix instead of
  the legacy per-mode diagonal formula (`TwrModalDampingAndChecks`, see Design
  decisions).
- A series of fix-rounds close out-of-bounds DOF reads, MAC-pairing gaps, and
  generalize the `p%PH`/`p%PM` lists for modes 3+ (`9a233c2b9`, `5b7b818fb`,
  `471d4024c`). Two final-review fixes follow: a fatal bound on
  `TwFAModes`/`TwSSModes` vs. `2*TwrNodes` in `ValidateTowerData`, and an
  absolute-tolerance branch in the delivered-zeta gate for `zeta_r=0`
  (`39675cbef`).
- Branches from `f/twr-nmodes` (see Caveats). Commits `d07a6ff40`..`a43e79342` are the
  shared N-mode-refactor commits common to both branches.

## Design decisions
- **Coupled N-mode damping matrix instead of a per-mode diagonal formula.** The
  legacy formula `CTFA(I,L) = (0.01*TwrFADmp(L))*KTFA(I,L)/(Pi*FreqTFA(L,1))` is
  exact only if the ED-metric generalized mass matrix is diagonal. Item 8b's
  cross-coupling report showed `c_ij` up to ~0.6 on the 5-MW modal smoke case's
  side-to-side direction, so a diagonal `C` would not deliver the requested
  per-mode damping ratio. The modal path instead solves the ED-metric
  eigenproblem and builds `C = M*Phi*diag(2*zeta_r*omega_r/m_r)*Phi^T*M`, a
  linear-algebra identity that delivers `zeta_r` exactly on every physical mode
  regardless of mass coupling, and reduces to the legacy formula when `M` is
  diagonal (`docs/twr-modal-notes.md`, "Coupled damping construction"). Rejected
  alternative: keep the legacy per-mode diagonal formula and accept the
  mis-calibration; not pursued because item 9's fatal verification gate would
  then fail on any case with non-trivial mass coupling.
- **Enrich the ED-metric mass/stiffness with tip static-moment/rotary-inertia
  terms (fix-round 2, Finding B, 2026-07-18).** The original ED-metric matrices
  used for item 9's calibration omitted the tip terms the FE solve uses, so the
  "physical modes" used to calibrate damping were a poor proxy for the true
  FE-solve modes (mode 3 calibrated at 12.5 Hz vs. the FE solve's 5.2 Hz, a 139%
  error). The fix adds the same `TwrTipInertia` tip static-moment/rotary-inertia
  cross terms to `MTFA`/`MTSS`/`KTFAGrav`/`KTSSGrav` on the modal path only,
  leaving the legacy (diagonal-only, no tip terms) path untouched
  (`docs/twr-modal-notes.md`, "Enriched calibration metric...").
- **MAC-based pole-to-mode pairing instead of sort order on pole modulus
  (fix-round 2, Finding B).** The item-9 state-matrix eigenanalysis originally
  paired poles to requested modes by ascending modulus, which let a real
  (overdamped) pole "pass" against the wrong mode's target: FA mode 3 reported
  `relerr=2.8e-10` damping while actually comparing against mode 2's number.
  Pairing now uses mass-weighted eigenvector correlation (MAC) against each
  requested mode shape; any pole with best MAC `< 0.9`, any mode claimed by more
  than one pole, or any real pole that best-correlates with a retained mode is
  fatal (`docs/twr-modal-notes.md`, same section).
- **Block-ordered, not interleaved, `p%PH`/`p%PM` append for modes 3+ (re-review
  I2).** The original plan called for extending `p%PH`/`p%PM` with the same
  interleaved-pair loop `SetTowerDOFMap` uses. The shipped fix instead appends
  all extra fore-aft modes, then all extra side-to-side modes. This is a
  deliberate, adjudicated deviation: a full-file grep confirmed every
  `p%PH`/`p%PM` consumer in `RtHS` indexes generically and is order-agnostic, so
  block order is functionally equivalent and simpler to implement
  (`docs/twr-modal-notes.md`, "Note on append order").
- **FE eigensolve runs on ED's own `TwrNodes` mesh, not a separate finer mesh.**
  `TwrNodes` doubles as the element count for `TwrAssembleKM` (`TwrNodes-1`
  two-node EB elements). A coarse mesh under-resolves higher modes the same way
  it would under-resolve the legacy polynomial integration; Gate 2a validates
  against a Python reference on the identical (not a converged) mesh
  (`docs/twr-modal-notes.md`, "Mesh / tip-inertia conventions"). Alternative
  (separate, finer internal FE mesh) was not pursued; not recorded why in the
  sources read for this section.

## Changes by file

| File | +/- | What changed |
|---|---|---|
| `modules/elastodyn/src/ElastoDyn.f90` | +2438/-1054 | Runtime DOF map, N-mode loops (ancestor); FE tower element, RNA tip inertia, eigensolve, mode tabulation, coupled damping + gates, summary-file section (this branch) |
| `modules/elastodyn/src/ElastoDyn_IO.f90` | +550/-47 | `TwrShapeMod` detection/parsing, modal-path input block, `ValidateTowerData` modal checks and fatal mode-count bound |
| `modules/elastodyn/src/ElastoDyn_Types.f90` | +732/-24 | Registry-generated types for new `InputFileData`/`ParameterType` fields (copy/destroy/pack/unpack boilerplate) |
| `modules/elastodyn/src/ElastoDyn_Registry.txt` | +64/-6 | New input/parameter field declarations; `CTFA`/`CTSS`/`KTFA`/`KTSS`/`FreqTFA`/`FreqTSS` changed from fixed `{2}{2}` to allocatable `{:}{:}` |
| `modules/openfast-library/src/FAST_AeroMap.f90` | +6/-7 | Ancestor-branch fix: repoints `DOF_BF`/`DOF_BE` usage from the swept `ElastoDyn_IO` constants to the runtime `T%ED%p(iED)%DOF_BF/DOF_BE` fields |
| `docs/twr-modal-notes.md` | +474/-0 | In-branch design notes: damping-construction rationale, fix-round diagnoses, input-file format, gate results, deferred items, changelog |
| `docs/a1-nmode-refactor-notes.md` | +201/-0 | In-branch notes for the ancestor `f/twr-nmodes` N-mode refactor |

### `ElastoDyn.f90`
- `SetTowerDOFMap` (`6430`) — builds `p%DOF_TFA(:)`/`p%DOF_TSS(:)` at runtime
  from the requested mode counts, replacing the legacy compile-time DOF
  constants (ancestor branch).
- `TwrModeOrd`/`TwrModePerturbFact` (`6395`, `6420`) — mode-order and
  init-time perturbation-factor helpers used by the Jacobian/linearization
  path; `TwrModePerturbFact`'s mode-1/mode-2 literals match the legacy values
  exactly (commit `5e327c95b`).
- `TwrAxRedDisp` (`6513`) — N-mode axial (geometric-shortening) displacement
  helper, generalizing the legacy 6-term quadratic form.
- `TwrElemKM_EB` (`6545`) — pure function building a single planar
  Euler-Bernoulli element's 4x4 stiffness (`Ke`) and consistent mass (`Me`)
  matrices from element `EI`, lineal mass `mu`, and length `h`.
- `TwrAssembleKM` (`6579`) — assembles `TwrNodes-1` elements into a
  constrained-cantilever `(2*TwrNodes)x(2*TwrNodes)` system; the base node is
  eliminated (not zeroed) at assembly, and the tip mass/static-moment/rotary-
  inertia (`TipM`/`TipS`/`TipI`) are lumped into the top node's 2x2 block.
- `TwrTipInertia` (`6679`) — computes the RNA tip mass, static moment, and
  rotary inertia (yaw bearing + nacelle + hub/rotor, rotor treated as an
  azimuth-averaged thin disk) consumed by `TwrAssembleKM` and the ED-metric
  mass/stiffness enrichment.
- `TwrModalShapes`/`TwrModalShapesDir` (`6797`, `6826`) — solves the FE
  eigenproblem per direction (`EigenSolve` on `TwrAssembleKM`'s `(K,M)`),
  runs a fatal FE-metric mode-orthogonality check, normalizes each retained
  mode so its tower-top translation is `+1`, and tabulates `p%TwrFASF`/
  `p%TwrSSSF` (value, slope, curvature) by Hermite interpolation of the
  cubic FE shape functions at each ED node, matching the element-center
  convention; the tower-top row uses the last element's curvature at xi=1
  instead of an element center (`6890-6932`).
- `TwrModalDampingAndChecks` (`6970`) — builds the coupled N-mode damping
  matrix, runs the item-8b mass cross-correlation check, the item-8c
  ED-metric frequency cross-check, and the item-9 fatal delivered-zeta gate
  via an independent `2N x 2N` state-matrix eigenanalysis (`LAPACK_DGGEV`)
  with MAC-based pole-to-mode pairing. Returns early (no-op) for a direction
  with zero requested modes, since a `0x0` LAPACK call is illegal.
- `ValidateTowerData` — modal-path branch: non-negative mode counts, at
  least 1 bending mode total, the spec-4.3.5 mesh-resolution warning
  (`MAX(TwFAModes,TwSSModes) > TwrNodes/3`), the fatal `2*TwrNodes` mode-count
  bound (final commit `39675cbef`), and torsion-column presence checks.
- `ED_PrintSum` — new "Modal-path tower eigensolve summary" section, gated
  on `p%TwrShapeMod==1` so the legacy `.sum` file stays byte-identical
  (verified by direct diff, commit `12c731836`).

### `ElastoDyn_IO.f90`
- `ReadTowerFile` — detects `TwrShapeMod` by peeking the tower file's 3rd
  line with `ReadStr` and tokenizing it; a legacy file (no `TwrShapeMod`
  token, or fewer than 2 tokens) falls through to the exact original parse
  sequence and echo. A modal file reads `TwFAModes`/`TwSSModes`/`TwTorModes`,
  per-mode damping (`TwrFADmpM`/`TwrSSDmpM`/`TwrTorDmp`) and stiffness
  tuners (`FAStTunrM`/`SSStTunrM`), then the distributed-property table with
  optional `TwGJStif`/`TwTorIner`/`TwEAStif` columns detected by header-name
  match, not fixed position.
- `ValidateTowerData` — see `ElastoDyn.f90` above (fatal/warn checks are
  split across both files; the `2*TwrNodes` bound and the mesh-resolution
  warning are in this file's modal branch).

## Interface changes
- New tower-file input fields (modal path only; legacy tower file format is
  unchanged): `TwrShapeMod` (`IntKi`, no default — must be `legacy`/`0` or
  `modal`/`1`), `TwFAModes`/`TwSSModes`/`TwTorModes` (`IntKi`, `>=0`,
  `TwFAModes+TwSSModes>=1` required on the modal path), `TwrFADmpM(1..TwFAModes)`/
  `TwrSSDmpM(1..TwSSModes)`/`TwrTorDmp(1..TwTorModes)` (`ReKi`, percent-critical
  damping per mode), `FAStTunrM(1..TwFAModes)`/`SSStTunrM(1..TwSSModes)` (`ReKi`,
  per-mode stiffness tuners), `AdjGJSt` (`ReKi`, torsion-stiffness scale factor).
  Optional distributed-table columns `TwGJStif`/`TwTorIner`/`TwEAStif`
  (`ReKi`, detected by header name, any order after the required 4 columns).
- A modal tower file requesting `TwFAModes`/`TwSSModes` greater than
  `2*TwrNodes` is now rejected at validation (`ValidateTowerData`, final
  commit `39675cbef`); previously an out-of-bounds read of `EigVect`/`Omega`
  was possible on such a (parser-legal) deck.
- No `.fst`/main ElastoDyn-file fields change; the modal path is selected
  entirely by the tower file.
- No new output channels. New `.sum`-file content (Task 6): a "Modal-path
  tower eigensolve summary" section, gated on `TwrShapeMod=modal`, legacy
  `.sum` output is unaffected.
- Backward compatibility: a pre-existing legacy tower file parses unchanged,
  byte-identical, because the peek-based detection falls back to the
  original `ReadCom` behavior when the 3rd line is not a `TwrShapeMod` line.
  No migration step is needed for existing decks.
- `TwTorModes`, `TwrTorDmp`, `TwGJStif`, `TwTorIner` are parsed and validated
  but not consumed by any solve on this branch (reserved for a later torsion
  extension, see Caveats); `TwEAStif` is parsed into a temporary buffer and
  stored nowhere.

## Results
- Gate 2a (FE-eigensolve frequency cross-check against a Python Euler-Bernoulli
  reference, `TwrNodes=20`, 6 fore-aft + 6 side-to-side modes): all 12
  mode/direction comparisons pass, max relative error 3.2e-11 against a 1e-6
  tolerance (`docs/twr-modal-notes.md`, "Task 7 gate results").
- Gate 2b (response-sanity statistics, 5-MW land, steady 8 m/s wind, 60 s):
  modal 2+2 vs. modal 3+3 agree tightly (mean delta <0.1%, std delta <3%).
  Legacy 2+2 vs. modal shows a larger gap (mean delta ~6-12%, std delta
  ~53-67%); a transient-decay model built from the FA-mode-1 frequency and
  the modal-vs-legacy delivered damping ratio (1% vs. an effective ~0.36%)
  predicts a std ratio of 1.5-2.2x, observed 2.1-3.0x — the right order of
  magnitude and sign, with the residual attributed to mode-shape/frequency
  differences between the polynomial and FE-eigensolve bases
  (`docs/twr-modal-notes.md`, "Task 7 gate results", Gate 2b).
- Task 6 summary-file smoke test (5-MW modal, `SumPrint` on): FE-solve vs.
  ED-matrix frequencies agree to <2%, max mass cross-correlation
  `MaxCij=0.0004` (well under the 0.05 warn threshold), and `DelivZeta`
  equals the requested 1% damping exactly for all 6 retained modes (commit
  `12c731836`).
- The legacy path is bit-identical to pre-branch behavior across the
  13-case gate used by the final-review commit (`39675cbef`); both of that
  commit's fixes are modal-path-only.

## Testing
- Final commit `39675cbef` records: a clean rebuild per the branch's own
  build recipe, a 13/13 bit-exact legacy gate (both final fixes are
  modal-path-only), a negative test (`TwFAModes=50`/`TwrNodes=20` fatal-aborts
  with the new message), a positive `TwFADmpM(1)=0` init/run test, and a
  positive-control run of a standard 5MW modal (3+3) fixture (source: commit
  message, `git show -s 39675cbef`).
- "Gate 2a" and "Gate 2b" (`docs/twr-modal-notes.md`, "Task 7 gate results")
  are the branch's accuracy/sanity checks, run via `check_freqs.py` and
  `check_gate2b_stats.py`; results are summarized under Results above.
  Command not recorded.
- `-fcheck=bounds` verification build with two added fixtures
  (`5MW_modal_fa1only_noaero`, `5MW_modal_n1_noaero`, both with a direction
  requesting fewer than 2 modes) confirmed zero bounds violations
  (`docs/twr-modal-notes.md`, re-review changelog entry).
- Bisection-by-mode-count fixtures (`5MW_modal_n1_noaero`, `..._n2_noaero`,
  `..._fa3_noaero`, `..._ss3_noaero`, `..._fa3ss1`) were used to isolate and
  then confirm the fix-round-3 `p%PH`/`p%PM` NaN root cause; the asymmetric
  `fa3ss1` case ran cleanly to `TMax=60s` with no NaN (`docs/twr-modal-notes.md`,
  "Root cause..." and "Task 7 gate results").
- A `.lin` state-ordering assertion (`check_lin_structure.py`) at 3+3 modes
  passed: 36 states, first 6 continuous-state rows in the expected
  `DOF_TFA1,DOF_TSS1,DOF_TFA2,DOF_TSS2,DOF_TFA3,DOF_TSS3` order
  (`docs/twr-modal-notes.md`, "Task 7 gate results").
- Earlier commits report additional gates, for example a "Task 7:
  verification ladder" closeout (`c8bc1f5d1`). No numeric pass/fail counts
  beyond what is quoted above are present in the sources read for this
  section.

## Caveats and open items
- `f/twr-nmodes` is an ancestor of `f/twr-modal` (confirmed by
  `git merge-base --is-ancestor f/twr-nmodes f/twr-modal`). `f/twr-modal`
  starts from the N-mode DOF-map refactor committed on `f/twr-nmodes`
  (shared commits `d07a6ff40`..`a43e79342`) and adds the FE eigensolve on
  top.
- `f/twr-tor` (tower torsion) branches from this tip (`39675cbef`) and adds
  9 further commits — see that section. It also changes the `TwrShapeMod`
  value convention and tower-file format (observed directly: the checked-out
  `f/twr-tor` working tree uses named constants `TwrShape_Legacy=1`/
  `TwrShape_Modal=2` and a fixed-length tower-file format, versus this
  branch's `0`/`1` peek-based detection) — a reviewer diffing the two
  branches should expect the tower-file format to change again on top of
  this tip, not stay as documented here.
- The item-9 delivered-zeta gate's 1e-6 relative threshold is breached by a
  hair (1.11e-6) at N=6 modes per direction on the Gate 2a fixture, while
  N<=5 passes cleanly; Task 7 documented this as a system-size-dependent
  floating-point/conditioning effect and did not loosen the threshold or fix
  it (`docs/twr-modal-notes.md`, "Task 7 gate results"). Local notes
  (tower-model-options.md) record the N=6 delivered-zeta threshold policy as
  still open; git shows no later commit on this branch resolving it.
  (local notes)
- `AxRedTFA`/`AxRedTSS` axial-shortening terms use the same small-curvature
  approximation as the legacy path; investigated as a leading suspect for
  the fix-round-3 NaN instability and ruled out, but its own accuracy at
  high mode number was not separately re-validated beyond the regression
  fixtures (`docs/twr-modal-notes.md`, "Mesh / tip-inertia conventions").
- The item-8c ED-metric coupled frequency is expected to differ from the
  FE-solve frequency by up to ~2% on the enriched-metric 3+3 case, flagged
  `ErrID_Warn` above 10% but not fatal — a documented approximation, not a
  defect (`docs/twr-modal-notes.md`, "Mesh / tip-inertia conventions").
- The spec-4.3.5 mesh-resolution `ErrID_Warn` text does not reach stdout
  during init, because `FAST_InitializeAll_T`'s `ErrStat`/`ErrMsg` are
  overwritten by later non-fatal init calls before the top-level printer
  runs — a pre-existing glue-code characteristic affecting all ED init-time
  warnings equally, out of scope for this branch's ElastoDyn-only file set
  (commit `12c731836`). Local notes record whether an upstream-issue report
  is warranted for this (I-2) as still an open decision by the branch
  author; git shows no later commit resolving it. (local notes)
- `TwTorModes`/`TwrTorDmp`/`TwGJStif`/`TwTorIner` are parsed and validated
  on this branch but not consumed by any solve; `TwEAStif` is parsed but
  stored nowhere (`docs/twr-modal-notes.md`, "Deferred items").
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

## Glossary
- **A1** — label for the N-mode DOF-map refactor on ancestor branch `f/twr-nmodes`, documented in `docs/a1-nmode-refactor-notes.md`.
- **C-1** — final-review Critical finding 1: the missing `2*TwrNodes` mode-count bound, fixed in commit `39675cbef`.
- **C1** — re-review Critical finding 1: out-of-bounds `DOF_TFA(2)`/`DOF_TSS(2)` reads, fixed in commit `9a233c2b9` and extended by `afa16509a`'s "C1-sweep".
- **EB** — Euler-Bernoulli, the beam-bending theory used for the new tower finite-element.
- **FA / SS** — fore-aft and side-to-side, the tower's two bending directions.
- **Gate 2a** — the FE-eigensolve frequency cross-check against a Python Euler-Bernoulli reference.
- **Gate 2b** — the response-sanity statistics check comparing modal and legacy tower paths.
- **I-1** — final-review Important finding 1, paired with C-1 in commit `39675cbef` (the zeta=0 damping-gate fix).
- **I-2** — an open decision (not yet resolved) on whether to file an upstream issue for a mesh-resolution warning that does not reach stdout.
- **I1** — re-review Important finding 1: guards for the unconditional 2-element `TwFADOF`/`TwSSDOF` repack and the 0-mode damping-check skip (`afa16509a`, `af0e281bf`).
- **I2** — re-review Important finding 2: the deliberate block-ordered (not interleaved) `p%PH`/`p%PM` append for modes 3+ (`87502c67d`).
- **M1** — re-review Minor finding 1: flags the silent MAC-pairing skip (`9a233c2b9`).
- **M2** — re-review Minor finding 2: supersedes stale item-9 numbers in the docs (`87502c67d`).
- **MAC** — mass-weighted eigenvector correlation, used to pair FE-solve poles to requested tower modes.
- **RNA** — rotor-nacelle assembly, the tip mass/inertia the eigensolve lumps onto the tower top.
- **Task 6, Task 7** — numbered work items: Task 6 is the modal-path summary-file reporting; Task 7 is the verification-ladder closeout.
