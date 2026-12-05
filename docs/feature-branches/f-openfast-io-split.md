# `f/openfast-io-split`

Topic group: Input and I/O. Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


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

## Background
At the base, `openfast_io/openfast_io/FAST_reader.py` is 3829 lines and
`openfast_io/openfast_io/FAST_writer.py` is 2998 lines (base SHA, `git show
1991c9c4d:openfast_io/openfast_io/FAST_reader.py | wc -l`). Both files hold one method per
module, mixed together, so a change to one module touches a file with every other module
in it.

Three of this branch's five fix commits repair bugs visible at the base:
- MoorDyn's `OUTPUTS` table loop tests `data_line[0][:3] != '---'` where `data_line` is a
  string, so `data_line[0]` is one character and the test is never false
  (`FAST_reader.py:3332` at the base). The loop only stops on a literal `END` line; 31 of
  35 r-test MoorDyn primary files close the section with a dashed line only, so the reader
  reads past the end of the section.
- `readline_filterComments` (`FAST_reader.py:36-48` at the base) strips and checks
  `f.readline()` but never tests for the empty string `f.readline()` returns at true
  end of file, so a truncated file makes the surrounding blank-line-skip loop run forever.
- The WaterKin reader stores the depth-type value as `fst_vt['WaterKin']['current_Z_type']`
  (`FAST_reader.py:3656`, lower-case `type`), but the writer reads
  `fst_vt['WaterKin']['current_Z_Type']` (`FAST_writer.py:2835`, capital `Type`) — a
  `KeyError` on write whenever `CurrentMod = 2`.
- `read_outlist` (`FAST_reader.py:299-313` at the base) skips blank lines with
  `while data.strip() == '': data = f.readline()`, which never terminates if the file ends
  before an `END` line.

These four code paths carry forward into the per-module split unchanged in behaviour (the
move commits are move-only); the fix commits correct them after the move.

## Approach
- Move-only split: reader and writer method bodies move into `openfast_io/io/<module>.py`
  (one file per OpenFAST module, e.g. `elastodyn.py`, `hydrodyn.py`, `moordyn.py`), with new
  `parsing.py` for shared line-parsing helpers. `InputReader_OpenFAST` and
  `InputWriter_OpenFAST` keep every original method name and signature and delegate to the
  moved functions (`d110def19`).
- Two-stage move: `222d06519` first binds `self.fst_vt` and path attributes to local names
  inside each method (no behaviour change). `d110def19` then moves the bodies out with one
  indent level removed, so the diff is close to a pure move (commit message, `d110def19`).
- Moved functions take `fst_vt` as their first positional argument, followed by the
  original positional arguments, with the needed path attributes (`FAST_directory`,
  `path2dll`, `FAST_InputFile`, `FAST_runDirectory`, `FAST_namingOut`) passed
  keyword-only. For example, at the tip, `InputReader_OpenFAST.read_ElastoDyn` is
  `return openfast_io.io.elastodyn.read_ElastoDyn(self.fst_vt, ed_file,
  FAST_directory=self.FAST_directory)` (`FAST_reader.py:97-98`), and the moved function
  signature is `def read_ElastoDyn(fst_vt, ed_file, *, FAST_directory):`
  (`io/elastodyn.py:26`).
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

## Design decisions
- **Move before fix.** The split (`222d06519`, `d110def19`) carries no behaviour change, so
  a reviewer can diff it with `--color-moved` and see only the move; the five bug fixes come
  after, each isolated in its own commit with its own test. Rejected alternative: fixing
  bugs while moving code, which would make the move diff not a pure move
  (`d110def19` commit message, review hint).
- **Bind to locals before moving, in a separate commit.** `222d06519` removes every
  `self.` prefix on `fst_vt` and the path attributes first, as a mechanical,
  easy-to-review diff; `d110def19` then moves bodies whose only remaining edits are the
  `def` line and calls between moved functions. This keeps the big move commit close to a
  pure text move (`222d06519`, `d110def19` commit messages).
- **Keyword-only path arguments, not an object.** Moved functions take `fst_vt` positionally
  and the path attributes they need as keyword-only arguments, rather than passing the
  `InputReader_OpenFAST`/`InputWriter_OpenFAST` instance through. This keeps the per-module
  functions free of any dependency on the class, at the cost of calls between moved
  functions no longer going through `self` (see subclass caveat below).
- **No functional rewrite.** This branch supersedes PR #3384, which a review found
  "over-built and under-verified" (local notes). The two branches share no recent commit
  history (merge-base 371 commits back, near `upstream/main`): this is a from-scratch
  restart on the move-then-fix plan, not a rebase of #3384's design.
- **Module-driver (standalone) inputs deferred.** Ten drivers were already ported to the
  `openfast_io_arch` branch; this branch does not carry that work, to keep its own diff to
  the split plus the five independent fixes (`docs/openfast-io-split-PR_DESCRIPTION.md`).

## Changes by file

| File | +/- | What changed |
|---|---|---|
| `openfast_io/openfast_io/FAST_reader.py` | -3615 lines (net) | Method bodies replaced by one-line delegations to `io/*.py` functions; imports of the new `io` and `parsing` modules added. |
| `openfast_io/openfast_io/FAST_writer.py` | -2775 lines (net) | Same pattern for the writer side; `write_MainInput` returns `FAST_InputFileOut` from the moved function. |
| `openfast_io/openfast_io/io/__init__.py` | +19 | New package marker (license header only; no logic). |
| `openfast_io/openfast_io/io/elastodyn.py` | +644 | `read_ElastoDyn`, `read_ElastoDynBlade`, `read_ElastoDynTower`, and their writer counterparts. |
| `openfast_io/openfast_io/io/aerodyn.py` | +914 | AeroDyn primary, blade, polar, coordinate and OLAF read/write functions. |
| `openfast_io/openfast_io/io/hydrodyn.py` | +922 | HydroDyn read/write, including the member-table parsing fixed by `9420f0247`. |
| `openfast_io/openfast_io/io/moordyn.py` | +651 | MoorDyn, WaterKin, NonLinearEA read/write; the `2c916c0bc`, `9420f0247` and `bb75055db` fixes land here. |
| `openfast_io/openfast_io/io/servodyn.py` | +694 | ServoDyn, StC, DISCON, speed-torque read/write; carries the `ROSCO_READ`/`ROSCO_WRITE` optional-import flags. |
| `openfast_io/openfast_io/io/subdyn.py` | +650 | SubDyn read/write. |
| `openfast_io/openfast_io/io/extptfm.py` | +504 | ExtPtfm, superelement, connection and forcing read/write; the `6ee0a8da0` EOF fix lands here. |
| `openfast_io/openfast_io/io/beamdyn.py` | +280 | BeamDyn primary and blade read/write. |
| `openfast_io/openfast_io/io/seastate.py` | +242 | SeaState read/write. |
| `openfast_io/openfast_io/io/inflowwind.py` | +208 | InflowWind read/write. |
| `openfast_io/openfast_io/io/fst.py` | +264 | Main `.fst` input read/write; the `9420f0247` `LinTimes` fix lands here. |
| `openfast_io/openfast_io/io/map.py` | +170 | MAP read/write. |
| `openfast_io/openfast_io/io/outlist.py` | +158 | `read_outlist`, `read_outlist_freeForm`, `get_outlist`; the `6ee0a8da0` EOF fix lands here. |
| `openfast_io/openfast_io/io/aerodisk.py` | +133 | AeroDisk read/write. |
| `openfast_io/openfast_io/io/simple_elastodyn.py` | +128 | SimpleElastoDyn read/write. |
| `openfast_io/openfast_io/parsing.py` | +290 | Shared helpers: `readline_filterComments`, `readline_skipBlank` (new), `read_array`, `bool_read`, `float_read`, `int_read`, `quoted_read`, `fix_path`, `auto_format`, `float_default_out`, `int_default_out`, `get_dict`. |
| `openfast_io/openfast_io/tests/*` (6 new test files, 11 new fixtures) | +1427 | See Testing. |
| `openfast_io/pyproject.toml` | +1 | Declares `pyyaml` as a dependency (`516e42de1`). |

### `openfast_io/openfast_io/io/__init__.py` and module layout
The package has no shared base class or registry; `FAST_reader.py` and `FAST_writer.py`
import each `io.<module>` submodule directly (`FAST_reader.py:38-52`,
`FAST_writer.py:34-48`) and call its functions by name. `io/outlist.py` is imported by
several other `io/*.py` files directly (e.g. `io/elastodyn.py:21`) for `get_outlist` and
`read_outlist`, not through the class.

### `openfast_io/openfast_io/parsing.py`
`readline_filterComments(f)` now returns `''` at true end of file instead of looping
forever, documented in its docstring: "Returns `''` at end of file" (`parsing.py:27-42` at
the tip). The new `readline_skipBlank(f)` (`parsing.py:49-65` at the tip) returns the next
non-blank line without filtering comment lines, used immediately before a section
separator read so a stray blank line is not mistaken for the separator (docstring,
`parsing.py`).

### `openfast_io/openfast_io/io/servodyn.py`
Carries two independent optional-import flags, `ROSCO_READ` (guards the imports
`FAST_reader.py` used) and `ROSCO_WRITE` (guards the import `FAST_writer.py` used).
`FAST_reader.ROSCO` and `FAST_writer.ROSCO` alias these flags, and the ROSCO names
(`read_DISCON`, `load_from_txt`, `ROSCO_turbine`) are only re-exported from
`FAST_reader.py`/`FAST_writer.py` when the import under the matching flag succeeded
(`FAST_reader.py:31-37`, commit message `d110def19`), so the package still imports when
`rosco` is absent or only partly installed.

## Interface changes
- **Public classes unchanged.** `InputReader_OpenFAST` and `InputWriter_OpenFAST` keep
  every method name and signature; `execute`, `update` and `update_outlist` are unchanged
  (`d110def19` commit message). Every name importable from `FAST_reader`/`FAST_writer`
  before this branch stays importable from there.
- **New import paths, additive only.** `openfast_io.io.<module>` and `openfast_io.parsing`
  are new modules; nothing is removed from `openfast_io.FAST_reader` or
  `openfast_io.FAST_writer`'s public surface.
- **One documented behaviour change for subclasses:** a subclass override of a method one
  moved function calls internally (for example `read_ElastoDynBlade`, called from
  `read_ElastoDyn`) is no longer reached by that internal call, because the call is now a
  plain function call to `openfast_io.io.elastodyn.read_ElastoDynBlade`, not
  `self.read_ElastoDynBlade`. Calls made directly from `execute` still go through `self`
  and still dispatch to a subclass override (`d110def19` commit message).
- **File-format changes (bug fixes, not schema changes):** `WaterKin` `CurrentMod=1`
  table rows now end with a newline on write, so a file written by this branch can be
  read back by this branch (it could not, before `bb75055db`). A missing `END` line in an
  `OutList` or `ExtPtfm` superelement block now raises a "Premature EOF" error instead of
  hanging (`6ee0a8da0`).
- **New dependency:** `pyyaml`, added to `openfast_io/pyproject.toml` (`516e42de1`); it was
  already imported by `FileTools.py` but undeclared.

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
- `bb75055db` adds `tests/test_roundtrip_waterkin.py` (3 tests): `test_waterkin_roundtrip`,
  `test_waterkin_current_z_type_key_matches_between_reader_and_writer`,
  `test_waterkin_currentmod1_roundtrip`, using fixtures `WaterKin.dat` and
  `WaterKin_CurrentMod1.dat`.
- `2c916c0bc` adds `tests/test_moordyn_eof.py` (5 tests, each run in a subprocess with a
  timeout so a regression fails instead of hanging the test run):
  `test_moordyn_truncated_outputs_section_raises_instead_of_hanging`,
  `test_moordyn_outputs_section_terminated_only_by_dashes_reads_correctly`,
  `test_moordyn_normal_glue_code_file_still_reads_correctly`,
  `test_read_nonlinear_ea_ends_at_eof_without_error`,
  `test_aerodyn_polar_truncated_mid_table_raises_instead_of_hanging`.
- `9420f0247` adds `tests/test_corpus_fixes.py` (5 tests) against five new fixtures
  (`hydrodyn_zero_joints_blankline.dat`, `moordyn_seastate_rods.dat`,
  `fst_main_lintimes_overcounted.fst`, plus two more):
  `test_hydrodyn_zero_count_list_followed_by_blank_line`,
  `test_moordyn_waterkin_seastate_sentinel_not_opened_as_file`,
  `test_moordyn_rod_id_is_int_and_write_roundtrips`,
  `test_fst_lintimes_overcounted_does_not_absorb_comment_text`,
  `test_fst_lintimes_zero_count_placeholder_still_truncates_to_empty`.
- `6ee0a8da0` adds `tests/test_eof_outlist_extptfm.py` (7 tests, subprocess + timeout, same
  pattern as the MoorDyn EOF tests):
  `test_read_outlist_freeform_no_end_trailing_blank_raises_instead_of_hanging`,
  `test_read_outlist_freeform_no_end_immediate_eof_raises_instead_of_hanging`,
  `test_read_outlist_freeform_with_end_reads_correctly`,
  `test_read_outlist_no_end_raises_instead_of_hanging`,
  `test_read_outlist_with_end_reads_correctly`,
  `test_read_extptfm_truncated_after_outlist_header_raises_instead_of_hanging`,
  `test_read_extptfm_normal_file_still_reads_correctly`.
- `516e42de1` adds `tests/test_dlls_exist_build_dir.py` (2 tests):
  `test_dlls_exist_honours_build_dir_override_and_passes`,
  `test_dlls_exist_missing_dll_fails_cleanly_not_via_sys_exit` — DISCON-DLL-present and
  DISCON-DLL-missing cases for `test_DLLs_exist` (commit message).
- Total new test functions across the five fix commits: 22, matching the Results count.
- Platform: not recorded in the branch; the PR description does not state OS. Command not
  recorded — no `pytest` invocation string is given in the branch or the PR description.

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
- Calls between moved functions no longer go through `self`; any downstream code that relies
  on overriding a nested reader/writer method (not just the top-level one called from
  `execute`) needs to call the replacement function directly, or the override will be
  silently skipped.

## Commits
| SHA | Subject | What it does |
|---|---|---|
| `222d06519` | openfast_io: bind fst_vt and path attributes to locals in reader/writer methods | No-behaviour-change prep: removes `self.` in front of `fst_vt` and path attributes inside each method body. |
| `d110def19` | openfast_io: move reader/writer method bodies into per-module files | Moves method bodies into `io/<module>.py`; class methods become one-line delegations. |
| `bb75055db` | openfast_io: fix WaterKin read/write round trip | Fixes `current_Z_type`/`current_Z_Type` key mismatch and a missing newline on `CurrentMod=1` table rows; adds 3 tests. |
| `2c916c0bc` | openfast_io: stop MoorDyn, NonLinearEA and polar readers hanging at end of file | Fixes the never-false string-slice test and `readline_filterComments`'s missing EOF check; adds 5 tests. |
| `9420f0247` | openfast_io: fix read/write failures found by the r-test glue-code decks | Fixes `LinTimes` over-read, a HydroDyn blank-line-as-separator bug, and MoorDyn `WaterKin=SEASTATE`/`Rod_ID` type bugs; adds 5 tests. |
| `6ee0a8da0` | openfast_io: stop OutList and ExtPtfm readers hanging at end of file | Replaces the never-terminating blank-line skip with `parsing.readline_skipBlank`; raises "Premature EOF" on a missing `END`; adds 7 tests. |
| `516e42de1` | openfast_io: declare pyyaml, and make test_DLLs_exist honour --build_dir | Declares the `pyyaml` dependency; fixes `test_DLLs_exist`'s `--build_dir` handling and `sys.exit`/`pytest.fail` bug; adds 2 tests. |

## References
- In-branch: `docs/openfast-io-split-PR_DESCRIPTION.md`
- Local review docs: `docs/openfast-io-split-review-guide-2026-11-25.html`, `docs/openfast-io-split-review-aid-2026-11-20.html`
- Related PR: #3384 on `OpenFAST/openfast`, head branch `openfast_io_arch`. This branch's
  stated purpose is to supersede it (`docs/openfast-io-split-PR_DESCRIPTION.md`); the two
  branches do not share recent commit history.

## Glossary
- **DISCON** — the generic controller dynamic-link library interface that ServoDyn calls to run an external turbine controller.
- **EOF** — end of file; several reader bugs fixed by this branch hung instead of stopping there.
- **OLAF** — AeroDyn's free-vortex-wake aerodynamics model; `io/aerodyn.py` carries its read/write functions.
- **ROSCO** — Reference Open-Source Controller, an optional external controller that `FAST_reader.py`/`FAST_writer.py` import only when it is installed.
- **UAMod** — UnsteadyAero's model-selection input (see `UA_Mod` in the shared glossary); the "Fake5MW" test decks need a per-`UAMod` polar field list that `openfast_io` does not yet have.
