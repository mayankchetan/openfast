# `f/subdyn-buckling`

Topic group: SubDyn. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/subdyn-buckling` |
| Tip SHA | `96b6143f1723fd9a973c0da04a5cda0315dccd1c` |
| Base | `12fa3fc671502a40f1071d323c4dbfb522e29b3f` (`origin/dev` merge-base, 2026-11-06) |
| Commits on top of base | 8 |
| Last commit | 2026-11-11 |
| Files changed | 20 files changed, 1722 insertions(+), 25 deletions(-) (`modules/subdyn/src/`, `modules/subdyn/tests/`, `openfast_io/`, `docs/source/user/subdyn/`, `reg_tests/`) |
| Related PR / issue | None |
| Status | Rebased and re-verified 2026-11-11; ready for sign-off; not yet opened as a PR |

## Goal
SubDyn has no check for member buckling under axial compression. This branch
adds an optional Euler buckling check: per-member capacity at init, a
per-call utilization ratio, warning/stop latches, and output channels, so a
SubDyn user can screen for member buckling without a separate tool.

## Approach
- New module `modules/subdyn/src/SD_Buckling.f90`: pure `NWTC_Library`-only
  kernels for Euler capacity, model dispatch, weak-axis `EI` minimum, element
  axial force, member utilization, and the accepted-state warning latch
  (`b160dcd30`).
- Four new optional input lines (`BuckModel`, `BuckWarnU`, `BuckStopU`,
  `BuckK`) are keyword-sniffed after `OutAll`, like the existing `OutCBModes`
  pattern, so decks without the lines are unaffected (`3103d6848`).
- `SD_BuckInit` builds one table row per member (element range, MemberID,
  Pcr) from FE element properties at init. Members containing any non-beam
  element (rigid link, cable, spring) are excluded (`Pcr = 0`) (`c360b3b82`).
- `SD_BuckCalc` computes element axial force and member utilization
  `U = P/Pcr` on every `CalcOutput` call when `BuckModel > 0`. It adds
  `BuckUMax`, `BuckUMem`, and per-member-output `M<a>BuckU` channels, sized
  by `NumBuckOuts` (0 when the check is off) (`3ed0a4fe8`).
- Warnings (once per member) and an optional fatal stop are evaluated one
  step late, from the last *accepted* time sample, via `SD_BuckLatch`. Calls
  from the Jacobian routines are excluded via `m%InPerturb`, so
  linearization perturbations don't trigger the latch (`97633f175`).
- `openfast_io` (`FAST_reader.py`, `FAST_writer.py`) reads/writes the four
  optional lines, sniffing `BUCKMODEL` after `OutAll`, round-tripping decks
  without the lines unchanged (`5c9f1f43a`).
- Documentation added across `docs/source/user/subdyn/{input_files,
  output_files,theory,appendixD}.rst` and `docs/source/user/api_change.rst`
  (`2877f5956`).
- Final-review fixes (tip, `96b6143f1`): native `.SD.out` opens only when
  `NumOuts > 0` or Buck columns exist (restores base suppression when only
  `OutAll` is set); `SD_BuckLatch` treats a call that goes back in time as
  non-accepted, same as a perturbed call; the `BuckModel` sniff skips blank
  records; `openfast_io` drops stale buckling keys from decks that have no
  buckling lines.

## Results
- Not recorded as physics/numeric results in the commit messages. This is a
  mechanism/screening check (utilization ratio), not a new physics solve.

## Testing
- Local notes (subdyn-buckling-pr1.md) record: rebased onto dev `12fa3fc67`
  and re-verified 2026-11-11, "all gates re-run green vs new
  `data/baseline-12fa3fc67/` (compare_exact 34/34)", and a Codex (`gpt-6-astra`)
  final review with findings addressed. These are local-notes claims about
  a run outside this git repo (a separate evidence/data tree), not
  independently verifiable from the commit history alone.
- In-repo analytic unit tests: `modules/subdyn/tests/subdyn_utest.F90`
  (+33 lines) and a new `modules/subdyn/tests/test_SD_Buckling.F90`
  (544 lines) added by `b160dcd30`. They cover closed-form Euler capacity,
  scaling, kinematic limits, the latch sequence, and agreement with
  `ElemK_Beam` (source: commit message).
- A new regression case is referenced by commit `3ed0a4fe8` ("Adds the
  SD_BuckEulerColumn regression case") via an `r-test` submodule bump. The
  `reg_tests/r-test` pointer in this branch moved from `dfb039d20` to
  `1aa404870` (confirmed: `git diff 12fa3fc67 f/subdyn-buckling --
  reg_tests/r-test`). The r-test branch's own commits are not inspectable
  from this clone.
- No test platform (OS/compiler) is recorded in any commit message.

## Caveats and open items
- Local notes record two pre-existing bugs found but left unfixed, by
  direction of the branch author: checkpoint restore does not reopen
  SubDyn's native `.SD.out` under `-VTKLin` with `OutSwtch` 1/3; and
  base-channel `SDWrOutput`/`LastOutTime` buffering on non-accepted calls.
  Neither fix is visible in this branch's diff; both are left for later by
  design.
- Local notes record one residual: a mode-shape operating point exactly at
  the last accepted time can change the stored `Buck` `UAcc` only.
- A global (eigen-)buckling follow-on (PR 2, once-factored stiffness matrix
  with warm-started subspace iteration) was discussed. The branch author
  directed that it not be built. This is discussion only; no code for it
  exists in this branch.
- `f/subdyn-buckling-pre-rebase-20261111` (tip `6bb6f6bc2`) is the pre-rebase
  backup of this same 3-commit-deep final-review tip. Its merge-base with
  `f/subdyn-buckling` is `773725f71` (an earlier `dev` tip than the current
  base `12fa3fc67`), confirming it was rebased forward.
- The fork also has an older branch `f/subdyn-global-buckling` at `d99ea7c6e`.
  It is not present in this clone, so its content and relationship to
  `f/subdyn-buckling` could not be inspected here. Treat it as a distinct,
  unreviewed branch.
- This local clone's `origin` remote tracks only `OpenFAST/openfast`, not a
  personal fork. The branch was pushed to the fork by URL on 2026-12-04.
- No docs/plans/test-log files beyond the tracked `docs/source/user/subdyn/`
  files were found under this repo's buckling worktree (same branch checked
  out, no extra untracked material).

## Commits
| SHA | Subject |
|---|---|
| `3103d6848` | SD: optional buckling-check input lines (BuckModel, BuckWarnU, BuckStopU, BuckK) |
| `b160dcd30` | SD: add SD_Buckling kernel module and subdyn_utest analytic tests |
| `c360b3b82` | SD: per-member buckling table and capacity at init (SD_BuckInit) |
| `3ed0a4fe8` | SD: buckling utilization per call and Buck output channels |
| `97633f175` | SD: buckling warning/stop latch on accepted states, perturbation guard |
| `5c9f1f43a` | openfast_io: read/write optional SubDyn buckling-check lines |
| `2877f5956` | docs: SubDyn member buckling check (input, outputs, theory, API change) |
| `96b6143f1` | SD buckling: final-review fixes (default-off file, non-accepted calls, parsing, docs) |

## References
- `docs/source/user/subdyn/input_files.rst`, `output_files.rst`, `theory.rst`,
  `appendixD.rst`, `docs/source/user/api_change.rst` (in branch)
- Related branch: `f/subdyn-buckling-pre-rebase-20261111` (pre-rebase backup)
- Related branch: `f/subdyn-global-buckling` (older, separate fork branch —
  not inspected, see Caveats)
- `reg_tests/r-test` submodule bump to `1aa404870` (new SD_BuckEulerColumn case)
