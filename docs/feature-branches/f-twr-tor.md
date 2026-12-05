# `f/twr-tor`

Topic group: Tower. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/twr-tor` |
| Tip SHA | `e3241c0dac02463ca51a128cc9bc5af1a4e2c4fb` |
| Base | `f5a01662c4fcac2c6ec584efeebb3c4e9e7c3725` (`upstream/dev` merge-base, 2026-06-25) |
| Commits on top of base | 37 |
| Last commit | 2026-08-11 |
| Files changed | 7 files changed, 5020 insertions(+), 1174 deletions(-) (`modules/elastodyn/src/*`, `modules/openfast-library/src/FAST_AeroMap.f90`, `docs/`) |
| Related PR / issue | None |
| Status | Final review ready; not yet merged upstream |

## Goal
Extends the N-mode tower work with a torsion degree of freedom (DOF). It also reworks the
tower input block into a fixed-length format. ElastoDyn tower decks then carry
torsion data (mode count, shape, damping) without legacy/modal string-mode
branching.

## Approach
- Branches from `f/twr-modal` at `39675cbef` (confirmed: `f/twr-modal` is an
  ancestor of `f/twr-tor`; `git merge-base --is-ancestor f/twr-modal f/twr-tor`
  succeeds) and adds 9 commits.
- Adds torsion DOF wiring, properties, and the `TTDspTor` initial condition
  (`a6475b8f0`). It adds a torsion eigensolve plus tip polar inertia `Izz` at a
  1e-6 gate (`3c171c457`). It adds runtime torsion terms: coordinate-system twist,
  `PAngVel` rows, polar inertia, `KTTor`/`CTTor` matrix rows, and linearization
  states (`c4791faba`). It adds torsion matrices with tip-coupled damping and a
  fatal delivered-zeta check in the `.sum` file (`48c02997c`). It adds output
  channel activation for `TTDspTwst`/`YawBrRDzt` (tip twist) (`684a24a86`).
- Reworks the tower input block to a fixed-length format: `TwrShapeMod`
  becomes an integer switch (1=legacy, 2=modal, replacing strings);
  `TwFAModes`/`TwSSModes`/`TwTorModes` lines are always present; damping and
  tuner values merge into one line each; `*M`-suffixed legacy array names
  are deleted; `TTDspTor` moves to the primary ElastoDyn file after
  `TTDspSS` (`d5a2cd879`). This is a deliberate hard break. Old decks fail to
  parse and need conversion (commit message, `git show -s d5a2cd879`).
- After `d5a2cd879`, one more commit (`e3241c0da`, the tip) changes the
  legacy path to overwrite `TwFAModes`/`TwSSModes`/`TwTorModes` with the
  effective legacy values (2/2/0) at read time, instead of fatally rejecting
  non-default values. This is needed because the fixed-length format requires
  the lines to exist even when ignored.
- `f501db8cc` and `54f3f1189` are documentation-only commits. They record the
  torsion verification ladder, a gate-3d tolerance rationale, and a noted
  deviation (T2) found during final review.

## Results
- Torsion mode 1 frequency and tip-inertia convention are documented as an
  open calibration question in local notes (tower-model-options.md):
  compiled torsion mode 1 = 1.304 Hz (0.986% vs. a 1.3218 Hz calibration
  pair). This gap is attributed to a 1.36% difference between a report
  appendix's default tip `Izz` (2.61e6 kg·m², nacelle-only) and the spec
  formula's value (2.466e7 kg·m², including rotor and transport terms). It
  is not present in the commit messages themselves; it is cited here as
  local-notes-only, not git-verified.
- No other numeric results are recorded in the commit messages read for
  this section.

## Testing
- Commit `e3241c0da` (tip) records: legacy gate 13/13 bit-identical,
  5MW_modal bending bit-identical, and a legacy deck edited to mode counts
  9/9/3 running bit-identical to baseline (source: commit message).
- Commit `d5a2cd879` records a "ladder re-run green" after the input-format
  rework: legacy 13/13 bit-identical, bending-only bit-identical, and
  several named gates unchanged from pre-rework numbers (source: commit
  message; exact gate names/tolerances are in that commit's long body, not
  reproduced in full here).
- Local notes describe a broader final-review pass (0 Critical findings,
  2 Important harness/doc fixes applied, scoped re-review clean) at an
  earlier tip (`f501db8cc`). This is a local-notes claim, not confirmed
  against a commit message in this task.

## Caveats and open items
- Relationship to `f/twr-nmodes`: that branch is also an ancestor of
  `f/twr-tor` (via `f/twr-modal`). No separate direct relationship exists
  beyond the shared ancestry already noted on `f/twr-modal`.
- The hard-break input format change means pre-branch tower decks do not
  parse. Local notes record a conversion tool
  (`a1-golden/tools/convert_fixed_format.py`) used on affected test decks.
  This tool is not part of the branch diff reviewed here; it lives in a
  separate local working-notes tree, not the OpenFAST repo.
- Local notes record an open tip-inertia ("TipIzz") corrigendum against an
  earlier report appendix. They also record an unresolved "gate-3d"
  tolerance-wording issue flagged for the branch author to amend. Git shows
  a documentation commit (`f501db8cc`) that addresses the tolerance
  rationale, but no later commit closes the corrigendum itself.
- Local notes also record an operating constraint not in any commit
  message: with `TwTorModes>0` plus yaw DOF and a servo spring, a real
  ~19 Hz mode appears. It requires a timestep at or below a quarter of the
  stock value. This is flagged as local-notes-only.
- `f/twr-nmodes` exists in this clone alongside `f/twr-modal` and
  `f/twr-tor`. No fourth related branch was found in `git branch -a`.

## Commits
Base is shared with `f/twr-modal` (28 commits, `d07a6ff40`..`39675cbef`, listed
in that section). Commits added on top of `f/twr-modal`'s tip:

| SHA | Subject |
|---|---|
| `a6475b8f0` | feat(ED): A2 wiring -- torsion DOF block, properties, TTDspTor IC |
| `3c171c457` | feat(ED): A2 torsion eigensolve + tip Izz (gate 3c 1e-6) |
| `c4791faba` | feat(ED): A2 runtime torsion -- coordsys twist, PAngVel rows, polar inertia, KTTor/CTTor rows, lin states |
| `48c02997c` | feat(ED): A2 torsion matrices + with-tip coupled damping + .sum (delivered-zeta fatal) |
| `684a24a86` | feat(ED): A2 torsion output -- activate TTDspTwst/YawBrRDzt (tip twist) |
| `54f3f1189` | docs(ED): A2 torsion verification ladder + notes + handover |
| `f501db8cc` | docs(ED): record gate-3d tolerance rationale + T2 deviation (final review) |
| `d5a2cd879` | feat(ED): fixed-length tower input format -- integer TwrShapeMod, merged damping/tuner arrays, TTDspTor to primary file |
| `e3241c0da` | feat(ED): ignore tower mode-count inputs on the legacy path |

## References
- `docs/twr-modal-notes.md` (in branch; extended relative to `f/twr-modal`'s
  version, 675 vs. 474 lines per `git diff --stat`)
- `docs/a1-nmode-refactor-notes.md` (in branch, shared with `f/twr-modal`)
- Related branch: `f/twr-modal` (parent, see previous section)
- Related branch: `f/twr-nmodes` (shared ancestor via `f/twr-modal`)
