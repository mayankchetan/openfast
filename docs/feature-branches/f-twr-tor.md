# `f/twr-tor`

Topic group: Tower. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.

| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/twr-tor` |
| Tip SHA | `e3241c0dac02463ca51a128cc9bc5af1a4e2c4fb` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 37 |
| Last commit | 2026-08-11 |
| Files changed | `docs/a1-nmode-refactor-notes.md \| 201 ++`, `docs/twr-modal-notes.md \| 675 +++++`, `modules/elastodyn/src/ElastoDyn.f90 \| 3820 ++++++++++++++++++-------`, `modules/elastodyn/src/ElastoDyn_IO.f90 \| 429 ++-`, `modules/elastodyn/src/ElastoDyn_Registry.txt \| 88 +-`, `modules/elastodyn/src/ElastoDyn_Types.f90 \| 968 ++++++-`, `modules/openfast-library/src/FAST_AeroMap.f90 \| 13 +-`; 7 files, 5020 insertions(+), 1174 deletions(-) |
| Related PR / issue | None |
| Status | Final review ready; not yet merged upstream |

## Goal
Adds a tower torsion degree of freedom (DOF) to ElastoDyn's modal tower
model, so torsion couples into the rigid-body and bending states the
same way fore-aft and side-to-side bending already do. It also reworks
the tower input block into a fixed-length format, so every deck carries
the same set of lines regardless of shape model or mode count. The two
changes are separable: torsion is `f/twr-tor`'s own 7 commits on top of
`f/twr-modal`; the input-format rework is 2 further commits on top of
that.

## Background
At the base (`f5a01662c4f`), ElastoDyn has no tower torsion DOF and no
fixed-length tower file. `f/twr-modal` (28 commits, documented in its
own section) adds N-mode fore-aft/side-to-side bending but only parses
`TwTorModes` without consuming it (base-relative comment in the
Registry at `f/twr-modal`'s tip: "parsed now, consumed by A2", per
commit `a6475b8f0`'s body). The legacy tower-shape path at the base
recognizes `TwrShapeMod` as a string switch and fatally requires
`TwFAModes`/`TwSSModes` to equal 2 and rejects any `TwTorModes /= 0`;
the tower file's layout differs between the legacy and modal shape
paths (different lines present), per the dual-branch read/echo
structure that `d5a2cd879` replaces.

## Approach
- Branches from `f/twr-modal` at `39675cbef` (confirmed: `f/twr-modal`
  is an ancestor of `f/twr-tor`; `git merge-base --is-ancestor
  f/twr-modal f/twr-tor` succeeds) and adds 9 commits: 7 for torsion
  (A2), 2 for the input-format rework.
- Torsion DOF (A2, 7 commits, `a6475b8f0`..`684a24a86`): follows the
  existing fore-aft/side-to-side bending-mode pattern end to end --
  Registry/Types wiring, a fixed-free 1-D finite-element (FE)
  eigensolve for mode shapes, runtime coupling through the kinematics
  chain (`SetCoordSy`, `PAngVel*`), mass/stiffness/damping matrix
  assembly (`FillAugMat`, `Coeff`), and output-channel activation.
  Torsion DOFs are appended after all bending tower DOFs rather than
  interleaved (`ElastoDyn.f90:2411-2413`, `SetTowerDOFMap`).
- Fixed-length input format (2 commits, `d5a2cd879`, `e3241c0da`):
  replaces the legacy/modal dual-branch tower-file reader with one
  linear read path (`ReadTowerFile`, `modules/elastodyn/src/
  ElastoDyn_IO.f90:2016-2619`) where every line is always present;
  `TwrShapeMod` becomes an integer switch read early in the file
  (`ElastoDyn_IO.f90:2129`) that gates which values are *used*
  downstream, not which lines are *present*.
- Data flow: `ReadTowerFile`/`ReadPrimaryFile` populate
  `ED_InputFile` -> `SetParameters`/`Init_DOFparameters` copy to
  `ParameterType` (`p%NTwTorModes`, `p%DOF_TTor`, ...) ->
  `TwrModalShapesTor` (`ElastoDyn.f90:7076-7193`) builds the torsion FE
  mode shapes and tip inertia -> `Coeff`/`FillAugMat` assemble
  `KTTor`/`CTTor`/`MTTor` and the per-timestep augmented matrix rows ->
  `CalcOutput` exposes `TTDspTwst`/`YawBrRDzt` (`ElastoDyn.f90:1053-1058`).

## Design decisions
- **Append, don't interleave, torsion DOFs.** `SetTowerDOFMap` places
  `DOF_TTor` directly after all bending tower DOFs, so downstream fixed
  indices shift via the existing `OffTw` offset rather than needing new
  index arithmetic throughout the file (`a6475b8f0` commit body).
- **Temporary fatal guard, moved not removed.** Task 2 (`a6475b8f0`)
  added a fatal guard so a torsion deck could not silently run
  bending-only (a Task-1 probe had shown exactly that silent-ignore
  failure mode). Task 3 (`3c171c457`) moved the guard to after the
  eigensolve instead of deleting it, because removing it before Task 4
  would let a torsion deck run with a singular `DOF_TTor` row in the
  augmented matrix (no partial velocities assembled yet) and produce
  NaN. Task 4 (`c4791faba`) removes it once partial-velocity coupling
  is wired.
- **With-tip coupled damping calibration (B.5 option 2), no gravity
  term.** `48c02997c` calibrates `CTTor` against `MTTor` (which
  includes the tip `Izz` term) rather than the distributed-only mass,
  and omits the gravity term that the bending calibration (Appendix B)
  also treats as symbolic/zero for this case (commit body).
- **`TTDspTwst`/`YawBrRDzt` reused instead of a new output channel.**
  `684a24a86`'s commit body records that the spec's planned
  `TTDspTor` tip-twist output already exists as the standard channel
  `TTDspTwst` (alias `YawBrRDzt`), hardcoded to zero before A2 because
  no torsion DOF existed; one guarded assignment activates it instead
  of adding a parallel channel.
- **`Q_TTor1`/`QD_TTor1`/`QD2_TTor1` modal-coordinate channels
  deferred.** Rationale in `684a24a86`: redundant with `TTDspTwst` at
  `M_Tor=1` (identical up to a degrees conversion); adding them would
  need a channel-table resort treated as PR-prep polish, not A2 scope.
- **Fixed-length format over dual-branch parsing (`d5a2cd879`,
  review-driven).** The commit body attributes this to review feedback
  on the A2 branch. It replaces the legacy/modal
  peek-and-echo dual path with one linear read, at the cost of a hard
  break for existing decks (rejected alternative: keep the dual-branch
  reader and add torsion lines only to the modal branch, which the
  branch does not take).
- **Per-mode damping/tuner arrays merged into one line each, `*M`
  variants deleted.** `TwrFADmpM`/`TwrSSDmpM`/`FAStTunrM`/`SSStTunrM`
  are removed from the Registry; `TwrFADmp`/`TwrSSDmp`/`FAStTunr`/
  `SSStTunr` become allocatable arrays read as one comma-separated line
  each, sized by the mode counts (`d5a2cd879` commit body; Registry
  diff below).
- **Torsion table columns (`TwGJStif`, `TwTorIner`) stay
  header-detected and legal in both shape modes**, rather than being
  positionally fixed columns, because the legacy path's table has a
  different base column set (`d5a2cd879` commit body; `ReadTowerFile`
  `HasGJ`/`HasTorIner`/`HasEAStif` header-detection logic,
  `ElastoDyn_IO.f90:2045-2053`).
- **Legacy mode-count inputs ignored, not fatal, at read time
  (`e3241c0da`).** After the hard-break rework, `TwFAModes`/
  `TwSSModes`/`TwTorModes` exist as lines even on the legacy path only
  to keep the file fixed-length. The first cut (`d5a2cd879`) made a
  mismatch fatal; the tip commit instead overwrites them with the
  effective legacy values (2/2/0) at read (`ElastoDyn_IO.f90:2170-2176`),
  so a legacy deck's mode-count fields are accepted but ignored rather
  than rejected.

## Changes by file

| File | +/- | What changed |
|---|---|---|
| `modules/elastodyn/src/ElastoDyn.f90` | +3820/-? (net of this diff range is included in the 5020/1174 branch total) | Torsion DOF wiring, `TwrModalShapesTor` eigensolve, runtime coupling (`SetCoordSy`, `PAngVel*`, `FillAugMat`), `KTTor`/`CTTor`/`MTTor` assembly, `TTDspTwst` output activation |
| `modules/elastodyn/src/ElastoDyn_IO.f90` | +429/- | Fixed-length `ReadTowerFile`, `TwrShapeMod` integer switch, merged damping/tuner array reads, `TTDspTor` moved into `ReadPrimaryFile`, legacy mode-count handling |
| `modules/elastodyn/src/ElastoDyn_Registry.txt` | +88/- | New/changed `ED_InputFile` and `ParameterType` fields (see Interface changes) |
| `modules/elastodyn/src/ElastoDyn_Types.f90` | +968/- | Regenerated (via `openfast_registry`) from the Registry changes above |
| `docs/twr-modal-notes.md` | +675 lines vs `f/twr-modal`'s 474 (per `git diff --stat 39675cbef e3241c0da`) | Torsion verification ladder, gate-3d tolerance rationale, T2/TipIzz deviations |
| `docs/a1-nmode-refactor-notes.md` | 201 lines, unchanged vs `f/twr-modal` | Shared N-mode refactor notes (no `f/twr-tor`-specific diff) |

`modules/openfast-library/src/FAST_AeroMap.f90` (13 lines) changed in
`f/twr-modal` but shows no diff between `39675cbef` and the `f/twr-tor`
tip: it is not part of what `f/twr-tor` adds on top.

### `ElastoDyn.f90`
- `Init_DOFparameters` (torsion DOF flags/descriptions):
  `p%DOF_Flag(p%DOF_TTor(I))` and the per-mode `DOF_Desc` string are set
  at `ElastoDyn.f90:2411-2413`; torsion is folded into `nExtraTwr`
  (`ElastoDyn.f90:2515`) so bending-only `PH`/`PM` array sizes stay
  byte-identical when `NTwTorModes=0`.
- `SetTowerDOFMap`: appends the torsion DOF block to `PH`/`PM` after all
  bending tower DOFs (`ElastoDyn.f90:2615-2632`).
- `TwrModalShapesTor` (`ElastoDyn.f90:7076-7193`): fixed-free 1-D
  GJ/rhoJ two-node torsion finite-element solve on the analysis mesh,
  tip yaw inertia on the top node (`NacYIner` + rotor diametral inertia
  term + hub/rotor transport term), eigensolve plus an FE-metric
  orthogonality assertion, `psi(L)=+1` tip normalization.
- `FillAugMat` torsion terms: distributed polar rotary inertia added to
  the tower-element loop (`InerTTor * DH * (a2 dyad)`, guarded separate
  statements to preserve legacy bit-exactness, per `c4791faba` commit
  body); `KTTor` assembled in the stiffness coefficient loop
  (`ElastoDyn.f90:5583-5587`, `int GJ psi'_i psi'_j`); `MTTor` assembled
  with the tip term added after `TwrModalShapesTor` runs
  (`ElastoDyn.f90:5462-5495`; a sequencing bug where the tip fill ran
  before the tip `Izz` was computed was caught by the `.sum`-file check
  and fixed, per `48c02997c` commit body).
- Torsion calibration block (`ElastoDyn.f90:5788-5792`): with-tip
  coupled damping via `TwrModalDampingAndChecks('Tor', MTTor, KTTor)`,
  producing `CTTor`, `TwrTorFreqED`, `TwrTorGenMass`,
  `TwrTorDelivZeta`, gated at a fatal 1e-6 delivered-zeta tolerance.
- Initial condition (`ElastoDyn.f90:4002-4006`): `TTDspTor` seeds
  `x%QT(p%DOF_TTor(1))`, the torsion-mode-1 generalized coordinate (`psi(L)=1` normalization makes this the physical tip twist).
- Output (`ElastoDyn.f90:1053-1058`): `YawBrRDzt` (alias `TTDspTwst`)
  is computed as `DOT_PRODUCT(AngPosXB, a2)*R2D` only when
  `p%NTwTorModes > 0`; otherwise it stays the pre-A2 hardcoded zero.

### `ElastoDyn_IO.f90`
- `ReadTowerFile` (`ElastoDyn_IO.f90:2016-2619`): single fixed-length
  read path. `TwrShapeMod` is read as an integer at
  `ElastoDyn_IO.f90:2129`, validated against `TwrShape_Legacy`/
  `TwrShape_Modal` at line 2137. On the legacy path, `TwFAModes`/
  `TwSSModes`/`TwTorModes` are overwritten with 2/2/0 right after being
  read (`ElastoDyn_IO.f90:2170-2176`, added in `e3241c0da`). Optional
  distributed-property table columns (`TwGJStif`, `TwTorIner`,
  `TwEAStif`) are header-detected via `GetWords` and column-index flags
  `HasGJ`/`HasTorIner`/`HasEAStif` (`ElastoDyn_IO.f90:2045-2053`).
- `ValidateTowerData`: legacy-path mode-count checks removed (were
  fatal in `d5a2cd879`); modal-path-only checks now guarded by
  `IF (TwrShapeMod /= TwrShape_Legacy)` (`ElastoDyn_IO.f90:4277`
  region); legacy mode-shape-coefficient validation still runs only
  `IF (TwrShapeMod == TwrShape_Legacy)` (`ElastoDyn_IO.f90:4360`).
- `ReadPrimaryFile`: gains the `TTDspTor` read, placed directly after
  `TTDspSS` in the primary ElastoDyn file (moved out of the tower file;
  `d5a2cd879` commit body); defaults to `0.0_ReKi`
  (`ElastoDyn.f90:190`, `InputFileData%TTDspTor`).

## Interface changes
Source: `git diff 39675cbef e3241c0da -- modules/elastodyn/src/ElastoDyn_Registry.txt`.

- **New input parameter** `TTDspTor` (`ED_InputFile`, `ReKi`, default
  `0.0`): "Initial tower-top twist (used only when `TwTorModes>0`)",
  radians. Lives in the primary ElastoDyn input file, not the tower
  file.
- **`TwrShapeMod` changes type and values.** Was a string switch at
  the base; through `f/twr-modal` and into `f/twr-tor` it is an
  `IntKi` switch with values `1` = legacy 2-mode polynomial, `2` =
  modal N-mode eigensolve (comment text updated from `{0: legacy, 1:
  modal}` to `{1: legacy, 2: modal}` by `d5a2cd879`; the earlier
  `f/twr-modal`-stage comment already used integers 0/1 before this
  branch's final renumbering).
- **Damping/tuner arrays merged, `*M` variants deleted.**
  `TwrFADmp`/`TwrSSDmp`/`FAStTunr`/`SSStTunr` change from fixed-length-2
  arrays to allocatable `{:}` arrays, one value per requested mode, read
  as one comma-separated line each. `TwrFADmpM`, `TwrSSDmpM`,
  `FAStTunrM`, `SSStTunrM` are removed from the Registry (previously
  separate per-mode arrays used only on the modal path).
- **`TwrTorDmp` and `AdjGJSt` lines are always present** in the fixed-
  length tower file; values are unused when `TwTorModes=0`.
- **`TwGJStif`/`TwTorIner` table columns** become optional,
  header-detected columns legal in both shape modes (were documented as
  "modal path, torsion columns only" before this branch).
- **New `ParameterType` fields** (runtime/summary, not user-facing
  inputs): `NTwTorModes`, `TwrTorFreqFE`, `TwrTorFreqED`,
  `TwrTorGenMass`, `TwrTorMaxCij`, `TwrTorDelivZeta`, `TwrTorTipIzz`,
  `DOF_TTor`, `TwrTorSF`, `StiffTTor`, `InerTTor`, `KTTor`, `CTTor`.
- **Backward compatibility / migration:** hard break. Pre-branch tower
  decks (variable-length, string `TwrShapeMod`) do not parse against
  `ReadTowerFile` at this tip. Local notes record a conversion tool,
  `a1-golden/tools/convert_fixed_format.py`, used on affected test
  decks (local notes); it is not part of this branch's diff and does
  not live in the OpenFAST repository.
- **Output channels:** no new channel name. `TTDspTwst` (alias
  `YawBrRDzt`) goes from a hardcoded zero to a live computed value when
  `NTwTorModes>0`; existing decks with `NTwTorModes=0` keep the same
  zero output.

## Results
- Commit `48c02997c` (full 5MW deck, compiled run): `DelivZeta` =
  0.010000 exact; `FreqED` 1.32179 Hz vs FE `FreqFE` 1.32178 Hz (6e-6
  relative difference, attributed to rectangle-rule vs consistent-mass
  integration); `GenMass` 2.486e7 kg·m^2 = 2.04e5 distributed +
  2.466e7 tip term (commit message).
- Commit `d5a2cd879` (post input-format rework, `-ffp-contract=off`
  build): gate 2a FA/SS eigensolve vs Euler-Bernoulli oracle <=3.5e-11;
  gate 3c torsion eigenfrequency relative error 6.5e-11 / 7.7e-9 /
  5.0e-9, TipIzz relative error 1.5e-16; Jacobian gate all legs PASS
  (T1 2.5e-7, T2 7.3e-7, T3 2.5e-7, L1 0.09, L2 9.5e-5); `DelivZeta`
  0.010000 exact; pluck test 0.883% peak error / 1.72e-5 frequency
  error / 3.88e-5 damping-ratio error; sign chain 1.145915627 deg
  exact (commit message).
- TipIzz value `2.465994835304612E+07` confirmed exact across all
  full-RNA decks tested, per `docs/twr-modal-notes.md:558-563`. The
  report-appendix corrigendum below is about this value's relationship
  to an existing report, not a defect in the branch.
- Torsion mode 1 frequency / tip-inertia convention open item (local
  notes, `tower-model-options.md`): compiled torsion mode 1 = 1.304 Hz
  (0.986% vs. a 1.3218 Hz calibration pair), attributed to a 1.36%
  difference between a report appendix's default tip `Izz` (2.61e6
  kg·m², nacelle-only) and the spec formula's value (2.466e7 kg·m²,
  including rotor and transport terms). This figure is local-notes-only
  and is not in a commit message read for this section.

## Testing
- Gate 3c (`3c171c457`): torsion eigenfrequency check against an oracle
  fixture (`check_freqs.py --torlog`, `proto/out/torref-5mw.json`);
  `TipIzz` relative error 1.5e-16 against a 1e-10 tolerance;
  `TorFreqFE` relative errors 6.5e-11 / 7.7e-9 / 5.0e-9 against a 1e-6
  tolerance (modes 2-3 via a `5MW_modal_tor3` variant deck); plus
  13/13 bit-identical legacy invariance and bit-identical 3+3 bending
  modal case (commit message).
- Jacobian gate (`check_tor_jacobian.py`, `c4791faba`/`48c02997c`): q=0
  torsion diagonal vs an ElastoDyn-convention prediction (2.5e-7
  relative), decoupling check (7.3e-7 normalized), side-to-side/torsion
  coupling vs a Kane `axis_tilt` fixture (5.4% relative,
  sign-correct under a documented coordinate-convention flip),
  frozen-diagonal drift (9.5e-5).
- Delivered-zeta gate: fatal check at 1e-6 tolerance that calibrated
  `CTTor` reproduces the requested `TwrTorDmp`, reused from the bending
  mode's MAC-pairing gate (`48c02997c` commit message).
- `e3241c0da` (tip commit) re-ran: legacy gate 13/13 bit-identical,
  5MW_modal bending bit-identical, and a legacy deck edited to mode
  counts 9/9/3 running bit-identical to baseline (commit message).
- `d5a2cd879` re-ran the full ladder after the input-format rework:
  legacy 13/13 bit-identical, bending-only bit-identical to the prior
  tip (9603-line comparison file `a2ctl`), gate 2a, gate 3c, Jacobian
  gate, `DelivZeta`, a 60 s full aero/servo run at DT/4, pluck test,
  gate 3d on both linearization decks, sign chain (commit message).
- `f501db8cc` records a documented gate-3d tolerance deviation: the
  Jacobian gate's T2 decoupling check gates at 1e-6, not an earlier
  plan's pinned 1e-8, because the measured value (7.305e-7) would fail
  1e-8 and `TwrTorSF`/`KTTor`/`CTTor` are single-precision (`ReKi`,
  ~1.2e-7 machine epsilon), making 1e-8 unachievable
  (`docs/twr-modal-notes.md:610-621`).
- Local notes describe a broader final-review pass (0 Critical
  findings, 2 Important harness/doc fixes applied, scoped re-review
  clean) at an earlier tip (`f501db8cc`); this is a local-notes claim,
  not confirmed against a commit message in this task.
- Command not recorded for `check_freqs.py`, `check_tor_jacobian.py`,
  `check_pluck_tor.py`: commit messages name the scripts and gate
  results but do not give invocation commands.

## Caveats and open items
- Relationship to `f/twr-nmodes`: that branch is also an ancestor of
  `f/twr-tor` (via `f/twr-modal`). No separate direct relationship
  exists beyond the shared ancestry already noted on `f/twr-modal`.
- Hard break: pre-branch tower decks do not parse. Conversion tool
  `a1-golden/tools/convert_fixed_format.py` is local-notes-only, not in
  the OpenFAST repository diff reviewed here.
- `docs/twr-modal-notes.md:660-662` records an open "Appendix-B report
  corrigendum": the report's `TipIzz` numbers should be cross-checked
  against this branch's fresh measurement (`2.465994835304612E+07`,
  confirmed exact across all full-RNA decks); it flags a reproducible
  ~1.2-1.36% `FreqED`-vs-compiled shift and leaves the decision to
  update the report text unresolved (left as the branch owner's call). Local notes also
  record this as an open "TipIzz" corrigendum against the report; no
  later commit in this branch closes it.
- `docs/twr-modal-notes.md:663-672` records two unclosed final-review
  minor items: (1) `FillAugMat`'s polar-inertia block projects
  non-zero onto platform roll/pitch partials when platform DOFs are
  active (zero on every fixture tested on this branch; needs a sign
  check on an offshore regression-test deck); (2) `TwrTorSF`/`KTTor`/
  `CTTor` are single precision (`ReKi`), matching the bending arrays,
  which is the direct cause of the ~1e-7-class Jacobian-gate
  decoupling floor recorded in Testing.
- `c4791faba`'s commit body documents an operating constraint, not a
  bug: with `TwTorModes>0` plus a yaw DOF and a servo yaw spring
  (9.03e9 in the tested deck), a real, lightly-damped ~19 Hz mode
  appears (distributed `rhoJ` inertia only ~2e5) that is numerically
  unstable at the stock timestep (`w*DT ~ 0.75`) and requires a
  quarter-size timestep; `48c02997c` notes that 1% damping on the
  1.32 Hz torsion mode does not stabilize it at the stock timestep
  either. This matches a local-notes entry on the same constraint.
- `f/twr-nmodes` exists in this clone alongside `f/twr-modal` and
  `f/twr-tor`. No fourth related branch was found in `git branch -a`.
- `Q_TTor1`/`QD_TTor1`/`QD2_TTor1` modal-coordinate output channels are
  deferred (`684a24a86` commit body), not implemented in this branch.

## Commits
Base is shared with `f/twr-modal` (28 commits, `d07a6ff40`..`39675cbef`,
listed in that section). Commits added on top of `f/twr-modal`'s tip:

| SHA | Subject | What it does |
|---|---|---|
| `a6475b8f0` | feat(ED): A2 wiring -- torsion DOF block, properties, TTDspTor IC | Registry/Types torsion fields, `Init_DOFparameters`/`SetTowerDOFMap` torsion DOF wiring, `TTDspTor` read into the modal tower-file block; dynamics still inert behind a temporary fatal guard |
| `3c171c457` | feat(ED): A2 torsion eigensolve + tip Izz (gate 3c 1e-6) | `TwrModalShapesTor` fixed-free 1-D GJ/rhoJ finite-element eigensolve, tip yaw inertia formula, `psi(L)=+1` normalization; moves (does not remove) the fatal guard |
| `c4791faba` | feat(ED): A2 runtime torsion -- coordsys twist, PAngVel rows, polar inertia, KTTor/CTTor rows, lin states | Full coupling into `SetCoordSy`/`PAngVel*`, `FillAugMat` polar inertia and `KTTor` rows, linearization-state registration; removes the fatal guard; fixes a mass-matrix indefiniteness bug from a missing partial-load column block |
| `48c02997c` | feat(ED): A2 torsion matrices + with-tip coupled damping + .sum (delivered-zeta fatal) | `MTTor` assembly including the tip term, with-tip coupled damping calibration producing `CTTor`/`TwrTorFreqED`/`TwrTorGenMass`/`TwrTorDelivZeta`, fatal 1e-6 delivered-zeta gate, `.sum` torsion table; fixes a tip-fill-ordering sequencing bug |
| `684a24a86` | feat(ED): A2 torsion output -- activate TTDspTwst/YawBrRDzt (tip twist) | Activates the existing `TTDspTwst`/`YawBrRDzt` output channel for torsion instead of adding a new channel; defers modal-coordinate channels |
| `54f3f1189` | docs(ED): A2 torsion verification ladder + notes + handover | Documentation: full gate re-run evidence, extends `docs/twr-modal-notes.md`, writes a handover document (outside this repository) |
| `f501db8cc` | docs(ED): record gate-3d tolerance rationale + T2 deviation (final review) | Documentation: records the 1e-6-vs-1e-8 tolerance rationale, the polar-inertia platform-coupling caveat, and the `ReKi`-precision choice |
| `d5a2cd879` | feat(ED): fixed-length tower input format -- integer TwrShapeMod, merged damping/tuner arrays, TTDspTor to primary file | Rewrites `ReadTowerFile` to a single fixed-length path; `TwrShapeMod` becomes an integer; merges per-mode damping/tuner arrays into one line each; deletes `*M` Registry variants; moves `TTDspTor` to the primary file; hard break for old decks |
| `e3241c0da` | feat(ED): ignore tower mode-count inputs on the legacy path | Overwrites `TwFAModes`/`TwSSModes`/`TwTorModes` with 2/2/0 at read on the legacy path instead of making a mismatch fatal |

## References
- `docs/twr-modal-notes.md` (in branch; extended relative to
  `f/twr-modal`'s version, 675 vs. 474 lines per `git diff --stat`)
- `docs/a1-nmode-refactor-notes.md` (in branch, shared with
  `f/twr-modal`, no `f/twr-tor`-specific changes)
- Related branch: `f/twr-modal` (parent, see previous section)
- Related branch: `f/twr-nmodes` (shared ancestor via `f/twr-modal`)

## Glossary
- **A2** — label for the tower-torsion DOF feature, this branch's own 7 commits added on top of `f/twr-modal`.
- **Gate 2a** — the FA/SS eigensolve-vs-Euler-Bernoulli-oracle frequency check, inherited from `f/twr-modal`.
- **Gate 3c** — the torsion eigenfrequency check against an oracle fixture (`check_freqs.py --torlog`), including the TipIzz relative-error check.
- **Gate 3d** — the full-verification-ladder name for the Jacobian-gate check, run on both linearization decks.
- **GJ** — torsional (St. Venant) stiffness, used in the torsion finite-element solve.
- **L1, L2** — two of the five labelled legs of the Jacobian gate (`check_tor_jacobian.py`); their relative-error values are reported in Results, but which check each leg maps to is not stated in the sources read.
- **rhoJ** — mass polar moment of inertia per unit length, used in the torsion finite-element solve.
- **T1, T2, T3** — three of the five labelled legs of the same Jacobian gate; T2 is identified as the decoupling check; T1/T3's exact mapping is not stated in the sources read.
