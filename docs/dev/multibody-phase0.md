# Multibody remedies for OpenFAST — Phase 0 feasibility: Chrono module vs. coupled SubDyn instances

**Status: Phase 0 feasibility findings + recommendation. Gated — no implementation
in this phase.** This report compares two candidate remedies for OpenFAST's
weakness in general multibody dynamics against the roadblock register of the
composability architecture study, and proposes a Phase 1 scope for the
recommended path. Approaches are recommended and decision points identified;
detailed design is deliberately left to Phase 1.

**Inputs.** `docs/dev/composability-study.md` (branch `arch/composability-study`;
roadblock register R1–R9 treated as ground truth — nothing found here
contradicts it) and `docs/dev/application-space-exploration.md` (branch
`arch/application-exploration`; gaps G1–G9, scenario §6.4). **Tree examined:**
`OpenFAST/openfast` `main` @ 2895884d2 — the same commit the architecture study
is pinned to; this branch (`feat/multibody-phase0`) is cut from it, so all
citations here and in the study refer to one tree.

**Options under assessment:**

- **Option A — Chrono as an optional structural module.** Project Chrono
  (C++ multibody engine) coupled into the OpenFAST glue as a module,
  HydroChrono-adjacent in spirit; must be optional at configure time.
- **Option B — multiple coupled SubDyn instances.** N SubDyn superelements
  (nonlinear rigid-body motion + linear elasticity + boundary interface nodes)
  connected through joints.

---

## 0. Executive summary

1. **Neither option displaces ElastoDyn, and neither needs to.** Both attach
   *below* ED's platform mesh exactly as SubDyn does today, so both are
   additive-compatible. Conversely, neither remedies the mandatory-turbine
   roadblocks (R1/R3) — a Chrono *backbone* (structure without ED) is blocked
   by the same interface-design work the architecture study already scoped,
   independent of Chrono itself (§2.1, §3.1).
2. **Option B is substantially closer than assumed.** Verified in source:
   SubDyn has no mutable module-level state; it carries genuine rigid-body
   states (`qR`, `qRdot`) with the Craig-Bampton elastic solution in a
   body-following frame (the "unrestricted rigid-body motion + linear
   elasticity" premise holds); it implements all four Jacobian routines; the
   TC solver group selects by module ID, so N instances would join the
   monolithic Newton solve automatically; and an SD↔SD weld through the
   existing mapping helpers is **wiring-only** and would be enforced
   *implicitly* — no loose-coupling stability limit at the connection (§3.2–3.4).
   The blocker is only the known R5 container pattern (scalar `Turbine%SD`
   slot, instance-1 literal, non-instance-indexed mesh-pointer resolvers),
   which has three worked in-tree precedents.
3. **But Option B's joints are linear.** SubDyn's internal pin/universal/ball
   joints are enforced by a constant direct-elimination matrix built once at
   init from undeflected geometry — small relative rotations only. And
   inter-instance mesh mappings transfer full 6-DOF motion; no partial-DOF
   mask exists anywhere in the transfer layer. So Option B's honest near-term
   coverage is: **welded assemblies of superelements undergoing large
   rigid-body motion, with small-rotation mechanisms inside each instance.**
   Large-angle articulation between instances is a NEEDS-DESIGN item either
   way (§3.5).
4. **Option A as an in-glue module is loose-only and re-entrancy-hazardous.**
   Chrono is TC-inadmissible on every axis the study identified (own implicit
   solver, constraint unknowns, no glue-compatible state form) — it enters as
   an Option-2 loose module, which surrenders exactly the stiff-coupling
   robustness (joints, contact, PTOs) that motivates buying a multibody engine;
   HydroChrono's authors report precisely this pain. Add C++17 interop with no
   stable C API (SWIG wrappers only), mesh flattening across the language
   boundary, and predictor-corrector rollback semantics Chrono was never
   designed for (§2.2–2.5). Feasible, additive, precedented (Bladed/OrcaFlex
   DLL pattern keeps it runtime-optional) — but months-scale for a coupling
   that is *weaker* at its own target regime than Option B's welds.
5. **The ecosystem already runs the strong form of Option A in the other
   direction.** HydroChrono, WEC-Sim, and QBlade compose OpenFAST *modules*
   (MoorDyn/AeroDyn C APIs) under an external multibody owner. For
   contact-rich, large-articulation problems, Chrono-as-glue consuming
   OpenFAST-modules-as-libraries is the proven pattern — and OpenFAST's
   cheapest contribution to it is filling the module C-binding gap (SubDyn
   has none), not embedding Chrono (§2.6).
6. **Recommendation: both-for-different-regimes, B first** (§6). Phase 1 =
   two welded SubDyn instances under tight coupling, validated against a
   monolithic-SD equivalent and the untouched regression suite. Option A
   proceeds *not* as an in-glue module but as the library seam: add a SubDyn
   C-binding and document the Chrono-external pattern; revisit
   Chrono-as-module only if a contact-driven application materializes and
   Phase 1's inter-instance joint design (the partial-DOF question) lands.

---

## 1. Method

Desk study, no code changes, no runs. Evidence gathered by directed source
surveys of the pinned tree (interop surfaces, SubDyn module audit, regression
inventory), a focused glue-code coupling-path trace (mapping/solver layers),
and web research on Chrono/HydroChrono (findings cited with URLs/DOIs).
Load-bearing claims were re-verified against the worktree by the author
(§8, Verification notes). Line citations are to 2895884d2.

---

## 2. Option A — Chrono as an optional structural module

### 2.1 Against the roadblock register

| Roadblock | Exposure |
|---|---|
| R1 (ED platform-frame monopoly) | **Not displaced.** A Chrono module cannot *supply* platform motion — no code path exists for any module to do so. It can only consume motion from ED (or from an SD node) and return loads, i.e. hang below the existing hub like SD/ExtPtfm/OrcaFlex. "Chrono as the structure" = resolving R1+R3a+R7 first — that work is Chrono-independent. |
| R2 (TC state-form rigidity) | **Hit head-on, unavoidably.** Chrono owns an implicit velocity-level integrator and a constraint solver (NSC complementarity or SMC penalty); its state does not decompose into glue-visible q/q̇ pairs with WM rotations, and the glue has no constraint-unknown slots (verified: zero `z` references in the TC solve). Chrono is admissible **only as a loose Option-2 module** — the study's §6 verdict, confirmed. |
| R3 (mandatory turbine shape) | Unaffected either way: ED must still exist; Chrono adds bodies, it cannot remove the turbine. |
| R4/R8 (hardcoded wiring + dispatch ladders) | Standard new-module tax: one `MV_AddModule` site, ~8–10 `FAST_Funcs` ladder arms, one `InitMappings_*` builder, mesh-pointer resolver halves. Known, mechanical, precedented. |
| R5 (singleton slots) | New named slot; could be born multi-instance (greenfield). |
| R9 (instance/rollback safety) | **The sleeper hazard.** See §2.5. |

### 2.2 Language interop path

Three viable mechanisms exist in-tree; none is missing infrastructure:

1. **Registry `-ccode` BIND(C) types** — the ExtLoads/ExternalInflow pattern:
   the Registry generates mirrored C structs (pointer+length pairs for flat
   arrays; `ExtLoadsDX_Types.h`, `generate_f90_types(... -ccode)` at
   `modules/extloads/CMakeLists.txt:18`). Proven for exactly this job:
   marshaling node positions, deflections, and loads to external C++.
2. **Runtime `dlopen` procedure pointers** — the Bladed/REDWIN/OrcaFlex
   pattern (`BladedInterface.f90:39–138`, `REDWINinterface.f90:41–100`,
   `dlOpen/dlSym` BIND(C) wrappers in the NWTC system files). A
   `ChronoDyn` module could load a shim library at runtime: **zero link-time
   dependency, dependency optional even post-build.**
3. **CMake `option()` gating** — `BUILD_OPENFAST_CPP_API`,
   `USE_DLL_INTERFACE`, etc. (`CMakeLists.txt:42–48`) — the precedent for
   optional native components.

The catch is on the Chrono side: **Chrono has no stable C API.** The API is
C++17; PyChrono/C# wrappers are SWIG-generated, not a C ABI. The shim —
C-callable wrapper exposing create-system / add-body / add-joint / set-motion /
get-loads / advance / save-state / restore-state — must be written and
maintained by this project, against an API that moves at major releases
(9.0.1 → 10.0.0 in ~9 months). That shim, not the Fortran side, is the
maintenance center of gravity.

### 2.3 Data marshaling

MeshType cannot cross the language boundary; the ExtLoads precedent flattens
meshes to coordinate/load arrays in BIND(C) structs and rebuilds
glue-side meshes at init. The same applies here: the Chrono module's
u/y meshes live in Fortran; each step marshals motion arrays → shim → Chrono
body states, and Chrono constraint/body reaction forces → load arrays → y
meshes. Flat, per-step, O(nodes) — mechanically fine. Hazards in §2.5.

### 2.4 Time integration compatibility

- **Loose (Option 2) coupling** — works: glue calls `UpdateStates(t→t+dt)`;
  the shim advances the Chrono system by dt (its HHT / implicit-Euler
  integrators are step-callable; FMI 2.0 co-sim module proves the
  externally-driven-stepping usage). dt must be the glue dt or an integer
  divisor (`ModVar.f90:436–457`).
- **Tight coupling** — blocked (R2, §2.1). No Jacobian ladder arms exist for
  a module that cannot expose dYdx/dXdu in glue state form; Chrono would also
  have to surrender its integrator, which defeats its constraint solver.
- **Consequence:** every Chrono↔OpenFAST interaction sits on the loose
  seam — the coupling is explicit at the interface even though both sides are
  internally implicit. Stiff interface dynamics (the joints/contact/PTO
  regime Chrono is bought for) drive dt down or destabilize: the classic
  Gasmi et al. (2013) loose-coupling limit, and the specific lesson the
  HydroChrono line reports from its explicit coupling experience.

### 2.5 Known-hazard exposure (tasking Q4)

- **Immutable parameters after Init:** low exposure. The Chrono system
  definition (bodies, joints, contact geometry) is fixed at Init like any
  module's p; runtime topology changes (contact pair activation) are internal
  to Chrono and invisible to the glue. Conforms.
- **Shared pointers across mixed-language consumers:** high exposure — this
  is the ExtLoads/ExtInfw hazard class. C-side pointers into
  Fortran-allocated arrays are invalidated by reallocation; lifetime and
  aliasing rules must be explicit in the shim contract. Copy-in/copy-out per
  step (not shared views) is the safe recommendation; the arrays are small
  enough that bandwidth is irrelevant.
- **Registry-generated types:** the `-ccode` generator supports flat
  numeric members only — no meshes, no nested allocatables across the
  boundary. The module's C-facing types must be designed within that subset
  (ExtLoads shows it suffices).
- **Corrector re-entrancy (R9, the serious one):** the glue's
  predictor-corrector calls loose `UpdateStates` repeatedly from the same
  start (`FAST_Funcs.f90:459+`); correctness requires all state in
  x/xd/z/OtherSt or faithful save/restore. Chrono state lives in C++ objects;
  the shim must snapshot/restore the full solver state (body states,
  constraint impulses, contact manifolds, warm-start caches) per correction
  iteration. Chrono exposes state get/set for smooth states, but NSC contact
  re-entrancy is exactly the "static DLL state" caveat the study flagged for
  OrcaFlex, in a sharper form. This needs a prototype answer before any
  in-glue Chrono module is credible. With `NumCorrections = 0` the hazard is
  dormant but the restriction must then be enforced, not assumed.

### 2.6 Build, licensing, maintenance — and the inverted alternative

License is clean: Chrono is BSD-3-Clause including optional modules;
compatible with OpenFAST's Apache-2.0. Build: CMake + C++17, Eigen the only
mandatory dependency; core builds standalone. Via the dlopen shim the
dependency can be invisible to every standard build. Actively maintained
(UW-Madison/UNIPR, DOE/NSF-funded through 2027).

The maintenance burden is therefore not licensing or build — it is owning a
hand-written C shim over a moving C++ API, plus the re-entrancy contract,
plus CI that exercises an optional native dependency.

**The inverted pattern already works.** HydroChrono (Chrono owns the loop,
consumes MoorDyn v2's C API), WEC-Sim (same MoorDyn API), QBlade (Chrono as
its structural backbone), and a published OpenFOAM↔Chrono↔OpenFAST
driver-level coupling all compose at the *library* seam. Ogden et al. (2023)
demonstrate that OpenFAST modules are consumable without the OpenFAST glue.
For the large-articulation/contact regime, the cheapest high-value OpenFAST
investment is completing that seam — **SubDyn is the only major module with
no C binding** (verified; AD/HD/MD/IfW/SeaState all have `*_C_Binding.f90`) —
rather than embedding Chrono behind a loose coupling that underserves the
target regime.

---

## 3. Option B — multiple coupled SubDyn instances

### 3.1 Against the roadblock register

| Roadblock | Exposure |
|---|---|
| R1 | **Not displaced.** Instance 1 keeps `ED_y_PlatformPtMesh → SD_u_TPMesh` exactly as today; instances 2..N chain below instance 1 (motion from an SD node mesh, reactions back). ED untouched. |
| R2 | **Avoided, not hit.** SD is already TC-whitelisted with all four Jacobian routines implemented (`SD_JacobianPInput` `SubDyn.f90:2282`, `SD_JacobianPContState` `:2400`; discrete/constraint trivial — SD has no real xd or z). N instances enter `iModTC` automatically because the pack selects by ID over the instance array (`FAST_Solver.f90:126–129`). |
| R4 | One new arm: `case (Module_SD)` inside `InitMappings_SD`'s source dispatch. Wiring-only (§3.3). |
| R5 | **The actual blocker, and it is the known one.** Scalar `Turbine%SD` slot (`FAST_Registry.txt:617`, `SubDyn_Data` with scalar `y`), single `MV_AddModule(..., Module_SD, 'SD', 1, ...)` (`FAST_Subs.f90:991`), and SD's mesh-pointer resolvers not threading `ModData%Ins` (`FAST_Mapping.f90:120,191` — contrast ED at `:92,165`). Three worked precedents (BD per blade, IceD per leg, per-rotor ED) cover the conversion recipe. |
| R6 | Untouched — group membership stays ID-based; no new scheduling needed for a chain topology. |
| R7 | Untouched — no scalar-vocabulary involvement. |
| R8 | Near-zero — SD is already in every dispatch ladder; only instance indexing changes. |
| R9 | **Audited, clean.** No `SAVE`/`COMMON` mutable module state anywhere in SubDyn (only two initialized-but-never-written validation arrays, `SD_FEM.f90:76,82` — flag for `PARAMETER`-hardening). All per-instance state lives in the passed derived types. Output collision risk is glue-side only: rootnames (glue must pass distinct `RootName` per instance — the IceD suffix pattern) and unprefixed channel names (`ReactFXss` etc.) — same problem BD/IceD already solved. |

### 3.2 The Option B premise, verified

SubDyn is what the proposal assumed: with a floating (unconstrained) base it
carries rigid-body continuous states `qR`, `qRdot`
(`SubDyn_Registry.txt:163–164`) and evaluates the Craig-Bampton elastic
solution in the rigid-body-following frame (`SubDyn.f90:695,736–756`;
`GUYAN_RIGID_FLOATING`, `SD_FEM.f90:95`) — genuinely nonlinear rigid-body
motion with linear elasticity on top. Boundary generality is also real:
multiple interface joints and multiple transition pieces
(`p%nNodes_I`, `p%nTP`, `TPMesh {:}`), partially-free base reactions
(`CheckBCs`, `SD_FEM.f90:1328–1352`), and CB retention of interface *and*
reaction DOFs together (`p%nDOF__Rb`, `SubDyn.f90:3233`) — a superelement can
have boundary nodes at both ends. Loose-mode caveat: SD integrates internally
with AB4/ABM4/RK4/AM2 and keeps multistep history in OtherState — fine for
rollback (it is in the four arrays), but the multi-instance benefit case is
the TC path, where the glue owns integration.

### 3.3 Coupling mechanism: what exists, what is wiring, what is design

Traced through the mapping and solver layers (verified against source):

- **SD1→SD2 motion:** `MapMotionMesh` from SD1's full-system motion output
  mesh (`y3Mesh`/`y2Mesh`, all nodes, point elements) to SD2's `TPMesh`
  input — identical in shape to the shipped ED→SD rule
  (`FAST_Mapping.f90:1960–1963`). **Wiring-only.**
- **SD2→SD1 loads:** `MapLoadMesh` from SD2's `Y1Mesh` reaction to SD1's
  `LMesh`; the sibling-displacement requirement is satisfied module-locally
  (SD1's own `y3Mesh` as destination sibling — the shipped HD→SD load rules
  already use this pattern; cousin resolution at `FAST_Mapping.f90:2333–2361`).
  **Wiring-only.**
- **What the chain enforces:** with both instances in the TC group, the
  mapped inputs enter the coupled Newton residual (`uCalc − u`,
  `FAST_Solver.f90:1141–1171`) and the mapping derivatives enter the coupled
  Jacobian (`J22 = dUdu + dUdy·dYdu`, `:1990–1993`). The inter-instance weld
  is solved **monolithically, implicitly, per time step** — it does not sit on
  a loose seam and has no explicit-coupling stability limit. This is the
  decisive structural advantage over Option A's in-glue form. Refutation
  attempt (does an unlisted mapping get silently excluded from the solve?):
  no — `SetVarSolveFlags` (`FAST_Solver.f90:306–390`) iterates all mappings
  generically and flags the motion *and* load variables of any TC↔TC mapping
  into the Newton solve automatically; a new SD↔SD mapping requires zero
  solver edits to be implicit.
- **Constraint states are not needed:** the joint is enforced through the
  input-output solve, not through z — consistent with the glue having no
  constraint slots. No solver work required for welds.

**Caveat (decision point):** TC membership requires
`p%ModCoupling /= LooseCoupling`. The release-support status of the tight
mode is the architecture study's open question 3 and is inherited here
unreduced: Phase 1 must run under TC, and its maturity is a project risk to
retire early.

### 3.4 What joints Option B has today

Inside one instance, SubDyn ships more mechanism vocabulary than commonly
assumed (regression-anchored: `SD_Revolute_Joint`, `SD_PendulumDamp`,
`SD_Spring_Case*`, `SD_Cable_5Joints`):

- **Joint types** cantilever/pin/universal/ball (`SD_FEM.f90:55–58`), 9-column
  joints schema with joint direction and optional joint stiffness; enforced by
  DOF duplication (`DistributeDOF`) + direct elimination through a constant
  reduction matrix (`JointElimination` `SD_FEM.f90:2288`, assembled by
  `BuildTMatrix` `:1835`, applied `K_red = TᵀKT` in `DirectElimination`
  `:2090`). No Lagrange multipliers — consistent with no-z.
- **Elements:** pretensioned cables (axial-only, constant force vector) and
  general 6×6 spring elements (21 coefficients).

**The limitation that defines the regime split:** `T_red` is built once at
init from *undeflected* geometry (`SubDyn.f90:326`) — pin axes and
universal-joint element frames are frozen. Internal joints therefore permit
only small relative rotations within the linear-FE/CB assumption; there are
no follower axes and no large-angle hinges. The `SD_PendulumDamp` case is a
linearized pendulum, not a swinging one.

### 3.5 Non-rigid inter-instance joints — the NEEDS-DESIGN item

Between instances the situation is complementary but also limited: mesh
motion mapping transfers whole fields — there is **no per-DOF or per-axis
mask anywhere** in `ModMesh_Mapping.f90` or the mapping-record layer
(verified by targeted search; field masks like `MASKID_ORIENTATION` gate
entire 3-vector fields). "Transfer 5 of 6 DOFs" or "leave rotation about axis
ê free" cannot be expressed by a new mapping rule; it requires new logic in
the transfer routines *and their linearization twins*, plus a joint-axis
update policy (follower axes = the same problem SD's frozen `T_red` has).
Three candidate shapes for Phase 2+, in rough order of preference — a
decision point, not a design:

1. **Partial-DOF motion/load transfer** in the mapping layer (constraint
   enforced implicitly in the TC solve, like the weld) — cleanest
   numerically; touches the most fundamental shared code.
2. **A connector module** (a "JointDyn": penalty/compliant 6×6 between two
   node meshes, zero stiffness on released axes — StC-shaped, SD-spring-
   shaped). Expressible today with zero mapping changes; conditioning and
   stiffness selection become the problem; inside TC the penalty is at least
   implicit.
3. **Glue-level constraint unknowns** (open R2) — the principled DAE answer;
   solver-class work; out of scope for anything near-term.

Until then the honest composition rule is: **large rotations between welded
superelement clusters; small-rotation mechanisms (pins, springs, cables)
inside an instance.**

### 3.6 Numerical conditioning (desk-level)

Coupling CB superelements through retained boundary DOFs is classic component
mode synthesis — the well-conditioned regime of substructuring. Specific
concerns to check numerically in Phase 1, none expected to block:

- **Stiffness disparity in one Jacobian:** stiff Guyan boundary blocks vs.
  soft CB modal DOFs, now from multiple instances, in one dense LU
  (`BuildJacobianTC`). The existing ED+SD TC solve already mixes comparable
  disparities; the conditioning question is quantitative, not structural.
- **Redundant constraints:** two instances welded at multiple nodes can
  over-constrain (mesh mapping enforces all 6 DOF at every mapped node);
  Phase 1 should weld at a single interface node pair.
- **Load-path completeness:** nothing validates user topologies (R6);
  Phase 1's hardcoded chain avoids this, but the eventual N-instance input
  schema inherits it.
- **Scaling:** residual mixes motion and load magnitudes; the solver's
  existing scaling handled ED/SD/BD — verify it degrades gracefully as
  instance count grows.

---

## 4. Side-by-side assessment

| Axis | A — Chrono module (in-glue) | B — coupled SubDyn instances |
|---|---|---|
| Physics coverage | Rigid bodies, large-angle joints, contact (NSC/SMC), ANCF cables/shells/FEA — the full multibody menu | Superelements: large rigid-body motion + linear elasticity; welds between instances; linearized pins/springs/cables within an instance; **no contact, no large-angle joints (yet)** |
| Coupling stability | Loose seam only (R2): explicit at the interface; stiff joints/contact/PTO — the target regime — is where loose coupling is weakest (Gasmi 2013; HydroChrono lesson) | Inter-instance welds inside the monolithic TC Newton solve with Jacobian coupling — implicit, no added stability limit |
| Architectural cost (register) | R4+R8 new-module tax; R2 caps it at loose forever (absent solver work); R9 re-entrancy contract unproven | R5 conversion (3 precedents) + one mapping arm; R9 audited clean; R2 avoided |
| ED displacement | None (hangs off ED/SD like today's stack); Chrono-backbone blocked by R1/R3 regardless | None (chains below existing ED→SD attachment) |
| External dependency | C++17 Chrono + hand-written C shim over an unstable C++ API; dlopen keeps it build-optional; BSD-3 license clean | None |
| Maintenance | Shim + optional-native CI + Chrono release tracking, indefinitely | Ordinary in-tree Fortran; SD owners' existing domain |
| Regression risk | Near-zero (not built by default) | Near-zero (default instance count 1 → identical behavior); needs bit-parity check |
| Validation anchor | ExtPtfm r-test case reproduced through a ChronoDyn superelement config; Chrono-side analytical mechanisms | Split-superelement parity vs. monolithic SD (r-test jacket + SD driver cases); floating-SD rigid-body decay vs. analytical |
| Effort to first demonstrable result | Months: module + shim + marshaling + re-entrancy design + optional-build CI | Weeks-scale: R5 recipe on SD + one mapping arm + validation cases |
| Regime it actually serves | Contact-rich, large-articulation, large-deformation — *if* tight enough coupling existed; today those problems are better served Chrono-outside | Mechanism-poor but structure-rich assemblies: multi-substructure supports, welded superelement clusters, jackets/frames beyond one CB model |

The regimes are real and complementary — the options are not substitutes. But
their *in-glue* costs are wildly asymmetric, and A's in-glue form underserves
its own regime because of R2.

---

## 5. Validation strategy (tasking Q5)

**Option B (Phase 1 gates):**

1. **Split-superelement parity:** one structure modeled (i) as monolithic
   SubDyn and (ii) as two SD instances welded at one node. Fixed-bottom
   linear case first (an `SD_2Beam_Cantilever`-style beam, then the OC4
   jacket split at an elevation): with all boundary modes retained, agreement
   should approach machine precision; with truncated CB modes, quantify the
   (physical, explainable) difference. This is the cross-validation case —
   trusted result on one side, new path on the other, same physics.
2. **Rigid-body sanity:** floating SD instance(s) — free-decay of a welded
   two-instance rigid assembly vs. single-instance and vs. analytical
   rigid-body frequencies.
3. **Regression parity (hard requirement):** full existing r-test suite
   bit-identical with the feature present and unused (instance count 1).
   Note: r-test submodule is not populated in this worktree — Phase 1 must
   check it out; relevant anchors are `5MW_OC4Jckt_DLL_WTurb_WavesIrr_MGrowth`,
   `5MW_OC3Mnpl_*` (CTestList.cmake:354–359), SD driver suite (:513–526),
   `5MW_OC4Jckt_ExtPtfm` (:368).

**Option A (if/when pursued):**

1. **ExtPtfm equivalence:** configure ChronoDyn as a rigid body + linear
   superelement matching the `5MW_OC4Jckt_ExtPtfm` case; reproduce the r-test
   answer through the new path. (ExtPtfm is the existing "bring your own
   structure" seam — the natural trusted anchor.)
2. **Analytical mechanisms Chrono-side** (pendulum, slider-crank) to validate
   the shim, then the same mechanism hung from ED's platform mesh to validate
   the coupling under motion.
3. Same regression-parity requirement (trivially met while `option()`-gated
   off).

---

## 6. Recommendation

**Both-for-different-regimes, sequenced — B now, A's library seam now, A's
in-glue module not yet.**

1. **Phase 1 = Option B minimal increment** (§7). It is weeks-scale, entirely
   in-tree, avoids R2, lands on an audited-clean module, and its coupling is
   implicit — the numerically *strong* form of multibody coupling available
   in this architecture today. It also mechanically advances the north star:
   lifting R5 for SD is the first real test of the study's
   "registry-not-solver" verdict and retires R9 for one module with evidence.
2. **In parallel, at low cost: add a SubDyn C-binding** (the one missing
   major-module binding) and document the Chrono-external composition pattern
   (HydroChrono/QBlade-style: Chrono owns the loop, consumes
   AD/HD/MD/SD-as-libraries). This serves Option A's regime — contact-rich,
   large-articulation problems — through the pattern the ecosystem has
   already validated, without taking on the shim/re-entrancy/loose-coupling
   liabilities.
3. **Defer Chrono-as-module** until two conditions hold: (i) a concrete
   application needs contact/large-articulation *inside* the OpenFAST glue
   (not satisfiable Chrono-outside), and (ii) either the corrector
   re-entrancy contract is prototyped viable, or the inter-instance joint
   design from B's Phase 2 has established what partial-DOF coupling the glue
   can express — both of which change A's cost-benefit materially. Neither-yet
   for the in-glue form is a finding, not a punt: R2 makes today's in-glue
   Chrono strictly weaker at its own regime than B's welds are at theirs.

## 7. Proposed Phase 1 scope (Option B) — smallest demonstrable increment

Additive only; existing input formats parse unchanged; default behavior
bit-identical. Recommend approaches, not designs:

- **Lift R5 for SubDyn:** `SubDyn_Data` fields arrayed over instances
  (ED's `y(:)`/`Input(:,:)` pattern), init loop, per-instance
  `MV_AddModule(..., Ins, ...)`, instance-threaded SD mesh-pointer resolvers,
  per-instance rootnames (IceD `Num2LStr(i)` pattern). Decision point:
  channel-name prefixing scheme (`SD1ReactFXss`-style vs. per-instance file).
- **Input mechanism:** a count + per-instance input-file list following the
  `NRotors`/`EDFile(:)` precedent, defaulting to 1 — exact schema is Phase 1
  design; the hard constraint is that existing primary files remain valid.
- **One new mapping arm:** `Module_SD` source case in `InitMappings_SD` —
  weld only: `SD(i)_y3Mesh → SD(j)_TPMesh` motion +
  `SD(j)_Y1Mesh → SD(i)_LMesh` load, single joint-node pair, chain topology
  only (parent index per instance; no general graph, no cycles — sidesteps R6).
- **Run under tight coupling;** establish the TC mode's maturity for this
  configuration early (inherited open question).
- **Validation:** §5 items 1–3. Success = split-superelement parity + clean
  regression suite.
- **Explicitly out of Phase 1:** non-rigid inter-instance joints (§3.5
  decision), HydroDyn/mooring attachment to secondary instances,
  linearization of multi-SD configurations (check whether it falls out of the
  instance-generic linearization machinery — likely, but verify),
  `PARAMETER`-hardening of `SD_FEM.f90:76,82` (trivial, do it opportunistically).

---

## 8. Verification notes, uncertainties, falsifiers

**Verified by the author against the pinned worktree** (beyond the
architecture study's own verifications, which are inherited): joint-type
parameters (`SD_FEM.f90:55–58`); `JointElimination`/`DirectElimination`
definitions (`:2288`, `:2090`) and the single init-time call
(`SubDyn.f90:326`); universal-joint two-element restriction
(`SD_FEM.f90:2345–2350`); SD's instance-1 `MV_AddModule` (`FAST_Subs.f90:991`);
scalar `y` in `SubDyn_Data` and scalar `SD` slot (`FAST_Registry.txt:398–404,
617`); the ID-based `iModTC` pack (`FAST_Solver.f90:126–129`); `qR`/`qRdot`
rigid-body states (`SubDyn_Registry.txt:163–164`); the implicit-coupling
claim's residual/Jacobian structure (`CalcResidual` output-then-InputSolve
sequence at `FAST_Solver.f90:1141–1175`; `J22 = dUdu + dUdy·dYdu` at
`:1990–1993`) plus an explicit refutation attempt via `SetVarSolveFlags`
(`:306–390`) — attempt failed, claim confirmed (§3.3).

**Recorded disconfirming searches:** `SAVE|COMMON` over `modules/subdyn/src`
(no hits beyond two never-written initialized arrays); per-DOF/axis masking
over `ModMesh_Mapping.f90` and the mapping-record layer (no hits); a stable
Chrono C API (none exists; SWIG wrappers only); prior Chrono-inside-OpenFAST
couplings (none found; only driver-level and Chrono-outside patterns).

**Uncertainties.**
- Survey-agent line numbers not independently re-checked may drift by a few
  lines; the SubDyn joints audit ran against the knowledge-system checkout of
  the same commit (key lines re-verified in this worktree, above).
- TC (`ModCoupling` tight) release-support status remains unestablished —
  inherited from the study; it is Phase 1's first risk to retire.
- Conditioning claims in §3.6 are desk-level reasoning, not computation.
- Chrono re-entrancy cost (§2.5) is inferred from API shape and the OrcaFlex
  analogy, not prototyped.
- No dynamic analysis anywhere: static source reading + literature.
- Web-sourced Chrono/HydroChrono facts are as of 2026-07; Chrono's API
  stability characterization is based on the 9.x→10.x cadence.

**This recommendation changes if:** (i) Phase 1's R5 lift hits
module-internal blockers the audit missed — that weakens B and the
registry-not-solver verdict simultaneously; (ii) the TC mode proves
unsupported/immature for multi-instance SD — B's welds then sit on the loose
seam and lose their decisive advantage over A; (iii) the glue grows
constraint-unknown support (R2 opens) — A's in-glue form should then be
re-scored, since tight Chrono coupling becomes conceivable; (iv) Chrono ships
a stable C API or an FMI-3 co-sim profile that OpenFAST could consume
generically — the shim burden drops.

---

## Glossary of ad-hoc codes

- **R1–R9** — roadblock register of `composability-study.md` §8 (R1 ED
  platform-frame monopoly, R2 TC state-form rigidity, R3 mandatory turbine
  shape, R4 hardcoded connection rules, R5 named singleton slots, R6
  solver-group/schedule hardcoding, R7 scalar-signal vocabulary, R8 dispatch
  ladders, R9 module-internal instance safety).
- **G1–G9** — capability gaps of `application-space-exploration.md` §4.
- **TC** — tight coupling (`iModTC`, generalized-α monolithic Newton solve);
  **Option 2** — sequential-explicit loose solve group; **CB** —
  Craig-Bampton; **WM** — Wiener–Milenković; **NSC/SMC** — Chrono's
  non-smooth (complementarity) / smooth (penalty) contact formulations;
  **ANCF** — absolute nodal coordinate formulation; **PTO** — power take-off;
  **StC** — ServoDyn structural control; **ED/SD/BD/HD/MD** — ElastoDyn,
  SubDyn, BeamDyn, HydroDyn, MoorDyn; **ADI** — AeroDyn-InflowWind combined
  library; **shim** — the C-callable wrapper this project would own around
  Chrono's C++ API.

## References

Source (all to `OpenFAST/openfast` main @ 2895884d2):
- `modules/subdyn/src/{SubDyn.f90, SD_FEM.f90, FEM.f90, SubDyn_Registry.txt,
  SubDyn_Output.f90}` — audit citations in §3.
- `modules/openfast-library/src/{FAST_Solver.f90, FAST_Mapping.f90,
  FAST_Subs.f90, FAST_Registry.txt, FAST_Library.f90, FAST_Funcs.f90}` —
  coupling-path trace citations in §3.3, interop in §2.2.
- `modules/extloads/`, `modules/externalinflow/`, `glue-codes/openfast-cpp/`,
  `modules/servodyn/src/BladedInterface.f90`,
  `modules/soildyn/src/REDWINinterface.f90` — interop precedents (§2).
- `reg_tests/CTestList.cmake` — validation anchors (§5).

Companion reports:
- *OpenFAST composability study* — `docs/dev/composability-study.md`,
  branch `arch/composability-study` (roadblock register).
- *Application-space exploration* — `docs/dev/application-space-exploration.md`,
  branch `arch/application-exploration` (gap map; §6.4 scenario).

Literature and external:
- Jonkman, J.M. (2013). AIAA 2013-0202 / NREL/CP-5000-57228 (module framework).
- Sprague, M.A., Jonkman, J.M., Jonkman, B.J. (2015). AIAA SciTech 2015-1461
  (tight coupling algorithms).
- Gasmi, A., Sprague, M.A., Jonkman, J.M. (2013). AIAA 2013 (OSTI 1064513) —
  loose-coupling stability.
- Ogden, D., et al. (2023). *HydroChrono: An Open-Source Hydrodynamics
  Package for Project Chrono.* EWTEC 2023. doi:10.36688/ewtec-2023-473.
- Project Chrono: BSD-3-Clause, C++17/CMake/Eigen, v10.0.0 (2025-04);
  integrators and FMI co-sim — api.projectchrono.org (install, timestepper,
  FMI module pages); github.com/projectchrono/chrono.
- HydroChrono — github.com/NREL/HydroChrono (v0.7 prototype; Chrono owns time
  loop; MoorDyn v2 C API coupling per moordyn.readthedocs.io C API docs).
- QBlade (Chrono as structural solver) — qblade.org.
- OpenFOAM↔Chrono↔OpenFAST coupling — Ocean Engineering (2025),
  S0141118725004109 (driver-level explicit coupling precedent).
- MoorDyn v2 C API — moordyn.readthedocs.io/en/latest/api_c.html.
