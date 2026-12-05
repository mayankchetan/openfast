# `feat/multibody-phase0`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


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

## Background
The report treats the composability study's roadblock register (R1-R9) as ground truth and re-reads the SubDyn and glue source at the same base commit to test each option against it.

- At the base commit, SubDyn already carries genuine rigid-body continuous states for a floating base, `qR` and `qRdot` (`modules/subdyn/src/SubDyn_Registry.txt:163-164`, verified at the base SHA), on top of its Craig-Bampton elastic reduction. It implements all four Jacobian routines tight coupling needs, and its instance-1 registration call is a single, literal site (`MV_AddModule(..., Module_SD, 'SD', 1, ...)`, `modules/openfast-library/src/FAST_Subs.f90:991`, verified).
- The tight-coupling solver selects members by module ID through `pack()` lists (`modules/openfast-library/src/FAST_Solver.f90:126-129`, verified at the base SHA — the same list the composability study verified), not by a hand-enumerated set of instances. The report reads this as the reason a second SubDyn instance would join the monolithic Newton solve without new solver code.
- SubDyn's internal joints (cantilever, pin, universal, ball) are enforced by a constant direct-elimination matrix built once at init from undeflected geometry (`SubDyn.f90:326`, `SD_FEM.f90:55-58, 2288, 2090`, verified). This is a hard limit the report carries forward: only small relative rotations are supported inside one instance, and no per-DOF or per-axis mask exists anywhere in the mesh-mapping layer, so inter-instance transfers move full 6-DOF fields.
- The problem the report sets out to answer, given that background: which of Chrono-as-module or welded-SubDyn-instances reaches a usable multibody capability with less architectural cost, and what should Phase 1 actually build.

## Approach
- Desk study only, cut from the same pinned commit (`2895884d2`) as the composability study. All file citations across the two reports refer to one tree. The report treats that report's roadblock register (R1-R9) as ground truth.
- Scores Option A (Chrono as an in-glue module) against R1-R9 (§2.1). It finds Option A is tight-coupling-inadmissible (R2), because Chrono owns its own implicit integrator and constraint solver with no glue-compatible state form. It traces three viable Fortran/C++ interop mechanisms already in-tree (§2.2): Registry `-ccode` BIND(C) types, runtime `dlopen` shims as used by `BladedInterface.f90`, and CMake `option()` gating. Chrono itself has no stable C API, so the hand-written C shim becomes the maintenance burden. §2.3 covers data marshaling, §2.4 time-integration compatibility, §2.5 corrector re-entrancy and other known-hazard exposure, §2.6 build/licensing/maintenance and the inverted ecosystem pattern.
- Scores Option B (N coupled SubDyn instances) against the same register (§3.1). It audits SubDyn source directly (`SubDyn.f90`, `SD_FEM.f90`, `SubDyn_Registry.txt`) and finds it has no mutable module-level `SAVE`/`COMMON` state (§3.2). An inter-instance "weld" via the existing mesh-mapping helpers (§3.3) would be wiring-only, solved implicitly inside the monolithic tight-coupling Newton solve, with no loose-coupling stability limit at the joint — a claim the report explicitly attempts to refute via `SetVarSolveFlags` and reports the refutation attempt failed.
- Identifies the key limitation of Option B (§3.4-§3.5): internal joints permit only small relative rotations (frozen-geometry elimination matrix), and no per-DOF/per-axis transfer mask exists anywhere in the mesh-mapping layer, so inter-instance joints can only transfer full 6-DOF motion today. §3.6 covers numerical-conditioning concerns to check in Phase 1, none expected to block.
- Produces a side-by-side table (§4), a validation strategy per option (§5), and a recommendation (§6) with a proposed Phase 1 scope for Option B (§7). §8 lists verification notes, disconfirming searches, uncertainties, and falsifier conditions.

## Design decisions
This is a documentation-only branch; "design decisions" below are the report's recommendations and the options it rejected, with the report's own section references. No implementation happens in this phase (status line; §1).

- **Recommendation: both options, sequenced — B now, A's library seam now, A's in-glue module not yet (§6).** Phase 1 builds two welded SubDyn instances under tight coupling (Option B). In parallel, the report recommends adding a SubDyn C-binding — the one major OpenFAST module currently without one — to serve the Chrono-external composition pattern already used by HydroChrono, WEC-Sim, and QBlade.
- **Rejected: Chrono as an in-glue structural module, for now (§2.1, §2.4, §6 item 3).** Chrono enters only as a loose (Option-2) module because it owns its own implicit integrator and constraint solver with no glue-compatible state form (R2). The report calls this "loose-only and re-entrancy-hazardous" and defers it until a concrete contact/large-articulation application needs it inside the glue, and until either the corrector re-entrancy question is prototyped or the inter-instance joint design question is resolved.
- **Rejected: treating Option A and Option B as substitutes to be ranked against each other (§4, §6).** The report frames them as serving different regimes — Option B for "mechanism-poor but structure-rich assemblies," Option A (via the library seam) for "contact-rich, large-articulation, large-deformation" problems — and explicitly declines to pick one winner.
- **Rejected: non-rigid inter-instance joints, HydroDyn/mooring attachment to secondary SubDyn instances, and multi-instance linearization, inside Phase 1 (§3.5, §7, "Explicitly out of Phase 1").** The report names three candidate designs for inter-instance joints (§3.5) as a Phase 2+ decision point, not a Phase 1 deliverable: a partial-DOF mapping-layer transfer, a new "JointDyn" connector module, or glue-level constraint unknowns (which reopens R2 and is called solver-class work, out of scope near-term).
- **Rejected: Chrono's own large-angle joints and contact machinery as the near-term coverage claim for Option B.** The report is explicit that Option B's honest near-term coverage is "welded assemblies of superelements undergoing large rigid-body motion, with small-rotation mechanisms inside each instance" (§0 item 3) — it does not claim Option B replaces Chrono's physics menu.

## Changes by file
This branch adds one file. There is no code; "changes by file" lists the report's sections.

| File | +/- | What it covers |
|---|---|---|
| `docs/dev/multibody-phase0.md` | +566/-0 | Full report: executive summary, method, Option A and Option B assessments, side-by-side table, validation strategy, recommendation, Phase 1 scope, verification notes |

### `docs/dev/multibody-phase0.md`
- **§0, Executive summary** — the six headline findings, including the "both-for-different-regimes, B first" recommendation.
- **§1, Method** — desk-study scope and the shared pinned commit with the composability study.
- **§2, Option A (Chrono)** — roadblock-register scoring (§2.1), interop mechanisms (§2.2), data marshaling (§2.3), time-integration compatibility (§2.4), known-hazard exposure including corrector re-entrancy (§2.5), and build/licensing/maintenance plus the inverted library-seam pattern (§2.6).
- **§3, Option B (coupled SubDyn)** — roadblock-register scoring (§3.1), the verified rigid-body-plus-CB premise (§3.2), the traced coupling mechanism and its refutation attempt (§3.3), SubDyn's existing joint vocabulary and its frozen-geometry limit (§3.4), the inter-instance non-rigid-joint design gap (§3.5), numerical conditioning concerns for Phase 1 (§3.6).
- **§4, Side-by-side assessment** — a nine-axis comparison table: physics coverage, coupling stability, architectural cost, ED displacement, external dependency, maintenance, regression risk, validation anchor, effort, and regime served.
- **§5, Validation strategy** — Phase 1 gates for Option B (split-superelement parity, rigid-body sanity, regression parity) and the equivalent anchors for Option A if pursued.
- **§6, Recommendation** — the sequenced, both-for-different-regimes decision and its two explicit gating conditions for revisiting Chrono-as-module.
- **§7, Proposed Phase 1 scope** — the smallest demonstrable increment for Option B, and what is explicitly excluded.
- **§8, Verification notes** — author-verified-verbatim claims, recorded disconfirming searches, uncertainties, and falsifier conditions.
- **Glossary** and **References** — short-code definitions and source/literature citations, including Chrono, HydroChrono, QBlade, and MoorDyn v2 C API sources.

## Interface changes
None (documentation only). No input parameters, output channels, file formats, or APIs change on this branch.

## Results
- Recommendation: "both-for-different-regimes, B first." Phase 1 implements two welded SubDyn instances under tight coupling. In parallel, the report recommends adding a SubDyn C-binding, the one major OpenFAST module currently without one, to serve the Chrono-external composition pattern already used by HydroChrono/WEC-Sim/QBlade. It recommends deferring Chrono-as-in-glue-module until a contact/large-articulation application needs it, and either the corrector re-entrancy question or the inter-instance joint design is resolved.
- Finding: neither option displaces ElastoDyn, or resolves R1 (platform-frame monopoly) or R3 (mandatory turbine shape). Both options attach below ED's platform mesh, exactly as SubDyn does today.
- Finding: Option B is "substantially closer than assumed." It is verified in source to have genuine rigid-body continuous states (`qR`, `qRdot`) plus Craig-Bampton elasticity, all four Jacobian routines, and no re-entrancy hazard, a clean `SAVE`/`COMMON` audit of `modules/subdyn/src`.
- Finding: Option A as an in-glue module is "loose-only and re-entrancy-hazardous." Chrono enters only as a loose (Option-2) module. This surrenders the stiff-coupling robustness (joints/contact/PTOs) that motivates using a multibody engine in the first place. The report cites HydroChrono's authors reporting the same loose-coupling pain.
- Proposed Phase 1 scope (Option B): lift the R5 (named singleton slot) restriction for SubDyn, following the BeamDyn-per-blade/IceDyn-per-leg precedent. Add one new weld-only mapping arm. Run under tight coupling. Validate via split-superelement parity against a monolithic SubDyn model, plus the existing regression suite. The scope explicitly excludes non-rigid inter-instance joints, HydroDyn/mooring attachment to secondary instances, and multi-instance linearization.
- Chrono version/timing numbers cited by the report: the Chrono C++ API moved from 9.0.1 to 10.0.0 in roughly 9 months (§2.2), which the report uses to characterize the shim-maintenance burden of tracking an API with no stable C ABI.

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
- Related branches: `arch/composability-study` (roadblock register R1-R9 treated as ground truth, explicitly stated as uncontradicted by this report's own findings); `arch/application-exploration` (G1-G9 gap map and §6.4 scenario, cited as context).
- Pushed to the fork on 2026-12-04; earlier local notes record this branch as unpushed, recommending welded SubDyn instances first and Chrono-as-module deferred. This is consistent with the branch content read here.

## Commits
| SHA | Subject | What it does |
|---|---|---|
| `988a4c0b4` | docs: Phase 0 multibody feasibility — Chrono module vs coupled SubDyn instances | Adds the full 566-line report: §§0-8, glossary, and references |

## References
- `docs/dev/multibody-phase0.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (roadblock register R1-R9, treated as ground truth input).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (gap map G1-G9 and §6.4 scenario, cited as context).
- Local workspace record: `RUNNING_LIST.md` row 7.

## Glossary
- **FMI-3** — Functional Mock-up Interface version 3, a co-simulation standard; named as one condition (if Chrono ships it) that would change this report's recommendation.
- **G1, G9** — two of the companion `arch/application-exploration` report's recurring-gap labels (G1 multi-instance, G9 plate/shell/solid structures), cited as context in the References.
- **MBD** — multibody dynamics; the capability this Phase 0 study scopes (Project Chrono vs. coupled SubDyn instances).
- **R1, R2, R3, R5, R9** — roadblocks from the companion `arch/composability-study` register, treated as ground truth here: R1 ED platform-reference monopoly, R2 tight-coupling state-form rigidity, R3 mandatory turbine shape, R5 named singleton slots, R9 unverified module-internal instance safety.
