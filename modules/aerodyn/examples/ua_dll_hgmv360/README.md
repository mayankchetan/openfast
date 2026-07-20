# ua_hgmv360 — reference HGMV360 UA DLL (UA_Mod=9)

C11 port of OpenFAST's built-in `UA_Mod=8` (HGMV formulation for 360-degree polars,
4 active continuous states, no vortex machine) as a UA user DLL, term-for-term from
`modules/aerodyn/src/UnsteadyAero.f90` + the Cn-based separation-table
pipeline of `AirfoilInfo.f90` (ComputeUA360_*). See the header comment in
`hgmv360_dll.c` for the model summary and Fortran line citations, and
`../ua_dll_hgm/README.md` for the general UA_Mod=9 packaging notes.

Required `UADLLParamFile` entries per polar (take them from the built-in
run's `.UA.sum`, which lists the processed UA_BL parameters):

    alphaLower  <rad>   alphaUpper  <rad>   # separation-table anchors


Optional: T_p, T_f0, A1, A2, b1, b2. Cd0 is forced to 0 (AirfoilInfo.f90:954).
Init fails loudly if a required key is missing. The acceptance case is
`reg_tests/r-test/modules/unsteadyaero/ua_dll_hgmv/`.

Build (enabled with `BUILD_TESTING` or `BUILD_UA_DLL_EXAMPLES`):

    cmake --build build --target ua_hgmv360

## Validation status (IMPORTANT)

The built-in `UA_Mod=8` is **hard-gated off** in this OpenFAST version
(`UA_ValidateInput`: "HGMV360 model not implemented for this version"), so a
DLL-vs-builtin acceptance run is not possible and this example is NOT
registered as a regression test. What IS validated:

- the Cn-based separation-table pipeline (Cd0=0 variant) matches the
  built-in AirfoilInfo `.Coefs` writeback of a `UA_Mod=8` init to writeback
  print precision (5e-7), including all derived breakpoints vs `.UA.sum`;
- all shared state/integrator machinery is bit-identical-validated through
  the `ua_dll_hgmv` acceptance case (UA_Mod=5).

The HGMV360-specific output equations (UnsteadyAero.f90:3843-3862) are
ported by inspection only. Re-run a full acceptance comparison when upstream
enables `UA_Mod=8`.
