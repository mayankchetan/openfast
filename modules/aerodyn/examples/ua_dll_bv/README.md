# ua_bv — reference Boeing-Vertol UA DLL (UA_Mod=9)

C11 port of OpenFAST's built-in `UA_Mod=7` (Boeing-Vertol dynamic stall, as
used in CACTUS: quasi-steady with a lagged angle of attack, no continuous
states) as a UA user DLL, term-for-term from
`modules/aerodyn/src/UnsteadyAero.f90`. See the header comment in `bv_dll.c`
for the model summary and Fortran line citations, and
`../ua_dll_hgm/README.md` for the general UA_Mod=9 packaging notes.

Required `UADLLParamFile` entries per polar (the ABI cannot carry them):

    alpha1  <positive stall angle, rad>
    alpha2  <negative stall angle, rad>
    tc      <relative thickness (profile-file RelThickness)>

Init fails loudly if any is missing. The acceptance case
(`reg_tests/r-test/modules/unsteadyaero/ua_dll_bv/`) runs the built-in
`UAMod=7` and this DLL on the same sinusoidal-pitch case and requires
channel-wise agreement (see `reg_tests/compare_ua_dll.py`).

Build (enabled with `BUILD_TESTING` or `BUILD_UA_DLL_EXAMPLES`):

    cmake --build build --target ua_bv
