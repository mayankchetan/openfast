# `f/ua-dll-modellib`

Topic group: Unsteady aerodynamics. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- Core DLL binding lives in `modules/aerodyn/src` (10 files changed): a `UA_Dll` module handling load,
  init, update, output, pack/unpack (checkpoint/restart), and end; registry support for `B1Ki`/`C_PTR` field
  types (`modules/openfast-registry/src`); and routing of `UpdateStates`/`CalcOutput`/`End` through the DLL
  path for `UA_Mod=9`.
- `NWTC_MAX_DLL_PROC` raised from 5 to 8 in `modules/nwtc-library/src` to make room for the UA DLL's ABI
  symbol set.
- Four new reference C DLLs, each porting one existing built-in UA model to the DLL interface, under
  `modules/aerodyn/examples/`: `ua_dll_hgm` (HGM, `UA_Mod=4`), `ua_dll_oye` (Øye, `UA_Mod=6`), `ua_dll_bv`
  (Beddoes-Vertol, `UA_Mod=7`), `ua_dll_hgmv` (`UA_Mod=5`), `ua_dll_hgmv360` (`UA_Mod=8`, partial — see
  Caveats). They share a `ua_dll_common` helper (parameter-file parsing, RK4, separation-table pipeline).
- Input-file support for `UADLLFileName`/`UADLLParamFile`. `FVW` + `UA_Mod=9` is rejected as fatal (not
  supported together).
- Documentation added in `docs/source/user/aerodyn/`: a new `ua_dll_api.rst` (709 lines, ABI reference) plus
  updates to `index.rst`, `input.rst`, and `theory_ua.rst` (including Beddoes-Vertol doc-equation fixes
  carried over from the verification audit).
- Regression support added in `reg_tests/` (`CMakeLists.txt`, `CTestList.cmake`, a new
  `compare_ua_dll.py` comparison script) and an `r-test` submodule pointer bump to
  `77b2e6c` (`v5.0.0-27-g77b2e6c`).

## Results
Per commit messages and the branch's own fix-wave commits (`88d9e87fd`..`c7be56e89`, 7 commits, all present
in `git log`):
- `UACutout` blend logic applied to `UA_Mod=9` outputs (commit `88d9e87fd`).
- `UA_ReInit` for the DLL path restores a pristine post-init state blob rather than a bare restart
  (`8eeca1062`).
- ABI symbols exported on Windows/ELF for all 5 example DLLs (`e4e33314e`).
- Pack-size validation and context teardown added on failed restart unpack (`fe70992a1`).
- Example parser hardened for multi-pair lines and strict number validation (`15fbda2ba`).
- Pointer-lifetime contract for the DLL init header documented. A generated-copy ownership pattern is noted
  as inherited from an existing ServoDyn precedent rather than fixed (`c7be56e89`, final commit).
- A separate fix, reproducing a pre-existing whole-array `alpha_dot` quirk in the Beddoes-Vertol DLL to match
  built-in behavior, is recorded in commit `50c13f133`.

## Testing
Git history does not contain test-run output directly (gates are run outside the repository), but the local
auto-memory note for this branch (`ua-dll-branch`, not part of this git history) reports:
- Driver sweep: 14/15 passing (one documented failure attributed to a frozen reference `hgm_dll.c`
  deep-stall gap, not the DLL interface itself).
- `ctest`: 5/5 passing.
- Acceptance checks described as bit-identical Cl/Cm between the DLL path and the corresponding built-in UA
  model, for the Øye, Beddoes-Vertol, and HGMV examples. HGMV360 (`UA_Mod=8`) is noted as only partially
  validated because the built-in model it mirrors is gated off upstream.
These test claims are not independently verifiable from git alone; cite the note, not git, for them.

## Caveats and open items
- **Branch lineage:** `f/ua-dll-modellib` is built directly on top of `f/ua-dll` (`git merge-base
  --is-ancestor f/ua-dll f/ua-dll-modellib` confirms ancestry). It carries all 17 of `f/ua-dll`'s commits plus
  15 of its own. `f/ua-dll` itself (tip `2e006a33e6c5bdd5470631da241d2b21761b3753`) implements the core
  `UA_Mod=9` interface and is pushed to the fork as its own branch; `f/ua-dll-modellib` is the superset that
  adds the reference model library and equivalence study.
- `UA_Mod=8` (HGMV360) support is explicitly partial. The branch's own commit message for `08130bd10` and
  the test registration pattern show it is not wired into `ctest`, because the built-in model it should match
  is hard-gated upstream as "not implemented for this version."
- No pull request or GitHub issue has been opened for this branch or for `f/ua-dll`. A companion fix,
  `fix/ua-driver-initinp-dt`, exists on the fork (not covered by this section) as a candidate standalone
  driver-level fix split out of this work.
- Pushed to the fork on 2026-12-04; earlier local workspace status notes (2026-08-24) record a decision to
  keep this branch local and unpushed.
- A related finding surfaced by this work — a whole-array `xd%alpha_dot` clobber in the built-in
  Beddoes-Vertol code — is reproduced deliberately in the DLL port (commit `50c13f133`) but is a pre-existing
  upstream issue, not something this branch fixes in the built-in code path.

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
- Related branch: `f/ua-dll` (base of this branch, core `UA_Mod=9` interface).
- Related branch: `f/ua-verification` (shared ancestor commit, equation audit that fed the doc fixes in
  this branch's commits `1d5d40ce1` and `50c13f133`).
- Related branch on the fork (not documented in this section): `fix/ua-driver-initinp-dt`, a standalone
  driver-level fix candidate split out of this UA-DLL work.
