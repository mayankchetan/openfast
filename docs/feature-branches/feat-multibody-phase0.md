# `feat/multibody-phase0`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:feat/multibody-phase0` |
| Tip SHA | `988a4c0b4123f85d07afe04b9468d13f5fe49ab5` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 1 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 566 insertions(+)` (new file `docs/dev/multibody-phase0.md`) |
| Related PR / issue | None |
| Status | Research report — Phase 1 implementation gated on direction decision |

## Goal
This is a Phase 0 feasibility study on general multibody dynamics (MBD) for OpenFAST. It compares two remedies: coupling Project Chrono in as an optional structural module (Option A), versus multiple coupled SubDyn instances welded together (Option B). Both options are scored against the roadblock register from `arch/composability-study`. The report recommends a Phase 1 scope.

## Approach
- Desk study only, cut from the same pinned commit (`2895884d2`) as the composability study. All file citations across the two reports refer to one tree. The report treats that report's roadblock register (R1–R9) as ground truth.
- Scores Option A (Chrono as an in-glue module) against R1–R9. It finds Option A is tight-coupling-inadmissible (R2), because Chrono owns its own implicit integrator and constraint solver with no glue-compatible state form. It traces three viable Fortran/C++ interop mechanisms already in-tree: Registry `-ccode` BIND(C) types, runtime `dlopen` shims as used by `BladedInterface.f90`, and CMake `option()` gating. Chrono itself has no stable C API, so the hand-written C shim becomes the maintenance burden.
- Scores Option B (N coupled SubDyn instances) against the same register. It audits SubDyn source directly (`SubDyn.f90`, `SD_FEM.f90`, `SubDyn_Registry.txt`) and finds it has no mutable module-level `SAVE`/`COMMON` state. SubDyn already implements all four Jacobian routines needed for tight coupling. An inter-instance "weld" via the existing mesh-mapping helpers would be wiring-only, solved implicitly inside the monolithic tight-coupling Newton solve, with no loose-coupling stability limit at the joint.
- Identifies the key limitation of Option B. SubDyn's internal joints (pin/universal/ball) are enforced by a constant elimination matrix, built once at init from undeflected geometry, so only small relative rotations are supported. Also, no per-DOF/per-axis transfer mask exists anywhere in the mesh-mapping layer, so inter-instance joints can only transfer full 6-DOF motion today.
- Produces a side-by-side table (§4), a validation strategy per option (§5), and a recommendation (§6) with a proposed Phase 1 scope for Option B (§7).

## Results
- Recommendation: "both-for-different-regimes, B first." Phase 1 implements two welded SubDyn instances under tight coupling. In parallel, the report recommends adding a SubDyn C-binding, the one major OpenFAST module currently without one, to serve the Chrono-external composition pattern already used by HydroChrono/WEC-Sim/QBlade. It recommends deferring Chrono-as-in-glue-module until a contact/large-articulation application needs it, and either the corrector re-entrancy question or the inter-instance joint design is resolved.
- Finding: neither option displaces ElastoDyn, or resolves R1 (platform-frame monopoly) or R3 (mandatory turbine shape). Both options attach below ED's platform mesh, exactly as SubDyn does today.
- Finding: Option B is "substantially closer than assumed." It is verified in source to have genuine rigid-body continuous states (`qR`, `qRdot`) plus Craig-Bampton elasticity, all four Jacobian routines, and no re-entrancy hazard, a clean `SAVE`/`COMMON` audit of `modules/subdyn/src`.
- Finding: Option A as an in-glue module is "loose-only and re-entrancy-hazardous." Chrono enters only as a loose (Option-2) module. This surrenders the stiff-coupling robustness (joints/contact/PTOs) that motivates using a multibody engine in the first place. The report cites HydroChrono's authors reporting the same loose-coupling pain.
- Proposed Phase 1 scope (Option B): lift the R5 (named singleton slot) restriction for SubDyn, following the BeamDyn-per-blade/IceDyn-per-leg precedent. Add one new weld-only mapping arm. Run under tight coupling. Validate via split-superelement parity against a monolithic SubDyn model, plus the existing regression suite. The scope explicitly excludes non-rigid inter-instance joints, HydroDyn/mooring attachment to secondary instances, and multi-instance linearization.

## Testing
- No code changes, no runs; explicitly "Desk study, no code changes, no runs" (§1, Method). Evidence is from directed source surveys, a focused glue-code coupling-path trace, and web research on Chrono/HydroChrono (cited with URLs/DOIs in the References section).
- §8 (Verification notes) lists specific claims the report's author re-verified verbatim against the pinned worktree, beyond what the composability study already verified. Examples: the `JointElimination`/`DirectElimination` matrix definitions and their single init-time call site; SubDyn's instance-1 `MV_AddModule` call; and an explicit "refutation attempt" on the implicit-coupling claim via `SetVarSolveFlags` — result: "attempt failed, claim confirmed."
- §8 also records disconfirming searches performed, and their results. No `SAVE`/`COMMON` hits were found in SubDyn source beyond two never-written validation arrays. No per-DOF/axis mask was found anywhere in the mesh-mapping layer. No stable Chrono C API was found. No prior Chrono-inside-OpenFAST coupling was found in the literature search.
- Validation anchors are named for a future Phase 1, but not yet run: `5MW_OC4Jckt_DLL_WTurb_WavesIrr_MGrowth`, `5MW_OC3Mnpl_*`, the SubDyn driver suite, and `5MW_OC4Jckt_ExtPtfm` (all `reg_tests/CTestList.cmake`). The report notes the r-test submodule is not populated in this worktree, so Phase 1 must check it out first.

## Caveats and open items
- Status: "Phase 0 feasibility findings + recommendation... Gated — no implementation in this phase." Phase 1 work has not started.
- Inherits an open question from the composability study, unreduced: the release-support/maturity status of the tight-coupling (`ModCoupling` tight) mode is unestablished. The report names this "Phase 1's first risk to retire."
- Chrono re-entrancy cost for Option A is explicitly "inferred from API shape and the OrcaFlex analogy, not prototyped." The report says it needs a prototype answer before any in-glue Chrono module is credible.
- The report lists explicit conditions under which its own recommendation changes (§8, "This recommendation changes if..."): Phase 1's SubDyn instancing work hitting unexpected module-internal blockers; the tight-coupling mode proving unsupported for multi-instance SubDyn; the glue gaining constraint-unknown (differential-algebraic equation, DAE) support; or Chrono shipping a stable C API or FMI-3 co-simulation profile.
- Related branches: `arch/composability-study` (roadblock register R1–R9 treated as ground truth, explicitly stated as uncontradicted by this report's own findings); `arch/application-exploration` (G1–G9 gap map and §6.4 scenario, cited as context).
- Pushed to the fork on 2026-12-04; earlier local notes record this branch as unpushed, recommending welded SubDyn instances first and Chrono-as-module deferred. This is consistent with the branch content read here.

## Commits
| SHA | Subject |
|---|---|
| `988a4c0b4` | docs: Phase 0 multibody feasibility — Chrono module vs coupled SubDyn instances |

## References
- `docs/dev/multibody-phase0.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (roadblock register R1–R9, treated as ground truth input).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (gap map G1–G9 and §6.4 scenario, cited as context).
- Local workspace record: `RUNNING_LIST.md` row 7.
