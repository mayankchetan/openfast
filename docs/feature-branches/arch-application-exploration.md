# `arch/application-exploration`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:arch/application-exploration` |
| Tip SHA | `5ddec4d235247dd5bbd688820363ca8557663b6c` |
| Base | `2895884d2be01862173c88d70f86b358d2f1a50a` (`upstream/main` merge-base, 2026-03-12) |
| Commits on top of base | 2 |
| Last commit | 2026-07-10 |
| Files changed | `1 file changed, 564 insertions(+)` (new file `docs/dev/application-space-exploration.md`) |
| Related PR / issue | None |
| Status | Research report — not for merge |

## Goal
The report asks what else a generalized OpenFAST could simulate. "Generalized" means variable module instances, user-defined coupling topology, and optional structural solvers. It builds a catalog of candidate applications outside wind turbines, and it finds the recurring capability gaps that block them.

## Background
The report grounds itself in the state of the glue code at the base commit, before any of this branch's edits.

- The coupling substrate is already generic at the base commit. Every active module registers into one array through `MV_AddModule` (`modules/nwtc-library/src/ModVar.f90:391`, verified at the base SHA). Mappings come from a double loop over all (destination, source) module pairs in `FAST_InitMappings` (`modules/openfast-library/src/FAST_Mapping.f90:367`, verified). Transfer runs through one generic `TransferMesh` routine (`FAST_Mapping.f90:3275`) that only knows point-vs-line2 and load-vs-motion kinds.
- The remaining rigidity sits in three hand-maintained sites, each confirmed at the base SHA. First: the fixed, named per-module fields of `FAST_TurbineType` (`modules/openfast-library/src/FAST_Registry.txt:606-625` — `ED`, `HD`, `SD`, `MD`, and 17 other one-slot fields). Second: the 20 per-destination `InitMappings_*` rule builders in `FAST_Mapping.f90`. Third: the `Comp*` category flags and their `IF/ELSEIF` ladders in `FAST_Subs.f90`.
- Multi-instance already exists inside one turbine for BeamDyn (one instance per blade, `p_FAST%NumBD = sum(Init%OutData_ED%NumBl)`, `modules/openfast-library/src/FAST_Subs.f90:402`, verified) and for IceDyn (one per leg, up to 4). HydroDyn, SubDyn, and MoorDyn stay singletons by a `FAST_TurbineType` structural choice, not a solver limit — the solver and mapping layers underneath already carry instance indices.
- This asymmetry creates the problem the report asks. The module library (AeroDyn, HydroDyn, SubDyn, MoorDyn, ServoDyn, and others) was built against one recurring recipe for a wind turbine: environment, load generation, structure, servo/control. The report treats OpenFAST as a mesh-mediated load/motion exchange broker, and asks which non-turbine systems that recipe already covers.
- The report records one gap in its own method. A companion "Track 1" composability report was referenced in the tasking, but did not exist in the workspace when this document was written. So its composability claims were not cross-checked against that study at authoring time (intro note; §7).

## Approach
- Desk study against the OpenFAST source tree (`OpenFAST/openfast` `main` at commit `2895884d2`, examined 2026-07-10). No code changes, no runs.
- Builds a module capability table (§1) from Registry files and user docs for all 18 domain modules (InflowWind, SeaState, AeroDyn, AeroDisk, HydroDyn, ElastoDyn, Simplified ElastoDyn, BeamDyn, SubDyn, ExtPtfm, LinDyn, MoorDyn, MAP++/FEAMooring, ServoDyn, SoilDyn, IceDyn/IceFloe, ExtLoads/ExternalInflow, OrcaFlexInterface), each with its baked-in physics assumptions.
- Builds a 30-item candidate application catalog (§2) across energy, marine, civil, aerospace, and transport. Each item gets a fit grade: A = mostly existing modules, B = existing modules plus one modification, C = needs a genuinely new capability class. Three classes of candidate were excluded up front: purely thermal/process systems, road-vehicle dynamics, and seismic-only building loads.
- Maps modules against 9 promising candidates in diagram form (§3): guyed masts, transmission lines, aquaculture, floating solar, a hybrid floating-wind-plus-wave-energy system, airborne/underwater kites, wind-assisted ships, long-span bridges, and multi-rotor drones.
- Inverts the per-candidate maps into 9 recurring gaps (§4), glossed G1 through G9, each scored by how many catalog candidates it blocks or degrades. G1 is multi-instance of a module. G2 is user-defined coupling topology. G3 is a free-flight or underway vehicle frame with trim. G4 is motion-dependent bluff-body aero or hydro. G5 is contact and joints. G6 is membrane, net, or fabric structures. G7 is a generic power-take-off (PTO) or actuator element. G8 is a static equilibrium or trim solve. G9 is plate, shell, or solid structures.
- Produces two ranked shortlists (§5): "least modification" (A1-A5) and "architecture stress" (B1-B5), plus a programmatic-fit overlay flagged as unverified speculation.
- Adds a counterfactual §6 scenario: singletons lifted, plus a multibody dynamics (MBD) module added. It re-scores the gap map (§6.1), the shortlist (§6.2), and opens a new candidate list N1-N10 (§6.3) under that assumption, then names the one open question the scenario creates (§6.4): how an MBD engine's own integrator would couple to the glue's solve.

## Design decisions
This is a documentation-only branch; "design decisions" below are the report's recommendations and the options it rejected, each with the section that makes the case.

- **Recommendation: take one candidate from each shortlist, not the top of either (§5, "The disagreement, stated plainly").** Ordering A (least modification) proves the recipe cheaply, but barely touches the generalization machinery. Ordering B (architecture stress) forces G1/G2/G3 into the open, but ships slowly. The report recommends A1 (guyed masts/transmission towers) paired with B2 (hybrid FOWT + WEC) as "the natural pair." It treats B1 (multi-rotor drone/eVTOL) as a benchmark the architecture must eventually pass, not a first project.
- **Rejected: averaging the two shortlists into one ranking.** The report keeps A and B separate deliberately (§5 intro). The two orderings answer different questions — validation-of-today versus validation-of-tomorrow — and averaging would hide that tension.
- **Rejected: treating G1 and G2 as new capability gaps.** The report's strongest finding (§4) is that G1 (multi-instance) and G2 (user topology) are not physics gaps at all. They are the same three hand-maintained rigidity sites named in Background. The solver and mesh-transfer layers underneath are already instance-aware and topology-agnostic.
- **Rejected: scoring G5/G6 (contact, joints, membranes) as native OpenFAST capability targets.** The report points instead at a coupling seam to an external multibody engine. It cites the in-tree precedent of outsourcing a whole physics domain (`OrcaFlexInterface`) and the external precedent of HydroChrono. It names hand-built contact modules per application (the IceDyn pattern) as the alternative that does not scale (§4, G5/G6 reading).
- **Recommendation under the §6 counterfactual: build the hybrid FOWT+WEC case (5) first if singletons are lifted and an MBD module exists.** It degrades gracefully to today's FOWT for regression. It also immediately forces the scenario's hard question (§6.4) about MBD-to-glue coupling.
- **Rejected under the same counterfactual: treating the bridge (19) and wind-assisted ship (11) candidates as unlocked by an MBD module.** Their blockers — G4 (motion-dependent bluff-body aero) and the earth-fixed environment frame — are untouched by adding multibody dynamics. The report redirects the recommendation to building G4 and a translating environment window as the next capability investments instead (§6.2, item 5).

## Changes by file
This branch adds one file. There is no code; "changes by file" lists the report's sections.

| File | +/- | What it covers |
|---|---|---|
| `docs/dev/application-space-exploration.md` | +564/-0 | Full report: grounding facts, 30-item catalog, 9 module maps, gap analysis, shortlists, counterfactual scenario, uncertainties |

### `docs/dev/application-space-exploration.md`
- **§1, Grounding** — the already-generic substrate and the three rigidity sites (reused in Background above).
- **§2, Candidate application catalog** — the 30-item table with sector, physics, and fit grade; the three excluded classes.
- **§3, Module maps** — ASCII diagrams for the 9 promising candidates, each flagged `[existing]`, `[mod]`, or `[MISSING: ...]` per module.
- **§4, Recurring gaps** — the G1-G9 table with blocked-candidate counts, and the reading that ties G1/G2 back to §1's rigidity sites.
- **§5, Shortlist** — orderings A and B, a programmatic-interest overlay, and the stated disagreement between the two orderings.
- **§6, Scenario** — the singletons-lifted-plus-MBD counterfactual: its effect on the gap map (§6.1), the shortlist (§6.2), ten newly opened candidates N1-N10 (§6.3), and the MBD-coupling open question (§6.4).
- **§7, Honest uncertainties** — the report's own falsifier and known cross-check gap.
- **Glossary** and **References** — short-code definitions and source citations (ModVar.f90, FAST_Mapping.f90, FAST_Solver.f90, FAST_Registry.txt, FAST_Subs.f90, AeroDyn_Registry.txt, MoorDyn.f90, ServoDyn_Registry.txt).

## Interface changes
None (documentation only). No input parameters, output channels, file formats, or APIs change on this branch.

## Results
- Finding: G1 (multi-instance) and G2 (user topology) are not physics gaps. They are exactly the three hand-maintained rigidity sites identified from source. The solver and mesh-transfer layers underneath are already instance-aware and topology-agnostic (`docs/dev/application-space-exploration.md` §4, as read via `git show`).
- G3 (vehicle frame/trim) is scored as the highest-value missing module class. It blocks 10 of 30 catalog candidates (§4 table), including ships, kites, drones, and towed systems.
- G4 (motion-dependent bluff-body aero) is scored as the highest-value missing *load* module. It blocks 9 candidates (§4 table). The report says it needs no architectural change, just a new module in the existing pattern.
- G1 blocks 8 candidates, G5 (contact/joints) blocks 5, G6 (membranes/nets) blocks 5, G7 (generic PTO) blocks 6, G8 (static trim) blocks 6, and G9 (plates/shells) blocks 4 but is largely mitigated today by the ExtPtfm Craig-Bampton superelement path (§4 table and reading).
- Under the §6 counterfactual (singletons lifted + an MBD module), the two shortlists "largely merge." A hybrid floating-wind plus wave-energy converter becomes the top near-term build. Floating solar and multi-rotor eVTOL move up. Long-span bridges and wind-assisted ships do not move. Their blockers, G4 and the earth-fixed environment frame, are untouched by adding an MBD module (§6.2).
- The scenario opens ten new candidates, N1-N10, that did not clear the §2 catalog bar beforehand; the report notes the expansion is disproportionately marine (§6.3).
- Author's self-assessed confidence: "high confidence for the mapping/solver claim, verified in source; medium for 'no hidden singleton assumptions elsewhere' — only a prototype would flush those out" (§4 reading note).

## Testing
- No code was built, run, or tested. All claims rest on reading the pinned OpenFAST source tree (Registry files, `.f90` source) and user documentation. The report calls this "desk analysis" and states that "none has been assembled or run" (§7, Honest uncertainties).
- Cross-check gap: the report could not find the companion "Track 1" composability report at authoring time. So its architecture claims were not cross-checked against that study when first written. The composability study, authored the same day on branch `arch/composability-study`, later confirms the G1/G2 "registry-not-solver" framing and adds further blockers it had not weighted (see that branch's §8/§10).

## Caveats and open items
- Status is explicitly "brainstorm / speculative." Every module map is a hypothesis, not a design.
- The G1/G2 "registry-not-solver" claim rests on the ModVar-era (post-rework) source in this tree. Older OpenFAST release branches do not have this substrate.
- Programmatic-interest claims (DOE/NASA/DOT sponsor fit) are stated as unverified impressions.
- The report records its own falsifier. If a prototype of a second instance of a singleton module (e.g. a second HydroDyn) hits singleton assumptions below the glue layer, that would demote the central finding to "solver rework required after all."
- Related branches: `arch/composability-study` (the architecture ground-truth report this document initially lacked, and later references as confirming/extending its gap analysis); `feat/multibody-phase0` (Phase 0 feasibility study that follows on from this document's §6 scenario).
- Pushed to the fork on 2026-12-04; earlier local notes (RUNNING_LIST.md and auto-memory) record it as unpushed as of the report date.

## Commits
| SHA | Subject | What it does |
|---|---|---|
| `3300a51d6` | docs: application-space exploration for a generalized module architecture | Adds §§1-5 and §7: grounding, catalog, module maps, gap table, shortlist, uncertainties |
| `5ddec4d23` | docs: add scenario section — singletons lifted + multibody module | Adds §6: the counterfactual scenario, re-scored gap map and shortlist, N1-N10 candidates, and the MBD-coupling open question |

## References
- `docs/dev/application-space-exploration.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (architecture ground truth, roadblock register R1-R9).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (Phase 0 feasibility study building on this document's §6 scenario).
- Local workspace record: `RUNNING_LIST.md` row 5.

---

## Glossary
- **A1–A5** — the report's "least modification" shortlist (§5); A1 is guyed masts/transmission towers.
- **B1–B5** — the report's "architecture stress" shortlist (§5); B1 is multi-rotor drone/eVTOL, B2 is hybrid FOWT+WEC. Unrelated to the UA bug also labelled B1 on other branches.
- **G1–G9** — the nine recurring capability gaps (§4): G1 multi-instance, G2 user coupling topology, G3 vehicle frame/trim, G4 motion-dependent bluff-body loads, G5 contact/joints, G6 membrane/fabric structures, G7 generic PTO, G8 static trim solve, G9 plate/shell/solid structures.
- **MBD** — multibody dynamics; the module class considered in the §6 counterfactual scenario.
- **N1–N10** — ten new candidate applications opened by the §6 counterfactual (singletons lifted + an MBD module).
- **PTO** — power take-off, a generic actuator/generator element (gap G7).
- **R1–R9** — the nine roadblocks from the companion `arch/composability-study` report's roadblock register, cited here as confirming/extending G1/G2.
