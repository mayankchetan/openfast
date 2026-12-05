# `f/ua-verification`

Topic group: Unsteady aerodynamics. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/ua-verification` |
| Tip SHA | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25; tip equals base — see Caveats) |
| Commits on top of base | 0 |
| Last commit | 2026-06-25 |
| Files changed | None — branch tip is an ancestor of `upstream/dev`, not a divergent commit |
| Related PR / issue | None |
| Status | Research audit — findings recorded outside the git history, not as commits on this branch |

## Goal
The branch marks the starting point for an UnsteadyAero (UA) verification study: an equation-by-equation
audit of UA models (`UA_Mod` 2-8) against the publications that define them. The goal is to confirm the
code matches theory and to find latent bugs before further UA work.

## Background
At this commit, AeroDyn's `UnsteadyAero.f90` implements six UA closure models selectable by `UAMod`:
`2` (Gonzalez Beddoes-Leishman), `3` (Minnema/Pierce Beddoes-Leishman), `4` (HGM, 4 states), `5` (HGMV,
5 states), `6` (Oye), `7` (Boeing-Vertol). `UA_ValidateInput` rejects `UAMod=8` (HGMV360) as fatal:
"HGMV360 model not implemented for this version"
(`git show f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725:modules/aerodyn/src/UnsteadyAero.f90:1514`). The
continuous-state models (`4`, `5`, `6`) integrate with one of four selectable methods — RK4, AB4, ABM4, or
BDF2 — validated at lines 1508-1511 of the same file. Before this audit, no equation-by-equation check
against the defining publications existed in the repository; each model had been implemented and used in
production, but not independently re-derived against its source paper (local notes,
`ua-verification-study`). The audit itself is a read-only exercise; it produced no committed code.

## Approach
- `git log` shows the branch tip, `f5a01662c`, sits on `upstream/dev` with no additional commits. The audit
  itself produced no code changes on this branch; it was carried out as a review exercise against the
  checked-out source at that commit.
- Each UA model's governing equations (`modules/aerodyn/src/UnsteadyAero.f90`) were compared term-by-term
  against the paper that defines the model (Gonzalez, Minnema/Pierce, Beddoes-Leishman theory, Boeing-Vertol
  CACTUS heritage), then adversarially re-checked (local notes, `ua-verification-study`).
- The follow-on UA-DLL work (`f/ua-dll`, `f/ua-dll-modellib`) branches from this same commit, so this SHA is
  the shared ancestor for the whole UA branch family.

## Design decisions
This branch is a report, not code; its "design decisions" are the audit's recommendations, each recorded
only in local notes (not in this git history):
- **Recommend `IntegrationMethod=4` (BDF2) over the RK4 default.** The audit found an RK4 stability bound
  `dt*U/c <= 2.37` for `UAMod` 4/5 that AeroDyn only warns on, not enforces; BDF2 is A-stable and avoids the
  bound (local notes, "(local notes)"). The alternative, leaving RK4 as the recommended default, was
  rejected because it leaves a silent instability risk for the user at the `dt*U/c` bound (local notes).
- **Treat the Boeing-Vertol per-event `Cl` step as an accepted, inherited behavior, not a bug.** The audit
  found a 10-30% `Cl_max` discontinuity at stall onset but attributed it to the model's CACTUS-inherited
  design, not a defect to fix (local notes).
- **Fix the documentation, not the code, for three identified mismatches.** The audit judged the running
  code correct and the documentation wrong for the BV `delta` formula, the BV `Cl_dyn` factor, and a report
  equation typo; the recommendation was a doc fix, carried out later in `f/ua-dll-modellib` commit
  `1d5d40ce1` (local notes; see References).
- **Recommend the UA-DLL (`UA_Mod=9`) design over extending a built-in model.** The audit's follow-on design
  work (`docs/plans/2026-07-11-ua-dll-implementation-plan.md`, local notes) proposed a pluggable C-ABI
  interface rather than adding yet another built-in closure, reasoning that "no tool anywhere (10 surveyed)
  has pluggable UA closure," making it first-of-kind (local notes).

## Changes by file
This branch carries no diff against `upstream/dev` (see Caveats); there are no in-branch report files. The
audit's findings and plans live in the OAK workspace, outside this repository:
| File (OAK workspace) | What it covers |
|---|---|
| `docs/ua-verification-report.html` (local notes) | The audit report: equation-by-equation findings, rendered. |
| `docs/superpowers/specs/2026-07-11-ua-verification-and-dll-design.md` (local notes) | The audit + UA-DLL design spec. |
| `docs/plans/2026-07-11-ua-dll-implementation-plan.md` (local notes) | 12-task implementation plan for `UA_Mod=9`, executed later on `f/ua-dll`. |
| `docs/plans/2026-07-11-ua-followon-briefs.md` (local notes) | Execution briefs for three follow-on tracks (driver tests, experimental comparison, stability-map sweep). |

## Interface changes
None (documentation/research only; no code in this branch's history).

## Results
Not recorded in git (no diff to cite). Per the local study note for this session (auto-memory
note `ua-verification-study`, not part of the git history and not independently verifiable from this repo):
- One confirmed bug, labelled B1, in the Gonzalez `Cn_q_circ` term (only when `UAMod=2` and
  `ShedEffect=true`): a missing `Cn_alpha/2` factor. At the base, `Cn_q_circ` is computed as
  `KC%C_nalpha_circ*KC%q_f_cur/2.0 - KC%X3 - KC%X4`
  (`git show f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725:modules/aerodyn/src/UnsteadyAero.f90`, lines 517-524,
  inside the `if (p%ShedEffect)` branch that also computes `X3`/`X4`): `X3` and `X4` are subtracted directly
  rather than scaled by the `Cn_alpha/2` factor the audit found missing (local notes, "(local notes)").
- Three documentation errors identified where the code was judged correct and the docs wrong (Beddoes-Vertol
  (BV) `delta` formula, BV `Cl_dyn` missing factor, and a report equation typo). The BV `Cl_dyn` fix was
  later applied in `theory_ua.rst` on `f/ua-dll-modellib` (commit `1d5d40ce1`): the doc equation gained a
  `(alpha_34 - alpha_0)` factor it was missing
  (`git diff f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725
  c7be56e89302b0009d5b4defcc18297d91bfb1f9 -- docs/source/user/aerodyn/theory_ua.rst`).
- A stability-bound finding for the RK4 integrator (`IntegrationMethod` 4/5), and a note that the Oye time
  constant default differs from the documented recommendation: at the base, `T_f0` is used directly as the
  Oye time constant (`modules/aerodyn/src/UnsteadyAero.f90:490-492`); the note records a default of `3.0`
  against a documented recommendation near `6.0`, implying half the intended lag at defaults (local notes).
- A separate, related finding from the same campaign: a pre-existing whole-array `xd%alpha_dot` assignment
  bug in the Boeing-Vertol discrete-state update (`UA_UpdateDiscOtherState_BV`), found later while building
  the UA-DLL reference model library on `f/ua-dll-modellib` and not part of this branch's own audit scope
  per the local notes' dated entries, but tracked in the same campaign (see References).

## Testing
Not recorded. No test runs, driver cases, or gate results are present in this branch's git history.

## Caveats and open items
- This branch carries **no unique commits**. `git merge-base f/ua-verification upstream/dev` returns the
  branch tip itself, and `git merge-base --is-ancestor` confirms the tip is already in `upstream/dev`'s
  history. A reviewer checking out this branch sees plain upstream `dev` as of 2026-06-25, not a diff.
- All audit findings therefore live outside this branch, in local working notes, not in this
  repository. They are not verifiable from the fork alone. Readers who need the findings should ask the
  branch owner for the audit report rather than expect it in `git log`/`git diff`.
- This branch is the common ancestor point for `f/ua-dll` and `f/ua-dll-modellib` (see below). It functions
  as a bookmark/starting commit for that follow-on work rather than as a deliverable itself.
- The B1 bug and the Oye time-constant finding are reported only in local notes; neither has a corresponding
  upstream issue draft in the OAK workspace docs checked for this task. Only the BV `alpha_dot` clobber has
  a drafted (unposted) issue, filed under the later `f/ua-dll-modellib` campaign, not this branch.

## Commits
No commits beyond the merge-base with `upstream/dev`.

## References
- Related branches: `f/ua-dll` (built on this commit), `f/ua-dll-modellib` (built on `f/ua-dll`).
- OAK workspace (local notes): `docs/ua-verification-report.html`, `docs/plans/2026-07-11-ua-dll-implementation-plan.md`,
  `docs/superpowers/specs/2026-07-11-ua-verification-and-dll-design.md`,
  `docs/plans/2026-07-11-ua-followon-briefs.md`.
- OAK workspace (local notes, later campaign): `docs/ua-dll-campaign/ISSUE_DRAFT-bv-alpha-dot-clobber.md`
  (the BV `alpha_dot` whole-array clobber, found during the `f/ua-dll-modellib` equivalence study).

---

## Glossary
- **B1** — the audit's label for one confirmed bug: a missing `Cn_alpha/2` factor in the Gonzalez `Cn_q_circ` term (`UA_Mod=2`, `ShedEffect=true`).
- **X3, X4** — UnsteadyAero lag states, subtracted directly in the `Cn_q_circ` term where the B1 bug was found.
