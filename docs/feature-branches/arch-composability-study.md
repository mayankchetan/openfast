# `arch/composability-study`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:arch/composability-study` |
| Tip SHA | `d35bf2950e13d402da6c0fd4c601352282e30c40` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 1 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 683 insertions(+)` (new file `docs/dev/composability-study.md`) |
| Related PR / issue | None |
| Status | Research report — not for merge |

## Goal
This is the "Track 1" composability report referenced by `arch/application-exploration`. It sets architecture ground truth for the current OpenFAST glue code. The question: how far does it permit general module composition, arbitrary instance counts, and user-defined coupling topology, and where does it resist? The answer is a ranked roadblock register.

## Background
The report maps the legacy glue vocabulary (Jonkman 2013; Sprague et al. 2015) onto the tree at the base commit `2895884d2` and states the problem it then audits.

- The legacy glue the published papers describe — `CalcOutputs_And_SolveForInputs`, hand-written `Transfer_ED_to_HD`-style calls, Option-1/Option-2 subroutines — is gone from this tree. One commented-out call is the only remnant (`modules/openfast-library/src/FAST_Subs.f90:6801`, as read by the report). It has been replaced by a module-variable (ModVar) registry, a generic mapping engine, and a generalized-α tight-coupling solver.
- At the base commit the registry primitive is `MV_AddModule`/`MV_AddVar` (`modules/nwtc-library/src/ModVar.f90`). It fills `ModDataType` (`NWTC_Library_Types.f90:196-207`, fields `ID`, `Ins`, `iRotor`, `SubSteps`, `Category`, `Vars`, `Lin`). The mapping record is `MappingType` (`modules/openfast-library/src/Glue_Registry.txt:37-61`), built by `FAST_InitMappings` (`FAST_Mapping.f90:367`, verified at the base SHA against this commit) and executed by `FAST_InputSolve` (`:3045`) calling `TransferMesh` (`:3275`).
- Tight coupling at the base commit is a closed whitelist `{ED, BD, SD, ExtPtfm}` selected by `p%ModCoupling` (`FAST_Solver.f90:126-129`, verified at the base SHA — this project's own check reproduced the same `pack()` list). The problem the report sets out to answer: is the remaining rigidity a registry/front-end problem, or does it reach into the solver?
- The report records that the study questions were originally written against the legacy vocabulary. That vocabulary no longer describes this tree's mechanics (§1); the mapping is necessary context before any roadblock claim can be read correctly.

## Approach
- Desk study of `OpenFAST/openfast` `main` at merge commit `2895884d2` (PR #3260 from `dev`), examined 2026-07-10. No code changes or refactoring are proposed. Load-bearing claims were re-verified verbatim against source by the report's own author (§12 lists the specific verifications, e.g. zero `z_op`/`%z(` references in `FAST_Solver.f90`, grep-verified).
- Maps the legacy Jonkman/Sprague glue vocabulary onto the current "generalized glue" (§1): legacy Option 1, Option 2, `Transfer_ED_to_HD`, and tight coupling (TC) map onto the ModVar registry, the generic mapping engine, and the generalized-α solver respectively.
- Walks the architecture by question, each with its own section: module registry/instantiation (Q1, §3), coupling topology (Q2, §4), ElastoDyn (ED) centrality (Q3, §5), state/solver assumptions (Q4, §6), in-tree and ecosystem precedents (Q5, §7).
- Produces a ranked roadblock register (§8), glossed R1 through R9: R1 ED platform-reference monopoly, R2 tight-coupling state-form rigidity, R3 mandatory turbine shape, R4 hardcoded connection rules, R5 named singleton slots, R6 solver-group/schedule hardcoding, R7 turbine-vocabulary scalar couplings, R8 per-module dispatch ladders, R9 unverified module-internal instance safety. Each entry is classed as interface-design, registry/front-end, or solver work, and ranked by hardness of fix times breadth of compositions blocked.
- §9 gives a "what a minimal generalization would touch" inventory at file/line level for two scenarios — variable instance counts and a data-driven connection graph — without proposing a design. §10 checks the code against the framework's own published generality claims. §11 lists eight open questions for module owners. §12 lists verification notes, uncertainties, and the report's own falsifier conditions.

## Design decisions
This is a documentation-only branch; "design decisions" below are the report's findings-level recommendations and the alternative framings it rejects, each with its section reference. No code change is proposed anywhere in this report (§0 item 6, §9 intro).

- **Recommendation: treat generalizing composition as mostly a registry/front-end problem, with two named exceptions.** The net verdict (§0 item 6, §8) is that the mapping engine, mesh-transfer primitives, solver loops, and Jacobian assembly already honor an arbitrary connection graph. The exceptions are the tight-coupling tier (R2) and the ElastoDyn hub role (R1, R3, half of R7). The report classes those two as genuine interface-design and solver work, not table-editing.
- **Rejected: scoring R1-R9 as equally tractable.** The register is explicitly ranked (§8) by hardness-of-fix times breadth-blocked. The report singles out R1+R3+half of R7 as "three of the top four entries" that together make ElastoDyn centrality one compound fact. The reference-frame provider, the mandatory module, and the signal vocabulary are the same fixed component — not nine independent, equally-sized problems.
- **Rejected: accepting the companion application-exploration report's G1/G2 framing unmodified.** §8's closing paragraph confirms the companion document's "registry-not-solver" claim for the loose tier and mesh couplings. But it explicitly adds R1, R2, and R7 as blockers that document had not weighted — the report corrects, rather than simply ratifies, the companion's gap analysis.
- **Rejected: treating the module-form documentation as an accurate description of solver generality.** §10 finds five specific contradictions between the published "any system whose models conform to the module form can be assembled" claim and the measured source. Constraint states (z) are a documented state class the TC solver cannot couple. Tight coupling is a property of four named modules, not of conforming to the form. A mandatory structural module contradicts the "assemble what you need" story. In the other direction, the execution machinery is more general than the published architecture descriptions suggest.
- **Left as open questions rather than resolved (§11):** whether the tight-coupling (`ModCoupling` tight) mode is release-supported, default, or experimental in the 5.x line (item 3); whether `CompElast = None` is a principled invariant or an artifact (item 2); and whether any module owner has attempted a second instance of a singleton module outside FAST.Farm (item 5). The report leaves these to NREL module owners, deliberately, rather than guessing.

## Changes by file
This branch adds one file. There is no code; "changes by file" lists the report's sections.

| File | +/- | What it covers |
|---|---|---|
| `docs/dev/composability-study.md` | +683/-0 | Full report: executive summary, legacy-vocabulary mapping, architecture map, five question-sections, roadblock register, touch inventory, generality-claim audit, open questions, verification notes |

### `docs/dev/composability-study.md`
- **§0, Executive summary** — the six headline findings, including the "split is clean" verdict and the net verdict for the north star.
- **§1, Generational note** — the legacy-to-current vocabulary table (reused in Background above).
- **§2, Architecture map** — the init-to-time-loop data-flow diagram with hand-maintained sites marked `[H]`, and the per-module dispatch surface in `FAST_Funcs.f90`.
- **§3, Q1 module registry** — the named `FAST_TurbineType` fields, the instance-aware runtime registry, the current multi-instance mechanisms (BeamDyn, IceDyn, multi-rotor), and the five pins that block N instances of a singleton module.
- **§4, Q2 coupling topology** — how `FAST_InitMappings` builds the connection graph, why execution order is fixed rather than computed, and the touch analysis for a user-defined connection graph.
- **§5, Q3 ElastoDyn centrality** — six mechanisms ranked hard to soft (§5.1-§5.6), from platform-reference monopoly to why BeamDyn and Simplified-ElastoDyn do not substitute for ED.
- **§6, Q4 state and solver assumptions** — the TC admission whitelist, the second-order structural state form, the absence of DAE/constraint-state support, the Jacobian contract and its 12-of-20-module coverage, and what a new structural module would need for loose versus tight admission.
- **§7, Q5 precedents** — nine in-tree precedents (BeamDyn, IceDyn, multi-rotor, `FAST_AllocateTurbines`, FAST.Farm, ExtPtfm, LinDyn, ExtLoads/ExternalInflow, OrcaFlexInterface, module C-bindings) and the HydroChrono/WEC-Sim ecosystem pattern.
- **§8, Roadblock register** — the ranked R1-R9 table with class and evidence-section columns, and the ElastoDyn-centrality synthesis.
- **§9, Minimal-generalization touch inventory** — file-level touch lists for lifting R5 (instance counts) and R4 (connection graph), and the asymmetry between the two.
- **§10, Generality-claim audit** — five contradictions between published docs and measured source.
- **§11, Open questions** — eight questions for NREL module owners.
- **§12, Verification notes** — author-verified-verbatim claim list, uncertainties, and falsifier conditions.
- **Glossary** and **References** — short-code definitions and source citations, plus the Jonkman/Sprague/Gasmi/Jonkman/Bortolotti/Ogden literature list.

## Interface changes
None (documentation only). No input parameters, output channels, file formats, or APIs change on this branch.

## Results
- Core finding: "the split is clean: execution is generic, topology is hardcoded" (Executive summary item 2). The mapping engine, mesh-transfer primitives, solver loops, and Jacobian assembly would honor an arbitrary connection graph unchanged. But which connections, instances, and solver-group memberships exist are literals in a small number of hand-maintained sites.
- ElastoDyn is assessed as a genuine architectural roadblock, not a convention. `CompElast` has no "None" option. ED's `PlatformPtMesh` is the sole motion-boundary/load-summation node even when SubDyn is present, verified: `ED_y_PlatformPtMesh → SD_u_TPMesh`, `FAST_Mapping.f90:1957-1962`. About 40 turbine-shaped scalar signals flow through ED. The tight-coupling loop contains ED-specific state surgery.
- Tight coupling (TC) is a closed whitelist {ED, BD, SD, ExtPtfm}. The solver assumes second-order displacement/velocity state pairs only, and silently drops any other derivative order (`TransferXtoQ`/`TransferQtoX`, `FAST_Solver.f90:2183-2215`, verified verbatim). Constraint states (z) never enter the glue solve; zero references, grep-verified. Only 12 of 20 modules implement the four Jacobian routines needed for TC/linearization.
- Multi-instance is "further along than commonly assumed." Current `main` supports N rotors per turbine (`NRotors`, `FAST_Subs.f90:2856`): N complete ElastoDyn+AeroDyn+ServoDyn stacks on one mandatory SubDyn, plus BeamDyn per blade and IceDyn per leg (up to 4). This capability is applied selectively, not generally.
- Net verdict: generalizing composition is mostly a registry/front-end problem, layered on an already-generic numerical substrate. The exception is the tight-coupling tier (R2) and the ED hub role (R1/R3/half of R7), where real interface and solver design work exists. This confirms and sharpens the companion `arch/application-exploration` document's G1/G2 framing. It adds R1, R2, and R7 as blockers that document had not weighted.
- Jacobian-ladder coverage count, exact: ADsk's four routines exist but are commented out; ExtInfw, ExtLd, FEAM, IceD, IceF, Orca, and SlD have none at all — so 8 of 20 modules can never be tightly coupled or linearized without new per-module Jacobian code (§6).

## Testing
- No code changes, no runs, no dynamic analysis. "Everything here is static source reading" (§12). All findings are source citations (file:line) to the pinned commit. A subset of load-bearing claims was explicitly re-verified verbatim by the report's author, listed in §12, for example the `iModTC/iModOpt1/iModOpt2/iModPost` pack lists, `CompElast` fatal validation, the `MV_AddModule` dt-divisor check, and the 20 `InitMappings_*` definitions by grep count.
- Multi-rotor (`NRotors > 1`) runtime maturity is explicitly flagged as unestablished: "no run was performed and the r-test submodule is absent from this worktree" (§12).

## Caveats and open items
- Status: "findings only." No code changes or refactoring proposals are made. §9 describes what would be touched, not how to change it.
- Open question flagged for NLR module owners: is tight-coupling (`ModCoupling` tight mode) release-supported, default, or experimental in the 5.x line? This is unresolved in this report (§11 item 3).
- R9 (module-internal instance safety — static DLL state, `SAVE`d module state, output-channel namespace collisions) is explicitly unaudited beyond interface-shape inference. The report calls this the item most likely to overturn its "registry-not-solver" verdict if a prototype hits it.
- Related/dependent branches: `arch/application-exploration` (companion document whose G1/G2 gap framing this study cross-checks and extends); `feat/multibody-phase0` (treats this report's roadblock register R1-R9 as ground truth for a Phase 0 feasibility decision).
- Pushed to the fork on 2026-12-04; earlier local notes (RUNNING_LIST.md and auto-memory) record it as unpushed at report time.

## Commits
| SHA | Subject | What it does |
|---|---|---|
| `d35bf2950` | docs: composability study — glue-code architecture map and roadblock register | Adds the full 683-line report: §§0-12, glossary, and references |

## References
- `docs/dev/composability-study.md` (this branch, the report itself).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (companion gap-analysis document; this study supplies the architecture ground truth it was missing).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (consumes this report's R1-R9 roadblock register as an input).
- Local workspace record: `RUNNING_LIST.md` row 6.

---

## Glossary
- **DAE** — differential-algebraic equation; a solver class that admits constraint (algebraic) states, which the glue's tight-coupling solver does not support today.
- **ED** — ElastoDyn; named here as the module behind the platform-reference monopoly (R1) and the mandatory-structural-module roadblock (R3).
- **G1, G2** — the companion `arch/application-exploration` report's gap labels: G1 is multi-instance, G2 is user-defined coupling topology; this study confirms and sharpens both as registry, not solver, problems.
- **Q1–Q5** — the report's five architecture questions (§3-§7): Q1 module registry/instantiation, Q2 coupling topology, Q3 ElastoDyn centrality, Q4 state/solver assumptions, Q5 in-tree and ecosystem precedents.
- **R1–R9** — the ranked roadblock register (§8): R1 ED platform-reference monopoly, R2 tight-coupling state-form rigidity, R3 mandatory turbine shape, R4 hardcoded connection rules, R5 named singleton slots, R6 solver-group/schedule hardcoding, R7 turbine-vocabulary scalar couplings, R8 per-module dispatch ladders, R9 unverified module-internal instance safety.
- **TC** — tight coupling, the OpenFAST solver mode that solves several modules' states together in one implicit Newton iteration; audited by Q4/§6 as a closed whitelist of four modules.
