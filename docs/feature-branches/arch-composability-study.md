# `arch/composability-study`

Topic group: Architecture studies. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- Desk study of `OpenFAST/openfast` `main` at merge commit `2895884d2` (PR #3260 from `dev`), examined 2026-07-10. No code changes or refactoring are proposed. Load-bearing claims were re-verified verbatim against source by the report's own author (§12 lists the specific verifications, e.g. zero `z_op`/`%z(` references in `FAST_Solver.f90`, grep-verified).
- Maps the legacy Jonkman/Sprague glue vocabulary onto the current "generalized glue." The legacy terms are Option 1, Option 2, `Transfer_ED_to_HD`, and tight coupling (TC). The current machinery is a module-variable (ModVar) registry (`MV_AddModule`, `ModVar.f90`), a generic mapping engine (`FAST_InitMappings`/`TransferMesh`, `FAST_Mapping.f90`), and a generalized-α tight-coupling solver (`FAST_Solver.f90`).
- Walks the architecture by question. Q1 covers module registry/instantiation (§3). Q2 covers coupling topology (§4). Q3 covers ElastoDyn (ED) centrality (§5). Q4 covers state/solver assumptions (§6). Q5 covers in-tree and ecosystem precedents (§7).
- Produces a ranked roadblock register, glossed R1 through R9. R1 is ED platform-reference monopoly. R2 is tight-coupling state-form rigidity. R3 is mandatory turbine shape. R4 is hardcoded connection rules. R5 is named singleton slots. R6 is solver-group/schedule hardcoding. R7 is turbine-vocabulary scalar couplings. R8 is per-module dispatch ladders. R9 is unverified module-internal instance safety. Each entry is classed as interface-design, registry/front-end, or solver work.
- §9 gives a "what a minimal generalization would touch" inventory at file/line level, without proposing a design. §10 checks the code against the framework's own published generality claims. §11 lists open questions for module owners.

## Results
- Core finding: "the split is clean: execution is generic, topology is hardcoded" (Executive summary item 2). The mapping engine, mesh-transfer primitives, solver loops, and Jacobian assembly would honor an arbitrary connection graph unchanged. But which connections, instances, and solver-group memberships exist are literals in a small number of hand-maintained sites.
- ElastoDyn is assessed as a genuine architectural roadblock, not a convention. `CompElast` has no "None" option. ED's `PlatformPtMesh` is the sole motion-boundary/load-summation node even when SubDyn is present, verified: `ED_y_PlatformPtMesh → SD_u_TPMesh`, `FAST_Mapping.f90:1957-1962`. About 40 turbine-shaped scalar signals flow through ED. The tight-coupling loop contains ED-specific state surgery.
- Tight coupling (TC) is a closed whitelist {ED, BD, SD, ExtPtfm}. The solver assumes second-order displacement/velocity state pairs only, and silently drops any other derivative order (`TransferXtoQ`/`TransferQtoX`, `FAST_Solver.f90:2183-2215`, verified verbatim). Constraint states (z) never enter the glue solve; zero references, grep-verified. Only 12 of 20 modules implement the four Jacobian routines needed for TC/linearization.
- Multi-instance is "further along than commonly assumed." Current `main` supports N rotors per turbine (`NRotors`, `FAST_Subs.f90:2856`): N complete ElastoDyn+AeroDyn+ServoDyn stacks on one mandatory SubDyn, plus BeamDyn per blade and IceDyn per leg (up to 4). This capability is applied selectively, not generally.
- Net verdict: generalizing composition is mostly a registry/front-end problem, layered on an already-generic numerical substrate. The exception is the tight-coupling tier (R2) and the ED hub role (R1/R3/half of R7), where real interface and solver design work exists. This confirms and sharpens the companion `arch/application-exploration` document's G1/G2 framing. It adds R1, R2, and R7 as blockers that document had not weighted.

## Testing
- No code changes, no runs, no dynamic analysis. "Everything here is static source reading" (§12). All findings are source citations (file:line) to the pinned commit. A subset of load-bearing claims was explicitly re-verified verbatim by the report's author, listed in §12, for example the `iModTC/iModOpt1/iModOpt2/iModPost` pack lists, `CompElast` fatal validation, the `MV_AddModule` dt-divisor check, and the 20 `InitMappings_*` definitions by grep count.
- Multi-rotor (`NRotors > 1`) runtime maturity is explicitly flagged as unestablished: "no run was performed and the r-test submodule is absent from this worktree" (§12).

## Caveats and open items
- Status: "findings only." No code changes or refactoring proposals are made. §9 describes what would be touched, not how to change it.
- Open question flagged for NLR module owners: is tight-coupling (`ModCoupling` tight mode) release-supported, default, or experimental in the 5.x line? This is unresolved in this report (§11 item 3).
- R9 (module-internal instance safety — static DLL state, `SAVE`d module state, output-channel namespace collisions) is explicitly unaudited beyond interface-shape inference. The report calls this the item most likely to overturn its "registry-not-solver" verdict if a prototype hits it.
- Related/dependent branches: `arch/application-exploration` (companion document whose G1/G2 gap framing this study cross-checks and extends); `feat/multibody-phase0` (treats this report's roadblock register R1–R9 as ground truth for a Phase 0 feasibility decision).
- Pushed to the fork on 2026-12-04; earlier local notes (RUNNING_LIST.md and auto-memory) record it as unpushed at report time.

## Commits
| SHA | Subject |
|---|---|
| `d35bf2950` | docs: composability study — glue-code architecture map and roadblock register |

## References
- `docs/dev/composability-study.md` (this branch, the report itself).
- `docs/dev/application-space-exploration.md` — branch `arch/application-exploration` (companion gap-analysis document; this study supplies the architecture ground truth it was missing).
- `docs/dev/multibody-phase0.md` — branch `feat/multibody-phase0` (consumes this report's R1–R9 roadblock register as an input).
- Local workspace record: `RUNNING_LIST.md` row 6.

---
