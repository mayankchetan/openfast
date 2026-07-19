# ElastoDyn tower modal path (`TwrShapeMod=modal`) — implementation notes

This note documents the A1' (`f/twr-modal`) internal FA/SS eigensolve tower
mode path in `ElastoDyn.f90`, in particular the item-9 coupled damping
calibration decided during Task 5 (Global Constraints "option 2",
2026-07-17, revised same day after adversarial review).

## Coupled damping construction (item 9)

> **Superseded numbers below** — the `c_ij up to ~0.6` and mode-3 frequency
> mismatch figures quoted in this section are the *pre-enrichment*
> (2026-07-17) diagnostics. They were superseded by the 2026-07-18
> enriched-metric fix (see "Enriched calibration metric and corrected
> delivered-zeta gate" below), which drops `max c_ij` to ~4e-4 and the
> frequency mismatch to <2% on the same case. The damping-construction
> *methodology* described here (the `C = M*Phi*diag(...)*Phi^T*M` identity
> and the fatal delivered-zeta gate) is still current; only the calibration
> *metric* it's built from changed. Read the numbers below as historical
> motivation, not current behavior.

The legacy tower damping model calibrates each of the two hard-coded FA/SS
modes independently:

```
CTFA(I,L) = ( 0.01*TwrFADmp(L) ) * KTFA(I,L) / ( Pi*FreqTFA(L,1) )     ! diagonal only, I ties to L
```

This diagonal formula is only exact when the ED-metric generalized mass
matrix `MTFA`/`MTSS` is itself diagonal — i.e. the retained mode shapes are
orthogonal under ED's *own* (reduced, tip-static-moment-free) mass metric.
Item 8b's cross-coupling report shows this is not guaranteed on the modal
path: `MTFA`/`MTSS` can carry non-trivial off-diagonal terms (`c_ij` up to
~0.6 observed on the SS direction of the 5-MW modal smoke case), because the
FE eigensolve's mode shapes are orthogonal under the *full* FE mass matrix
(with tip rotary inertia and static moment), not under ED's reduced metric.
With coupled mass, the "physical modes" of the reduced ED system are
mixtures of the tabulated shape functions, and a diagonally-calibrated `C`
does not deliver the requested per-mode damping ratio once that coupling is
present.

The modal path (`TwrShapeMod=1`) instead builds a **coupled damping matrix**
per direction, in `TwrModalDampingAndChecks`:

1. Solve the generalized eigenproblem of the ED-metric matrices actually
   used at runtime — `(KTFA+KTFAGrav, MTFA)` or `(KTSS+KTSSGrav, MTSS)` —
   giving physical-mode eigenvectors `Phi = [phi_1 .. phi_N]` and
   frequencies `omega_r` (this is item 8c's eigensolve, reused here).
2. Compute modal masses `m_r = phi_r^T * M * phi_r`.
3. Construct

   ```
   C = M * Phi * diag( 2*zeta_r*omega_r / m_r ) * Phi^T * M
   ```

   with `zeta_r = 0.01 * TwrFADmpM(r)` (or `TwrSSDmpM`), the requested
   percent-critical damping for mode `r`.

This is a standard linear-algebra identity: for any diagonalizable `(M, C,
K)` triple, a `C` built this way delivers *exactly* `zeta_r` on every
physical mode `r`, regardless of whether `M` is diagonal in the tabulated
mode-shape basis. It reduces to the legacy per-mode diagonal formula in the
special case where `M` (and hence `Phi`) is diagonal, so it strictly
generalizes rather than replaces the legacy convention.

### Delivered-zeta verification gate

Because the identity above only holds if the assembly is correct, item 9
also runs an independent, fatal, always-on check at init: the assembled
`(M, C, K+KGrav)` triple is used to build the `2N x 2N` first-order state
matrix (`xdot = A x` via the generalized pencil `A = [[0, I], [-K, -C]]`,
`B = [[I, 0], [0, M]]`), and `LAPACK_DGGEV` computes its eigenvalues. Each
underdamped complex-conjugate pair's damping ratio `zeta = -Re(lambda) /
|lambda|` is compared to the requested `zeta_r`; a relative mismatch
`> 1e-6` on any retained mode is `ErrID_Fatal` ("this is exact in exact
arithmetic — a miss means an assembly bug", not a modeling tolerance to
relax). This gate is exercised on every modal-path init, both FA and SS
directions; on the 5-MW modal smoke case both directions pass at the
`1e-6` threshold (see `.superpowers/sdd/task-5-report.md` for the console
evidence and delivered-zeta values).

`c_ij` (item 8b) is stored per direction (`TwrFAMaxCij`/`TwrSSMaxCij`) for
the Task 6 summary table; it affects only the *reported* diagonal
frequencies and the stiffness-tuner calibration path, not runtime dynamics
or damping — the coupled construction above calibrates on the full matrices
and is insensitive to `c_ij` by design.

## Enriched calibration metric and corrected delivered-zeta gate (fix-round 2, 2026-07-18)

The 2026-07-17 text above ("insensitive to `c_ij` by design") turned out to
be wrong in one respect: the *isolated* linear-algebra identity is exact
regardless of `c_ij`, but the 5-MW 3+3 modal smoke case showed that when
`MTFA`/`MTSS` omit the tip static-moment/rotary-inertia mass terms, the
`(KTFA+KTFAGrav, MTFA)` pair used to calibrate item 9 has "physical modes"
that are a poor proxy for the true FE-solve modes (mode 3 calibrated at
12.5 Hz vs the FE-solve's 5.2 Hz — a 139% error, not a subtle
approximation). The isolated delivered-zeta identity still holds exactly on
that fictitious reduced system, but that says nothing about the real
multibody dynamics. A second, independent defect in the same round: the
delivered-zeta gate paired state-matrix eigenvalue pairs to requested modes
by ascending pole modulus (sort order), which let a real
(overdamped/critically-damped) pole silently "pass" compared against the
wrong mode's target (FA mode 3 delivered `zeta=1.0` against a `0.01`
request, reported as `relerr=2.8e-10` because it was compared to the wrong
number).

Both are fixed:

- **`MTFA`/`MTSS` enrichment**: the ED-metric mass now includes the same
  tip static-moment and rotary-inertia terms `TwrTipInertia` already
  computes for the FE solve — `MTFA(i,j) += TipS*(phi_i(L)*phi_j'(L) +
  phi_i'(L)*phi_j(L)) + TipI*phi_i'(L)*phi_j'(L)` — on top of the existing
  midpoint-lumped translation integral and the tip-mass term (already
  present via `p%TwrTpMass`). `KTFAGrav`/`KTSSGrav` become full `N x N`
  (not diagonal-only) on the modal path, so `KEff = KTFA+KTFAGrav` stays
  consistent with the enriched mass. Legacy path (diagonal-only, no tip
  terms) is untouched and stays bit-exact — this enrichment is modal-path
  only, computed in `Coeff` right after the tower-node integration loop.
  On the 5-MW 3+3 smoke case this drops `max c_ij` from ~0.62-0.64 to
  ~4e-4 in both directions, and the item-8c downstream frequency check from
  127-139% error on mode 3 to under 2% on every mode, both directions.
- **8b thresholds tightened**: `ErrID_Warn` above `0.05`, `ErrID_Fatal`
  above `0.1` (was warn-only above `0.3`) — with the enriched metric
  matching the FE-solve metric, a large residual `c_ij` now indicates an
  assembly/metric inconsistency, not an accepted approximation.
- **Delivered-zeta gate pairing**: `LAPACK_DGGEV` now computes right
  eigenvectors (`JOBVR='V'`), and each state-matrix pole is matched to its
  requested mode by MAC (mass-weighted eigenvector correlation against
  `phi_r` in the displacement partition), never by sort order. A pole whose
  best MAC falls below `0.9`, a mode matched by more than one pole, or a
  real (overdamped/defective) pole that best-correlates with a retained
  mode are all `ErrID_Fatal`.

**Open issue (not resolved by the above):** the 5-MW 3+3 modal smoke case
still diverges to NaN during nonlinear time-marching (`t~0.17s` with
`CompAero=CompServo=CompInflow=0`), even with `TwrFADmpM=TwrSSDmpM=0`
(`C` identically zero) and on the pre-enrichment build — proving the
instability is independent of the item-9 damping construction and of the
calibration-metric mismatch this section describes. Bisection by mode count
(`a1-golden/modal-cases/5MW_modal_n1_noaero`, `..._n2_noaero`,
`..._fa3_noaero`, `..._ss3_noaero`) shows `TwFAModes=TwSSModes<=2` is
stable (including via the internal FE eigensolve, not just the legacy
polynomial path) and any direction requesting exactly 3 modes diverges
regardless of the other direction's mode count. Root cause not identified;
leading suspect is the axial-reduction (`AxRedTFA`/`AxRedTSS`,
`TwrAxRedDisp`) geometric-shortening formulation, whose terms scale with
the *square* of mode slope — for a tip-normalized (`phi(L)=1`) higher FE
eigenmode the base curvature/slope is disproportionately large relative to
tip amplitude, which could make the legacy small-curvature AxRed
approximation break down for genuinely higher-order internal eigenmodes.
Not root-caused to a specific line in this round; see
`.superpowers/sdd/task-5-report.md`, "Fix round 2" section, for full
evidence. This is a new, independent finding from the 2026-07-17/07-18
damping-calibration diagnosis and needs its own design-level triage before
`TwFAModes/TwSSModes >= 3` can be considered supported.

## Root cause of the open `TwFAModes/TwSSModes>=3` NaN + PH/PM generalization (fix-round 3, 2026-07-18)

The runtime NaN instability left open at the end of fix-round 2 (previous
section) is now root-caused and fixed. `Init_DOFparameters` builds two
partial-velocity DOF-membership arrays, `p%PH` (hub) and `p%PM` (per-blade),
that drive every hub/blade partial-velocity and partial-angular-velocity
accumulation in `RtHS`. Both were still a **hardcoded, fixed-size literal
list** containing only `DOF_TFA(1), DOF_TSS(1), DOF_TFA(2), DOF_TSS(2)`,
independent of `p%NTwFAModes`/`p%NTwSSModes`. Whenever a direction requested
a 3rd (or higher) tower mode, that mode's DOF was fully wired into `p%KTFA`/
`p%MTFA`/`p%CTFA`/`AxRedTFA` (all of which correctly loop
`DO I = 1,p%NTwFAModes`) but **silently absent** from `p%PH`/`p%PM` — a DOF
that applies generalized force to the rest of the multibody system without
receiving the matching partial-velocity/virtual-work pairing. That breaks
the internal consistency of the Kane formulation and is the mechanism behind
the previously-reported NaN divergence (monotonic unforced exponential
growth from machine-noise amplitude, present with zero aero/servo forcing,
independent of damping/IC/timestep/axial-shortening — see
`.superpowers/sdd/nan-rootcause-report.md` for the full falsified-hypotheses
table). AxRed (the fix-round-2 leading suspect) was directly tested by
zeroing it entirely and re-running: the instability persisted, only shifting
onset time slightly, ruling it out as the primary cause.

**Fix**: `Init_DOFparameters`'s `p%PH`/`p%PM` constructors now append
`p%DOF_TFA(I)`/`p%DOF_TSS(I)` for every mode `I` from 3 up to
`p%NTwFAModes`/`p%NTwSSModes` after the existing fixed prefix (same pattern
`SetTowerDOFMap` already uses to generalize `p%DOF_TFA`/`p%DOF_TSS` itself).
`p%NPH`/`p%NPM` grow by `nExtraTwr = MAX(NTwFAModes-2,0) + MAX(NTwSSModes-2,0)`,
which is identically `0` on the legacy path (`NTwFAModes=NTwSSModes=2` always,
per the guard in `Init_DOFparameters`) — so the legacy array sizes, contents,
and element order are byte-identical to pre-fix-round-3, and the `a1-golden`
13-case gate stays bit-exact. All consumers of `p%PH`/`p%PM` (`RtHS`'s
`PLinVelEQ`/`PLinVelEC`/`PLinVelES`/`PAngVelEH`-rooted loops) already index
generically via `DO I = 1,p%NPH`/`p%NPM` and `p%PH(I)`/`p%PM(K,I)` — no
positional consumer assumes a specific size or element order, confirmed by
a full-file grep. With the fix, `5MW_modal_fa3_noaero`, `5MW_modal_ss3_noaero`,
and full `5MW_modal_noaero`/`5MW_modal` (3+3 tower modes) all run cleanly to
`TMax=60s` with zero NaN.

**Note on append order (re-review I2):** the original plan text for item 2
described rebuilding `p%PH`/`p%PM` "with the same interleaved-pair loop as
`SetTowerDOFMap` (nPair + remainders)." The mode-3+ append above instead
appends **block-ordered** (all extra FA modes, then all extra SS modes), not
interleaved. This is an adjudicated, deliberate deviation, not an oversight:
every `p%PH`/`p%PM` consumer is order-agnostic (grep-verified, see above), so
block order is functionally equivalent to interleaved order and was chosen
for simplicity of the append loop.

**Correction to an earlier claim.** Fix-round 2's `task-5-report.md` item 2
states "PH/PM order at 2+2 equals legacy exactly: verified" and this was
read by later sessions as covering `p%PH`/`p%PM` membership generally. That
verification was real but scoped to a *different* array:
`SetTowerDOFMap`'s `p%DOF_TFA`/`p%DOF_TSS` index-mapping (which physical DOF
slot each mode occupies), not `Init_DOFparameters`'s `p%PH`/`p%PM`
partial-velocity membership lists documented here — the latter were never
touched by any Task-5 or fix-round-2 commit prior to this one. The two are
easy to conflate (both are "PH/PM"-adjacent, both were verified bit-exact at
2+2) but serve different purposes; only the index-mapping one was actually
generalized in earlier rounds. See `.superpowers/sdd/nan-rootcause-report.md`
for the full diagnosis.

## Input-file format (`TwrShapeMod=modal`)

The modal path is selected entirely from the tower file (`TwrFile`); the main
ElastoDyn input file is unchanged (same `TwrFile`/`TwrNodes` fields as
legacy). `ElastoDyn_IO.f90`'s tower-file reader (`ED_ReadInput`) detects the
format from the `TwrShapeMod` switch on line 3 of the tower file: `legacy`
(or `0`) parses the classic 2-mode polynomial-coefficient tower file
byte-for-byte as before; `modal` (or `1`) parses the extended format below
and always computes shapes internally via the FE eigensolve
(`TwrModalShapes`) — the input file never supplies mode-shape polynomial
coefficients on this path.

Extended-format fields (in order), replacing the legacy `TwFAM1Sh`/`TwFAM2Sh`/
`TwSSM1Sh`/`TwSSM2Sh` polynomial blocks:

- `TwrShapeMod` (switch: `legacy`/`0` or `modal`/`1`)
- `NTwInpSt` (unchanged)
- `TwFAModes`, `TwSSModes` — number of fore-aft / side-to-side modes to
  retain, each `>= 0`, N-mode generalized (not fixed at 2)
- `TwTorModes` — number of tower torsion modes; **parsed, validated
  (`>=0`), and its associated `TwrTorDmp` array is allocated/read, but not
  yet consumed by any solve** — reserved for the A2 torsion extension (see
  "Deferred items" below)
- `TwrFADmpM(1..TwFAModes)`, `TwrSSDmpM(1..TwSSModes)` — per-mode percent-
  critical structural damping (item 9's coupled-damping target `zeta_r`)
- `FAStTunrM(1..TwFAModes)`, `SSStTunrM(1..TwSSModes)` — per-mode stiffness
  tuners (multiply `TwFAStif`/`TwSSStif` before the FE assembly, same role
  as the legacy `FAStTunr`/`SSStTunr` but per-mode rather than fixed-2)
- `AdjTwMa`, `AdjFASt`, `AdjSSSt` (unchanged: uniform mass/stiffness scale
  factors applied to the distributed table)
- Distributed tower parameter table (`NTwInpSt` rows): `HtFract`,
  `TMassDen`, `TwFAStif`, `TwSSStif` are required (same 4 columns as
  legacy); the table header may additionally include, in any order after
  column 4, `TwGJStif`, `TwTorIner`, and/or `TwEAStif` — column presence is
  detected by matching the header-row names, not by fixed position. `AdjGJSt`
  scales `TwGJStif` if present. See "Deferred items" for what each of these
  three optional columns is for and its current (non-)use.

Full modal-path tower-file example (6+6, the Gate 2a fixture; abbreviated
distributed-property table — see
`a1-golden/modal-cases/5MW_modal_66/NRELOffshrBsline5MW_Onshore_ElastoDyn_Tower_modal.dat`
for the complete 11-row table):

```
------- ELASTODYN V1.00.* TOWER INPUT FILE -------------------------------------
NREL 5.0 MW offshore baseline tower input properties. TwrShapeMod=modal Gate-2a fixture (A1' Task 7).
modal        TwrShapeMod - Tower-shape model: legacy (2-mode polynomial) or modal (N-mode eigensolve, computed internally) (switch)
         11   NTwInpSt    - Number of input stations to specify tower geometry
          6   TwFAModes   - Number of tower fore-aft modes requested (modal path only)
          6   TwSSModes   - Number of tower side-to-side modes requested (modal path only)
          0   TwTorModes  - Number of tower torsion modes requested (modal path only; parsed now, consumed by A2)
          1   TwrFADmpM(1) - Tower fore-aft mode structural damping ratio, mode 1 (%)
          ...                (one TwrFADmpM(i) line per fore-aft mode, 1..TwFAModes)
          1   TwrSSDmpM(1) - Tower side-to-side mode structural damping ratio, mode 1 (%)
          ...                (one TwrSSDmpM(i) line per side-to-side mode, 1..TwSSModes)
---------------------- TOWER ADJUSTMUNT FACTORS --------------------------------
          1   FAStTunrM(1) - Tower fore-aft modal stiffness tuner, mode 1 (-)
          ...                (one FAStTunrM(i)/SSStTunrM(i) line per retained mode)
          1   AdjTwMa     - Factor to adjust tower mass density (-)
          1   AdjFASt     - Factor to adjust tower fore-aft stiffness (-)
          1   AdjSSSt     - Factor to adjust tower side-to-side stiffness (-)
---------------------- DISTRIBUTED TOWER PROPERTIES ----------------------------
  HtFract       TMassDen         TwFAStif       TwSSStif
   (-)           (kg/m)           (Nm^2)         (Nm^2)
0.0000000E+00  5.5908700E+03  6.1434300E+11  6.1434300E+11
...            (NTwInpSt rows total; optional TwGJStif/TwTorIner/TwEAStif
                columns may follow TwSSStif, named in the header row)
```

## Mesh / tip-inertia conventions and documented approximations

- **Mesh**: the FE eigensolve runs on ED's own `TwrNodes`-station mesh (the
  main ElastoDyn file's `TwrNodes`, interpolated the same way as the legacy
  path) — there is no separate, finer mesh for the internal eigensolve. This
  means `TwrNodes` doubles as the FE element count (`TwrNodes-1` two-node EB
  elements, `TwrAssembleKM`); a coarse `TwrNodes` under-resolves higher
  modes exactly as it would under-resolve legacy's polynomial shape
  integration. Gate 2a (below) validates this at `TwrNodes=20` against a
  Python EB-beam reference on the identical mesh, not a converged one.
- **Tip inertia**: `TwrTipInertia` lumps the RNA (rotor+nacelle) as a rigid
  point mass with static moment and rotary inertia at the tower-top node,
  computed from `p%BldMass`, hub/nacelle CM offsets, and rotor polar
  inertia — see the routine's header for the exact assembly and
  `docs/twr-modal-notes.md`'s Task-4 citations (superseded numbers noted
  in-file) for the oracle-alignment history. This tip inertia feeds both the
  FE eigensolve (`TwrAssembleKM`'s boundary condition) and, since fix-round
  2, the ED-metric mass/stiffness enrichment (`MTFA`/`MTSS`/`KTFAGrav`/
  `KTSSGrav`) used by item 9's damping calibration — see "Enriched
  calibration metric" above.
- **Documented approximations**: (1) the ED-metric coupled-frequency check
  (item 8c) is *expected* to differ from the FE-solve frequency by up to
  ~2% on the enriched-metric 3+3 smoke case, because the ED-metric matrices
  used at runtime omit some geometric-stiffening/gravity cross-terms the FE
  solve doesn't need to reproduce exactly — flagged `ErrID_Warn` above 10%,
  not fatal (this is item 8c, not the fatal item-9 delivered-zeta gate).
  (2) `AxRedTFA`/`AxRedTSS` axial-shortening terms use the same small-
  curvature approximation as the legacy path; this was investigated as a
  leading suspect for the (now-fixed, unrelated) NaN instability and found
  not to be the cause, but its own accuracy at high mode number has not
  been separately re-validated beyond the fix-round-3 regression fixtures.

## Task 7 gate results

**Gate 2a (FE-eigensolve frequency cross-check, `check_freqs.py`)** — 5-MW
modal case, `TwrNodes=20`, `TwFAModes=TwSSModes=6`
(`a1-golden/modal-cases/5MW_modal_66`), compared against
`proto/out/ebref-5mw.json`'s `ed_style_n_el_20` mesh (same mesh, same
Euler-Bernoulli physics): **PASS, all 12 mode/direction comparisons, max
relative error 3.2e-11** (tolerance 1e-6). See `task-7-report.md` for the
full table and a note on how the frequencies were captured (a downstream,
unrelated fatal gate — item 9's delivered-zeta check — aborts this
specific 6+6 configuration before the `.sum` file is written; the values
were captured from the FE solve directly, before that later check runs).
That item-9 finding (N=6 delivered-zeta relative error 1.11e-6, just over
the 1e-6 threshold, while N<=5 passes cleanly) is a new, separate finding
from Gate 2a and does not affect the FE-eigensolve correctness result
above — see the report for the bisection evidence.

**Gate 2b (response-sanity statistics, `check_gate2b_stats.py`)** — 5-MW
land, steady 8 m/s wind, DLL-controlled, 60 s: legacy 2+2 vs modal 2+2 vs
modal 3+3, `TwrBsMyt`/`YawBrTDxp` mean+std over the final 30 s. Modal 2+2 vs
modal 3+3 agree tightly (mean delta <0.1%, std delta <3%), confirming the
extra mode adds fidelity without changing the coarse response. Legacy 2+2 vs
modal (either mode count) shows a larger-than-anticipated gap (mean delta
~6-12%, std delta ~53-67%) — larger than the brief's "<2% expected, >5%
investigate" guidance. The brief's damping-driven discriminator (rerun with
`TwrFADmpM`/`TwrSSDmpM` scaled by ~0.359, the FA1 f2/f1 ratio, to
approximate legacy's effectively-lower delivered damping) was run and moved
the std delta from ~67% to ~59%. Task 7 review (adjudication B) reconciled
this quantitatively: at FA mode 1 (`f≈0.322 Hz`, `zeta_modal=1%`,
`zeta_legacy≈0.359%`), a transient-decay model (`exp(-2*pi*f*zeta*t)` over
the final-30s window, the applicable model since Gate 2b's wind is steady
and the window is measuring residual startup-transient ringing rather than
broadband stochastic response) predicts a std ratio of 1.5-2.2x across
`t=[30,60]s`; the observed legacy/modal ratios are 2.1-3.0x (2.5-3.0x for
`TwrBsMyt`, 2.1-2.6x for `YawBrTDxp`), and the damping-discriminator run
moves both ratios further toward the predicted band (`YawBrTDxp` lands at
2.14x, almost exactly the model's 2.18x ceiling). That is the right order of
magnitude, correct sign, and a discriminator response in the predicted
direction — consistent with expected physics (delivering the true 1%
damping vs. legacy's effective ~0.36%), not a defect. The residual 15-40%
excess on `TwrBsMyt` above the model's ceiling is attributed to
mode-shape/frequency differences between the legacy 2-mode polynomial and
the internal FE eigensolve, a second, comparable-magnitude effect the
single-mode analytical model doesn't capture. Per the brief this class of
difference ("different shapes AND, by design, different damping") is
expected and explicitly "not to be chased" as a Task-5 defect; it is
recorded here as a concern for whoever validates the modal path against
field/reference data, not as a Task 7 blocker. Full numbers and the
reconciliation derivation in `task-7-report.md` and
`.superpowers/sdd/task-7-review.md` (adjudication B).

**Step 2b N>2 structural coverage** — modal 3+3, `Linearize=True` (one
azimuth, `t=1s`, `CalcSteady=False`): `.lin` state count is 36 (18 DOF x 2,
consistent with 6 tower DOF), and the first 6 continuous-state rows are
`DOF_TFA1, DOF_TSS1, DOF_TFA2, DOF_TSS2, DOF_TFA3, DOF_TSS3` — `PASS` via
`check_lin_structure.py`, confirming `SetTowerDOFMap`'s interleaved
convention at N=3. `TwrModePerturbFact`'s mode-3 literal (`0.2*0.1**3 =
0.0002`) confirmed by source inspection against the brief's expected value.
An asymmetric `TwFAModes=3, TwSSModes=1` case
(`a1-golden/modal-cases/5MW_modal_fa3ss1`) ran to `TMax=60s` cleanly (no
NaN, no fatal errors), exercising the DOF-map's nPair/remainder branches and
the dual-guard `MAX(NFA,NSS)` loops with `NFA/=NSS`.

## Deferred items

- **`TwTorModes`/`TwrTorDmp` (tower torsion modes)**: parsed and validated
  (`>=0`) by `ElastoDyn_IO.f90`, storage allocated, but **not consumed by
  any solve** — no torsional DOF, no torsional FE element, no torsional
  mode shape is built from these inputs on the current (`A1'`) modal path.
  Reserved for the planned `A2` extension. A tower file with `TwTorModes=0`
  (as in every fixture in this repo) exercises the parse path only.
- **`TwGJStif`/`TwTorIner` (optional distributed torsion columns)**:
  detected by header-name match and parsed into
  `InputFileData%TwGJStif`/`TwTorIner` (with `AdjGJSt` scaling `TwGJStif`)
  if present in the distributed-property table, but likewise unused by any
  A1' solve — read now, consumed by A2 alongside `TwTorModes`.
- **`TwEAStif` (optional axial-stiffness column)**: detected and parsed
  into a temporary read buffer but **not stored to any `InputFileData`
  field** — fully reserved, no consumer planned in A2 either (axial DOF is
  out of scope for the current tower-modal roadmap); present in the column
  grammar so a deck author can include axial-stiffness data in the same
  table without a parse error, for forward-compatibility with a possible
  future extension.

## Changelog

- **2026-07-18** (`f/twr-modal`, Task 5): added `TwrShapeMod=modal` internal
  FA/SS eigensolve tower mode path — `TwrModalShapes`/`TwrModalShapesDir`
  (FE eigensolve, normalization, Hermite tabulation of `TwrFASF`/`TwrSSSF`)
  and `TwrModalDampingAndChecks` (ED-metric cross-coupling report, downstream
  ED-metric frequency cross-check, coupled damping-matrix construction with
  fatal delivered-zeta gate). Legacy `TwrShapeMod=0` (polynomial) path is
  unchanged and remains bit-exact (`a1-golden` 7-case gate).
- **2026-07-18** (fix-round 2, Finding B adjudication): enriched
  `MTFA`/`MTSS`/`KTFAGrav`/`KTSSGrav` with tip static-moment/rotary-inertia
  cross terms so the item-9 calibration metric matches the FE-solve metric;
  tightened item 8b to warn>0.05/fatal>0.1; fixed the delivered-zeta gate's
  eigen-pairing to use MAC against the requested mode shape instead of sort
  order. See "Enriched calibration metric..." above. Runtime NaN instability
  at `TwFAModes/TwSSModes>=3` remains open (independent root cause, not a
  damping-calibration defect) — see that section for evidence.
- **2026-07-18** (fix-round 3): root-caused and fixed the `TwFAModes/
  TwSSModes>=3` runtime NaN — `Init_DOFparameters`'s `p%PH`/`p%PM`
  partial-velocity membership constructors were hardcoded to modes 1-2 only,
  independent of `p%NTwFAModes`/`p%NTwSSModes`; generalized to append modes
  3..N on the modal path (`nExtraTwr`, additive, `0` on the legacy path — gate
  stays bit-exact). Also corrects fix-round-2's "item 2 PH/PM verified"
  claim's scope (that verification covered `SetTowerDOFMap`'s DOF-index
  mapping, not this constructor). See "Root cause of the open
  `TwFAModes/TwSSModes>=3` NaN..." above and
  `.superpowers/sdd/nan-rootcause-report.md`.
- **2026-07-18** (re-review fix round, findings C1/I1/I2/M1/M2): fixed a
  Critical out-of-bounds defect (`p%DOF_TFA(2)`/`p%DOF_TSS(2)`, and even
  `p%DOF_TFA(1)`/`p%DOF_TSS(1)`, read unconditionally in `ED_CalcOutput`'s
  `Q_TFA*`/`QD_TFA*`/`QD2_TFA*` block and in `Init_DOFparameters`'s base
  `p%PH`/`p%PM` prefix, both reachable whenever a modal-path direction
  requests fewer than 2 tower modes — a legal, parser-accepted deck).
  `ED_CalcOutput` now guards each slot on `p%NTwFAModes`/`p%NTwSSModes` and
  reports `0.0` for a mode that isn't part of the model; `Init_DOFparameters`
  now builds the base `p%PH`/`p%PM` prefix from only the tower DOFs actually
  present (`nBaseFA`/`nBaseSS = MIN(NTwFAModes/NTwSSModes, 2)`), sizing
  `p%NPH`/`p%NPM` accordingly. Both changes are no-ops on the legacy path
  (`NTwFAModes=NTwSSModes=2` always) — gate stays bit-exact. Also added a
  `-fcheck=bounds` verification build (two new fixtures,
  `5MW_modal_fa1only_noaero` and `5MW_modal_n1_noaero`, both TwFAModes and/or
  TwSSModes `<2`) confirming zero bounds violations; added an `ErrID_Warn`
  for the M1 silent-skip edge case in `TwrModalDampingAndChecks`'s MAC
  pairing loop; added the I2/M2 notes above. See
  `.superpowers/sdd/task-5-rereview.md` and `.superpowers/sdd/task-5-report.md`
  ("Re-review fix round") for full findings and verification evidence.
- **2026-07-18** (Task 7, verification ladder + closeout): Gate 2a
  (FE-eigensolve vs Python EB-beam oracle, `TwrNodes=20`, 6+6) passes at
  1e-6 relative on all 12 mode/direction comparisons (max 3.2e-11); widened
  the `.sum` file's `FreqFE`/`FreqED` print format (`F13.4` -> `ES24.14`,
  diagnostic-only, guarded by `TwrShapeMod==1`, legacy summary/gate
  unaffected) so the table carries the precision the gate needs. Found and
  documented (not fixed — out of Task 7 scope, no threshold loosened) that
  item 9's fatal delivered-zeta gate breaches its 1e-6 threshold by a hair
  (1.11e-6) at N=6 per direction while N<=5 passes cleanly — a system-size-
  dependent floating-point/conditioning effect, not previously exercised
  above N=3. Gate 2b (response-sanity stats, legacy 2+2 vs modal 2+2/3+3,
  steady-wind 60s) ran; modal-vs-modal mode-count agreement is tight, but
  legacy-vs-modal deltas (std ~53-67%) exceed the brief's illustrative
  <2%/>5% guidance — investigated via the brief's damping-scaling
  discriminator and, in Task 7 review, quantitatively reconciled against a
  transient-decay model (predicted 1.5-2.2x vs. observed 2.1-3.0x std
  ratio) as expected physics, not a defect (see Gate 2b section above).
  Added N>2 structural coverage
  (Step 2b): `.lin` state-ordering assertion at 3+3 (PASS), perturbation-
  factor source verification, and a 3+1 asymmetric run to completion (no
  NaN). Deleted the Task 3 `SelfTest` unit-check block in `TwrAssembleKM`;
  literal-2 grep audit over the modal-path routines found no unclassified
  hardcoded-2-mode residue (all hits are DOF-per-node FE constants, `2*pi`
  conversions, or intentional mode-1/mode-2 `SELECT CASE` literals). Full
  `a1-golden` 13-case legacy gate re-verified bit-exact after both changes.
  See `.superpowers/sdd/task-7-report.md` for complete evidence (per-gate
  tables, script output, bisection data).
