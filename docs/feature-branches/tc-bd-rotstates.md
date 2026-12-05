# `tc-bd-rotstates`

Topic group: Tight coupling (2025). Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- `modules/beamdyn/src/BeamDyn.f90` (commit `726db36a8`, +399/-1): adds the root- and hub-based rotating
  state computation described in the commit title, "for easier comparisons."
- `modules/openfast-library/src/FAST_ModGlue.f90` (commit `26dacdb37`, +3/-3): fixes incorrect state
  variable indexing in the linearization file, found as a prerequisite/side-effect of the BD state work.
- The branch sits directly on top of the tight-coupling `dev-tc` line. Past that point it already carries
  `dev-tc`'s separate BStC multi-timeseries change (merge commit at the base), and it inherits the rest of
  `dev-tc`'s tight-coupling content. This section documents only the 2 commits added on top.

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
