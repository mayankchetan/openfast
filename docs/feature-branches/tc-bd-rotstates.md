# `tc-bd-rotstates`

Topic group: Tight coupling (2025). Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:tc-bd-rotstates` |
| Tip SHA | `726db36a85d5edbea85aba857d81d360afc40933` |
| Base | `96fa5e615dec838352773912378de6d1519a642f` (merge-base with upstream `dev-tc`/`dev` via the `deslaughter`/openfast remote, same commit for both, 2025-07-08) |
| Commits on top of base | 2 |
| Last commit | 2025-07-11 |
| Related PR / issue | None recorded in-branch (merge commit at the base references PR #3 in the `deslaughter`/openfast fork, "Multiple prescribed force timeseries files for BStC," already landed before the two new commits) |
| Files changed | 2 files changed, 402 insertions(+), 4 deletions(-) |
| Status | Pushed to fork 2026-12-04; small, self-contained addition on top of `dev-tc`; looks review-ready, but not opened as a PR |

## Goal
BeamDyn's linearized/rotating states are hard to compare against other modules because they live in
BeamDyn's own rotating reference frame. This branch adds optional root- and hub-based rotating states
so results can be compared more directly across modules, and it fixes a state-indexing bug uncovered
while doing that comparison work.

## Background
At the base commit, `BD_ContStateToInertialFrame`, `BD_ContStateToRotatingFrame`, and
`BD_ContStateDerivToRotatingFrame` each held one body that converted continuous states between BeamDyn's
blade/root frame and the inertial frame, using only the root motion input (`u%RootMotion`) and
`OtherState%GlbRot`. `BD_InitVars` only tagged a BeamDyn continuous-state variable with the `VF_RotFrame`
registry flag when the input flag `p%RotStates` was true: `Flags = ior(Flags, VF_RotFrame)` was inside
`if (p%RotStates) ...` (base `BeamDyn.f90`, unified-diff context around what is now
`BeamDyn.f90:5996-5998` at the tip). Separately, `WrLinFile_txt_Table`
(`modules/openfast-library/src/FAST_ModGlue.f90`) prints one text row per linearization state/output,
with a row/column index number in the first column. For WM-parameterized BeamDyn rotation states (the
branch flagged `VF_WM_Rot`), the index-printing code at the base wrote the same `RowColIdx` value for all
three rotation-vector components instead of incrementing it, so the three rows for one WM rotation state
showed an identical index (base `FAST_ModGlue.f90:1617-1619`, 3 lines each writing plain `RowColIdx`).

## Approach
- Frame choice is a Fortran `PARAMETER`, not a runtime input: `logical, parameter :: HubRotatingFrame =
  .false.` (`BeamDyn.f90:64`). `BD_ContStateToInertialFrame`, `BD_ContStateToRotatingFrame`, and
  `BD_ContStateDerivToRotatingFrame` each become small dispatchers that call a `...Hub...` routine if
  `HubRotatingFrame` is true, else a `...Root...` routine (`BeamDyn.f90:6180-6184`, `6386-6392`,
  `6594-6600`). With `HubRotatingFrame` hardcoded false, the hub-based path is compiled in but inactive
  unless a developer edits the source and rebuilds; it is not exposed as an input-file option.
- Root-based routines (`BD_ContStateToRootInertialFrame`, `BD_ContStateToRootRotatingFrame`,
  `BD_ContStateDerivToRootRotatingFrame`) are the base commit's original, unchanged bodies, renamed. They
  work in the existing root/blade frame: translational/rotational displacement pass through unchanged, and
  only velocities are corrected for the root's rigid-body motion using `u%RootMotion` and `OtherState%GlbRot`
  (`BeamDyn.f90:6321-6367`, renamed body of the former `BD_ContStateToRotatingFrame`).
- Hub-based routines (`BD_ContStateToHubInertialFrame`, `BD_ContStateToHubRotatingFrame`,
  `BD_ContStateDerivToHubRotatingFrame`, all new) instead reference the hub: they take
  `u%HubMotion%Position/Orientation/TranslationVel/RotationVel(:,1)` and build a quaternion
  `InertialToRotating = quat_compose(HubRotI, p%AzimuthRot)` (`BeamDyn.f90:6222`, `6425`, `6638`) that
  removes shaft tilt and blade azimuth (`p%AzimuthRot`, computed elsewhere in the module at the base) from
  the hub orientation. Node position, orientation, translational and rotational velocity are each
  recomputed relative to the hub through quaternion composition/rotation (`quat_compose`, `quat_rotate_vec`,
  `dcm_to_quat`, `wm_to_quat`), not a simple vector offset.
- `BD_InitVars` sets `Flags = ior(Flags, VF_RotFrame)` unconditionally for the AeroMap/2nd-derivative
  continuous-state variables (`BeamDyn.f90:5996-5998`), removing the `if (p%RotStates)` guard. The
  comment above the line ("if rotating states is true, set flags to rotating states") is unchanged and
  no longer matches the code.
- `FAST_ModGlue.f90` indexing fix: the WM-rotation branch of `WrLinFile_txt_Table` now writes
  `RowColIdx + 0`, `RowColIdx + 1`, `RowColIdx + 2` for the three rotation-vector rows
  (`FAST_ModGlue.f90:1617-1619`), matching the pattern already used one branch above it for the
  orientation/DCM case (`FAST_ModGlue.f90:1603-1605`, unchanged by this commit). This fixes only the
  index number printed in the human-readable `.lin` text table; it does not change the numeric Jacobian
  values written elsewhere in the file.
- The branch sits directly on top of the tight-coupling `dev-tc` line. Past that point it already carries
  `dev-tc`'s separate BStC multi-timeseries change (merge commit at the base), and it inherits the rest of
  `dev-tc`'s tight-coupling content. This section documents only the 2 commits added on top.

## Design decisions
- Keep both root- and hub-based conversions in the source, switched by a compile-time constant, rather
  than adding a new input-file flag. No commit body or in-branch doc states the reason; this keeps the
  change isolated to `BeamDyn.f90` with no registry/input-file changes, at the cost of needing a rebuild
  to switch frames. (reasoning inferred from the code; not stated in a commit message.)
- Always flag BeamDyn continuous states `VF_RotFrame` in `BD_InitVars`, instead of conditioning it on
  `p%RotStates`. This makes the `VarRotFrame` column of the `.lin` text table report BeamDyn states as
  rotating-frame regardless of whether `RotStates` is enabled at run time, which is a visible behavior
  change in the linearization output, not just internal bookkeeping. No commit body documents this
  tradeoff.
- Rejected alternative (visible in code, not stated as a decision): keep the index fix local to the
  WM-rotation branch rather than refactoring `RowColIdx` handling across all branches of
  `WrLinFile_txt_Table`; the minimal 3-line change matches the existing DCM-branch pattern exactly.

## Changes by file
| File | +/- | What changed |
|---|---|---|
| `modules/beamdyn/src/BeamDyn.f90` | +399/-1 | Adds hub-based rotating-state conversion routines; renames root-based bodies; makes `VF_RotFrame` unconditional |
| `modules/openfast-library/src/FAST_ModGlue.f90` | +3/-3 | Fixes row/column index increment for WM-rotation states in the `.lin` text table |

### `modules/beamdyn/src/BeamDyn.f90`
- `HubRotatingFrame` (line 64): module-level `PARAMETER`, `.false.` by default, selects hub- vs. root-based
  conversion at compile time.
- `BD_InitVars` (lines 5996-5998): continuous-state `Flags` now always include `VF_RotFrame`.
- `BD_ContStateToInertialFrame` / `BD_ContStateToRotatingFrame` / `BD_ContStateDerivToRotatingFrame`
  (lines 6180, 6386, 6594): become dispatchers on `HubRotatingFrame`.
- `BD_ContStateToHubInertialFrame`, `BD_ContStateToHubRotatingFrame`,
  `BD_ContStateDerivToHubRotatingFrame` (new, ~lines 6192-6360, 6398-6510, 6606-6700): convert node
  translational/rotational displacement and velocity between the rotating and inertial frames using the
  hub's position, orientation, and velocities plus `p%AzimuthRot`.
- `BD_ContStateToRootInertialFrame`, `BD_ContStateToRootRotatingFrame`,
  `BD_ContStateDerivToRootRotatingFrame` (renamed from the base's un-suffixed routines): unchanged
  root-based logic.
- **Dispatch inconsistency visible in code**: `BD_ContStateToRotatingFrame`'s non-hub branch calls
  `BD_ContStateToRootInertialFrame` (`BeamDyn.f90:6391`), not the newly defined
  `BD_ContStateToRootRotatingFrame` (`BeamDyn.f90:6512`). `BD_ContStateToRootRotatingFrame` has no other
  caller in the file (one match for its name, the definition itself). The parallel derivative dispatcher,
  `BD_ContStateDerivToRotatingFrame`, calls the correctly matching
  `BD_ContStateDerivToRootRotatingFrame` (`BeamDyn.f90:6599`). This asymmetry is a fact about the diff, not
  a tested runtime failure; it needs a maintainer's confirmation of intent.

### `modules/openfast-library/src/FAST_ModGlue.f90`
- `WrLinFile_txt_Table`, `VF_WM_Rot` branch (lines 1617-1619): writes `RowColIdx + 0/+1/+2` for the three
  rotation-vector rows, instead of writing `RowColIdx` three times.

## Interface changes
None to the primary input file or output channels. `HubRotatingFrame` is a source-level `PARAMETER`
(`BeamDyn.f90:64`), not an input-file field; switching it requires editing the source and rebuilding.
The `VarRotFrame` column of the `.lin` linearization text file now reports BeamDyn continuous states as
rotating-frame unconditionally (see Design decisions), a behavior change in that output file's content,
not its format. Backward compatible for all other modules and for non-linearization runs.

## Results
Not recorded. No benchmark numbers or comparison plots are present in the branch or local notes.

## Testing
Not recorded. Neither commit adds or modifies a test file.

## Caveats and open items
- 2026-12-04 fork update: the fork's `tc-bd-rotstates` moved from `f20d71c6a` to `726db36a8`,
  3 commits newly pushed: `96fa5e615` (merge of PR #3, "Multiple prescribed force timeseries files for
  BStC"; this is the previous tip's content being folded back in, not new work), `26dacdb37` (indexing
  fix), and `726db36a8` (root/hub rotating states). Only the last two represent new functional change;
  the merge-base calculation above already accounts for the merge commit.
- A related, differently-named branch exists on the same fork: `tc-bd-rotstates-hubRef`. It is not in
  scope here. A reviewer should check whether it supersedes or duplicates this work.
- A separate, unrelated BeamDyn rotating-states effort is tracked in local auto-memory under
  `bd-linearization-tower-freq` (branch `f/bd-rotstates-framefix`, PR #3400, base `rc-5.0.1`). That work
  fixes a linearization-frame bug in `BD_JacRotFrame`. It is a different branch from a different base and
  should not be confused with `tc-bd-rotstates`.
- Commit authorship is `deslaughter`, differing from the fork owner. This is upstream `dev-tc`
  collaboration content carried onto the fork, not work by the branch author.

## Commits
| SHA | Subject |
|---|---|
| `726db36a8` | Added Root and Hub based rotating states to BD for easier comparisons |
| `26dacdb37` | Fix incorrect state variable indexing in linearization file |

## References
- Local auto-memory: `bd-linearization-tower-freq` note describes a related but distinct BD
  rotating-states linearization fix (PR #3400, branch `f/bd-rotstates-framefix`); see Caveats.
- No in-branch docs reference this feature. No local workspace record found for `tc-bd-rotstates`.

## Glossary
- **BStC** — Blade Structural Control, the blade-mounted StC (structural-control) submodule; referenced only via the inherited `dev-tc` merge commit ("Multiple prescribed force timeseries files for BStC"), not changed by this branch's own 2 commits.
- **DCM** — direction cosine matrix, the rotation-matrix representation used by the `.lin` text table's orientation branch, whose row-index pattern this branch's fix matches.
- **TC** — tight coupling; this branch sits on OpenFAST's `dev-tc` line and only touches BeamDyn's rotating-state handling within it.
- **WM** — Wiener-Milenkovic, the three-parameter rotation representation BeamDyn uses for its rotation states; the branch's indexing fix is in the WM-rotation branch of the `.lin` text table.
