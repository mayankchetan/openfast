# `arch/application-exploration`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- Desk study against the OpenFAST source tree (`OpenFAST/openfast` `main` at commit `2895884d2`, examined 2026-07-10). No code changes, no runs.
- Grounds the exercise in two source-verified facts. The coupling substrate (`MV_AddModule`, `FAST_InitMappings`, `TransferMesh`) is already generic. The remaining rigidity sits in three hand-maintained sites: named `FAST_TurbineType` fields, the 20 `InitMappings_*` rule builders, and the `Comp*` flag ladders.
- Builds a 30-item candidate application catalog across energy, marine, civil, aerospace, and transport. Each item gets a fit grade: A = mostly existing modules, B = existing modules plus one modification, C = needs a genuinely new capability class.
- Maps modules against 9 promising candidates, including guyed masts, transmission lines, aquaculture, floating solar, a hybrid floating-wind-plus-wave-energy system, kites, bridges, drones, and towed arrays. It then inverts the analysis into 9 recurring gaps, glossed G1 through G9. G1 is multi-instance of a module. G2 is user-defined coupling topology. G3 is a free-flight or underway vehicle frame with trim. G4 is motion-dependent bluff-body aero or hydro. G5 is contact and joints. G6 is membrane, net, or fabric structures. G7 is a generic power-take-off (PTO) or actuator element. G8 is a static equilibrium or trim solve. G9 is plate, shell, or solid structures.
- Produces two ranked shortlists: "least modification" (A1–A5) and "architecture stress" (B1–B5). It also adds a counterfactual §6 scenario: singletons lifted, plus a multibody dynamics (MBD) module added. It then re-scores the whole gap map and shortlist under that assumption.

## Results
- Finding: G1 (multi-instance) and G2 (user topology) are not physics gaps. They are exactly the three hand-maintained rigidity sites identified from source. The solver and mesh-transfer layers underneath are already instance-aware and topology-agnostic (`docs/dev/application-space-exploration.md` §4, as read via `git show`).
- G3 (vehicle frame/trim) is scored as the highest-value missing module class. It blocks 10 of 30 catalog candidates, including ships, kites, drones, and towed systems.
- G4 (motion-dependent bluff-body aero) is scored as the highest-value missing *load* module. It blocks 9 candidates. The report says it needs no architectural change, just a new module in the existing pattern.
- Under the §6 counterfactual (singletons lifted + an MBD module), the two shortlists "largely merge." A hybrid floating-wind plus wave-energy converter becomes the top near-term build. Floating solar and multi-rotor eVTOL move up. Long-span bridges and wind-assisted ships do not move. Their blockers, G4 and the earth-fixed environment frame, are untouched by adding an MBD module.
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
| SHA | Subject |
|---|---|
| `3300a51d6` | docs: application-space exploration for a generalized module architecture |
| `5ddec4d23` | docs: add scenario section — singletons lifted + multibody module |

## References
- `docs/dev/application-space-exploration.md` (this branch, the report itself).
- `docs/dev/composability-study.md` — branch `arch/composability-study` (architecture ground truth, roadblock register R1–R9).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (Phase 0 feasibility study building on this document's §6 scenario).
- Local workspace record: `RUNNING_LIST.md` row 5.

---
