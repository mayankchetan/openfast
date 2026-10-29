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
!> Analytic unit tests for the SD_Buckling kernels (Task 1b).
MODULE test_SD_Buckling

   USE NWTC_Library
   USE SD_Buckling
   USE FEM, ONLY: ElemK_Beam, FEKi
   USE testdrive, ONLY: new_unittest, unittest_type, error_type, check

   IMPLICIT NONE

   PRIVATE
   PUBLIC :: test_SD_Buckling_suite

   REAL(R8Ki), PARAMETER :: PiR8 = ACOS(-1.0_R8Ki)

CONTAINS

   !> Collect all exported unit tests
   SUBROUTINE test_SD_Buckling_suite(testsuite)
      TYPE(unittest_type), ALLOCATABLE, INTENT(OUT) :: testsuite(:)
      testsuite = [ &
                  new_unittest("test_pcr_euler_cases", test_pcr_euler_cases), &
                  new_unittest("test_pcr_scaling", test_pcr_scaling), &
                  new_unittest("test_capacity_dispatch", test_capacity_dispatch), &
                  new_unittest("test_axial_inclined", test_axial_inclined), &
                  new_unittest("test_axial_rigid_translation", test_axial_rigid_translation), &
                  new_unittest("test_axial_transverse", test_axial_transverse), &
                  new_unittest("test_axial_finite_rotation", test_axial_finite_rotation), &
                  new_unittest("test_member_u", test_member_u), &
                  new_unittest("test_weak_axis_and_taper", test_weak_axis_and_taper), &
                  new_unittest("test_latch_sequence", test_latch_sequence), &
                  new_unittest("test_latch_repeated_t", test_latch_repeated_t), &
                  new_unittest("test_latch_last_call_at_t_wins", test_latch_last_call_at_t_wins), &
                  new_unittest("test_latch_time_regression", test_latch_time_regression), &
                  new_unittest("test_axial_matches_ElemK_Beam", test_axial_matches_ElemK_Beam) &
                  ]
   END SUBROUTINE

   !> Closed-form Euler Pcr for a circular steel tube, several K.
   SUBROUTINE test_pcr_euler_cases(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: E = 2.1e11_R8Ki
      REAL(R8Ki), PARAMETER :: D = 0.5_R8Ki
      REAL(R8Ki), PARAMETER :: t = 0.02_R8Ki
      REAL(R8Ki), PARAMETER :: L = 10.0_R8Ki
      REAL(R8Ki) :: I, EImin, Pcr, PcrExpect
      REAL(R8Ki) :: Ks(4)
      INTEGER :: i_k

      I = PiR8 / 64.0_R8Ki * (D**4 - (D - 2.0_R8Ki*t)**4)
      EImin = E * I

      Ks = [1.0_R8Ki, 2.0_R8Ki, 0.5_R8Ki, 0.7_R8Ki]
      DO i_k = 1, SIZE(Ks)
         Pcr = SD_BuckPcrEuler(EImin, L, Ks(i_k))
         PcrExpect = PiR8**2 * EImin / (Ks(i_k)*L)**2
         CALL check(error, Pcr, PcrExpect, "Pcr Euler", thr=1.0e-12_R8Ki*ABS(PcrExpect), rel=.FALSE.)
         IF (ALLOCATED(error)) RETURN
      END DO
   END SUBROUTINE

   !> Pcr scales as 1/L^2 and 1/K^2.
   SUBROUTINE test_pcr_scaling(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: EImin = 1000.0_R8Ki
      REAL(R8Ki), PARAMETER :: L = 10.0_R8Ki
      REAL(R8Ki) :: PcrL, Pcr2L, PcrK1, PcrK2

      PcrL  = SD_BuckPcrEuler(EImin, L, 1.0_R8Ki)
      Pcr2L = SD_BuckPcrEuler(EImin, 2.0_R8Ki*L, 1.0_R8Ki)
      CALL check(error, Pcr2L/PcrL, 0.25_R8Ki, "Pcr(2L)/Pcr(L)", thr=1.0e-12_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      PcrK1 = SD_BuckPcrEuler(EImin, L, 1.0_R8Ki)
      PcrK2 = SD_BuckPcrEuler(EImin, L, 2.0_R8Ki)
      CALL check(error, PcrK2/PcrK1, 0.25_R8Ki, "Pcr(K=2)/Pcr(K=1)", thr=1.0e-12_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> Model dispatch: 0 and unknown models -> 0; model 1 -> SD_BuckPcrEuler.
   SUBROUTINE test_capacity_dispatch(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: EImin = 1.0e6_R8Ki, L = 12.0_R8Ki, K = 1.3_R8Ki
      REAL(R8Ki) :: Pcr

      Pcr = SD_BuckCapacity(0_IntKi, EImin, L, K)
      CALL check(error, Pcr, 0.0_R8Ki, "model 0 -> 0", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      Pcr = SD_BuckCapacity(99_IntKi, EImin, L, K)
      CALL check(error, Pcr, 0.0_R8Ki, "unknown model -> 0", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      Pcr = SD_BuckCapacity(1_IntKi, EImin, L, K)
      CALL check(error, Pcr, SD_BuckPcrEuler(EImin, L, K), "model 1 == SD_BuckPcrEuler", thr=1.0e-12_R8Ki, rel=.TRUE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> Axial force of an inclined member under a pure axial perturbation.
   SUBROUTINE test_axial_inclined(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: E = 2.0e11_R8Ki, A = 0.01_R8Ki, Le = 5.0_R8Ki, delta = 1.0e-3_R8Ki
      REAL(R8Ki) :: ez(3), u1(3), u2(3), N, Nexpect

      ez = [1.0_R8Ki, 2.0_R8Ki, 2.0_R8Ki] / 3.0_R8Ki
      u1 = 0.0_R8Ki

      u2 = -delta * ez
      N = SD_BuckAxialForce(E, A, Le, ez, u1, u2)
      Nexpect = -E*A*delta/Le
      CALL check(error, N, Nexpect, "compression", thr=1.0e-12_R8Ki*ABS(Nexpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      u2 = delta * ez
      N = SD_BuckAxialForce(E, A, Le, ez, u1, u2)
      Nexpect = E*A*delta/Le
      CALL check(error, N, Nexpect, "tension", thr=1.0e-12_R8Ki*ABS(Nexpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> Rigid-body translation of both nodes gives zero axial force exactly.
   SUBROUTINE test_axial_rigid_translation(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: E = 2.0e11_R8Ki, A = 0.01_R8Ki, Le = 5.0_R8Ki
      REAL(R8Ki) :: ez(3), u(3), N

      ez = [0.0_R8Ki, 0.0_R8Ki, 1.0_R8Ki]
      u  = [3.7_R8Ki, -1.2_R8Ki, 9.9_R8Ki]

      N = SD_BuckAxialForce(E, A, Le, ez, u, u)
      CALL check(error, N, 0.0_R8Ki, "rigid translation -> N = 0 exactly", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> A purely transverse relative displacement gives zero axial force.
   SUBROUTINE test_axial_transverse(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: E = 2.0e11_R8Ki, A = 0.01_R8Ki, Le = 5.0_R8Ki
      REAL(R8Ki) :: ez(3), u1(3), u2(3), N

      ez = [0.0_R8Ki, 0.0_R8Ki, 1.0_R8Ki]
      u1 = 0.0_R8Ki
      u2 = [0.5_R8Ki, 0.0_R8Ki, 0.0_R8Ki] ! strictly perpendicular to ez

      N = SD_BuckAxialForce(E, A, Le, ez, u1, u2)
      CALL check(error, ABS(N) <= 1.0e-12_R8Ki*E*A, "transverse displacement -> |N| <= 1e-12*EA")
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> Second-order linear-kinematics limit for a finite end rotation about
   !! a fixed node (documented in theory.rst): N = -EA(1-cos(theta)) and the
   !! quadratic scaling N(theta)/N(theta/2) = 4 at small theta.
   SUBROUTINE test_axial_finite_rotation(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki), PARAMETER :: E = 2.0e11_R8Ki, A = 0.01_R8Ki, L = 5.0_R8Ki
      REAL(R8Ki) :: ez(3), eperp(3), u1(3), u2(3), N, Nexpect, theta
      REAL(R8Ki) :: N_theta, N_halftheta

      ez    = [0.0_R8Ki, 0.0_R8Ki, 1.0_R8Ki]
      eperp = [1.0_R8Ki, 0.0_R8Ki, 0.0_R8Ki]
      u1    = 0.0_R8Ki

      theta = 0.3_R8Ki
      u2 = L * ((COS(theta) - 1.0_R8Ki)*ez + SIN(theta)*eperp)
      N = SD_BuckAxialForce(E, A, L, ez, u1, u2)
      Nexpect = -E*A*(1.0_R8Ki - COS(theta))
      CALL check(error, N, Nexpect, "finite rotation N = -EA(1-cos(theta))", thr=1.0e-10_R8Ki*ABS(Nexpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      theta = 1.0e-3_R8Ki
      u2 = L * ((COS(theta) - 1.0_R8Ki)*ez + SIN(theta)*eperp)
      N_theta = SD_BuckAxialForce(E, A, L, ez, u1, u2)

      u2 = L * ((COS(theta/2.0_R8Ki) - 1.0_R8Ki)*ez + SIN(theta/2.0_R8Ki)*eperp)
      N_halftheta = SD_BuckAxialForce(E, A, L, ez, u1, u2)

      CALL check(error, N_theta/N_halftheta, 4.0_R8Ki, "N(theta)/N(theta/2) = 4 at theta = 1e-3", thr=1.0e-3_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> Member utilization from element forces and capacity.
   SUBROUTINE test_member_u(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki) :: N(4), U

      N = [5.0_R8Ki, -3.0_R8Ki, -7.0_R8Ki, 1.0_R8Ki] * 1.0e3_R8Ki
      U = SD_BuckMemberU(N, 1.4e4_R8Ki)
      CALL check(error, U, 0.5_R8Ki, "U = 0.5", thr=1.0e-12_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      N = [5.0_R8Ki, 3.0_R8Ki, 7.0_R8Ki, 1.0_R8Ki] * 1.0e3_R8Ki ! all tension
      U = SD_BuckMemberU(N, 1.4e4_R8Ki)
      CALL check(error, U, 0.0_R8Ki, "all tension -> U = 0", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      N = [5.0_R8Ki, -3.0_R8Ki, -7.0_R8Ki, 1.0_R8Ki] * 1.0e3_R8Ki
      U = SD_BuckMemberU(N, 0.0_R8Ki) ! Pcr = 0 -> no division, U = 0
      CALL check(error, U, 0.0_R8Ki, "Pcr = 0 -> U = 0", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> SD_BuckEIMin = min_e(E_e * min(Ixx_e, Iyy_e)) is the kernel Tasks 2-4
   !! call to reduce a member's per-element section properties before
   !! feeding the result into SD_BuckPcrEuler/SD_BuckCapacity. Exercises
   !! weak-axis selection (rectangular and arbitrary cross-sections, where
   !! Ixx /= Iyy on a single element), a tapered member (3 elements, the
   !! governing one need not be first or last), and the zero-size (no beam
   !! elements / excluded member) case.
   SUBROUTINE test_weak_axis_and_taper(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(R8Ki) :: EImin, Pcr, PcrExpect
      REAL(R8Ki), PARAMETER :: L = 8.0_R8Ki, K = 1.0_R8Ki
      REAL(R8Ki) :: Eempty(0), Ixxempty(0), Iyyempty(0)

      ! Rectangular cross-section, Sa /= Sb -> Ixx /= Iyy, single element.
      ! Ixx = 2.0e-4, Iyy = 5.0e-4 (weak axis is x).
      EImin = SD_BuckEIMin(E=[2.0e11_R8Ki], Ixx=[2.0e-4_R8Ki], Iyy=[5.0e-4_R8Ki])
      Pcr = SD_BuckPcrEuler(EImin, L, K)
      PcrExpect = PiR8**2 * (2.0e11_R8Ki*2.0e-4_R8Ki) / (K*L)**2
      CALL check(error, Pcr, PcrExpect, "rect Sa /= Sb -> weak-axis Ixx used", thr=1.0e-12_R8Ki*ABS(PcrExpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      ! Arbitrary cross-section, Jxx < Jyy (brief's naming for Ixx < Iyy) -> Ixx governs.
      EImin = SD_BuckEIMin(E=[2.0e11_R8Ki], Ixx=[1.5e-4_R8Ki], Iyy=[3.0e-4_R8Ki])
      Pcr = SD_BuckPcrEuler(EImin, L, K)
      PcrExpect = PiR8**2 * (2.0e11_R8Ki*1.5e-4_R8Ki) / (K*L)**2
      CALL check(error, Pcr, PcrExpect, "arb Jxx < Jyy -> Ixx used", thr=1.0e-12_R8Ki*ABS(PcrExpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      ! Tapered tube, 3 elements, monotonically decreasing (Ixx=Iyy per element) ->
      ! the smallest-section element (the tip) governs EImin.
      EImin = SD_BuckEIMin(E=[2.1e11_R8Ki, 2.1e11_R8Ki, 2.1e11_R8Ki], &
                           Ixx=[8.0e-4_R8Ki, 5.0e-4_R8Ki, 2.0e-4_R8Ki], &
                           Iyy=[8.0e-4_R8Ki, 5.0e-4_R8Ki, 2.0e-4_R8Ki])
      Pcr = SD_BuckPcrEuler(EImin, L, K)
      PcrExpect = PiR8**2 * (2.1e11_R8Ki*2.0e-4_R8Ki) / (K*L)**2
      CALL check(error, Pcr, PcrExpect, "tapered tube -> tip element governs EImin", thr=1.0e-12_R8Ki*ABS(PcrExpect), rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN

      ! Zero-size input (e.g. a member with no beam elements) -> EImin = 0,
      ! which SD_BuckPcrEuler/SD_BuckCapacity/SD_BuckMemberU treat as "no check".
      EImin = SD_BuckEIMin(E=Eempty, Ixx=Ixxempty, Iyy=Iyyempty)
      CALL check(error, EImin, 0.0_R8Ki, "zero-size input -> EImin = 0", thr=0.0_R8Ki, rel=.FALSE.)
      IF (ALLOCATED(error)) RETURN
   END SUBROUTINE

   !> test_latch_sequence: exact sequence and expectations from the task-1b
   !! brief (as hand-traced in the controller's notes): the latch evaluates
   !! the PREVIOUSLY accepted UAcc before overwriting it with the new U.
   SUBROUTINE test_latch_sequence(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(DbKi) :: LastT
      REAL(R8Ki) :: UAcc(1)
      LOGICAL    :: HaveAcc, Warned(1)
      REAL(R8Ki), PARAMETER :: WarnU = 0.8_R8Ki, StopU = 1.0_R8Ki
      INTEGER(IntKi) :: iWarn(1), nWarn, iStop
      INTEGER(IntKi) :: totalWarn
      LOGICAL :: everStopped

      LastT   = -1.0_DbKi
      UAcc    = -999.0_R8Ki
      HaveAcc = .FALSE.
      Warned  = .FALSE.
      totalWarn = 0
      everStopped = .FALSE.

      ! call 1: (t=0, F, 0.5) -- first accepted sample; HaveAcc was false -> no evaluation
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 1: no evaluation before HaveAcc"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 1: no stop"); IF (ALLOCATED(error)) RETURN
      CALL check(error, HaveAcc, .TRUE., "call 1: HaveAcc set"); IF (ALLOCATED(error)) RETURN
      CALL check(error, UAcc(1), 0.5_R8Ki, "call 1: UAcc stored", thr=0.0_R8Ki, rel=.FALSE.); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 2: (t=0, F, 0.5) -- repeated t=0 (t == LastT from call 1): NOT evaluated (the
      ! time gate is "t > LastT", not ">="), only overwrites UAcc; the assertion below holds
      ! either way since 0.5 < WarnU.
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 2: 0.5 < WarnU"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 2: no stop"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 3: (t=0.1, F, 0.7) -- evaluates stored UAcc=0.5 -> no warn
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.7_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 3: 0.5 < WarnU"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 4: (t=0.1, InPerturb=T, 9.0) -- pure no-op: no change to UAcc/Warned/LastT
      CALL SD_BuckLatch(0.1_DbKi, .TRUE., [9.0_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 4 (perturb): no warning evaluated"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 4 (perturb): no stop evaluated"); IF (ALLOCATED(error)) RETURN
      CALL check(error, UAcc(1), 0.7_R8Ki, "call 4 (perturb): UAcc unchanged", thr=0.0_R8Ki, rel=.FALSE.); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.1_DbKi, "call 4 (perturb): LastT unchanged", thr=0.0_DbKi, rel=.FALSE.); IF (ALLOCATED(error)) RETURN
      CALL check(error, Warned(1), .FALSE., "call 4 (perturb): Warned unchanged"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 5: (t=0.1, F, 0.85) -- repeated t=0.1 (t == LastT from call 3): NOT evaluated (same
      ! time-gate reason as call 2); only overwrites UAcc to 0.85 (the perturb call 4 did not
      ! change it). The assertion below holds either way since the stored UAcc was 0.7 < WarnU.
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.85_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 5: 0.7 < WarnU"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 6: (t=0.2, F, 0.9) -- evaluates stored UAcc=0.85 >= WarnU=0.8 -> THE warning
      CALL SD_BuckLatch(0.2_DbKi, .FALSE., [0.9_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 1_IntKi, "call 6: warning fires (UAcc=0.85)"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iWarn(1), 1_IntKi, "call 6: member 1 warns"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 6: no stop"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 7: (t=0.3, F, 1.1) -- evaluates stored UAcc=0.9: already Warned -> no 2nd warning; 0.9 < StopU -> no stop
      CALL SD_BuckLatch(0.3_DbKi, .FALSE., [1.1_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 7: no second warning (already Warned)"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 7: UAcc=0.9 < StopU -> no stop"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      ! call 8: (t=0.4, F, 1.1) -- evaluates stored UAcc=1.1 >= StopU=1.0 -> stop
      CALL SD_BuckLatch(0.4_DbKi, .FALSE., [1.1_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 8: no new warning"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 1_IntKi, "call 8: stop fires (UAcc=1.1)"); IF (ALLOCATED(error)) RETURN
      totalWarn = totalWarn + nWarn
      IF (iStop /= 0) everStopped = .TRUE.

      CALL check(error, totalWarn, 1_IntKi, "exactly one warning across the whole sequence"); IF (ALLOCATED(error)) RETURN
      CALL check(error, everStopped, .TRUE., "the sequence stops exactly once, at call 8"); IF (ALLOCATED(error)) RETURN

   END SUBROUTINE

   !> test_latch_repeated_t (Task 4 fix round 1): the time gate ("evaluate only
   !! when HaveAcc .AND. t > LastT") lives in the kernel. Repeated non-perturbed
   !! calls at the SAME t, even with a stored UAcc already >= WarnU/StopU, must
   !! not warn or stop until t actually advances past LastT -- and once it does,
   !! it is the LAST such repeated-t call's U that gets evaluated (overwritten
   !! every non-perturbed call, regardless of the time gate).
   SUBROUTINE test_latch_repeated_t(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(DbKi) :: LastT
      REAL(R8Ki) :: UAcc(1)
      LOGICAL    :: HaveAcc, Warned(1)
      REAL(R8Ki), PARAMETER :: WarnU = 0.8_R8Ki, StopU = 0.95_R8Ki
      INTEGER(IntKi) :: iWarn(1), nWarn, iStop

      LastT   = -1.0_DbKi
      UAcc    = -999.0_R8Ki
      HaveAcc = .FALSE.
      Warned  = .FALSE.

      ! call 1: (t=0, F, 0.5) -- first accepted sample; establishes LastT=0, no evaluation
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 1: no evaluation before HaveAcc"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.0_DbKi, "call 1: LastT established"); IF (ALLOCATED(error)) RETURN

      ! call 2: (t=0, F, 0.95) -- repeated t=0 (t == LastT); 0.95 >= WarnU AND >= StopU,
      ! but t has NOT advanced past LastT -> must NOT warn, must NOT stop.
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.95_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 2 (repeated t=0): no warning despite stored UAcc>=WarnU"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 2 (repeated t=0): no stop despite stored UAcc>=StopU"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.0_DbKi, "call 2 (repeated t=0): LastT not advanced"); IF (ALLOCATED(error)) RETURN
      CALL check(error, UAcc(1), 0.95_R8Ki, "call 2 (repeated t=0): UAcc still overwritten", thr=0.0_R8Ki, rel=.FALSE.); IF (ALLOCATED(error)) RETURN

      ! call 3: (t=0, F, 0.99) -- another repeat at t=0; still no warn/stop; UAcc overwritten again.
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.99_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 3 (repeated t=0): still no warning"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 3 (repeated t=0): still no stop"); IF (ALLOCATED(error)) RETURN

      ! call 4: (t=0.1, F, 0.5) -- t finally advances past LastT=0: evaluates the LAST
      ! repeated-t=0 sample (0.99, from call 3, not 0.5 from call 1 or 0.95 from call 2)
      ! -> warns (0.99>=WarnU) AND stops (0.99>=StopU), both delayed until t advanced.
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 1_IntKi, "call 4: warning fires once t advances (evaluates UAcc=0.99)"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iWarn(1), 1_IntKi, "call 4: member 1 warns"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 1_IntKi, "call 4: stop fires once t advances (evaluates UAcc=0.99)"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.1_DbKi, "call 4: LastT now advances"); IF (ALLOCATED(error)) RETURN

   END SUBROUTINE

   !> test_latch_last_call_at_t_wins (Task 4 fix round 1, controller-specified
   !! case): (t0,F,0.9), (t0,F,0.5), (t1,F,0.5) must give NO warning at all --
   !! the second call at t0 (0.5) overwrites the first (0.9) before t0 is ever
   !! evaluated (the first-ever call never evaluates anything, by the
   !! before-HaveAcc rule), so when t1 finally advances past t0 the kernel
   !! evaluates the LAST t0 sample (0.5, which is below WarnU), not the first
   !! (0.9, which would have warned had it survived to be evaluated).
   SUBROUTINE test_latch_last_call_at_t_wins(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(DbKi) :: LastT
      REAL(R8Ki) :: UAcc(1)
      LOGICAL    :: HaveAcc, Warned(1)
      REAL(R8Ki), PARAMETER :: WarnU = 0.8_R8Ki, StopU = 0.0_R8Ki ! StopU<=0: stop check disabled
      INTEGER(IntKi) :: iWarn(1), nWarn, iStop

      LastT   = -1.0_DbKi
      UAcc    = -999.0_R8Ki
      HaveAcc = .FALSE.
      Warned  = .FALSE.

      ! (t0=0, F, 0.9) -- first-ever call: no evaluation (nothing stored yet to evaluate).
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.9_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "(t0,0.9): first call, no evaluation"); IF (ALLOCATED(error)) RETURN

      ! (t0=0, F, 0.5) -- repeated t0: no evaluation (t not advanced); overwrites UAcc to 0.5.
      CALL SD_BuckLatch(0.0_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "(t0,0.5): repeated t0, no evaluation"); IF (ALLOCATED(error)) RETURN

      ! (t1=0.1, F, 0.5) -- t advances: evaluates the LAST t0 sample (0.5, not 0.9) -> NO warning.
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "(t1,0.5): evaluates UAcc=0.5 (the last t0 call), not 0.9 -> no warning"); IF (ALLOCATED(error)) RETURN
      CALL check(error, ANY(Warned), .FALSE., "no member ever warned in this sequence"); IF (ALLOCATED(error)) RETURN

   END SUBROUTINE

   !> test_latch_time_regression (Task 4 fix round 2, R20): a non-perturbed call
   !! going strictly BACK in time relative to the last accepted sample (e.g. a
   !! mode-shape-visualization operating point earlier than LastT) must be a
   !! pure no-op, identical to InPerturb=.TRUE. -- no evaluation, no warn, no
   !! stop, and UAcc/HaveAcc/LastT/Warned all unchanged. After accepted samples
   !! at t=0.1 (U=0.5) and t=0.2 (U=0.5, LastT becomes 0.2), a call at t=0.1
   !! with U above both WarnU and StopU must change nothing. The NEXT truly
   !! accepted call (t=0.3) must then evaluate the t=0.2 sample normally (as if
   !! the back-in-time call never happened).
   SUBROUTINE test_latch_time_regression(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(DbKi) :: LastT
      REAL(R8Ki) :: UAcc(1)
      LOGICAL    :: HaveAcc, Warned(1)
      REAL(R8Ki), PARAMETER :: WarnU = 0.8_R8Ki, StopU = 0.9_R8Ki
      INTEGER(IntKi) :: iWarn(1), nWarn, iStop

      LastT   = -1.0_DbKi
      UAcc    = -999.0_R8Ki
      HaveAcc = .FALSE.
      Warned  = .FALSE.

      ! call 1: (t=0.1, F, 0.5) -- first accepted sample; establishes LastT=0.1, no evaluation.
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, LastT, 0.1_DbKi, "call 1: LastT established at 0.1"); IF (ALLOCATED(error)) RETURN

      ! call 2: (t=0.2, F, 0.5) -- t advances past LastT=0.1: evaluates UAcc=0.5 (no warn, 0.5<WarnU)
      ! and advances LastT to 0.2.
      CALL SD_BuckLatch(0.2_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 2: no warning (stored UAcc=0.5 < WarnU)"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.2_DbKi, "call 2: LastT advances to 0.2"); IF (ALLOCATED(error)) RETURN

      ! call 3: (t=0.1, F, 0.95) -- goes BACK in time (t=0.1 < LastT=0.2); 0.95 is above BOTH
      ! WarnU and StopU, but this must be a pure no-op: no warn, no stop, and UAcc/HaveAcc/LastT/
      ! Warned must all be unchanged (same as an InPerturb=.TRUE. call).
      CALL SD_BuckLatch(0.1_DbKi, .FALSE., [0.95_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 3 (back in time): no warning"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 3 (back in time): no stop"); IF (ALLOCATED(error)) RETURN
      CALL check(error, UAcc(1), 0.5_R8Ki, "call 3 (back in time): UAcc unchanged", thr=0.0_R8Ki, rel=.FALSE.); IF (ALLOCATED(error)) RETURN
      CALL check(error, HaveAcc, .TRUE., "call 3 (back in time): HaveAcc unchanged"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.2_DbKi, "call 3 (back in time): LastT unchanged"); IF (ALLOCATED(error)) RETURN
      CALL check(error, Warned(1), .FALSE., "call 3 (back in time): Warned unchanged"); IF (ALLOCATED(error)) RETURN

      ! call 4: (t=0.3, F, 0.5) -- the next truly accepted call: t=0.3 advances past LastT=0.2,
      ! so it evaluates the t=0.2 sample (UAcc=0.5, untouched by call 3) normally -> no warning,
      ! exactly as if call 3 had never happened.
      CALL SD_BuckLatch(0.3_DbKi, .FALSE., [0.5_R8Ki], LastT, UAcc, HaveAcc, WarnU, StopU, Warned, iWarn, nWarn, iStop)
      CALL check(error, nWarn, 0_IntKi, "call 4: evaluates the t=0.2 sample (0.5 < WarnU) normally"); IF (ALLOCATED(error)) RETURN
      CALL check(error, iStop, 0_IntKi, "call 4: no stop"); IF (ALLOCATED(error)) RETURN
      CALL check(error, LastT, 0.3_DbKi, "call 4: LastT advances to 0.3"); IF (ALLOCATED(error)) RETURN

   END SUBROUTINE

   !> SD_BuckAxialForce must reproduce the node-2 local-z force obtained from
   !! the full element stiffness matrix K = ElemK_Beam(...) (FEM.f90), for an
   !! arbitrary 12-vector of nodal (translation + rotation) displacements and
   !! an inclined DirCos, for both Timoshenko (Shear=T) and Euler-Bernoulli
   !! (Shear=F) elements.
   SUBROUTINE test_axial_matches_ElemK_Beam(error)
      TYPE(error_type), ALLOCATABLE, INTENT(OUT) :: error
      REAL(ReKi), PARAMETER :: A = 0.015_ReKi, L = 6.0_ReKi, Ixx = 3.0e-4_ReKi, Iyy = 4.0e-4_ReKi
      REAL(ReKi), PARAMETER :: Jzz = 5.0e-4_ReKi, E = 2.1e11_ReKi, G = 8.0e10_ReKi
      REAL(ReKi), PARAMETER :: kappa_x = 0.53_ReKi, kappa_y = 0.53_ReKi
      REAL(FEKi) :: DirCos(3, 3), K(12, 12)
      REAL(FEKi) :: u(12), f(12)
      REAL(R8Ki) :: N_kernel, N_fromK, thr
      REAL(R8Ki) :: ez(3), u1(3), u2(3)
      LOGICAL :: shearCases(2)
      INTEGER :: iCase

      ! An inclined, non-trivial direction-cosine (element to global), orthonormal.
      DirCos(:, 3) = [1.0_FEKi, 2.0_FEKi, 2.0_FEKi] / 3.0_FEKi                 ! local z (axial)
      DirCos(:, 1) = [2.0_FEKi, -2.0_FEKi, 1.0_FEKi] / 3.0_FEKi                ! local x, orthogonal to z
      DirCos(:, 2) = cross(DirCos(:, 3), DirCos(:, 1))                        ! local y completes the right-handed triad

      ! Arbitrary 12-vector of nodal displacements/rotations (translation + rotation, both nodes).
      u = [0.013_FEKi, -0.021_FEKi, 0.007_FEKi, 0.004_FEKi, -0.002_FEKi, 0.009_FEKi, &
           -0.011_FEKi, 0.018_FEKi, -0.006_FEKi, -0.003_FEKi, 0.005_FEKi, -0.008_FEKi]

      shearCases = [.TRUE., .FALSE.]
      DO iCase = 1, 2
         CALL ElemK_Beam(A, L, Ixx, Iyy, Jzz, shearCases(iCase), kappa_x, kappa_y, E, G, DirCos, K)
         f = MATMUL(K, u)

         ! Node-2 local-z force = dot(DirCos(:,3), f_global(7:9)) (DirCos^T rotates global -> local).
         N_fromK = REAL(DOT_PRODUCT(DirCos(:, 3), f(7:9)), R8Ki)

         ez = REAL(DirCos(:, 3), R8Ki)
         u1 = REAL(u(1:3), R8Ki)
         u2 = REAL(u(7:9), R8Ki)
         N_kernel = SD_BuckAxialForce(REAL(E, R8Ki), REAL(A, R8Ki), REAL(L, R8Ki), ez, u1, u2)

         thr = 100.0_R8Ki * REAL(EPSILON(1.0_ReKi), R8Ki) * MAX(ABS(N_fromK), 1.0_R8Ki)
         CALL check(error, N_kernel, N_fromK, "SD_BuckAxialForce matches ElemK_Beam node-2 local-z force", thr=thr, rel=.FALSE.)
         IF (ALLOCATED(error)) RETURN
      END DO

   END SUBROUTINE

   !> Local cross product helper (FEKi), to avoid depending on SD_FEM.
   PURE FUNCTION cross(a, b) RESULT(c)
      REAL(FEKi), INTENT(IN) :: a(3), b(3)
      REAL(FEKi) :: c(3)
      c(1) = a(2)*b(3) - a(3)*b(2)
      c(2) = a(3)*b(1) - a(1)*b(3)
      c(3) = a(1)*b(2) - a(2)*b(1)
   END FUNCTION

END MODULE test_SD_Buckling
