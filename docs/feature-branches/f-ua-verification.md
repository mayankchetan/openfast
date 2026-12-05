# `f/ua-verification`

Topic group: Unsteady aerodynamics. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- `git log` shows the branch tip, `f5a01662c`, sits on `upstream/dev` with no additional commits. The audit
  itself produced no code changes on this branch; it was carried out as a review exercise against the
  checked-out source at that commit.
- The follow-on UA-DLL work (`f/ua-dll`, `f/ua-dll-modellib`) branches from this same commit, so this SHA is
  the shared ancestor for the whole UA branch family.

## Results
Not recorded in git (no diff to cite). Per the local study note for this session (auto-memory
note `ua-verification-study`, not part of the git history and not independently verifiable from this repo):
- One confirmed bug, labelled B1, in the González `Cn_q_circ` term (only when `UAMod=2` and
  `ShedEffect=true`): a missing `Cn_alpha/2` factor.
- Three documentation errors identified where the code was judged correct and the docs wrong (Beddoes-Vertol
  (BV) `delta` formula, BV `Cl_dyn` missing factor, and a report equation typo).
- A stability-bound finding for the RK4 integrator (`IntegrationMethod` 4/5), and a note that the Øye time
  constant default differs from the documented recommendation.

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

## Commits
No commits beyond the merge-base with `upstream/dev`.

## References
- Related branches: `f/ua-dll` (built on this commit), `f/ua-dll-modellib` (built on `f/ua-dll`).

---
