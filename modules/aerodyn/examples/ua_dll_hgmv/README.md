# ua_hgmv — reference HGMV UA DLL (UA_Mod=9)

C11 port of OpenFAST's built-in `UA_Mod=5` (HGM with vortex modifications,
5 continuous states) as a UA user DLL, term-for-term from
`modules/aerodyn/src/UnsteadyAero.f90` + the Cn-based separation-table
pipeline of `AirfoilInfo.f90` (ComputeUA360_*). See the header comment in
`hgmv_dll.c` for the model summary and Fortran line citations, and
`../ua_dll_hgm/README.md` for the general UA_Mod=9 packaging notes.

Required `UADLLParamFile` entries per polar (take them from the built-in
run's `.UA.sum`, which lists the processed UA_BL parameters):

    alphaLower  <rad>   alphaUpper  <rad>   # separation-table anchors
    Cn1 <->  Cn2 <->                        # vortex on/off thresholds

Optional (defaults otherwise): Cd0, T_p, T_f0, T_V0, T_VL, A1, A2, b1, b2.
Init fails loudly if a required key is missing. The acceptance case is
`reg_tests/r-test/modules/unsteadyaero/ua_dll_hgmv/`.

Build (enabled with `BUILD_TESTING` or `BUILD_UA_DLL_EXAMPLES`):

    cmake --build build --target ua_hgmv
