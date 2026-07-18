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
