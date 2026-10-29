!**********************************************************************************************************************
! LICENSING
! Copyright (C) 2026 National Renewable Energy Laboratory
!
! Licensed under the Apache License, Version 2.0 (the "License");
! you may not use this file except in compliance with the License.
! You may obtain a copy of the License at
!
!     http://www.apache.org/licenses/LICENSE-2.0
!
! Unless required by applicable law or agreed to in writing, software
! distributed under the License is distributed on an "AS IS" BASIS,
! WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
! See the License for the specific language governing permissions and
! limitations under the License.
!
!**********************************************************************************************************************
!> SD_Buckling: pure, SubDyn-type-free buckling-check kernels.
!!
!! These routines are the single implementation of the SubDyn member-buckling
!! screening check (capacity, element axial force, member utilization, and
!! the per-member warn/stop latch). SubDyn.f90 (and SD_FEM.f90, SD_Output.f90)
!! call these kernels; they must not re-implement the formulas. This module
!! depends only on NWTC_Library -- never on SubDyn_Types -- so it can be unit
!! tested with purely analytic inputs.
MODULE SD_Buckling

   USE NWTC_Library

   IMPLICIT NONE

   PRIVATE

   PUBLIC :: SD_BuckEIMin
   PUBLIC :: SD_BuckPcrEuler
   PUBLIC :: SD_BuckCapacity
   PUBLIC :: SD_BuckAxialForce
   PUBLIC :: SD_BuckMemberU
   PUBLIC :: SD_BuckLatch

   !> pi, in the R8Ki working precision of this module (NWTC_Library's `Pi` is
   !! a run-time module variable set by SetConstants(); this module must not
   !! depend on that call having happened).
   REAL(R8Ki), PARAMETER :: Pi_Buck = ACOS(-1.0_R8Ki)

CONTAINS

   !> Minimum bending stiffness of a member, reduced over its elements:
   !!   EImin = min_e( YoungE_e * min(Ixx_e, Iyy_e) )
   !! `E`, `Ixx`, `Iyy` are the per-element values of one member (already
   !! converted to R8Ki by the caller); all three must be the same size. This
   !! picks up both weak-axis bending (Ixx /= Iyy on a given element) and a
   !! tapered/non-uniform member (the governing element need not be the first
   !! or last). A zero-size input (e.g. a member with no beam elements) returns
   !! 0, matching `SD_BuckCapacity`/`SD_BuckMemberU`'s "Pcr <= 0 -> no check"
   !! convention for excluded (non-beam) members.
   PURE FUNCTION SD_BuckEIMin(E, Ixx, Iyy) RESULT(EImin)
      REAL(R8Ki), INTENT(IN) :: E(:)   !< Young's modulus of each element of the member (Pa)
      REAL(R8Ki), INTENT(IN) :: Ixx(:) !< Second moment of area about local x of each element (m^4)
      REAL(R8Ki), INTENT(IN) :: Iyy(:) !< Second moment of area about local y of each element (m^4)
      REAL(R8Ki)             :: EImin  !< Minimum bending stiffness of the member, E*Imin (N.m^2)

      IF (SIZE(E) == 0) THEN
         EImin = 0.0_R8Ki
      ELSE
         EImin = MINVAL(E * MIN(Ixx, Iyy))
      END IF

   END FUNCTION SD_BuckEIMin

   !> Euler elastic critical buckling load for a prismatic member:
   !!   Pcr = pi^2 * EImin / (K*L)^2
   PURE FUNCTION SD_BuckPcrEuler(EImin, L, K) RESULT(Pcr)
      REAL(R8Ki), INTENT(IN) :: EImin !< Minimum bending stiffness of the member, E*Imin (N.m^2)
      REAL(R8Ki), INTENT(IN) :: L     !< Member length (m)
      REAL(R8Ki), INTENT(IN) :: K     !< Effective-length factor (-)
      REAL(R8Ki)             :: Pcr   !< Euler critical buckling load (N)

      Pcr = Pi_Buck**2 * EImin / (K*L)**2

   END FUNCTION SD_BuckPcrEuler

   !> Dispatch the buckling-capacity calculation on the active model.
   !! BuckModel = 1: Euler elastic (SD_BuckPcrEuler). Any other value
   !! (including 0 = off, and any model not yet implemented) returns 0;
   !! a new model adds a `CASE` here (and, later, its own extra inputs).
   PURE FUNCTION SD_BuckCapacity(BuckModel, EImin, L, K) RESULT(Pcr)
      INTEGER(IntKi), INTENT(IN) :: BuckModel !< Buckling-check model switch (0: off, 1: Euler elastic)
      REAL(R8Ki),     INTENT(IN) :: EImin     !< Minimum bending stiffness of the member, E*Imin (N.m^2)
      REAL(R8Ki),     INTENT(IN) :: L         !< Member length (m)
      REAL(R8Ki),     INTENT(IN) :: K         !< Effective-length factor (-)
      REAL(R8Ki)                 :: Pcr       !< Buckling capacity (critical axial load), N; 0 if not computed

      SELECT CASE (BuckModel)
      CASE (1)
         Pcr = SD_BuckPcrEuler(EImin, L, K)
      CASE DEFAULT
         Pcr = 0.0_R8Ki
      END SELECT

   END FUNCTION SD_BuckCapacity

   !> Constant-strain axial force carried by a 2-node beam element (tension
   !! positive):
   !!   N = E*A/Le * dot(ez, u2 - u1)
   !! `ez` is the element's local-z (axial) unit vector expressed in global
   !! coordinates; `u1`, `u2` are the node-1/node-2 translational
   !! displacements, also in global coordinates. This is the constant
   !! element-strain force, not the peak section force; under distributed
   !! axial load along the element the peak is underestimated by about
   !! w*Le/2 (see theory.rst).
   PURE FUNCTION SD_BuckAxialForce(E, A, Le, ez, u1, u2) RESULT(N)
      REAL(R8Ki), INTENT(IN) :: E        !< Young's modulus (Pa)
      REAL(R8Ki), INTENT(IN) :: A        !< Element cross-section area (m^2)
      REAL(R8Ki), INTENT(IN) :: Le       !< Element length (m)
      REAL(R8Ki), INTENT(IN) :: ez(3)    !< Element local-z (axial) unit vector, global coordinates (-)
      REAL(R8Ki), INTENT(IN) :: u1(3)    !< Node-1 translational displacement, global coordinates (m)
      REAL(R8Ki), INTENT(IN) :: u2(3)    !< Node-2 translational displacement, global coordinates (m)
      REAL(R8Ki)              :: N       !< Element axial force, tension positive (N)

      N = (E * A / Le) * DOT_PRODUCT(ez, u2 - u1)

   END FUNCTION SD_BuckAxialForce

   !> Member utilization U = P / Pcr, where P = max(0, max_e(-N_e)) is the
   !! largest compressive force among the member's elements (N_e(:) are the
   !! element axial forces of one member, tension positive, so compression is
   !! negative). Pcr <= 0 (no capacity computed, e.g. a non-beam member, or
   !! BuckModel = 0) returns U = 0 with no division.
   PURE FUNCTION SD_BuckMemberU(N, Pcr) RESULT(U)
      REAL(R8Ki), INTENT(IN) :: N(:) !< Element axial forces of one member, tension positive (N)
      REAL(R8Ki), INTENT(IN) :: Pcr  !< Member buckling capacity (N); <= 0 means "no check"
      REAL(R8Ki)              :: U   !< Member utilization (-)

      REAL(R8Ki) :: P

      IF (Pcr <= 0.0_R8Ki) THEN
         U = 0.0_R8Ki
      ELSE
         P = MAX(0.0_R8Ki, MAXVAL(-N))
         U = P / Pcr
      END IF

   END FUNCTION SD_BuckMemberU

   !> Pure state update for the per-member buckling warn/stop latch.
   !!
   !! Semantics (fixed by the task-1b brief's `test_latch_sequence`, extended by
   !! Task 4 fix round 1's repeated-t cases):
   !!  - `HaveAcc` is false until the first accepted sample has been stored
   !!    into `UAcc`/`LastT`; nothing is evaluated against uninitialized
   !!    latch state before that first store (so no warning can fire from
   !!    stale/garbage data, e.g. right after a restart or at a repeated
   !!    t=0 init call).
   !!  - `InPerturb = .true.` (a Jacobian/mode-shape-visualization perturbed
   !!    call) is a pure no-op: `U` is NOT accepted into `UAcc`/`LastT`, and
   !!    no warning or stop is evaluated or reported for it. `Warned` is
   !!    likewise untouched.
   !!  - A non-perturbed call with `HaveAcc .AND. t < LastT` (i.e. it arrives
   !!    strictly BEFORE the last accepted sample's time) is likewise NOT an
   !!    accepted sample: it is a pure no-op, identical to `InPerturb` --  no
   !!    evaluation, no store into `UAcc`, no `LastT`/`Warned` change. This is
   !!    the fix-round-2 rule (R20): since every accepted call only ever
   !!    advances or holds `LastT`, this covers every mode-shape operating
   !!    point earlier than the last accepted time. The one case this does
   !!    NOT cover is a mode-shape operating point exactly equal to the last
   !!    accepted time (`t == LastT`): that still falls into the
   !!    "repeated/non-advancing call" branch below and so can still
   !!    overwrite the stored `UAcc` (no warning/stop is evaluated or
   !!    reported from it either way). Callers that must keep `UAcc` pristine
   !!    at a repeated-t operating point need to guard that case themselves;
   !!    SD_End's final check is skipped whenever linearization was
   !!    requested, which is the scenario that produces repeated-t calls.
   !!  - Otherwise (an accepted, non-perturbed call that has not gone back in
   !!    time), the time gate is the
   !!    single source of truth for "is this a new accepted sample": the
   !!    PREVIOUSLY stored `UAcc` is evaluated against `WarnU`/`StopU` ONLY
   !!    IF `HaveAcc .AND. t > LastT` -- i.e. only once simulation time has
   !!    actually advanced past the last accepted sample's time. `LastT` is
   !!    likewise only advanced to `t` when that same condition holds. This
   !!    means a warning/stop reported on a given call reflects the
   !!    utilization accepted on the call before it, one step delayed by
   !!    design -- it is the latch looking at the last converged state
   !!    before absorbing the newest one -- AND that a repeated call at the
   !!    SAME `t` (e.g. a linearization OP re-evaluation right after the
   !!    real accepted call at that `t`) can neither trigger a warning/stop
   !!    nor advance `LastT`.
   !!  - `UAcc`/`HaveAcc` are instead updated on EVERY non-perturbed call,
   !!    regardless of the time gate: the newest `U` always overwrites
   !!    `UAcc`. So when several non-perturbed calls land at the same `t`
   !!    (before `t` advances), the LAST one of them is what eventually gets
   !!    evaluated once `t` does advance -- "the last call at a given t
   !!    wins", not the first.
   !!  - A member warns at most once: once `Warned(i)` is set it is never
   !!    evaluated for a new warning again. `iWarn(1:nWarn)` lists the
   !!    member indices that become newly warned on this call (0 if none).
   !!  - `iStop` is the first member index whose evaluated `UAcc` is >=
   !!    `StopU`, reported on EVERY evaluation where this holds (unlike
   !!    `Warned`, there is no latch on the stop report -- the caller
   !!    aborts the run on first return with `iStop /= 0`, so it only
   !!    matters once). `StopU <= 0` disables the stop check entirely.
   PURE SUBROUTINE SD_BuckLatch(t, InPerturb, U, LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      REAL(DbKi),     INTENT(IN)    :: t          !< Simulation time of this call (s)
      LOGICAL,        INTENT(IN)    :: InPerturb  !< True for a perturbed (Jacobian / mode-shape) call: no-op
      REAL(R8Ki),     INTENT(IN)    :: U(:)       !< Candidate member utilizations for this call (-), size nMem
      REAL(DbKi),     INTENT(INOUT) :: LastT      !< Simulation time of the last accepted sample (s)
      REAL(R8Ki),     INTENT(INOUT) :: UAcc(:)    !< Last accepted member utilizations (-), size nMem
      LOGICAL,        INTENT(INOUT) :: HaveAcc    !< True once the first accepted sample has been stored
      REAL(R8Ki),     INTENT(IN)    :: WarnU      !< Warn-once utilization threshold (-)
      REAL(R8Ki),     INTENT(IN)    :: StopU      !< Stop utilization threshold (-); <= 0 means never
      LOGICAL,        INTENT(INOUT) :: Warned(:)  !< True once a member has already warned, size nMem
      INTEGER(IntKi), INTENT(OUT)   :: iWarn(:)   !< Newly warned member indices, iWarn(1:nWarn) valid, size >= nMem
      INTEGER(IntKi), INTENT(OUT)   :: nWarn      !< Number of newly warned members this call
      INTEGER(IntKi), INTENT(OUT)   :: iStop      !< First member index with UAcc >= StopU this call; 0 if none

      INTEGER(IntKi) :: iMem

      nWarn  = 0
      iStop  = 0
      iWarn  = 0_IntKi

      IF (InPerturb) RETURN ! pure no-op: no evaluation, no state change

      IF (HaveAcc .AND. (t < LastT)) RETURN ! non-accepted call going back in time: pure no-op (R20)

      IF (HaveAcc) THEN
         IF (t > LastT) THEN
            ! Time has advanced past the last accepted sample: evaluate the
            ! previously-accepted sample (not yet overwritten) against the
            ! thresholds, then advance LastT.
            DO iMem = 1, SIZE(UAcc)
               IF ((.NOT. Warned(iMem)) .AND. (UAcc(iMem) >= WarnU)) THEN
                  Warned(iMem)   = .TRUE.
                  nWarn          = nWarn + 1
                  iWarn(nWarn)   = iMem
               END IF
               IF ((iStop == 0) .AND. (StopU > 0.0_R8Ki) .AND. (UAcc(iMem) >= StopU)) THEN
                  iStop = iMem
               END IF
            END DO
            LastT = t
         END IF
         ! t <= LastT (a repeated/non-advancing call at an already-accepted time):
         ! no evaluation, no LastT update -- but UAcc is still overwritten below,
         ! so the LAST call at this t is what a later, truly-advancing call sees.
      ELSE
         ! First-ever accepted sample: nothing to evaluate yet, but LastT must be
         ! established now so the NEXT call's "t > LastT" comparison is meaningful.
         LastT = t
      END IF

      ! Accept and store the new sample for the next evaluation (every
      ! non-perturbed call, independent of the time gate above).
      UAcc    = U
      HaveAcc = .TRUE.

   END SUBROUTINE SD_BuckLatch

END MODULE SD_Buckling
