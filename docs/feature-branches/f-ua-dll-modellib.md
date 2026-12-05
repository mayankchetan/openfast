# `f/ua-dll-modellib`

Topic group: Unsteady aerodynamics. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/ua-dll-modellib` |
| Tip SHA | `c7be56e89302b0009d5b4defcc18297d91bfb1f9` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 32 (17 inherited from `f/ua-dll` + 15 added on this branch) |
| Last commit | 2026-07-21 |
| Files changed | 41 files changed, 6855 insertions(+), 77 deletions(-) |
| Related PR / issue | None |
| Status | Feature complete, all regression gates passing; not yet opened as a pull request |

## Goal
Adds `UA_Mod=9`, a C-ABI (application binary interface) user-pluggable interface for the UnsteadyAero (UA)
closure model in AeroDyn. A user can then supply their own UA model as a shared library (DLL), instead
of using a built-in model. This branch extends the base interface (built on `f/ua-dll`). It adds a model
library of reference DLL implementations covering the other built-in UA models, plus an equivalence study.

## Background
At the base commit, AeroDyn selects its UA closure model with the `UAMod` switch in
`modules/aerodyn/src/UnsteadyAero.f90`: `2`/`3` (Beddoes-Leishman variants), `4`/`5` (HGM), `6` (Oye), `7`
(Boeing-Vertol, BV). Each model's physics is Fortran compiled into AeroDyn. A user cannot change the
closure without editing and recompiling AeroDyn source. `UA_ValidateInput` at the base hard-rejects
`UAMod=8` (HGMV360): "HGMV360 model not implemented for this version"
(`git show f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725:modules/aerodyn/src/UnsteadyAero.f90`, around the
`UA_ValidateInput` subroutine). `NWTC_MAX_DLL_PROC` is `5`
(`modules/nwtc-library/src/NWTC_Base.f90` at the base), the ceiling on procedures the generic `DLL_Type`
dynamic-library loader can resolve — too few for the 7-entry-point UA ABI this branch adds.
A pre-existing bug in the BV discrete-state update, found during this work, is present at the base: the
whole-array assignment `xd%alpha_dot = alpha_dot` (no `(i,j)` index) in `UA_UpdateDiscOtherState_BV`
overwrites the stored pitch rate for every blade node with the last-processed node's value
(local notes, `docs/ua-dll-campaign/ISSUE_DRAFT-bv-alpha-dot-clobber.md`; line dates to commit `63ce06e43`,
2021-06-18, per that note). This branch does not fix the built-in bug; it reproduces it deliberately in the
BV reference DLL so the two paths match bit-for-bit (see Design decisions).

## Approach
- Core DLL binding lives in `modules/aerodyn/src` (10 files changed): a `UA_Dll` module handling load,
  init, update, output, pack/unpack (checkpoint/restart), and end; registry support for `B1Ki`/`C_PTR` field
  types (`modules/openfast-registry/src`); and routing of `UpdateStates`/`CalcOutput`/`End` through the DLL
  path for `UA_Mod=9`.
- `NWTC_MAX_DLL_PROC` raised from 5 to 8 in `modules/nwtc-library/src` to make room for the UA DLL's ABI
  symbol set.
- Four new reference C DLLs, each porting one existing built-in UA model to the DLL interface, under
  `modules/aerodyn/examples/`: `ua_dll_hgm` (HGM, `UA_Mod=4`, inherited from `f/ua-dll`), `ua_dll_oye`
  (Oye, `UA_Mod=6`), `ua_dll_bv` (Boeing-Vertol, `UA_Mod=7`), `ua_dll_hgmv` (`UA_Mod=5`), `ua_dll_hgmv360`
  (`UA_Mod=8`, partial — see Caveats). They share a `ua_dll_common` helper (parameter-file parsing, RK4
  integrator, separation-table pipeline).
- Data flow per time step: AeroDyn's `UA_UpdateStates`/`UA_CalcOutput` batch all blade elements into one
  `ua_dll_update`/`ua_dll_output` call each (one DLL call per rotor per step, not one per element), using the
  `UA_DllElemInput`/`UA_DllElemOutput` arrays from `ua_dll_api.h`. The DLL owns its internal state in an
  opaque `ctx` pointer; OpenFAST never inspects it directly, only through `ua_dll_pack`/`ua_dll_unpack`.
- Input-file support for `UADLLFileName`/`UADLLParamFile`. `FVW` + `UA_Mod=9` is rejected as fatal (not
  supported together).
- Documentation added in `docs/source/user/aerodyn/`: a new `ua_dll_api.rst` (709 lines, ABI reference) plus
  updates to `index.rst`, `input.rst`, and `theory_ua.rst` (including Beddoes-Vertol doc-equation fixes
  carried over from the verification audit).
- Regression support added in `reg_tests/` (`CMakeLists.txt`, `CTestList.cmake`, a new
  `compare_ua_dll.py` comparison script) and an `r-test` submodule pointer bump to
  `77b2e6c` (`v5.0.0-27-g77b2e6c`).

## Design decisions
- **Mandatory pack/unpack, no optional capability bit.** `ua_dll_pack`/`ua_dll_unpack` are resolved and
  called unconditionally by the loader; `UA_DLL_CAP_PACK` is documented as advisory metadata only
  (`modules/aerodyn/src/ua_dll_api.h`, commit `2e006a33e`). Alternative (an optional pack capability DLLs
  could skip) was rejected: every DLL must round-trip state exactly for checkpoint/restart to be exact.
- **Reference DLL for `UA_Mod=4` is HGM, not Oye.** The branch's lineage note records a deliberate change
  from an earlier plan that used Oye as the first reference model (local notes, `ua-dll-branch`).
- **Batched per-rotor calls, not per-element.** `ua_dll_update`/`ua_dll_output` take arrays of
  `UA_DllElemInput`/`Output` sized `n_elem`, avoiding one DLL call per blade node per step
  (`modules/aerodyn/src/ua_dll_api.h`).
- **Reproduce, not fix, the BV `alpha_dot` whole-array bug in the BV DLL.** Commit `50c13f133` models
  `alpha_dot` as a single shared `ctx` scalar so the DLL port matches the built-in BV model exactly,
  "incl. VAWT guard + alpha_dot_minus1 reads." The alternative (fix the DLL to use per-node state, breaking
  bit-identical agreement with the built-in model) was rejected because the acceptance goal is equivalence
  with existing behavior, not correctness; the underlying built-in bug is left for a separate upstream fix.
- **Registry-level handle aliasing left unpatched, flagged for discussion.** The generated `UA_CopyParam`/
  `UA_DestroyParam` routines alias the opaque `UA_DLL_ctx` handle (`MiscVarType`) with the `UA_DLL` handle
  (`ParameterType`, `DLL_Type`): destroying a copied parameter set closes a handle the original still
  references. Commit `c7be56e89` documents this as matching an existing ServoDyn pattern
  (`ServoDyn_Types.f90:4103`, `DLL_Trgt`) rather than fixing it, flagging it "for upstream discussion" on
  whether the registry generator should support refcounted or non-copyable DLL handles.
- **No OLAF (`Wake_Mod=3`) support for `UA_Mod=9`.** Commit `cf2e2acf5` makes the combination a fatal error
  at init rather than allow silent stale-state behavior; the local notes record a deliberate choice to defer
  OLAF wiring "until `UA_Mod=9` is field-tested."
- **Three-stage Cl separation-table pipeline, ported in full for Oye/BV/HGMV/HGMV360.** Commit `93fe19950`
  found the first implementation ported only the Kirchhoff first pass of the built-in
  `ComputeUASeparationFunction_zero` logic; it added the re-derivation ("harmony") pass so deep-stall
  behavior (alpha up to 33 deg) matches the built-in `.Coefs` writeback to 1e-6. The frozen `hgm_dll.c`
  reference (inherited from `f/ua-dll`) keeps the simpler first-pass-only builder by design (see Caveats).

## Changes by file
| File | +/- | What changed |
|---|---|---|
| `modules/aerodyn/src/UA_Dll.f90` | +121/-0 (modellib increment) | `blob0` capture in `UADll_Init`, pack-size validation, new `UnpackDllBlob` helper |
| `modules/aerodyn/src/UnsteadyAero.f90` | +13/-1 | `UA_ReInit` DLL branch restores `blob0`; `UA_ReInit_DLL` tears down ctx on failed unpack; `UA_CalcOutput` applies `UA_BlendSteady` to DLL outputs |
| `modules/aerodyn/src/UnsteadyAero_Driver.f90` | +16/-1 | `ReInitTime`-triggered `UA_ReInit` call added to both driver time loops |
| `modules/aerodyn/src/UA_Dvr_Subs.f90` | +10/-0 | Optional `ReInitTime` driver input line, defaults to `-1.0` (disabled) |
| `modules/aerodyn/src/UnsteadyAero_Registry.txt` | +4/-2 | `UA_DLL_blob0` field added to `ParameterType`; ownership-hazard comments on `UA_DLL`/`UA_DLL_ctx` |
| `modules/aerodyn/src/UnsteadyAero_Types.f90` | +17/-0 | Generated `UA_DLL_blob0` allocatable array plus copy/destroy/pack/unpack support |
| `modules/aerodyn/src/ua_dll_api.h` | +29/-1 | `UA_DLL_EXPORT` macro (Windows `dllexport`/GCC `visibility`); init-pointer lifetime contract documented |
| `modules/aerodyn/examples/ua_dll_oye/*` (3 files) | +394/0 | Oye reference DLL (`UA_Mod=6` port) |
| `modules/aerodyn/examples/ua_dll_bv/*` (3 files) | +486/0 | Boeing-Vertol reference DLL (`UA_Mod=7` port), reproduces the `alpha_dot` quirk |
| `modules/aerodyn/examples/ua_dll_hgmv/*` (3 files) | +506/0 | HGMV reference DLL (`UA_Mod=5` port) |
| `modules/aerodyn/examples/ua_dll_hgmv360/*` (3 files) | +407/0 | HGMV360 reference DLL (`UA_Mod=8` port, partial validation) |
| `modules/aerodyn/examples/ua_dll_common/ua_dll_common.h` | +816/0 | Shared parameter-file parser, RK4 integrator, Cl/Cn separation-table pipeline |
| `modules/aerodyn/examples/ua_dll_hgm/hgm_dll.c` | +42/-0 | Minor hardening only; physics kept frozen from `f/ua-dll` |
| `docs/source/user/aerodyn/ua_dll_api.rst` | +40 (modellib increment) | "Pointer and ownership semantics" subsection added |
| `reg_tests/CMakeLists.txt`, `CTestList.cmake` | +44/-25, +28 | Staging and registration for the four new example DLL tests, plus the OLAF-rejection negative test |

### `modules/aerodyn/src/UA_Dll.f90`
`UADll_Init` (`modules/aerodyn/src/UA_Dll.f90`) now captures a pristine post-init state blob into
`p%UA_DLL_blob0` immediately after the DLL's own init call, using the same query-then-allocate-then-write
pattern as `UADll_Pack`. `UnpackDllBlob` is a new internal helper, exported from the module, that restores
DLL state from any `B1Ki` blob (used by `UA_ReInit` to replay `blob0`). Both `UADll_Init` and `UADll_Pack`
now reject a negative or over-`IntKi`-range pack size and verify the DLL's reported write size matches the
queried size, each as a fatal error naming the DLL path and the offending byte count.

### `modules/aerodyn/src/UnsteadyAero.f90`
`UA_ReInit`'s `UA_DLL` branch (previously a no-op comment: "nothing to reinitialize here") now calls
`UnpackDllBlob` with `p%UA_DLL_blob0` when that blob has been captured, replaying the pristine post-init
state so a mid-run reinit resets the external model the same way the built-in zeroing does for other
models. `UA_ReInit_DLL` now tears down the freshly created DLL context via `UADll_End` if the restart
unpack fails, instead of leaking it. `UA_CalcOutput`'s `UA_DLL` branch now calls `UA_BlendSteady` on the
DLL's cached batched output (`misc%UA_DLL_y`), applying the same `UACutout` linear blend to steady outputs
that built-in models already receive; the comment notes "the DLL stays `UACutout`-agnostic by design."

### `modules/aerodyn/src/UnsteadyAero_Driver.f90` / `UA_Dvr_Subs.f90`
A new `ReInitTime` optional driver input line (defaults to `-1.0`, disabled, for back-compatibility with
older driver input files) triggers one `UA_ReInit` call, once, in each of the driver's two time-stepping
loops, when simulation time first reaches `ReInitTime`.

### `modules/aerodyn/src/ua_dll_api.h`
Adds the `UA_DLL_EXPORT` macro, resolving to `__declspec(dllexport)` under `_WIN32`+`UA_DLL_BUILD` or GCC's
`__attribute__((visibility("default")))` otherwise, applied to all seven entry-point declarations. The
header's `UA_DllInitInput` comment documents that every pointer field (chord, polar_id, polars, and the
arrays inside each `UA_DllPolar`) is valid only for the duration of the `ua_dll_init` call; a DLL that needs
the data later must deep-copy it.

### Reference example DLLs (`modules/aerodyn/examples/ua_dll_*`)
Each example implements the seven fixed ABI entry points (`ua_dll_getinfo`, `_init`, `_update`, `_output`,
`_pack`, `_unpack`, `_end`) against `ua_dll_api.h`, using `ua_dll_common.h` for shared parsing and RK4
integration. `hgm_dll.c` (HGM, inherited unmodified in physics from `f/ua-dll`) is the one example that
retains the stage-1-only separation-table builder; the other four examples carry the full two-stage builder
added in `93fe19950`.

## Interface changes
- **New input lines:** `UADLLFileName` (path to the UA DLL; relative paths resolve against the AeroDyn
  primary input file's directory) and `UADLLParamFile` (free-form string passed verbatim to the DLL's init
  routine, not path-resolved) — required together, immediately after `UAMod`, only when `UAMod=9`
  (`docs/source/user/aerodyn/input.rst`). Omitting both lines defaults `UADLLFileName` to `"unused"` and
  disables `UA_Mod=9`; older input files are unaffected.
- **New `UAMod` value:** `9` (user-supplied DLL), documented alongside existing values `2`-`7` and the
  separately-added `8` (HGMV360) in `docs/source/user/aerodyn/input.rst` / `theory_ua.rst`.
- **New optional UA driver input line:** `ReInitTime` (real, seconds; default `-1.0` = disabled) in the
  standalone UnsteadyAero driver input file.
- **New registry field:** `UA_DLL_blob0` (`B1Ki`, allocatable array) on `UA_ParameterType`, checkpointed via
  the generated pack/unpack routines.
- **No output channel changes.**
- **Backward compatibility:** all new input lines are optional for `UAMod` values other than `9`; existing
  input files that do not use `UAMod=9` or the UA driver parse unchanged. `UA_Mod=9` combined with
  `WakeMod=3` (OLAF) is a new fatal-error input combination.
- **Build-system:** `BUILD_UA_DLL_EXAMPLES` CMake option (default `OFF`) builds the five example DLLs;
  they also build automatically under `BUILD_TESTING`.

## Results
Per commit messages and the branch's own fix-wave commits (`88d9e87fd`..`c7be56e89`, 7 commits, all present
in `git log`):
- `UACutout` blend logic applied to `UA_Mod=9` outputs (commit `88d9e87fd`).
- `UA_ReInit` for the DLL path restores a pristine post-init state blob rather than a bare restart
  (`8eeca1062`).
- ABI symbols exported on Windows/ELF for all 5 example DLLs (`e4e33314e`); verified exported on macOS with
  `nm -gU` per the commit message.
- Pack-size validation and context teardown added on failed restart unpack (`fe70992a1`).
- Example parser hardened for multi-pair lines and strict number validation (`15fbda2ba`).
- Pointer-lifetime contract for the DLL init header documented. A generated-copy ownership pattern is noted
  as inherited from an existing ServoDyn precedent rather than fixed (`c7be56e89`, final commit).
- A separate fix, reproducing a pre-existing whole-array `alpha_dot` quirk in the Beddoes-Vertol DLL to match
  built-in behavior, is recorded in commit `50c13f133`; the same commit message reports "ctest 3/3 green;
  BV acceptance still bit-identical."
- The Cl separation-table pipeline fix (`93fe19950`) reports validation "vs the built-in `.Coefs` writeback
  to 1e-6 across the full polar," with the frozen HGM reference's deep-stall deviation measured at "~1.5%
  Cl at 33 deg" (commit message; local notes give the driver-sweep figure as ~2%, see Testing).

## Testing
Git history does not contain test-run output directly (gates are run outside the repository), but the local
auto-memory note for this branch (`ua-dll-branch`, not part of this git history) reports:
- Driver sweep: 14/15 passing (one documented failure attributed to a frozen reference `hgm_dll.c`
  deep-stall gap, not the DLL interface itself).
- `ctest`: 5/5 passing. Registered cases (from `reg_tests/CTestList.cmake`): `ua_dll_hgm` (inherited),
  `ua_dll_oye`, `ua_dll_bv`, `ua_dll_hgmv`, and the negative test `ad_UADLL_OLAF_reject` (checks AeroDyn's
  `AD_Init` aborts with "is not yet supported with Wake_Mod" when `UA_Mod=9` is combined with `Wake_Mod=3`).
  `ua_dll_hgmv360` is deliberately not registered (see Caveats).
- Acceptance checks described as bit-identical Cl/Cm between the DLL path and the corresponding built-in UA
  model, for the Oye, Beddoes-Vertol, and HGMV examples. HGMV360 (`UA_Mod=8`) is noted as only partially
  validated because the built-in model it mirrors is gated off upstream; per its
  `modules/aerodyn/examples/ua_dll_hgmv360/README.md` (tip SHA), the separation-table pipeline alone is
  checked against the built-in `AirfoilInfo` `.Coefs` writeback "to writeback print precision (5e-7)."
- Rotor-level campaign, 5MW reference turbine: 4/4 passing (local notes), including a bit-exact (0.0
  difference) result for Boeing-Vertol with the reproduced `alpha_dot` quirk in place.
These test claims are not independently verifiable from git alone; cite the note, not git, for them.
Command not recorded.

## Caveats and open items
- **Branch lineage:** `f/ua-dll-modellib` is built directly on top of `f/ua-dll` (`git merge-base
  --is-ancestor f/ua-dll f/ua-dll-modellib` confirms ancestry). It carries all 17 of `f/ua-dll`'s commits plus
  15 of its own. `f/ua-dll` itself (tip `2e006a33e6c5bdd5470631da241d2b21761b3753`) implements the core
  `UA_Mod=9` interface and is pushed to the fork as its own branch; `f/ua-dll-modellib` is the superset that
  adds the reference model library and equivalence study.
- `UA_Mod=8` (HGMV360) support is explicitly partial. The branch's own commit message for `08130bd10` and
  the test registration pattern show it is not wired into `ctest`, because the built-in model it should match
  is hard-gated upstream as "not implemented for this version."
- `hgm_dll.c` (the one example inherited unmodified from `f/ua-dll`) keeps the first-pass-only separation
  builder; its deep-stall case (`ua_dll_hgm` driver case C) is a documented, accepted gap, not a defect in
  this branch's own code.
- No pull request or GitHub issue has been opened for this branch or for `f/ua-dll`. A companion fix,
  `fix/ua-driver-initinp-dt`, exists on the fork (not covered by this section) as a candidate standalone
  driver-level fix split out of this work.
- Pushed to the fork on 2026-12-04; earlier local workspace status notes (2026-08-24) record a decision to
  keep this branch local and unpushed.
- A related finding surfaced by this work — a whole-array `xd%alpha_dot` clobber in the built-in
  Beddoes-Vertol code (`UnsteadyAero.f90`, `UA_UpdateDiscOtherState_BV`) — is reproduced deliberately in the
  DLL port (commit `50c13f133`) but is a pre-existing upstream issue, not something this branch fixes in the
  built-in code path. An unposted draft issue for it exists in local notes
  (`docs/ua-dll-campaign/ISSUE_DRAFT-bv-alpha-dot-clobber.md`).
- Registry-generator aliasing of `UA_DLL`/`UA_DLL_ctx` handles across copy/destroy (see Design decisions) is
  left as a flagged, unfixed hazard, not a regression introduced by this branch.
- The MSVC `__declspec(dllexport)` code path added by commit `e4e33314e` "has never been executed (no
  Windows CI/CD)" per that commit's message; only the GCC/macOS path is verified.

## Commits
| SHA | Subject |
|---|---|
| `8613636fe` | refactor(nwtc): raise NWTC_MAX_DLL_PROC 5->8 for UA DLL interface |
| `44c863017` | feat(aerodyn): add UA user-DLL C ABI header (UA_Mod=9) |
| `f5889ac9e` | feat(registry): support B1Ki and C_PTR field types |
| `0645e3d58` | feat(aerodyn): registry fields for UA DLL (handle, ctx, blob, input file entries) |
| `836318bbd` | feat(aerodyn): UA_Dll binding module (load, init, update, output, pack/unpack, end) |
| `9a941c0b2` | feat(aerodyn): reference HGM UA DLL example (C, self-contained) |
| `da4bd0396` | fix(aerodyn): HGM DLL steady-state init + output purity + init hardening |
| `b3c7a39a4` | feat(aerodyn): accept UA_Mod=9, load+init user DLL in UA_Init |
| `d50cb637d` | feat(aerodyn): route UpdateStates/CalcOutput/End through UA DLL for UA_Mod=9 |
| `cf2e2acf5` | fix(aerodyn): use Fatal() cleanup idiom for UA_Mod=9 FVW rejection |
| `8277b472a` | feat(aerodyn): input-file entries UADLLFileName/UADLLParamFile (UA_Mod=9) |
| `42b24806c` | fix(aerodyn): correct UA DLL input docs order + parse-idiom consistency |
| `5680227ad` | test(aerodyn): UA DLL acceptance case — reference HGM DLL vs built-in UA_Mod=4 |
| `a129d9d47` | feat(aerodyn): exact UA DLL state restore across checkpoint/restart |
| `09da07538` | test(aerodyn): register ua_dll_hgm module test; bump r-test |
| `1d5d40ce1` | docs(aerodyn): UA DLL API reference, ML packaging guidance, BV doc-equation fixes |
| `2e006a33e` | fix(aerodyn): final-review fixes — pack contract, multi-table guard, Windows staging, doc/robustness polish |
| `99c589a7c` | feat(aerodyn): Oye UA DLL example + shared example helpers (UA_Mod=6 port) |
| `d8a65978d` | fix(aerodyn): portable tokenizer + order-independent UA DLL param parser |
| `4c3bae3d9` | feat(aerodyn): Boeing-Vertol UA DLL example (UA_Mod=7 port) |
| `50c13f133` | fix(aerodyn): reproduce builtin whole-array alpha_dot quirk in BV DLL |
| `0c45a70d3` | feat(aerodyn): HGMV UA DLL example (UA_Mod=5 port) |
| `08130bd10` | feat(aerodyn): HGMV360 UA DLL example (UA_Mod=8 port; partial validation) |
| `9cf1bdc23` | test(aerodyn): negative test -- UA_Mod=9 rejected under OLAF |
| `93fe19950` | fix(aerodyn): complete 3-stage Cl separation-table pipeline (deep-stall fidelity) |
| `88d9e87fd` | fix(aerodyn): apply UACutout blend to UA_Mod=9 outputs (adversarial-review HIGH) |
| `8eeca1062` | fix(aerodyn): UA_ReInit resets UA_Mod=9 DLL state via pristine post-init blob (adversarial-review HIGH) |
| `b6e740b3b` | fix(aerodyn): UA DLL examples round-trip the initialized flag in pack blobs |
| `e4e33314e` | fix(aerodyn): export UA DLL ABI symbols on Windows/ELF (adversarial-review HIGH) |
| `fe70992a1` | fix(aerodyn): validate UA DLL pack sizes; tear down ctx on failed restart unpack |
| `15fbda2ba` | fix(aerodyn): UA DLL example parser — multi-pair lines + strict number validation |
| `c7be56e89` | docs(aerodyn): UA DLL init-pointer lifetime in header; document generated-copy ownership hazard |

## References
- Added in-branch: `docs/source/user/aerodyn/ua_dll_api.rst` (ABI reference).
- Added in-branch: `modules/aerodyn/examples/ua_dll_hgmv360/README.md` (validation-status caveats for
  `UA_Mod=8`); each example directory carries its own `README.md`.
- Related branch: `f/ua-dll` (base of this branch, core `UA_Mod=9` interface).
- Related branch: `f/ua-verification` (shared ancestor commit, equation audit that fed the doc fixes in
  this branch's commits `1d5d40ce1` and `50c13f133`).
- Related branch on the fork (not documented in this section): `fix/ua-driver-initinp-dt`, a standalone
  driver-level fix candidate split out of this UA-DLL work.

## Glossary
- **ABI** — application binary interface; here, the C calling convention of the seven-entry-point UA DLL interface this branch adds.
- **BV** — Boeing-Vertol, one of the built-in UnsteadyAero dynamic-stall models (`UA_Mod=7`); its reference DLL deliberately reproduces a built-in whole-array `alpha_dot` bug.
- **DLL** — dynamic-link library (shared object), the plug-in mechanism `UA_Mod=9` loads a user's own closure model from.
- **HGM / HGMV / HGMV360** — variants of the Hansen-Gaunaa-Madsen UnsteadyAero dynamic-stall model (`UA_Mod` 4, 5, 8).
- **OLAF** — AeroDyn's free-vortex-wake aerodynamics model (`Wake_Mod=3`); this branch rejects it as fatal when combined with `UA_Mod=9`.
- **Oye** — a built-in UnsteadyAero dynamic-stall closure model (`UA_Mod=6`), named for its author; ported to a reference DLL on this branch.
- **RK4** — fourth-order Runge-Kutta, the time-integration scheme used by the reference DLLs' shared helper library.
- **UA** — UnsteadyAero, the AeroDyn module this branch's new DLL interface plugs into.
- **UA_Mod** — the UnsteadyAero model-selection input; this branch adds value `9` (user DLL).
