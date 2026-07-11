# OpenFAST composability study — glue-code architecture and roadblock register

**Status: findings only.** This is the "Track 1" composability report: what the current
OpenFAST glue-code architecture actually permits for general module composition
(arbitrary instance counts, user-defined coupling topology), and where it resists.
No code changes or refactoring proposals are made; §9 describes *what would be
touched*, not *how to change it*.

Companion document: `docs/dev/application-space-exploration.md` (branch
`arch/application-exploration`) maps the application space a generalized OpenFAST
could serve; this report supplies the architecture ground truth that document
cross-referenced as pending.

**Tree examined:** `OpenFAST/openfast` `main` at merge commit 2895884d2
(PR #3260 from `dev`), examined 2026-07-10. All file:line citations are to this
commit. Load-bearing claims were re-verified verbatim against the source
(verification notes in §12); remaining citations are from directed source
surveys, spot-checked.

---

## 0. Executive summary

1. **The tree the questions were written about no longer exists on `main`.** The
   legacy glue (`CalcOutputs_And_SolveForInputs`, hand-written `Transfer_ED_to_HD`
   calls, Option-1/Option-2 subroutines) has been fully replaced by the
   "generalized glue" rework: a module-variable (ModVar) registry, a generic
   mapping engine, and a generalized-α tight-coupling solver. One commented-out
   call is the only remnant (`FAST_Subs.f90:6801`). §1 maps the legacy vocabulary
   onto the new machinery.
2. **The split is clean: execution is generic, topology is hardcoded.** The
   mapping engine, mesh-transfer primitives, solver loops, Jacobian assembly, and
   the `Ready`-flag data-dependency gate would honor an arbitrary connection
   graph without change. But *which* connections exist, *which* modules may be
   instantiated (and how many), and *which* solver group each belongs to are
   literals in the source, concentrated in a small number of hand-maintained
   sites (§4, §8).
3. **ElastoDyn is a genuine architectural roadblock, not a convention.** A
   structural module is mandatory (`CompElast` has no `None`), ED's
   `PlatformPtMesh` is the single motion-boundary and load-summation node for the
   entire substructure/hydro/mooring/ice stack even when SubDyn is present, ~40
   turbine-shaped scalar signals flow through ED, and the tight-coupling loop
   contains ED-specific state surgery. The two nominal alternatives do not
   generalize: BeamDyn is an ED add-on (its instance count and root frames come
   from ED), and Simplified-ElastoDyn buys speed by *deleting* the offshore
   stack (§5).
4. **The tight-coupling tier is rigidly second-order-structural.** TC membership
   is a closed whitelist {ED, BD, SD, ExtPtfm}; the solver assumes
   displacement/velocity state pairs, acceleration residuals,
   Wiener–Milenković rotation increments, no algebraic constraints, and no
   module-owned integrators. A multibody engine (constraint states z, own
   implicit solver) fits today **only as a loosely coupled module** (§6).
5. **Multi-instance is further along than commonly assumed.** Current `main`
   supports N rotors per turbine as a user input (`NRotors`,
   `FAST_Subs.f90:2856`): N complete ElastoDyn+AeroDyn+ServoDyn stacks on one
   mandatory SubDyn substructure, with SubDyn carrying an *array* of
   transition-piece meshes (`SubDyn_Registry.txt:302`). Together with BeamDyn
   per blade, IceDyn per leg, and `FAST_AllocateTurbines(N)` at the C API, the
   codebase contains every ingredient of variable instancing — applied
   selectively, never generally (§3, §7).
6. **Net verdict for the north star:** generalizing composition is a
   *registry/front-end* problem (instance tables, connection tables, group
   membership) layered on an already-generic numerical substrate — **except** at
   the tight-coupling tier and the ED hub role, where real solver and interface
   design work exists. This confirms and sharpens the companion document's
   G1/G2 assessment, and adds the TC state-form rigidity as a co-equal blocker
   it had not weighted.

---

## 1. Generational note: mapping the legacy vocabulary onto this tree

The study questions were posed in the framework's published vocabulary
(Jonkman 2013; Sprague et al. 2015). Those concepts survive, relocated:

| Legacy concept | Where it lives now |
|---|---|
| Module form u/y/x/xd/z/p | Unchanged per module; glue-visible variables now *registered* per module via `MV_AddModule`/`MV_AddVar` (`modules/nwtc-library/src/ModVar.f90`) into `ModDataType` (`NWTC_Library_Types.f90:196–207`: `ID`, `Ins`, `iRotor`, `SubSteps`, `Category`, `Vars`, `Lin`) |
| Hand-written `Transfer_<A>_to_<B>` glue transfers | Gone. Generic mapping records (`MappingType`, `Glue_Registry.txt:37–61`) built by `FAST_InitMappings` (`FAST_Mapping.f90:367`), executed by `FAST_InputSolve` (`:3045`) → `TransferMesh` (`:3275`) |
| Option 1 solve (implicit input-output solve) | `p%iModOpt1` group (`FAST_Solver.f90:132–141`): inputs enter the coupled Newton solve (`VF_Solve` flags), states advanced by the module's own `UpdateStates` |
| Option 2 solve (sequential explicit) | `p%iModOpt2` group (`FAST_Solver.f90:144–159`): once per correction iteration, InputSolve → UpdateStates → CalcOutput in fixed order |
| Tight coupling (Sprague et al.) | `p%iModTC` group (`FAST_Solver.f90:126–129`): states + inputs assembled into one generalized-α Jacobian solve; production code, selected by `p%ModCoupling` (`Glue_Registry.txt:74`) |
| Predictor-corrector (`NumCrctn`) | Outer correction loop `do while (CorrIter <= NumCorrections)` (`FAST_Solver.f90:1252–1254`) wrapping an inner Newton convergence loop `do ConvIter = 0, p%MaxConvIter` (`:1401`), tolerance `p%ConvTol` on the mean L2 norm of the state+input update (`:1542–1549`) |
| Mesh-mapping layer | Unchanged: `modules/nwtc-library/src/ModMesh_Mapping.f90`, topology-agnostic (§4.3) |

Consequence for reading older material: statements about the glue code
("written around fixed modules, hand-written transfers") remain true of every
release through 4.x and of the *rules* in the new glue, but no longer describe
the new glue's *mechanics*.

---

## 2. Architecture map of the coupling machinery

Data flow, init → time-marching, with the hand-maintained sites marked **[H]**:

```
FAST input file ──> FAST_InitializeAll (FAST_Subs.f90:~140)
  │  Comp* switches (validated :2003–2039 [H]), NRotors (:2856)
  │
  ├─ per-module init ladder [H]: select case / IF blocks per Comp* flag
  │    ED per rotor (:331–366) · BD per blade (:398–471) · singletons (:544–1300)
  │    each ends in MV_AddModule(m_Glue%ModData, Module_X, abbr, Ins, dt, …)
  │    — 21 call sites [H], instance index literal 1 for 11 modules
  │
  ├─ FAST_InitMappings (FAST_Mapping.f90:367)
  │    O(N²) (dst, src) pair loop over module array (:397, :452)
  │    rotor-scope guard (:456)  ·  per-dst dispatch select case [H] (:460–501)
  │    20 InitMappings_* builders [H] — every edge a literal DatLoc pair,
  │    gated on Comp*/Linearize/MHK flags; Map{Load,Motion}Mesh/MapVariable/
  │    MapCustom helpers (generic) create MeshMap + append MappingType record
  │
  └─ FAST_SolverInit (FAST_Solver.f90:34)
       group membership by module-ID pack() [H] (:117–163):
       iModInit / iModTC {ED,BD,SD,ExtPtfm} / iModOpt1 / iModOpt2 / iModPost
       ModGlue_CombineModules(TC+Opt1) → global q/x/u/J indexing (:210–290)

time loop: FAST_Prework_T (extrap inputs, FAST_Subs.f90:5160)
        →  FAST_SolverStep (FAST_Solver.f90:1195)
   CorrIter loop (:1252)                                  ← legacy NumCrctn
     reset Ready flags (:1257) · copy CURR→PRED states
     per-TC-module state fix-ups [H] (:1264–1300: ED azimuth/pitch,
       BD accel shuttle + BD_UpdateGlobalRef)
     generalized-α predictor (:1310)
     Opt2 block (:1336): InputSolve→UpdateStates→CalcOutput, fixed order
     Opt1 block (:1359): InputSolve→UpdateStates
     Newton loop (:1401)                                   ← Option-1/TC solve
       CalcOutput all TC+Opt1 · residual = [dx_vel − vd_pred; u_calc − u]
       (:1520–1524) · BuildJacobianTC on countdown (:1509) · LAPACK solve
       (:1534) · apply Δstate/Δinput (:1558–1589) · exit on ConvTol (:1549)
     iModPost input solves (:1596)
```

Execution primitives (all generic): `FAST_InputSolve` zeroes destination load
meshes then executes every `Ready` mapping whose `iModDst` matches
(`FAST_Mapping.f90:3110–3145`); producers mark their outbound mappings ready
after `CalcOutput` (`FAST_Funcs.f90:864–867`); `TransferMesh` dispatches on
transfer type only (`:3275`); `ModMesh_Mapping.f90` maps any committed
point/line2 mesh pair by field masks, knowing nothing of module identity
(`MeshMapCreate`, motion gate `:157`, load gate `:213`).

The per-module **dispatch surface** (`FAST_Funcs.f90`) is the other
hand-maintained layer [H]: `select case (ModData%ID)` ladders in
`FAST_ExtrapInterp` (:162), `FAST_UpdateStates` (:435), `FAST_CalcOutput`
(:722), `FAST_GetOP`/`FAST_SetOP`, `FAST_JacobianPInput` (:1352),
`FAST_JacobianPContState` (:1462), `FAST_CopyStates` (:1585), `FAST_CopyInput`
(:1765), `FAST_ModEnd` (:1908) — plus the mesh-pointer resolvers
`FAST_InputMeshPointer`/`FAST_OutputMeshPointer` (`FAST_Mapping.f90:70,144`),
which delegate to registry-*generated* per-module pointer functions
(`ED_InputMeshPointer` etc.), so the per-module halves are auto-generated and
only the glue-side ladder is hand-written. Unsupported IDs hit
`ErrMsg = "Unsupported module ID"` defaults (`FAST_Funcs.f90:1446–1448`).

---

## 3. Q1 — Module registry and instantiation

**Enumeration.** Modules are identified by integer constants `Module_*`
(`FAST_Types.f90:56–82`, `NumModules = 22`). Storage is the fixed, *named*,
*scalar* per-module fields of `FAST_TurbineType` (`FAST_Registry.txt:606–625`):
`ED`, `SED`, `BD`, `SrvD`, `AD`, `ADsk`, `ExtLd`, `IfW`, `ExtInfw`, `SeaSt`,
`HD`, `SD`, `SlD`, `MAP`, `FEAM`, `MD`, `Orca`, `IceF`, `IceD`, `ExtPtfm` —
one slot each. Multiplicity, where it exists, lives *inside* a slot as
allocatable arrays over instances.

**The runtime registry is instance-aware.** Every active module instance
registers via `MV_AddModule` (21 call sites in `FAST_InitializeAll`) with an
explicit instance index and per-instance dt; `ModDataType` carries `Ins`,
`iRotor`, `SubSteps`, `Category`. Everything downstream (mappings, solver
groups, Jacobian indexing) iterates this array, not the named fields.

**Who is multi-instance today, and by what mechanism:**

| Module | Multiplicity | Mechanism |
|---|---|---|
| BeamDyn | one per blade, `NumBD = sum(NumBl)` over rotors | arrays `BD%{Input,x,xd,z,OtherSt,p,y,m}(NumBD,…)` + init loop + `BDRotMap`/`BDBldMap` (`FAST_Subs.f90:398–471`) |
| IceDyn | one per leg, cap `IceD_MaxLegs = 4` (`FAST_Types.f90:84`) | same array pattern (`FAST_Subs.f90:1270–1335`); per-instance output rootname suffix `Num2LStr(i)` (`:1316`) |
| ElastoDyn, AeroDyn, ServoDyn, (BD) | **one per rotor**, `NRotors` read from the primary input (`FAST_Subs.f90:2856`) | per-rotor allocation (`:331–341`) and `MV_AddModule(…, iRot, …)` (`:366, :722, :1465`); `NRotors > 1` *requires* `CompSub = SD` and `CompAero = AD` (`:2082–2089`); SubDyn exposes an array of transition-piece meshes, `TPMesh {:}` (`SubDyn_Registry.txt:302`), one per rotor |
| All others (HD, SD, MD, MAP, FEAM, Orca, IfW, SeaSt, SlD, IceF, ExtPtfm, ExtLd, ExtInfw, SED, ADsk) | singleton | instance index literal `1` at their `MV_AddModule` site |

**What structurally prevents N instances of, say, SubDyn.** Nothing in the
solver or mapping engine — those consume the instance-indexed module array.
The pins are: (1) the scalar named field (`Turbine%SD`) and its non-arrayed
inner allocation; (2) the init ladder, which contains exactly one `SD_Init`
call reached via `CompSub == Module_SD`; (3) the `Comp*` enumeration itself —
"the substructure module" is a *category with one occupant*, not a list
(`CompSub {None; SD; ExtPtfm; SlD}`); (4) every `InitMappings_*` rule that
names SD assumes that single occupancy (e.g. HD↔SD wiring at
`FAST_Mapping.f90:1646–1661`); (5) per-module output-channel names and summary
files have no instance namespace except where hand-added (BD, IceD pattern).
The BD/IceD/rotor precedents show the conversion recipe is mechanical but
touches all five pins per module.

---

## 4. Q2 — Coupling topology

**Construction.** `FAST_InitMappings` (`FAST_Mapping.f90:367`) loops all
(destination, source) module pairs (`:397, :452`), skipping cross-rotor pairs
(`:456–457`), and dispatches on destination ID to one of **20**
`InitMappings_*` builders (count verified). Each builder is a `select case`
over source ID in which **every connection is a literal**: a
`MapLoadMesh`/`MapMotionMesh`/`MapVariable`/`MapCustom` call naming source and
destination fields as `DatLoc(<field-id>, <instance>)` tuples, guarded by an
`Active =` expression over `Comp*`/`Linearize`/`CompAeroMaps`/MHK flags and by
mesh commitment (helpers silently skip uncommitted meshes,
`:2282, :2421`). Example (blade loads AD→ED):
`Active = CompAeroAD .and. CompElastED .and. (NotCompAeroMaps .or. i==1)`
(`:970–971`).

**Execution.** A `MappingType` record is module-agnostic: endpoint indices,
IDs, instances, `DatLoc`s, map/transfer kind, a `MeshMapType`, a `Ready` flag
(`Glue_Registry.txt:37–61`). Runtime transfer order is **not** a computed
topological sort: modules are visited in the fixed group order
Opt2 → Opt1 → TC → Post, in the fixed order within each `pack()` list, and a
producer-consumer `Ready` gate ensures a transfer fires only after its source's
`CalcOutput` this iteration (`FAST_Mapping.f90:3260–3269`,
`FAST_Funcs.f90:864–867`). The code assumes the hardcoded order is a valid
schedule for the hardcoded graph; nothing checks it, because nothing needs to —
today the graph and the schedule are co-designed by hand.

**Mesh primitive layer** (`ModMesh_Mapping.f90`): fully topology-agnostic;
requires only committed meshes with compatible field masks; picks
P2P/L2P/P2L/L2L from element tables. No module knowledge.

**Is the connection graph hardcoded?** Yes — at exactly these sites:
1. the per-destination dispatch `select case` (`FAST_Mapping.f90:460–501`);
2. the 20 `InitMappings_*` builders (every edge a source literal);
3. the string-keyed custom couplings (`Custom_InputSolve`, `:3298+`:
   `Custom_SrvD_to_AD`, `Custom_ED_to_IfW`, ED/BD damping, FAST.Farm
   injection) — non-mesh, non-linearizable, hand-written transforms;
4. the solver-group `pack()` lists (`FAST_Solver.f90:117–163`) and the fixed
   visitation order;
5. the glue-side halves of the mesh-pointer resolvers
   (`FAST_Mapping.f90:70,144`).

**What a user-defined connection graph would require of the glue** (touch
analysis, not a proposal): replace sites 1–2 with a data source of
(SrcMod, SrcField, DstMod, DstField, kind) tuples feeding the *existing*
`Map*` helpers, which need no change; generalize field-name→pointer resolution
(site 5; the per-module halves are already registry-generated); make group
membership and visitation order configuration (site 4) — plus something the
current code never needed: **validation/scheduling of arbitrary graphs**
(cycle detection or iteration-to-convergence policy) because the
Ready-gate + fixed-order scheme only terminates correctly for schedules known
to be valid. The custom couplings (site 3) are the irreducible tail: each is a
bespoke transform that no tuple schema captures.

---

## 5. Q3 — ElastoDyn centrality (roadblock treatment)

ED is `Module_ED = 4`. Six distinct mechanisms make it the hub; ranked
hard→soft:

**5.1 Platform-reference monopoly (HARD).** ED's `PlatformPtMesh` is the
motion boundary condition and load-summation node for the entire
substructure/hydro/mooring/ice/StC stack. With `CompSub = None`, HD, MAP, MD,
FEAM, IceD, IceF, Orca, ExtPtfm all map loads to `ED_u_PlatformPtMesh`
(`FAST_Mapping.f90:1071–1258`, `Active` guards on `CompSub`). With
`CompSub = SD`, SubDyn does **not** become the motion source: ED still drives
it — `ED_y_PlatformPtMesh → SD_u_TPMesh` (`FAST_Mapping.f90:1957–1962`,
verified) — and SD returns reaction loads `SD_y_Y1Mesh → ED_u_PlatformPtMesh`
(`:1247–1256`). There is no code path in which SubDyn, ExtPtfm, or any
external module *supplies* platform motion; ExtPtfm is loads-only into ED
(`:1487–1497`). Any "SubDyn-backbone" or "no-ED structure" composition is
blocked here first.

**5.2 Mandatory instantiation (HARD, narrow).** `CompElast` accepts 1/2/3 →
ED/BD/SED and maps anything else to `Module_Unknown`
(`FAST_Subs.f90:2870–2878`, verified), which is fatal (`:2003`, verified; the
error text doesn't even admit SED). Every other `Comp*` switch has a `None`.
There is no structure-free configuration, hence no "environment + loads only"
or externally-integrated-structure composition.

**5.3 Fixed turbine topology (HARD).** ED's DOF vector is compile-time:
platform 6-DOF + one tower (4 modal DOFs) + one nacelle (yaw, furl) + one
drivetrain (`DOF_GeAz`, `DOF_DrTr`) + ≤3 blades (`MaxBl = 3`,
`ElastoDyn_IO.f90:38`; `NDOF = 19/24/27`, `ElastoDyn.f90:2237–2244`; fixed DOF
index constants `ElastoDyn_IO.f90:42–68`). Multi-rotor is achieved by N
*complete* ED instances — each with its own tower and platform point — mounted
on one SubDyn (§3), not by generalizing ED. Precluded: two rotors on one
nacelle/tower, >3 blades, rotor-less structures, arbitrary body counts.

**5.4 Scalar-signal hub (MEDIUM-HARD).** ~40 turbine-vocabulary scalars flow
ED↔SrvD/ADsk/IfW/ExtLd: registered taps (`ED_y_{BlPitch,Yaw,YawRate,HSS_Spd,
BlPRate} → SrvD_u_*`, `FAST_Mapping.f90:2152–2178`; `SrvD_y_{GenTrq,BlPitchCom,
YawMom,…} → ED_u_*`, `:1194–1210`) plus hand-written blocks
(`Custom_ED_to_SrvD` `:3547–3582` — shaft moments, nacelle IMU, azimuth,
RotPwr; `Custom_ED_to_ADsk` `:3350`; `Custom_ED_to_IfW` `:3470–3480`, flagged
in-source for refactor to a hub mesh; `Custom_ED_to_ExtLd` `:3456`). Even
BeamDyn's internal processing reads ED scalars (`:3366, :3527–3535`). Any
alternative structural hub must speak this exact vocabulary; SED does so by
zeroing the signals it can't provide (`Custom_SED_to_SrvD`, `:3584+`).

**5.5 Solver and AeroMap special-casing (MEDIUM).** ED is hard-listed first in
`iModInit`/`iModTC`/`iModOpt2` (`FAST_Solver.f90:117–146`, verified); the TC
corrector contains ED-only azimuth/pitch state surgery
(`ED_UpdateAzimuth`/`ED_UpdateBlPitch`, `:1273–1277`, verified) and BD-only
acceleration shuttling (`SetBDAccel`/`BD_UpdateGlobalRef`, `:1279–1295`,
verified); the ServoDyn HSS-brake feature requires ED's internal integrator to
be AB4/ABM4 (`FAST_Subs.f90:1472–1476`); `FAST_AeroMap.f90` supports only
ED-or-BD module orderings (`:160–166`) with a hard `iED = 1` (`:39`) and no
SED path (`FAST_Subs.f90:5721`: "FIXME: SED is not included").

**5.6 The alternatives don't substitute (context).** BeamDyn replaces blade
elasticity only; its instance count derives from ED's blade count
(`NumBD = sum(OutData_ED%NumBl)`, `FAST_Subs.f90:402`), its root motion comes
from `ED_y_BladeRootMotion`, its reactions return to `ED_u_BladeRootLoads`
(`FAST_Mapping.f90:882–905, 1036–1049`). SED is a strict subset (rigid rotor +
generator DOF; no platform-load input, no tower/nacelle load inputs,
`SED_Registry.txt:71,82–86`) and is *fatally incompatible* with SubDyn,
HydroDyn, ice, mooring, MHK, and ExternalInflow (`FAST_Subs.f90:2033–2039`)
and with all structural controllers (`:1484–1489`); it is also excluded from
tight coupling and AeroMap. SED narrows composition; it does not generalize it.

**Assessment:** 5.1–5.3 are the load-bearing blockers; they are *interface
design* problems (who may provide the platform frame; may structure be absent;
what is "a structure"), not plumbing. 5.4–5.5 are wide but mechanical-ish.
The function-dispatch and mapping *substrates* treat ED as just another module
— ED-centrality lives entirely in init ordering, the mapping topology, the
scalar vocabulary, and the solver's special cases.

---

## 6. Q4 — State and solver assumptions

**Admission is a whitelist.** Tight coupling: `{ED, BD, SD, ExtPtfm}` and
nothing else (`FAST_Solver.f90:126–129`, verified verbatim). Option 1 adds
`SrvD-with-StC, SED, AD (MHK only), HD, Orca, MD`; Option 2 the rest; `SrvD`
and `ExtInfw` get post-solves (`:132–163`, verified). A new module ID appears
in no `pack()` list and is silently excluded from every group until each list
is edited.

**The TC solver hardwires the second-order structural form.**
- Solve vector = continuous states of TC modules only, partitioned
  displacement-first/velocity-second (`CalcVarGlobalIndices`,
  `FAST_Solver.f90:575–730`); `TransferXtoQ`/`TransferQtoX` handle DerivOrder
  0 and 1 **only** — anything else is silently dropped (`:2183–2215`, verified
  verbatim).
- The Newton residual assumes the velocity partition's `dx` *is* acceleration:
  `XB = dx(iX2) − StatePred%vd` (`:1520`, verified).
- Rotations must be rotation-vector/Wiener–Milenković increments:
  quaternion composition in `CalculateStateQ` (`:2133–2158`) and tangent
  correction `rvec_to_tan` in the Jacobian (`:1952–1956`).
- Generalized-α coefficients and state storage (`q, x, v, vd, a`;
  `Glue_Registry.txt:164–169`) are purely second-order mechanical.

**No DAE support.** Constraint states z never enter the glue solve: zero
references to `z_op`/`%z(` in `FAST_Solver.f90` (grep-verified, 0 hits);
`NumQ` is built from `Vars%x` alone. Discrete (xd) and constraint (z) states
advance only inside module `UpdateStates`. BeamDyn is TC-admissible because it
condenses its constraints internally and exposes a second-order state — and
even then the solver needs bespoke hooks (`SetBDAccel`, `BD_UpdateGlobalRef`,
§5.5) to shuttle accelerations and re-reference its states.

**Jacobian contract.** A TC module supplies dXdx, dXdu, dYdx, dYdu via
`FAST_JacobianPContState`/`FAST_JacobianPInput`; Option-1 modules supply dYdu
only (`FAST_Solver.f90:1895–1937`). The glue combines them with the
mesh-mapping Jacobians dUdu/dUdy (`FAST_LinearizeMappings`) into one LU-
factored matrix, refactored on a countdown, back-substituted per Newton
iteration (`:1961–2021, :1534`). **Coverage is partial:** only 12 modules
implement the Jacobian ladders (AD, BD, ED, SED, ExtPtfm, HD, IfW, MAP, MD,
SD, SeaSt, SrvD — verified by case count; ADsk commented out; ExtInfw, ExtLd,
FEAM, IceD, IceF, Orca, SlD absent) — the remaining 8 can never be tightly
coupled *or linearized* without new per-module Jacobian code.

**Time steps.** Module dt must equal the glue dt or be an exact integer
divisor (fatal otherwise, `ModVar.f90:440–457`, verified verbatim); loose
modules sub-cycle (`FAST_Funcs.f90:462–470`); TC modules may not sub-step —
requests are overridden to the glue dt (`FAST_Solver.f90:194–199`).

**Corrector re-entrancy.** Rollback is by state copy: TC states CURR→PRED at
each corrector top (`:1260–1268`); every loose `UpdateStates` first copies
CURR→PRED then integrates, making repeated calls idempotent from the same
start (`FAST_Funcs.f90:459+`). This covers x/xd/z/OtherSt — a module with
hidden internal state outside the four arrays (e.g. static DLL state, as in
the OrcaFlex interface) breaks correction semantics silently.

**What a new structural module (multibody engine: constraint states, own
implicit integrator) would require:**
- *Loose (Option 2) — achievable today:* implement the module form; keep all
  state in x/xd/z/OtherSt so rollback works; dt an integer divisor of glue dt;
  expose coupling quantities as mesh motion/load fields; then hand-edit the
  per-module ladders (~8 `FAST_Funcs` routines), one `MV_AddModule` site, the
  `iModOpt2` pack, and an `InitMappings_*` builder. Constraints and the
  internal integrator remain invisible to the glue. This is the HydroChrono/
  OrcaFlex-shaped path.
- *Tight coupling — blocked without solver work:* additionally requires
  membership in the closed `iModTC` list, four Jacobian blocks, states recast
  as DerivOrder-0/1 pairs with acceleration-consistent `dx`, WM rotation
  increments, surrender of the module's own integrator (glue generalized-α
  force-marches TC states at the glue dt), and — on current evidence (ED/BD
  cases at `:1264–1300`) — bespoke corrector hooks. Algebraic constraints must
  be eliminated module-internally; the glue has no constraint-unknown slots.

---

## 7. Q5 — Precedents

In-tree:

| Precedent | Pattern established | Limitation |
|---|---|---|
| BeamDyn per blade (§3) | full N-instance recipe inside one turbine: arrays over instances, init loop, instance→parent maps, per-instance `MV_AddModule` | count derived from ED; not user-set |
| IceDyn per leg (§3) | same, plus per-instance output rootnames | hard cap `IceD_MaxLegs = 4` |
| Multi-rotor `NRotors` (§3) | whole subsystem stacks (ED+AD+SrvD+BD) arrayed per rotor; SubDyn as shared support with arrayed `TPMesh {:}`; cross-rotor mapping guard | each rotor is a complete ED (own tower+platform); requires SD+AD; test coverage not established in this tree (r-test not checked out) |
| `FAST_AllocateTurbines(nTurbines)` (`FAST_Library.f90:53–83`, verified) | N whole-turbine instances in one process, `Turbine(:)` array, per-turbine C entry points | granularity is the whole turbine; no inter-turbine coupling in the library itself |
| FAST.Farm (`FAST_Farm_Subs.f90:684`) | orchestration layer: N `FWrap` instances + shared AWAE/IfW + farm-level MoorDyn | its own glue code; turbines couple only through the wind field and shared mooring |
| ExtPtfm (`modules/extptfm/`) | "bring your own structure" as a Craig-Bampton superelement (M,C,K + modes from file); a TC-admissible generic structural interface | linear, loads-only into ED's platform point (§5.1); singleton |
| LinDyn (`modules/lindyn/`) | generic M-C-K second-order module | benchmarking status; not wired into the glue's `Comp*` scheme |
| ExtLoads / ExternalInflow | external-CFD coupling seam (actuator-line motions→loads / velocities) with BIND(C) data structures | loose only; no Jacobians (not linearizable); single rotor assumptions in ExtInfw |
| OrcaFlexInterface | outsourcing a whole physics domain via DLL (platform 6-DOF motion → 6-DOF load) | loose only; static DLL state (single instance, rollback caveat §6) |
| Module c-bindings: ADI (multi-rotor: `ADI_C_SetupRotor`, `rotors(iWT)`), MoorDyn, HydroDyn, SeaState, InflowWind | modules as standalone libraries consumable by external glue (WEC-Sim, HydroChrono pattern); ADI proves multi-instance at the module-library level | **SubDyn has no c-binding**; each binding is bespoke |

Ecosystem: HydroChrono couples Chrono multibody + BEM hydrodynamics +
**MoorDyn v2 via its C API** — external tools compose OpenFAST *modules*
without the OpenFAST glue (Ogden et al. 2023); no OpenFAST-glue coupling
exists. WEC-Sim consumes MoorDyn the same way (WEC-Sim PR #1212). The pattern
these precedents establish: **module-as-library composition already works and
is the de-facto composability story outside the glue; inside the glue,
multiplicity has been added case-by-case wherever a turbine-shaped need arose,
never as a general capability.**

---

## 8. Roadblock register (ranked)

Ranked by (hardness of the fix) × (breadth of compositions blocked).
"Class": **interface-design** = requires deciding what the abstraction is;
**registry/front-end** = mechanical generalization of hand-maintained tables;
**solver** = numerical-method work.

| # | Roadblock | Class | Evidence (§) | Blocks |
|---|---|---|---|---|
| R1 | **ED platform-reference monopoly** — no alternative provider of the structural boundary frame; SD/ExtPtfm are loads-only under an ED-owned point | interface-design | §5.1 | every non-ED-backbone or externally-integrated-structure composition; N-substructure configurations |
| R2 | **TC state-form rigidity** — closed {ED,BD,SD,ExtPtfm} whitelist; second-order q/q̇ only; no constraint unknowns; WM rotations; glue-owned integrator; bespoke per-module corrector hooks; Jacobian ladders cover 12/20 modules | solver | §6 | tight coupling (and linearization) of any new structural/multibody module; stiff couplings (PTOs, hinges, contact) that loose coupling handles poorly |
| R3 | **Mandatory turbine shape** — `CompElast` has no None (R3a); ED topology fixed at platform-tower-nacelle-drivetrain-≤3-blades (R3b); SED subtracts capability; BD is an ED add-on | interface-design | §5.2, §5.3, §5.6 | no-rotor structures, multi-rotor-per-nacelle, >3 blades, arbitrary body counts |
| R4 | **Hardcoded connection rules** — 20 `InitMappings_*` builders + destination dispatch; every edge a source literal gated on `Comp*` | registry/front-end | §4 | user-defined topology; any wiring not foreseen per module pair |
| R5 | **Named singleton slots** — `FAST_TurbineType` scalar fields + one-shot init ladder + `Comp*` categories with single occupancy | registry/front-end | §3 | N instances of HD/MD/SD/…; the companion doc's G1 gap |
| R6 | **Solver-group and schedule hardcoding** — `pack()` whitelists, fixed visitation order, no graph validation/scheduling for arbitrary topologies | registry/front-end (+ scheduling design) | §4, §6 | data-driven graphs even after R4/R5 fall; correctness of user schedules |
| R7 | **Turbine-vocabulary scalar couplings** — ~40 ED↔SrvD/ADsk/IfW/ExtLd taps incl. hand-written `Custom_*` transforms; string-keyed, non-linearizable | interface-design (tail: per-coupling) | §5.4, §4 site 3 | controller/actuation coupling for any non-turbine system; hub substitution |
| R8 | **Per-module dispatch ladders** — ~10 `FAST_Funcs` routines + glue-side mesh-pointer resolvers require hand edits per new module; no registration mechanism | registry/front-end | §2 | cost/error-surface of adding any module; silent exclusion of unlisted IDs |
| R9 | **Module-internal instance safety unverified** — static DLL state (Orca), output-channel namespaces, `SAVE`d module state; rollback assumes all state in x/xd/z/OtherSt | unknown (needs audit/prototype) | §6, §12 | trust in any N-instance conversion; corrector correctness |

ElastoDyn centrality, assessed explicitly per the tasking: it is **R1 + R3
plus the vocabulary half of R7** — three of the top four entries. It is not
one roadblock but the compound fact that the architecture's *reference frame
provider*, *mandatory module*, and *signal vocabulary* are the same fixed
component. Softenings to date (BD, SED, per-rotor ED arrays) all preserved the
hub role; none touched R1.

Relative to the companion document's gap analysis: its G1/G2
("registry-not-solver") claim is confirmed for the *loose* tier and for mesh
couplings (R4/R5/R6 are registry-class), but this study **adds R1, R2, and R7
as blockers that are not registry problems** — they require interface and
solver design. "Topology as data on a generic substrate" is the right slogan
for loose, mesh-mediated composition only.

---

## 9. What a minimal generalization would touch

Findings-level touch inventory (no design proposed). Assumes the ModVar-era
glue as the base.

**(a) Variable module instance counts** (lifting R5, following the BD/IceD/
rotor precedents):
- `FAST_Registry.txt:606–625` — affected named fields become arrays (or a
  collection keyed by the module registry); regenerated `FAST_Types.f90`.
- `FAST_Subs.f90` `FAST_InitializeAll` — each affected module's init block:
  allocation over count, init loop, per-instance `MV_AddModule` (the 21 call
  sites already take an instance argument), per-instance rootnames
  (IceD pattern, `:1316`).
- Input plumbing — a count + per-instance input-file list per module
  (`NRotors`/`EDFile(:)` at `FAST_Registry.txt:138,166` is the existing
  pattern).
- `FAST_Mapping.f90` — `DatLoc` instance arguments in the affected
  `InitMappings_*` rules (the SD `TPMesh, SrcMod%Ins` pattern at `:1960`), and
  the glue-side mesh-pointer ladders where the storage indexing changes.
- Instance-scoping semantics — the pair loop's rotor guard (`:456`) is the
  only cross-instance scoping rule today; N-instance modules need an
  equivalent "which instance couples to what" datum, which is R4 territory.
- Downstream namespaces — output channels, summary files, VTK, checkpoint
  contents (`FAST_ModGlue.f90` packing) per instance.
- **Not touched:** `FAST_Solver.f90` mechanics, `FAST_Funcs.f90` dispatch
  (already instance-indexed via `ModData%Ins`), `ModMesh_Mapping.f90`,
  `ModVar.f90`.

**(b) Data-driven connection graph** (lifting R4, and forcing R6):
- `FAST_Mapping.f90` — the dispatch `select case` (`:460–501`) and the 20
  builders are replaced/augmented by a table-driven front end calling the
  existing `Map*` helpers; the helpers, `MappingType`, `FAST_InputSolve`,
  `TransferMesh`, and the Jacobian path (`FAST_LinearizeMappings`) stand.
- A field-name→`DatLoc`→pointer resolution mechanism (glue-side ladders at
  `:70,144`; per-module halves are registry-generated already).
- `FAST_Solver.f90:117–163` — group membership and order from configuration;
  category bitmask machinery stands.
- New obligations with no current code: graph validation (mappable mesh pairs,
  load-path completeness), schedule construction or convergence policy
  (replacing the assume-valid fixed order + `Ready` gate), and a policy for
  connections needing transforms beyond mesh/variable maps (today's
  `Custom_*` tail).
- The `Comp*` validation wall (`FAST_Subs.f90:2003–2103`) — currently the
  encoding of every legal configuration — either generalizes or is bypassed;
  it is where R1/R3 decisions become unavoidable (what must exist for a
  configuration to be legal).

The asymmetry between (a) and (b): (a) has three worked precedents in-tree and
touches nothing numerical; (b) has zero precedents for the validation/
scheduling half, and its hard edge is exactly where it meets R1/R2/R7.

---

## 10. Where the code contradicts the documented generality

The framework papers state the module form supports "loose and tight
coupling" with "module-independent inputs, outputs, states, and parameters"
in continuous, discrete, and *constraint* form (Jonkman 2013), and the current
glue-code docs say "the glue code decides what data to use for the time-domain
solve" with modules declaring their variables. Measured against the source:

1. **Constraint states are a documented state class the solver cannot couple.**
   z exists in the module form and in every module template, but the TC solve
   has no constraint unknowns and drops non-DerivOrder-0/1 states silently
   (§6). The generality of the *form* outruns the generality of the *solver*.
2. **Tight coupling is not a property of conforming modules but of four named
   ones** (`FAST_Solver.f90:126–129`) — and in practice requires bespoke
   solver-side hooks per member (§5.5), which no module-form document
   describes.
3. **"Any system whose models conform to the module form can be assembled" is
   true only up to the mapping registry**: conforming is necessary, being
   named in 20 builders + ~10 ladders + group lists is sufficient — and only
   the latter is what the glue actually consults (unlisted IDs are fatal or
   silently excluded, §2, §6).
4. **A mandatory module contradicts compositional generality** (`CompElast`
   has no None, §5.2) — the framework's own "assemble what you need" story is
   false for the structural slot.
5. Conversely, the docs *undersell* one thing: the 5.0 execution machinery
   (mapping engine, Ready-gate, per-instance registry) is more general than
   the published architecture descriptions suggest — the documented
   Option-1/Option-2 narrative describes the old hand-written glue, while the
   new engine is genuinely graph-agnostic below the rule layer (§4).

---

## 11. Open questions for NREL module owners

1. **Platform frame abstraction (R1):** is there any intent to let a module
   other than ED provide the platform/foundation motion boundary (SD-as-
   backbone, external multibody hub)? What would the owners of ED/SD consider
   the natural interface — a promoted `PlatformPtMesh` contract, or a new
   "structural hub" module kind?
2. **`CompElast = None` (R3a):** is the mandatory structural module a
   principled invariant (the solver needs at least one TC/Opt1 state source?)
   or an artifact? What actually breaks with zero structural modules?
3. **TC roadmap (R2):** is the `iModTC` whitelist intended to open? Is there
   appetite for constraint-state (DAE) support or module-owned integrators in
   the TC solve, or is the official position "condense internally like
   BeamDyn, or stay loose"? What is the support status of `ModCoupling`
   tight modes in 5.0 (default? release-supported? experimental)?
4. **Multi-rotor maturity:** is `NRotors > 1` (per-rotor whole-ED on SubDyn)
   regression-tested and release-supported? Is per-rotor-own-tower the
   intended long-term topology, or a stepping stone?
5. **Module-internal singletons (R9):** which modules are known N-instance
   safe (re-entrant, no `SAVE`/static-DLL state, namespaced outputs)? Has
   anyone attempted a second HydroDyn/MoorDyn instance in one process outside
   FAST.Farm?
6. **Registry roadmap (R8):** any plans to generate the `FAST_Funcs`/mapping
   glue-side ladders from the Registry (the per-module mesh-pointer halves
   already are), which would collapse the marginal cost of new modules?
7. **`Custom_*` couplings (R7):** the IfW hub-mesh refactor is flagged
   in-source (`FAST_Mapping.f90:3471`); is there a general intent to retire
   string-keyed custom transfers in favor of mesh/variable maps, and what is
   irreducible (RotPwr, IMU signals, pitch vocabulary)?
8. **SubDyn c-binding:** SubDyn is the only major module without a standalone
   library interface (§7) — deliberate, or just unrequested?

---

## 12. Verification notes, uncertainties, falsifier

**Verified verbatim against the tree by the author of this report** (not just
survey agents): the `iModTC/iModOpt1/iModOpt2/iModPost` pack lists
(`FAST_Solver.f90:117–163`); `CompElast` mapping and fatal validation
(`FAST_Subs.f90:2870–2878, 2003`); `ED_y_PlatformPtMesh → SD_u_TPMesh`
(`FAST_Mapping.f90:1957–1962`); zero `z_op`/`%z(` references in
`FAST_Solver.f90`; `TransferXtoQ`/`TransferQtoX` DerivOrder-0/1-only
(`:2183–2215`); the acceleration residual (`:1520`); ED/BD corrector special
cases (`:1264–1300`); the 12-module Jacobian ladder (ADsk commented);
`MV_AddModule` dt divisor checks (`ModVar.f90:436–457`); 20 `InitMappings_*`
definitions (grep count); `FAST_AllocateTurbines` (`FAST_Library.f90:53–75`);
`NRotors` input read and >1 validation (`FAST_Subs.f90:2856, 2082–2089`);
`TPMesh {:}` (`SubDyn_Registry.txt:302`); absence of any topology/connection
input file in the glue (disconfirming grep over `openfast-library/src`,
graphics-only hits).

**Uncertainties.**
- Line numbers from the survey agents that were not independently re-checked
  may drift by a few lines; module-count "~20" figures are ±1 where ladders
  contain commented arms.
- Multi-rotor (`NRotors > 1`) is asserted from init/validation/mapping code;
  no run was performed and the r-test submodule is absent from this worktree —
  runtime maturity unestablished.
- ExtPtfm read as loads-only into ED (no platform-motion-provider path found);
  a deeper ExtPtfm-internal read would confirm.
- Module-internal singleton risks (R9) are inferred from interface shape
  (OrcaFlex static DLL state), not audited module-by-module.
- Whether the TC (`ModCoupling` tight) path is the supported default in 5.0
  releases was not established from this tree — flagged as open question 3.
- No dynamic analysis: everything here is static source reading.

**This conclusion changes if:** (i) a prototype second instance of a singleton
module hits module-*internal* blockers (R9) — that would move R5 from
"mechanical" toward "module rework" and weaken the registry-not-solver
verdict; (ii) the TC solver grows constraint-unknown support or opens
`iModTC` — that would demote R2; (iii) an in-flight upstream refactor
supersedes the mapping/solver layout described here (this report is pinned to
2895884d2 and should be re-based before acting on it).

---

## Glossary of ad-hoc codes

- **R1–R9** — roadblock register entries (§8): R1 platform-frame monopoly,
  R2 TC state-form rigidity, R3 mandatory turbine shape, R4 hardcoded
  connection rules, R5 named singleton slots, R6 solver-group/schedule
  hardcoding, R7 scalar-signal vocabulary, R8 dispatch ladders, R9
  module-internal instance safety.
- **G1–G9** — capability gaps defined in the companion
  `application-space-exploration.md` §4 (G1 multi-instance, G2 user topology…).
- **TC** — tight coupling (`iModTC` group, generalized-α Jacobian solve);
  **Option 1 / Option 2** — legacy names for the implicit-input /
  sequential-explicit solve groups (§1); **ModVar** — the module-variable
  registry framework (`ModVar.f90`); **WM** — Wiener–Milenković rotation
  parameters; **CB** — Craig-Bampton; **StC** — ServoDyn structural control;
  **DAE** — differential-algebraic equation system; **[H]** — hand-maintained
  site (§2); **ED/BD/SED/SD/HD/MD/…** — standard OpenFAST module
  abbreviations (ElastoDyn, BeamDyn, Simplified-ElastoDyn, SubDyn, HydroDyn,
  MoorDyn, …).

## References

Source (all to `OpenFAST/openfast` main @ 2895884d2, examined 2026-07-10):

- `modules/openfast-library/src/FAST_Subs.f90` — `FAST_InitializeAll` init
  ladders, `MV_AddModule` sites, `NRotors`, `Comp*` validation.
- `modules/openfast-library/src/FAST_Mapping.f90` — `FAST_InitMappings`,
  20 `InitMappings_*` builders, `Map*` helpers, `FAST_InputSolve`,
  `TransferMesh`, `Custom_InputSolve`, mesh-pointer resolvers.
- `modules/openfast-library/src/FAST_Solver.f90` — `FAST_SolverInit` group
  packs, `FAST_SolverStep`, `BuildJacobianTC`, `TransferXtoQ`,
  `CalculateStateQ`.
- `modules/openfast-library/src/FAST_Funcs.f90` — per-module dispatch ladders.
- `modules/openfast-library/src/{FAST_Registry.txt, Glue_Registry.txt,
  FAST_Types.f90, Glue_Types.f90, FAST_Library.f90, FAST_AeroMap.f90}`.
- `modules/nwtc-library/src/{ModVar.f90, ModMesh_Mapping.f90,
  NWTC_Library_Types.f90}`.
- `modules/{elastodyn,simple-elastodyn,subdyn,extptfm,lindyn,extloads,
  externalinflow,orcaflex-interface,aerodyn,moordyn,hydrodyn,seastate}/src/` —
  registries and interfaces cited in §5–§7.
- `glue-codes/fast-farm/src/FAST_Farm_Subs.f90`.

Literature:

- Jonkman, J.M. (2013). *The New Modularization Framework for the FAST Wind
  Turbine CAE Tool.* AIAA 2013-0202 / NREL/CP-5000-57228.
- Sprague, M.A., Jonkman, J.M., Jonkman, B.J. (2015). *FAST Modular Framework
  for Wind Turbine Simulation: New Algorithms and Numerical Examples.* AIAA
  SciTech 2015-1461.
- Gasmi, A., Sprague, M.A., Jonkman, J.M. (2013). *Numerical Stability and
  Accuracy of Temporally Coupled Multi-Physics Modules in Wind Turbine CAE
  Tools.* AIAA 2013 (OSTI 1064513).
- Jonkman, J.M., Jonkman, B.J. (2016). *FAST modularization framework for
  wind turbine simulation: full-system linearization.* J. Phys.: Conf. Ser.
  753 082010. doi:10.1088/1742-6596/753/8/082010.
- Bortolotti, P., Chetan, M., Branlard, E., Jonkman, J., Platt, A.,
  Slaughter, D., Rinker, J. (2024). *Wind Turbine Aeroelastic Stability in
  OpenFAST.* TORQUE 2024; NREL/CP-5000-88266.
- Ogden, D., et al. (2023). *HydroChrono: An Open-Source Hydrodynamics
  Package for Project Chrono.* EWTEC 2023. doi:10.36688/ewtec-2023-473.
- OpenFAST documentation, glue-code overview (readthedocs, `main`), and
  `github.com/NREL/HydroChrono`, WEC-Sim PR #1212 (MoorDyn v2 coupling).
