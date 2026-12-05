# Feature branches on mayankchetan/openfast

This folder is a record of 12 feature branches pushed to the `mayankchetan/openfast` fork on 2026-12-04. Each branch has its own file. It gives the goal, approach, results, testing, and caveats, plus the commit list and SHAs. Sources are the git history, in-branch documents, and the author's local working notes. Any claim that only local notes support carries a label to that effect. This is a snapshot dated 2026-12-04; branch tips can move after this date.

## Index

| Branch | Topic | Tip | Base | Commits | Status |
|---|---|---|---|---|---|
| [`f/twr-modal`](f-twr-modal.md) | ElastoDyn N-mode tower FE eigensolve | `39675cbef` | `f5a01662c` | 28 | Final review ready; not yet merged upstream |
| [`f/twr-tor`](f-twr-tor.md) | ElastoDyn tower torsion DOF + fixed-length input | `e3241c0da` | `f5a01662c` | 37 | Final review ready; not yet merged upstream |
| [`f/subdyn-buckling`](f-subdyn-buckling.md) | SubDyn member buckling check | `96b6143f1` | `12fa3fc67` | 8 | Rebased and re-verified; ready for sign-off |
| [`f/ua-verification`](f-ua-verification.md) | UnsteadyAero equation-by-equation audit | `f5a01662c` | `f5a01662c` | 0 | Research audit; no code change on this branch |
| [`f/ua-dll-modellib`](f-ua-dll-modellib.md) | UA_Mod=9 user-DLL interface + reference model library | `c7be56e89` | `f5a01662c` | 32 | Feature complete; regression gates passing |
| [`f/yaml-input-v2`](f-yaml-input-v2.md) | YAML input design spec, rev 6 | `481d381f8` | `336fdc411` | 5 | Design spec; awaiting lead-developer review |
| [`f/openfast-io-split`](f-openfast-io-split.md) | openfast_io reader/writer per-module split + fixes | `516e42de1` | `1991c9c4d` | 7 | Ready for review; not yet opened as a PR |
| [`arch/application-exploration`](arch-application-exploration.md) | Generalized-OpenFAST application catalog | `5ddec4d23` | `2895884d2` | 2 | Research report; not for merge |
| [`arch/composability-study`](arch-composability-study.md) | Glue-code architecture roadblock register (R1-R9) | `d35bf2950` | `2895884d2` | 1 | Research report; not for merge |
| [`feat/multibody-phase0`](feat-multibody-phase0.md) | Multibody dynamics Phase 0 feasibility study | `988a4c0b4` | `2895884d2` | 1 | Research report; Phase 1 gated |
| [`postCommands`](postCommands.md) | Post-run completion hook | `69d33f190` | `c3183caa1` | 1 | Draft; single commit, not yet a PR |
| [`tc-bd-rotstates`](tc-bd-rotstates.md) | BeamDyn root/hub rotating states (tight coupling) | `726db36a8` | `96fa5e615` | 2 | Review-ready; not yet opened as a PR |

## Mirror update (not a feature branch)

`rc-4.0.5` is not a feature branch; it is a mirror of upstream `OpenFAST/openfast:rc-4.0.5`. On 2026-12-04,
the fork's `rc-4.0.5` moved fast-forward from `00fde5620` to `407e7b4d68241f6608ff26721ba20424893bd1d8`.
The new tip equals upstream `OpenFAST/openfast:rc-4.0.5`. It holds no fork-specific commits.

## Not in this record

The following branches existed at the time of this snapshot but were not pushed to the fork on
2026-12-04, so they are not documented here:
- Local backup branches (`backup/*`, `f/subdyn-buckling-pre-rebase-20261111`).
- Curriculum seed branches (`wip/*-seed`).
- `f/yaml-input` (v1, superseded by `f/yaml-input-v2`). Its local and fork copies had diverged.

## Glossary

- **UA** — UnsteadyAero, the AeroDyn module that models dynamic-stall aerodynamic loads.
- **UA_Mod** — the UnsteadyAero model-selection input; its integer values pick a closure model (2–9).
- **TC** — tight coupling, the OpenFAST solver mode that solves several modules' states together in one implicit Newton iteration.
- **ED** — ElastoDyn, OpenFAST's built-in structural-dynamics module for the tower, blades, and drivetrain.
- **BD** — BeamDyn, OpenFAST's finite-element beam module, used for blades.
- **SD** — SubDyn, OpenFAST's finite-element module for substructures (e.g. jackets, monopiles).
- **MBD** — multibody dynamics; also used for "Multibody" as a topic label.
- **DOF** — degree of freedom, an independent coordinate in the structural model.
- **FE** — finite element, the numerical method used for the tower and SubDyn structural models.
- **ABI** — application binary interface; here, the C calling convention used by the UA DLL interface.
- **DLL** — dynamic-link library (or shared object), a plug-in loaded at runtime.
- **PTO** — power take-off, a generic actuator/generator element referenced in the application-exploration gap map.
- **DAE** — differential-algebraic equation; a solver that supports constraint (algebraic) states as well as ordinary differential states.
- **RK4** — fourth-order Runge-Kutta, a numerical time-integration scheme.
- **BV** — Beddoes-Vertol, one of the built-in UnsteadyAero dynamic-stall models.
- **HGM**, **HGMV**, **HGMV360** — variants of the Hansen-Gaunaa-Madsen UnsteadyAero dynamic-stall model (`UA_Mod` 4, 5, 8).
- **B1** — the UA-verification study's label for one confirmed bug (a missing `Cn_alpha/2` factor in the González `Cn_q_circ` term).
- **G1–G9** — the nine recurring capability gaps found by the `arch/application-exploration` report (multi-instance, user coupling topology, vehicle frame/trim, motion-dependent bluff-body loads, contact/joints, membrane/fabric structures, generic PTO, static trim solve, plate/shell/solid structures).
- **R1–R9** — the nine roadblocks found by the `arch/composability-study` report (ED platform-reference monopoly, tight-coupling state-form rigidity, mandatory turbine shape, hardcoded connection rules, named singleton slots, solver-group/schedule hardcoding, turbine-vocabulary scalar couplings, per-module dispatch ladders, unverified module-internal instance safety).
- **A1–A5 / B1–B5** — the `arch/application-exploration` report's two ranked shortlists ("least modification" and "architecture stress"); this B1–B5 list is unrelated to the UA bug also labelled B1.
- **C-1, I-1, I-2, M1, M2, T2** — fix/finding codes used in the `f/twr-modal` and `f/twr-tor` final-review and re-review passes (Critical, Important, Minor, and Torsion finding numbers respectively).
- **gate-3c, gate-3d, Gate-2b** — named numerical-tolerance checks in the tower-torsion verification ladder.
- **ModVar** — OpenFAST's module-variable registry substrate (`MV_AddModule`, `ModVar.f90`) that the architecture-study branches cite as already generic.
- **STE** — Simplified Technical English, the writing style rule applied to this file's prose.
