# `f/openfast-io-split`

Topic group: Input and I/O. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:f/openfast-io-split` |
| Tip SHA | `516e42de1b9ac1424e1473486888c3e832edeaca` |
| Base | `1991c9c4dc7be2f01337bf8424e01b5b922fb94e` (`upstream/dev` merge-base, 2026-11-18; also an ancestor of `upstream/rc-5.0.1`, 17 commits behind that branch's tip) |
| Commits on top of base | 7 |
| Last commit | 2026-11-25 |
| Files changed | 38 files changed, 8644 insertions(+), 6269 deletions(-) |
| Related PR / issue | None opened for this branch. It supersedes draft PR #3384 (source: in-branch `docs/openfast-io-split-PR_DESCRIPTION.md`: "Supersedes #3384"). Branch history shows no shared recent ancestor with PR #3384's head (`openfast_io_arch`): their merge-base is 371 commits back, near `upstream/main`, so this is a from-scratch restart, not a rebase of #3384. |
| Status | Ready for review — one PR, not yet opened |

## Goal
`openfast_io`'s `FAST_reader.py` and `FAST_writer.py` held every OpenFAST module's read and
write code in two large files. This branch splits that code into one file per module. It
also fixes bugs, found along the way, that hung or broke reads and writes on real r-test
decks. It replaces an earlier, more invasive rewrite (PR #3384) that a review found
"over-built and under-verified" (local notes; not a git-sourced fact).

## Approach
- Move-only split: reader and writer method bodies move into `openfast_io/io/<module>.py`
  (one file per OpenFAST module, e.g. `elastodyn.py`, `hydrodyn.py`, `moordyn.py`), with new
  `parsing.py` for shared line-parsing helpers. `InputReader_OpenFAST` and
  `InputWriter_OpenFAST` keep every original method name and signature and delegate to the
  moved functions (`d110def19`).
- Two-stage move: `222d06519` first binds `self.fst_vt` and path attributes to local names
  inside each method (no behaviour change). `d110def19` then moves the bodies out with one
  indent level removed, so the diff is close to a pure move (commit message, `d110def19`).
- One documented API change: a subclass override of a nested reader/writer (e.g.
  `read_ElastoDynBlade`) is no longer called by its parent method, because calls between
  moved functions no longer go through `self`. Calls from `execute` are unaffected
  (`d110def19` commit message).
- Five follow-on bug-fix commits, each with a regression test built from an r-test fixture:
  - `bb75055db` — WaterKin round trip: a reader/writer key mismatch (`current_Z_type` vs
    `current_Z_Type`) and a missing newline after each `CurrentMod=1` table row.
  - `2c916c0bc` — MoorDyn/NonLinearEA/AeroDyn-polar readers hung at end of file: a string
    slice comparison that was never false, and `readline_filterComments` that never
    returned at EOF.
  - `9420f0247` — three r-test glue-code decks fixed: `LinTimes` array over-read into
    comment text, a blank line misread as a HydroDyn section separator, and MoorDyn
    `WaterKin=SEASTATE` / `Rod_ID` type bugs.
  - `6ee0a8da0` — OutList and ExtPtfm readers hung at missing `END`; now raise "Premature
    EOF", matching OpenFAST's own `NWTC_IO` behaviour.
  - `516e42de1` — declares `pyyaml` as a dependency (it was imported but undeclared) and
    fixes `test_DLLs_exist` to honour `--build_dir` and fail via `pytest.fail` instead of
    `sys.exit(1)`.
- Module-driver (standalone) input files are explicitly deferred to a separate follow-up PR
  (`docs/openfast-io-split-PR_DESCRIPTION.md`).

## Results
From the in-branch PR description (`docs/openfast-io-split-PR_DESCRIPTION.md`):
- 77 r-test glue-code decks (r-test pinned at the commit `rc-5.0.1` references): read/write
  output identical to `rc-5.0.1`, except the 3 decks the fix commits intentionally change.
- API signatures: 0 differences from the pre-split classes.
- pytest: 37 pass / 6 fail — the same pass/fail split as `rc-5.0.1`. The 6 failures are
  environment issues, and the last commit (`516e42de1`) fixes one of them
  (`test_DLLs_exist`).
- 22 new unit tests added, none needing an OpenFAST binary.

## Testing
- Move commit (`d110def19`) checked against the unmodified package on 77 r-test glue-code
  decks: `fst_vt` dictionaries, written files (byte for byte), and `FAST_InputFileOut` are
  identical. Decks that already failed to read/write fail identically (commit message).
- Each of the five fix commits ships a regression test that fails before the fix and passes
  after it, built from an r-test or hand-built fixture (commit messages for `bb75055db`,
  `2c916c0bc`, `9420f0247`, `6ee0a8da0`).
- `516e42de1` adds a test that checks both the DISCON-DLL-present and DISCON-DLL-missing
  cases for `test_DLLs_exist` (commit message).
- Platform: not recorded in the branch; the PR description does not state OS.

## Caveats and open items
- Not fixed, by design (`9420f0247` commit message and PR description): multi-rotor decks
  (`NRotors > 1`, not supported by `openfast_io`); two "Fake5MW" decks whose UA polar format
  needs a per-`UAMod` field list; no AeroMap mode in `openfast_io`; one r-test deck
  (`5MW_OC3Mnpl_Sld_REDWIN`) is missing a required ElastoDyn line, called out as a fault in
  the r-test deck, not in this branch.
- Standalone module-driver input files (10 drivers, ported separately to branch
  `openfast_io_arch`) are deferred to a follow-up PR; this branch adds no driver support.
- Related branch `oak/openfast-io-dev-773725f` exists on the fork remote. It is not described
  by any commit message or doc read for this task — "Not recorded" on its relationship to
  this branch.
- The PR description checklist includes an open box, "r-test branch merging required"
  (`docs/openfast-io-split-PR_DESCRIPTION.md`). An r-test-side companion may still be needed;
  this is not resolved in this branch's commits.

## Commits
| SHA | Subject |
|---|---|
| `222d06519` | openfast_io: bind fst_vt and path attributes to locals in reader/writer methods |
| `d110def19` | openfast_io: move reader/writer method bodies into per-module files |
| `bb75055db` | openfast_io: fix WaterKin read/write round trip |
| `2c916c0bc` | openfast_io: stop MoorDyn, NonLinearEA and polar readers hanging at end of file |
| `9420f0247` | openfast_io: fix read/write failures found by the r-test glue-code decks |
| `6ee0a8da0` | openfast_io: stop OutList and ExtPtfm readers hanging at end of file |
| `516e42de1` | openfast_io: declare pyyaml, and make test_DLLs_exist honour --build_dir |

## References
- In-branch: `docs/openfast-io-split-PR_DESCRIPTION.md`
- Local review docs: `docs/openfast-io-split-review-guide-2026-11-25.html`, `docs/openfast-io-split-review-aid-2026-11-20.html`
- Related PR: #3384 on `OpenFAST/openfast`, head branch `openfast_io_arch`. This branch's
  stated purpose is to supersede it (`docs/openfast-io-split-PR_DESCRIPTION.md`); the two
  branches do not share recent commit history.
