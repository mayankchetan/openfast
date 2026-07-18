# ElastoDyn tower modal path (`TwrShapeMod=modal`) — implementation notes

This note documents the A1' (`f/twr-modal`) internal FA/SS eigensolve tower
mode path in `ElastoDyn.f90`, in particular the item-9 coupled damping
calibration decided during Task 5 (Global Constraints "option 2",
2026-07-17, revised same day after adversarial review).

## Coupled damping construction (item 9)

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

## Changelog

- **2026-07-18** (`f/twr-modal`, Task 5): added `TwrShapeMod=modal` internal
  FA/SS eigensolve tower mode path — `TwrModalShapes`/`TwrModalShapesDir`
  (FE eigensolve, normalization, Hermite tabulation of `TwrFASF`/`TwrSSSF`)
  and `TwrModalDampingAndChecks` (ED-metric cross-coupling report, downstream
  ED-metric frequency cross-check, coupled damping-matrix construction with
  fatal delivered-zeta gate). Legacy `TwrShapeMod=0` (polynomial) path is
  unchanged and remains bit-exact (`a1-golden` 7-case gate).
