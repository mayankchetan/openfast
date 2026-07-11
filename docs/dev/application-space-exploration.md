# Application-space exploration for a generalized OpenFAST

**Status: brainstorm / speculative.** This document maps what a generalized OpenFAST
(variable module instances, user-defined coupling topology, optional structural
solvers) could credibly simulate. It is deliberately allowed to be wrong in
interesting ways: every mapping below is a hypothesis, not a design. No
implementation is proposed here.

*Cross-reference note:* a "Track 1" composability-roadblocks report was referenced
in the tasking but does not exist in the workspace at time of writing; where this
document speculates about composability blockers it does so from direct source
inspection, flagged as such.

---

## 1. Grounding: what the architecture actually provides today

Two facts change the shape of this exercise, both verified against the source tree
(`openfast-knowledge-system/.openfast-src`, post-ModVar `main`):

**1. The coupling substrate is already generic.** This tree carries the
ModVar/tight-coupling rework. There are no hand-written `Transfer_ED_to_HD`-style
calls left in the glue code: every active module registers into a single array via
`MV_AddModule` (`modules/nwtc-library/src/ModVar.f90:391`) with an explicit
instance index (`ModDataType%Ins`, `%iRotor`), mappings are built by a double loop
over all (destination, source) module pairs (`FAST_InitMappings`,
`modules/openfast-library/src/FAST_Mapping.f90:367`), and the actual transfer is
one generic `TransferMesh` (`FAST_Mapping.f90:3275`) that only knows point-vs-line2
and load-vs-motion. The solver (`FAST_Solver.f90`) assembles Jacobians and solves
over an arbitrary ordered module list; loose vs. tight coupling is a runtime
parameter.

**2. The remaining rigidity is concentrated in three hand-maintained places:**

- the fixed, named per-module fields of `FAST_TurbineType`
  (`FAST_Registry.txt:606-624`) — `ED`, `HD`, `SD`, `MD`, ... one slot each;
- the 20 per-destination `InitMappings_*` rule builders in `FAST_Mapping.f90`
  that encode *which* quantities flow between *which* module pairs;
- the `Comp*` category flags (`CompElast {ED;BD;SED}`, `CompAero {None;ADsk;AD}`,
  `CompSub {None;SD;ExtPtfm;SlD}`, `CompMooring {None;MAP;FEAM;MD;Orca}`, ...)
  and their scattered `IF/ELSEIF` ladders in `FAST_Subs.f90`.

Multi-instance already exists inside one turbine for BeamDyn (one instance per
blade, `p_FAST%NumBD = sum(NumBl)`, `FAST_Subs.f90:400-418`) and IceDyn (per leg,
up to 4). HydroDyn/SubDyn/MoorDyn singleton status is a `FAST_TurbineType`
structural choice, **not** a solver limitation — the solver and mapping layers
already carry instance indices. That asymmetry (generic substrate, hand-built
registry on top) is the single most important fact for everything below.

**Module capability anchors** used for the mappings (from Registry files and user
docs; see `modules/*/src/*Registry*` for each):

| Module | What it actually does | Baked-in assumptions that matter here |
|---|---|---|
| InflowWind | samples wind velocity at arbitrary points from steady/turbulent/user fields | horizontally homogeneous, frozen-turbulence, earth-fixed frame |
| SeaState | wave elevation + kinematics (1st/2nd-order Airy) on a fixed grid | water surface at z=0, earth-fixed grid box, no forward speed |
| AeroDyn | lifting-line rotor aero (BEM/FVW) + strip-theory drag on tower/nacelle; supports MHK rotors (buoyancy, added mass) | attached-flow lifting surfaces; bluff-body aero is drag-only strip |
| AeroDisk (ADsk) | table-lookup rigid-rotor actuator disk | rigid rotor, collective pitch only |
| HydroDyn | potential-flow + Morison loads on a substructure | one substructure per instance; linear radiation/diffraction |
| ElastoDyn (ED) | modal turbine structure incl. free 6-DOF platform rigid body | turbine-shaped topology (tower, nacelle, ≤3 blades, drivetrain) |
| Simplified ED (SED) | rigid rotor + generator DOF | even more turbine-shaped |
| BeamDyn (BD) | geometrically exact nonlinear composite beam | slender beam; one member per instance; already multi-instance |
| SubDyn (SD) | linear FE frame/cable substructure w/ Craig-Bampton reduction | linear, small-deflection; cantilevered boundary or SSI via SoilDyn |
| ExtPtfm | generic Craig-Bampton superelement (M,C,K + forcing from file/DLL) | linear modal; *this is the "bring your own structure" seam* |
| LinDyn | generic prescribed M-C-K linear system | linear; currently a benchmarking module |
| MoorDyn (MD) | lumped-mass line dynamics: lines, points, rods, bodies, seabed friction | slender lines/rods; networks of lines OK within one instance |
| MAP++ / FEAMooring | quasi-static / FE catenary alternatives | as above, less dynamic fidelity |
| ServoDyn (SrvD) | controllers via DLL + structural control (StC: tuned mass dampers at nacelle/tower/blade/platform) | turbine control vocabulary (pitch/torque/yaw), but DLL + StC are generic seams |
| SoilDyn (SlD) | foundation stiffness/damping via REDWIN DLL | point-foundation abstraction |
| IceDyn / IceFloe | ice crushing loads on vertical legs | bespoke contact module; per-leg multi-instance precedent |
| ExtLoads / ExternalInflow | load/inflow exchange with external CFD (AMR-Wind etc.) | the actuator-line composability seam |
| OrcaFlexInterface | whole-mooring/platform outsourcing via DLL | precedent for "outsource a physics domain" |

The recurring recipe from the seed applications — *environment → load generation →
structure(s) → servo/control* — is really a statement that OpenFAST is a
**mesh-mediated load/motion exchange broker with a library of domain modules**.
The question "what else can it simulate" reduces to: for which systems do the
existing domain modules cover the physics, and where they don't, which *classes*
of missing module recur?

---

## 2. Candidate application catalog (divergent phase)

Breadth first; filtering comes later. Fit column is a coarse prior: **A** = mostly
existing modules, **B** = existing modules + one significant modification, **C** =
needs at least one genuinely new capability class.

| # | Candidate | Sector | One-line physics | Fit |
|---|---|---|---|---|
| 1 | Wave energy converters (seed) | energy | floating body + waves + PTO | B |
| 2 | Floating/fixed tidal & river current turbines (seed) | energy | rotor in current + support structure | A |
| 3 | Airborne wind energy (tethered kites) | energy | flying wing + tether + winch PTO | C |
| 4 | Floating offshore solar (PV raft arrays) | energy | many small interconnected floats in waves | B |
| 5 | Hybrid FOWT + co-located WEC | energy | turbine platform + N wave absorbers + PTOs | B |
| 6 | Ocean-current (underwater) kites | energy | flying body in current + tether + PTO | C |
| 7 | Ground-mount solar trackers in gusts | energy/civil | torsional galloping of tracker rows, stow control | B |
| 8 | Floating green-H2 / process platforms | energy | floating platform + topside process loads | B |
| 9 | Tethered aerostats / high-altitude platforms | energy/aero | buoyant hull + tether + wind | B |
| 10 | Floating VAWT | energy | VAWT aero + floating platform | C (OWENS overlap) |
| 11 | Wind-assisted ship propulsion (seed) | transport | sails + hull underway in waves | B/C |
| 12 | Autonomous sail drones (USVs) | transport | small WASP; sensing/controls dominant | B/C |
| 13 | Towed underwater bodies (sonar/seismic arrays) | marine | long towed lines + depressor bodies | B |
| 14 | Cable/pipeline lay operations | marine | vessel motion + line payout to seabed | B |
| 15 | Floating crane / heavy-lift ops | marine | multibody + pendulum load + contact | C |
| 16 | Marine aquaculture (net pens, kelp longlines) | marine | nets/lines + floats in waves & current | B |
| 17 | Transmission line wind loading (seed) | civil | conductors + lattice towers + foundations | B |
| 18 | Guyed masts & telecom towers | civil | lattice/pole + guys + gusts | A |
| 19 | Long-span bridges (buffeting, flutter, cables) | civil | bluff deck aeroelasticity + cable nets | C |
| 20 | Tall buildings with tuned mass dampers | civil | bluff-body wind response + StC | C |
| 21 | Submerged floating tunnels | civil | buoyant tube + tethers + waves/current | B |
| 22 | Cable-supported roofs / stadium structures | civil | cable net + membrane + gusts | C |
| 23 | Subsea pipeline free spans (VIV) | civil/marine | slender span in current, vortex shedding | C |
| 24 | Launch vehicle on pad, ground winds | aerospace | slender cantilever + gusts + vortex shedding | B/C |
| 25 | Multi-rotor drones / eVTOL | aerospace | N rotors + flexible frame + flight dynamics | C |
| 26 | Helicopter / single main rotor aeroelasticity | aerospace | articulated rotor + fuselage + trim | C |
| 27 | Cable cars / ropeways in wind | transport | long span cables + hanging vehicles | B |
| 28 | Tower cranes under gusts (operational limits) | industrial | slender boom + swinging payload | B/C |
| 29 | Train pantograph–catenary interaction | transport | cable dynamics + sliding contact | C (wrong-but-interesting) |
| 30 | Offshore fish-feeding / service barges at pens | marine | multibody moored cluster | B |

Deliberately excluded after a first look: purely thermal/process systems (no
structural-dynamic core), road-vehicle dynamics (tire/ground contact dominates,
no environment-field coupling), and buildings under seismic-only load (no
environment module; input-motion problem better served by civil tools).

---

## 3. Module maps for the promising candidates

Notation: `[existing]` used as-is, `[mod]` needs modification, `[MISSING: ...]`
capability absent. Arrows are load/motion exchanges the mapping layer would carry.
Seed examples from the tasking (WEC, tidal, grid infrastructure, WASP ships,
drones) are included only where the source inspection adds something.

### 3.1 Guyed masts & telecom towers (candidate 18) — the near-zero-mod case

```
InflowWind [existing] ──wind──> AeroDyn tower-strip drag [mod: standalone tower,
                                 no rotor; drag/lift coeffs per member]
                                      │ loads
SubDyn [existing: lattice/pole FE] <──┘
   │ ▲ guy tensions
MoorDyn [mod: "mooring" in air — trivial fluid-density change; taut-line guys,
         gravity sag, galloping left out] 
   │
SoilDyn [existing] ── foundation compliance
ServoDyn [not needed]  ·  SeaState/HydroDyn [not needed]
```

Speculation flag: MoorDyn-as-guy-wire assumes its hydro terms degrade gracefully
to air (density swap); ice-accretion galloping (the design driver in many climates)
is motion-dependent aero and lands in gap G4. Baseline gust buffeting, though, is
essentially assembled from stock parts. **Notable architectural point: this is the
first candidate with *no rotor and no ElastoDyn at all* — it directly tests
"optional structural solvers" and a turbine-free `Comp*` configuration.**

### 3.2 Transmission-line wind loading (candidate 17, seed — refined)

As the seed recipe (InflowWind + AeroDyn strip + MoorDyn conductors + SubDyn
towers + SoilDyn), with two grounded corrections: (a) a multi-span line needs
either N SubDyn instances (one per tower) or one large SubDyn model — the former
is exactly gap G1; (b) conductor galloping and iced-profile aero are
motion-dependent bluff-body loads (gap G4); plain drag buffeting works today.

### 3.3 Marine aquaculture: net pens and kelp longlines (candidate 16)

```
SeaState [existing] ──wave kinematics──> HydroDyn [mod: Morison on floater collar]
InflowWind [optional, surface floats]          │
MoorDyn [existing: mooring grid + bridles] <───┤
MoorDyn or 2nd instance [mod: net as line network; needs net-shielding /
        solidity drag model — literature precedent exists for MoorDyn nets]
BeamDyn [optional: kelp stipes as slender beams, low stiffness]
ServoDyn [not needed initially; feed-barge winches later via DLL]
[MISSING: net solidity/shielding hydrodynamic model (G6-lite); biofouling as
 time-varying drag/mass — parameter schedule, not physics]
```

Two MoorDyn instances (mooring grid vs. net) with different drag closures is a
clean, *small* multi-instance test case (G1) that WPTO-adjacent blue-economy
programs would recognize.

### 3.4 Floating offshore solar (candidate 4)

```
SeaState [existing] ──> HydroDyn ×N [MISSING today: N instances per "turbine";
                         each raft/pontoon a small Morison body]
MoorDyn [existing: shared mooring grid + inter-raft connectors as lines]
[MISSING: hinge/joint constraints between rafts — rigid-link or hinge
 connectors; MoorDyn bodies+rods approximate but article-hinge topology is G5-lite]
InflowWind + AeroDyn [mod: flat-plate panel aero for wind uplift — G4]
ServoDyn [not needed]
```

This is the purest "N-of-a-module" stressor: hundreds of near-identical floats.
It argues for instance counts being data, not code — precisely the
`FAST_TurbineType` named-field rigidity.

### 3.5 Hybrid FOWT + co-located WEC (candidate 5)

```
InflowWind ──> AeroDyn ──> ElastoDyn/BeamDyn   [existing turbine stack, unchanged]
SeaState [existing, shared] ──> HydroDyn(platform) [existing]
                            ──> HydroDyn(WEC) ×N [MISSING: 2nd..Nth instance]
WEC floats ── PTO reaction ──> platform  [MISSING: generic PTO element — a
        force law between two bodies w/ its own state & control; ServoDyn StC
        is the nearest existing thing (spring-mass-damper at a node) but has
        no power take-off / external control port]
MoorDyn [existing, shared]
ServoDyn [mod: second control channel for PTO via DLL]
```

Stresses G1 (N HydroDyn), G7 (PTO abstraction), and user-defined wiring (WEC → 
platform load path that no `InitMappings_*` rule currently describes) — G2.

### 3.6 Airborne wind energy / kites (candidate 3) and underwater kites (candidate 6)

```
InflowWind [mod: kite operates across large altitude sweep — field extent, not
            physics]                      (underwater: SeaState/current instead)
AeroDyn [mod: FVW lifting line for a swept flying wing is plausible; BEM is not.
         control surfaces (flaps/rudder) MISSING in load model]
[MISSING: free-flight 6-DOF vehicle EOM with trim & large mean motion — ED's
 platform rigid body is 6-DOF free but earth-anchored in concept; no
 "vehicle" module exists  → G3]
MoorDyn [existing: tether; mod: reel-in/out (variable line length exists in MD)]
ServoDyn [mod: flight controller via DLL — vocabulary mismatch, pitch/torque/yaw
          → aileron/winch]
PTO: winch torque = generator [G7 again]
```

Underwater kite variant is identical topology with SeaState+current and HydroDyn
added mass on the wing — a striking illustration that the recipe is
medium-agnostic. Both are C-fit: G3 is a genuinely new module class.

### 3.7 Wind-assisted ship propulsion (candidate 11, seed — refined) & sail drones (12)

The seed mapping (InflowWind+AeroDyn sails, SeaState+HydroDyn hull, ExtPtfm hull
flexibility, ServoDyn) holds, with the grounded caveat that **forward speed is the
real blocker, not the module list**: SeaState kinematics live on an earth-fixed
grid box and InflowWind assumes a fixed frame; a vessel making way needs
encounter-frequency waves and a translating environment window (G3). Rigid sails
(rotors, wing sails) fit AeroDyn-strip/FVW; soft sails are membranes (G6).
Maneuvering hydrodynamics (hull forces as function of drift angle, rudder) is a
missing load model closer to G4 than to anything present.

### 3.8 Long-span bridges (candidate 19)

```
InflowWind [existing: turbulence, coherent gusts across 1-2 km span — check
            coherence model validity at that scale]
[MISSING: motion-dependent bluff-body aero — flutter derivatives / rational-
 function aero for deck sections; buffeting via strip drag is possible today
 but flutter is THE design question → G4, the whole ballgame]
BeamDyn [existing: deck as nonlinear beam; towers as BD or SubDyn]
SubDyn ×2 [towers, pylons — G1 again] + SoilDyn [existing]
MoorDyn/MAP [mod: stay cables / hangers in air; cable vibration]
ServoDyn StC [existing: TMDs — bridges actually use them; StC is genuinely reusable]
Linearization framework [existing, load-bearing: flutter = coupled-mode
 eigenanalysis vs wind speed — the ModVar linearization machinery is exactly
 the right tool and almost no other candidate exercises it this well]
```

### 3.9 Multi-rotor drones / eVTOL (candidate 25, seed "drones" — refined)

```
InflowWind [existing: gusts, shear near structures]
AeroDyn ×N rotors [substrate exists: ModDataType%iRotor and the ADI (AeroDyn-
  InflowWind) driver already handle multiple rotors; glue-code FAST_TurbineType
  does not — G1 in its sharpest form]
BeamDyn ×N [existing multi-instance precedent: arms/booms as beams]
[MISSING: free-flight vehicle EOM + trim (hover trim, transition) → G3]
[MISSING: rotor-rotor and rotor-airframe interference (BEM assumes isolated
 rotor; FVW could couple in principle — speculation)]
ServoDyn [mod: flight control mixing N torque/RPM commands — DLL seam works,
  vocabulary doesn't]
```

### 3.10 Towed arrays / cable-lay (candidates 13, 14)

Vessel motion (prescribed or ExtPtfm) + MoorDyn long lines with hydrodynamic
loading + payout (variable-length lines exist in MD). Mostly existing physics;
blocked in practice by G3 (steady forward speed through an earth-fixed SeaState
box) and, for cable-lay, seabed contact on touchdown (MoorDyn has seabed
friction — plausibly sufficient). B-fit, quietly close.

### 3.11 Solar trackers (candidate 7), launch pad (24), tall buildings (20), SFT (21)

- **Trackers:** SubDyn/LinDyn torque-tube + [MISSING G4: torsional galloping
  aero, the killer failure mode] + ServoDyn stow logic via DLL. B-fit only if
  motion-dependent aero arrives.
- **Launch pad:** SubDyn cantilever + AeroDyn strip drag + [G4: vortex-shedding
  lock-in]. The structural side is trivially present.
- **Tall buildings:** StC/TMD reuse is real; across-wind response is G4; likely
  better served by dedicated wind-engineering tools — flagged as a weak candidate.
- **Submerged floating tunnel:** BeamDyn tube + HydroDyn Morison + MoorDyn
  tethers + SeaState — surprisingly complete coverage today (B-fit); VIV of the
  tube is the gap (G4-in-water).

---

## 4. Recurring gaps (the inverted analysis)

Scoring gaps by how many catalog entries they block or degrade:

| Gap | Description | Blocks/degrades (candidate #) | Count |
|---|---|---|---|
| **G1** | N instances of a module per simulation (N rotors, N floats, N substructures) | 4, 5, 8, 16, 17, 19, 25, 30 | 8 |
| **G2** | User-defined coupling topology (wiring not describable by existing `InitMappings_*` rules) | every non-turbine candidate to some degree; acutely 5, 6, 25 | ~all |
| **G3** | Vehicle frame: free-flight/underway 6-DOF EOM, trim, large mean translation through environment fields | 3, 6, 9, 11, 12, 13, 14, 25, 26, 28 | 10 |
| **G4** | Motion-dependent bluff-body aero/hydro (galloping, flutter, VIV, vortex shedding) | 7, 11, 17, 18(icing), 19, 20, 21, 23, 24 | 9 |
| **G5** | Contact/impact/joints (hinges, sliding contact, grounding) | 4, 14, 15, 28, 29 | 5 |
| **G6** | Membrane/net/fabric structures | 3(soft kites), 9, 11(soft sails), 16, 22 | 5 |
| **G7** | Generic PTO/actuator: a controllable force element between two bodies with its own states and power bookkeeping | 1, 3, 5, 6, 15, 28 | 6 |
| **G8** | System-level static equilibrium / trim solve before time marching | 3, 6, 11, 16, 19, 26 | 6 |
| **G9** | Plate/shell/solid structures beyond beams (decks, hulls, rafts) | 4, 8, 11, 20 — mitigated by ExtPtfm superelements | 4 |

**Reading of the table, related to the architecture findings:**

- **G1 and G2 are not physics gaps — they are exactly the three hand-maintained
  rigidity sites** identified in §1 (named `FAST_TurbineType` fields, per-pair
  mapping builders, `Comp*` ladders). The solver and mesh-transfer layers beneath
  them are already instance-aware and topology-agnostic. This is the strongest
  finding of the exercise: *the generalization the north star asks for is a
  registry/configuration problem sitting on an already-generic numerical
  substrate,* not a solver rewrite. (Speculation grade: high confidence for the
  mapping/solver claim, verified in source; medium for "no hidden singleton
  assumptions elsewhere" — only a prototype would flush those out.)
- **G3 is the highest-value genuinely new module.** A "VehicleDyn" — rigid 6-DOF
  body with trim, plus environment modules that can serve a translating window —
  unlocks ten candidates spanning ships, kites, drones, and towed systems. Note
  ElastoDyn's floating platform already proves the solver handles a free rigid
  body; the missing pieces are the moving environment frame (InflowWind/SeaState
  earth-fixed grids) and a trim/equilibrium capability (G8, which co-occurs with
  G3 in almost every case — they are probably one work package).
- **G4 is the highest-value new *load* module.** A motion-dependent section-aero
  module (coefficient tables + flutter-derivative/rational-function unsteady
  models, per member) is to civil/bluff-body applications what AeroDyn is to
  rotors. It reuses the existing pattern perfectly: consume motions + a wind
  field, return loads on a line mesh. No architectural change required at all —
  evidence that the module *pattern* generalizes even where no module exists.
- **G5/G6 point at the multibody question.** Hinged rafts, cranes, sliding
  contact, nets, and membranes are where Chrono-class multibody/contact machinery
  earns its keep. The in-tree precedents for outsourcing a whole physics domain
  (OrcaFlexInterface; HydroChrono externally) suggest the credible path is a
  *coupling seam to a multibody engine* rather than native contact — consistent
  with the seed WEC example already using Chrono. IceDyn (bespoke per-leg contact
  module) is the cautionary precedent for the alternative: hand-built contact
  modules per application do not scale.
- **G7 (PTO/actuator element)** is small, self-contained, and recurs across the
  entire marine-energy family; ServoDyn's StC (a spring-damper-mass at a node)
  is 70% of the shape but lacks the control port and power bookkeeping.
- **G9 is largely mitigated today** by the ExtPtfm Craig-Bampton superelement
  path (bring M,C,K from any external FE tool), provided G1 allows several of
  them. LinDyn could graduate from benchmarking module to first-class generic
  linear structure — the cheapest imaginable "optional structural solver."

---

## 5. Shortlist (convergent phase)

Two orderings, deliberately not averaged. Composite candidates were kept only if
they appeared near the top of at least one axis.

### Ordering A — least modification required (validation-of-today value)

| Rank | Candidate | Why |
|---|---|---|
| A1 | **Guyed masts / telecom + transmission towers** (17, 18) | Stock modules end-to-end for gust buffeting; first turbine-free configuration; only G4 (galloping) deferred |
| A2 | **Marine aquaculture** (16) | SeaState+HydroDyn+MoorDyn cover it; net closure is a drag-model modification, not a new class; 2-instance MoorDyn is the gentlest G1 test |
| A3 | **Towed arrays / cable-lay** (13, 14) | MoorDyn variable-length lines + vessel motion; blocked only by the moving-frame environment window |
| A4 | **Submerged floating tunnel** (21) | Surprisingly complete stock coverage; VIV deferred |
| A5 | **Floating tidal turbine** (2, seed) | Effectively already supported (AeroDyn MHK); listed as the baseline "done" reference point |

### Ordering B — architecture stress / validation-of-tomorrow value

| Rank | Candidate | What it stresses |
|---|---|---|
| B1 | **Multi-rotor drone / eVTOL** (25) | G1 at its sharpest (N AeroDyn where substrate has `iRotor` but glue has one slot), G2 (novel wiring), G3 (free flight + trim) — the maximal single test of "topology as data" |
| B2 | **Hybrid FOWT + WEC** (5) | N HydroDyn instances, G7 PTO element, cross-body load paths no mapping rule describes — and it degrades gracefully to today's FOWT for regression |
| B3 | **Long-span bridge** (19) | New G4 load module exercised through the *existing* module pattern; rich static topology (deck+2 towers+cables+soil); uniquely exercises the ModVar linearization machinery (flutter eigenanalysis) |
| B4 | **Wind-assisted ship** (11, seed) | The moving-frame problem (G3) in its purest form; membrane sails (G6) optional |
| B5 | **Airborne/underwater kite** (3, 6) | Everything at once (G3+G4+G7+G8); high risk, high novelty — ranked last *because* it stresses too much simultaneously to isolate failures |

### Programmatic overlay (flagged as speculation — not verified against any FOA)

- WPTO / marine energy: B2, A2 (blue economy), A5, kites (6).
- Grid resilience & security: A1/17 — transmission hardening under extreme wind
  is an active DOE + utility concern and the least-modification winner; likely
  the best *first external story*.
- Beyond DOE: B1 (NASA/AAM, DoD), B3 (DOT/FHWA), B4 (MARAD, maritime decarb).
  These diversify sponsors but need partnerships the lab may or may not want.

### The disagreement, stated plainly

Ordering A says: prove the recipe on guyed towers and fish farms — cheap wins,
real users, near-zero risk, but they barely touch the generalization machinery.
Ordering B says: build the drone/hybrid-WEC cases — they force G1/G2/G3 into the
open, which is the point of the north star, but none ships quickly. A defensible
portfolio takes one from each list (A1 + B2 is the natural pair: one turbine-free
stock assembly, one multi-instance + PTO stressor, both with DOE-legible
sponsors) and treats B1 as the design benchmark the architecture must *eventually*
pass rather than the first project.

---

## 6. Scenario: singletons lifted + a multibody dynamics module

**Assumptions (counterfactual, not a plan):** (1) the G1 rigidity is removed —
instance counts become configuration data rather than named `FAST_TurbineType`
fields; (2) a multibody dynamics (MBD) module of the Chrono class joins the
module library: rigid bodies, joints/constraints, contact, force elements, and
(if Chrono specifically) ANCF cable/shell flexible elements and static solves.
Everything below is speculation conditioned on those two assumptions.

### 6.1 Effect on the gap map

| Gap | Status under the scenario |
|---|---|
| G1 multi-instance | removed by assumption |
| G5 contact/joints | removed — this is what MBD engines are for |
| G7 PTO element | mostly removed — MBD force elements between bodies; residual glue work is the ServoDyn control port + power bookkeeping |
| G3 vehicle frame | **half removed.** MBD supplies the free 6-DOF vehicle EOM (and much of G8 statics). The environment half remains: InflowWind/SeaState serve earth-fixed grids, so ships underway and long-range kites are still unfed. |
| G8 trim/statics | largely removed (MBD static solve), except aero-coupled trim (hover trim, sail trim) which needs glue support |
| G6 membranes/nets | engine-dependent: covered if the MBD brings ANCF cables/shells; untouched if rigid-body-only |
| G4 motion-dependent bluff-body aero | **untouched — becomes the single dominant gap in the map** |
| G2 user topology | reduced in practice: an MBD hub absorbs much wiring diversity (everything exchanges loads/motions with MBD bodies), but the 20 pair-rule builders remain the mechanism |
| G9 plates/shells | partially covered (MBD flexible bodies + ExtPtfm superelements) |

### 6.2 Effect on the shortlist — the two orderings largely merge

The A-vs-B tension in §5 existed mostly *because* G1/G5 made the
architecture-stressing candidates expensive. With both gone:

1. **FOWT + WEC hybrid (5) becomes the clear first build.** N HydroDyn + an
   MBD-hosted PTO is assembly, not development; it degrades to today's FOWT
   for regression; and it immediately forces the scenario's new hard question
   (§6.4).
2. **Floating solar (4) jumps to top-tier** — hinges and instance counts were
   its only blockers. Hundreds of hinged Morison floats is now the purest
   scale test of data-driven instancing, and it is cheap.
3. **Multi-rotor eVTOL (25) moves from "eventual benchmark" to near-term.**
   MBD provides the airframe EOM; N AeroDyn is unlocked; a local InflowWind
   box is adequate for hover/low-speed flight, so the moving-frame gap bites
   less than for ships. Residual blockers shrink to aero-coupled trim and
   rotor–rotor interference — load-model-sized, not architecture-sized.
4. **Crane/heavy-lift (15) and pantograph–catenary (29) graduate from C to B.**
5. **Long-span bridge (19) and WASP ship (11) do not move.** Their blockers
   (G4 flutter aero; earth-fixed environment window) are untouched. The
   recommendation inverts: stop treating them as applications to attempt and
   treat their blockers as the next two capability investments — a
   motion-dependent section-aero module (which needs *zero* architectural
   change; it is just a new module in the existing pattern) and a translating
   environment window.
6. **The old A-list winners (guyed masts 18, aquaculture 16) keep their
   feasibility but lose their purpose** — they validated assembly-from-stock
   under today's constraints and exercise none of the new machinery.
   Aquaculture stays interesting only if the MBD engine brings ANCF nets.

### 6.3 Applications newly opened by the scenario

Systems that did not make the §2 catalog (or sat at C-fit) because
multi-instance + articulation/contact were prohibitive, and that become B-fit
or better under the scenario:

| # | New candidate | Sketch | Still missing |
|---|---|---|---|
| N1 | Articulated-attenuator WECs (Pelamis-class) | chain of MBD bodies + hinge PTOs, N HydroDyn segments, SeaState | nothing structural — the canonical MBD-WEC |
| N2 | Very large floating structures: pontoon bridges, floating breakwaters, floating airfields/piers | many hinged/moored modules, N HydroDyn, MoorDyn grid | hydroelastic (wave-structure) refinement; G4-in-water for current |
| N3 | Marine installation & operations: float-over, jack-up + crane lifts, blade-mating with tuglines | multi-vessel MBD + contact/fenders + MoorDyn riggings + SeaState/InflowWind | operability criteria layer; moving-frame if transiting |
| N4 | Wave gliders / two-body tethered wave-propelled vehicles | surface float + subsurface glider as MBD pair, HydroDyn ×2, MoorDyn umbilical | forward-speed environment window for long transits |
| N5 | Multi-vessel mooring/offloading (ship-to-ship, FSRU + shuttle) | 2+ hulls (HydroDyn ×N or ExtPtfm ×N), fender contact via MBD, shared MoorDyn | maneuvering hull forces (G4-adjacent) |
| N6 | Deep-sea mining vertical transport (riser + buffer + collector) | vessel + MoorDyn/BeamDyn riser string + MBD collector vehicle on seabed | granular seabed interaction — genuinely new physics; ties to the stated "mining" direction |
| N7 | Multi-kite / stacked-kite AWE systems on shared tethers | N wings (MBD bodies + AeroDyn FVW), branched MoorDyn tether tree | control surfaces; aero-coupled trim; wake interaction between kites |
| N8 | Shipboard UAV launch & recovery | vessel (HydroDyn/ExtPtfm) + free-flying MBD vehicle + N rotors + deck contact | relative-motion guidance layer; local airwake model |
| N9 | Offshore robotics / manipulators for O&M on floating assets | platform + MBD arm chain + contact with workpiece | task-space control vocabulary via DLL seam |
| N10 | Generalized drifting-ice fields | N ice floes as MBD contact bodies against structure — would *replace* the bespoke per-leg IceDyn pattern with the generic machinery | ice fracture/crushing constitutive models stay bespoke |

Pattern worth naming: almost every N-entry is *marine operations and
marine-energy adjacency* — the scenario disproportionately expands the ocean
portfolio, because that is where articulation, contact, and N-body clusters
were the binding constraints. The aerospace side (N7, N8) expands only where
flight stays short-range; anything that *travels* still waits on the
environment-window half of G3.

### 6.4 The new critical question the scenario creates

How the MBD module couples to the ModVar tight-coupling solver. The current
substrate assumes modules expose states (and Jacobians, for TC) to a
glue-level solve; an MBD engine with its own integrator and constraint solver
is naturally a *co-simulation* partner — which drags exactly the stiff,
tightly-connected systems the MBD was bought for (hinged rafts, PTOs, fenders)
back toward loose coupling and its stability limits. All in-tree precedents
for outsourcing a physics domain (OrcaFlexInterface, ExtLoads/ExternalInflow)
are loose seams. The first architecture-stress test under this scenario is
therefore not an application at all: it is candidate 5 (FOWT+WEC) run both
ways — MBD as loosely-coupled external engine vs. any path to Jacobian
exchange — to decide between two futures: **MBD as universal structural
backbone** (the HydroChrono pattern generalized, ED/BeamDyn/SubDyn demoted to
optional specialists) vs. **MBD as specialist module** for joints/contact with
the existing structural stack remaining the backbone. The §5 portfolio advice
holds either way; which future wins determines everything downstream of it.

## 7. Honest uncertainties

- All "Fit" grades and module maps are desk analysis against Registry files and
  user docs; none has been assembled or run. Hidden singleton assumptions inside
  modules (not just the glue) would only surface in a prototype.
- The G1/G2 "registry-not-solver" claim rests on the ModVar-era source in this
  tree; older release branches do not have this substrate.
- No Track 1 composability report was available to cross-check the roadblock
  analysis in §4.
- Programmatic-interest claims are unverified impressions, not program-office
  intelligence.

**This conclusion changes if:** a prototype instantiating a second HydroDyn (or
any second singleton module) inside one `FAST_TurbineType` hits singleton
assumptions *below* the glue layer (module-internal globals, mesh-sibling
constraints, output-channel name collisions) — that would demote the central
"registry-not-solver" finding to "solver rework required after all," and would
reorder shortlist B accordingly. It also changes if the ModVar/TC framework is
substantially revised before this work starts.

## Glossary of ad-hoc codes

- **G1–G9** — recurring capability gaps defined in §4 (G1 multi-instance, G2
  user-defined topology, G3 vehicle frame/trim, G4 motion-dependent bluff-body
  loads, G5 contact/joints, G6 membranes/nets, G7 PTO/actuator element, G8
  static equilibrium/trim solve, G9 plate/shell structures).
- **A1–A5 / B1–B5** — shortlist ranks in §5 orderings A (least modification) and
  B (architecture stress).
- **N1–N10** — applications newly opened under the §6 scenario (singletons
  lifted + MBD module); **MBD** — multibody dynamics; **ANCF** — absolute nodal
  coordinate formulation (Chrono's flexible cable/shell elements).
- **Fit A/B/C** — catalog grades in §2 (stock / one modification / new
  capability class).
- **StC** — ServoDyn structural control element (tuned mass damper family);
  **PTO** — power take-off; **ModVar/TC** — the module-variable, tight-coupling
  glue framework; **CB** — Craig-Bampton reduction; **MHK** — marine hydrokinetic;
  **FVW** — free vortex wake; **SSI** — soil-structure interaction.

## References

All source references are to the OpenFAST tree at
`openfast-knowledge-system/.openfast-src` (post-ModVar `main`,
upstream `github.com/OpenFAST/openfast`), verified 2026-07-10:

- `modules/nwtc-library/src/ModVar.f90` — `MV_AddModule` (:391), `ModDataType`.
- `modules/openfast-library/src/FAST_Mapping.f90` — `FAST_InitMappings` pair
  loop (:367, :452), 20 `InitMappings_*` builders, generic `TransferMesh` (:3275).
- `modules/openfast-library/src/FAST_Solver.f90` — TC solver; zero `Transfer_`
  calls remain (grep-verified, likewise `FAST_Subs.f90`).
- `modules/openfast-library/src/FAST_Registry.txt` — `FAST_TurbineType` fields,
  `Comp*` flag enumerations (:139-147), `IceD_MaxLegs = 4` (:71).
- `modules/openfast-library/src/FAST_Subs.f90` — 21 `MV_AddModule` call sites;
  `p_FAST%NumBD = sum(NumBl)` (:400-402); `Comp*` `IF/ELSEIF` ladders.
- `modules/aerodyn/src/AeroDyn_Registry.txt` — `MHK` switch (:118, :358).
- `modules/moordyn/src/MoorDyn.f90` — `DeltaL`/`DeltaLdot` active-tensioning
  inputs (:2565-2572).
- `modules/servodyn/src/ServoDyn_Registry.txt` — `NumBStC`/`NumNStC` (blade/
  nacelle structural controllers, :159-162) and tower/substructure variants.
- Per-module capability sheets: respective `modules/*/src/*Registry*` files and
  `docs/source/user/<module>/` in the same tree.
