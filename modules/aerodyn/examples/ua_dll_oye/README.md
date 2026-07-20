# ua_oye — reference Øye UA DLL (UA_Mod=9)

C11 port of OpenFAST's built-in `UA_Mod=6` (Stieg Øye dynamic-stall model:
one separation-function lag state) as a UA user DLL, term-for-term from
`modules/aerodyn/src/UnsteadyAero.f90`. See the header comment in
`oye_dll.c` for the model summary and Fortran line citations, and
`../ua_dll_hgm/README.md` for the general UA_Mod=9 packaging notes (this
example follows the same ABI, build, and staging pattern).

Shared helpers (polar deep-copy, Cl-based separation tables, RK4 kinematics,
`UADLLParamFile` parser) live in `../ua_dll_common/ua_dll_common.h`.

Param file: only `T_f0` is consulted (default 3.0). The acceptance case
(`reg_tests/r-test/modules/unsteadyaero/ua_dll_oye/`) runs the built-in
`UAMod=6` and this DLL on the same sinusoidal-pitch case and requires
channel-wise agreement (see `reg_tests/compare_ua_dll.py`).

Build (enabled with `BUILD_TESTING` or `BUILD_UA_DLL_EXAMPLES`):

    cmake --build build --target ua_oye
