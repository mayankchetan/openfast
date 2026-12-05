# `postCommands`

Topic group: Tight coupling (2025). Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); shared short codes are in its [glossary](README.md#glossary); file-specific codes are at the end of this file.


| Field | Value |
|---|---|
| Fork branch | `mayankchetan/openfast:postCommands` |
| Tip SHA | `69d33f190f2b5a420ad7968eba2f81d4ae9b196c` |
| Base | `c3183caa15f957a189368431abce4cdae0ad8c97` (merge-base with both `origin/dev-tc` and `origin/dev`, identical commit, 2025-07-10) |
| Commits on top of base | 1 |
| Last commit | 2025-08-07 |
| Files changed | 7 files changed, 151 insertions(+) |
| Related PR / issue | None |
| Status | Draft — single-commit addition, not yet opened as a PR |

## Goal
A simulation run has no way to notify an external process when it finishes. This branch adds a
post-completion hook so a run can call a user-supplied command on success or failure. It helps users
chain jobs or trigger notifications without wrapping OpenFAST in a shell script.

## Background
At the base commit, `FAST_ReadPrimaryFile` (`modules/openfast-library/src/FAST_Subs.f90`) ends its
read sequence with the VTK-output block: `VTK_Type`, `VTK_fields`, `VTK_fps`, with `VTK_fps` the last
field read before `call cleanup(); RETURN` (base `FAST_Subs.f90:3330-3344`). The primary input file has
no field after that, and the run loop has no exit-time hook: `ExitThisProgram_T`
(`modules/openfast-library/src/FAST_Subs.f90`) calls `ProgAbort` or prints a message and stops, with no
call to any external command on either path. There is no notification mechanism for job chaining or
monitoring.

## Approach
- Adds `PostHookType` to `modules/nwtc-library/src/NWTC_Library_Types.f90:120-125`: a `HasPostHooks` flag
  plus `SuccessHook` and `FailureHook` command strings (each `CHARACTER(1024)`), with copy/pack/unpack
  routines generated through the registry (`Registry_NWTC_Library.txt:42-44`,
  `Registry_NWTC_Library_base.txt:42-44`).
- Adds `ExecutePostCompletionHook` to `modules/nwtc-library/src/NWTC_IO.f90:4417-4456`. Given the
  `PostHookType` data and a success/failure flag, it: returns immediately if `HasPostHooks` is false;
  otherwise picks `SuccessHook` or `FailureHook`; returns if the picked string is blank; else prints
  "Executing post-completion hook: ..." and runs the string with the Fortran `SYSTEM` intrinsic, capturing
  its exit status. A non-zero exit status is reported back as `ErrID_Warn`, not a fatal error.
- Wires the new type into `modules/openfast-library/src/FAST_Registry.txt` and
  `modules/openfast-library/src/FAST_Types.f90`, and calls the hook from
  `modules/openfast-library/src/FAST_Subs.f90` (the single commit touches all seven files together).
- Data flow: `p%PostHooks` (type `PostHookType`, field of `FAST_ParameterType`) is populated once, when
  `FAST_ReadPrimaryFile` parses the primary input file. `ExitThisProgram_T` reads `Turbine%p_FAST%PostHooks`
  at exit time and passes it, read-only, to `ExecutePostCompletionHook`; the hook never changes simulation
  state.

## Design decisions
- Read the two new fields as plain optional trailing lines, not through a keyword/namelist check:
  `ReadStr` (`modules/nwtc-library/src/NWTC_IO.f90:6524-6559`, unchanged by this commit) reads the next raw
  line into the variable with `READ (UnIn,'(A)',IOSTAT=IOS)`; it never compares the line's text against the
  `"PostSuccessCmd"` name passed in for `VarName` — that argument is used only for echo output and error
  messages. So any extra text placed after the VTK block, with or without a `PostSuccessCmd` label, is read
  into `SuccessHook`. This keeps the change backward compatible (existing decks with no trailing text are
  unaffected) at the cost of not validating that the line is actually a hook command (see Caveats).
  (reasoning inferred from the read code; no commit body or in-branch doc states the rationale.)
- Treat a short/missing read as "no hook configured" rather than a fatal error:
  `FAST_Subs.f90:3353-3360` checks `ErrStat2 == ErrID_None` after each `ReadStr` call before trying the
  next one, and never forwards `ErrStat2`/`ErrMsg2` to the subroutine's own `ErrStat`/`ErrMsg`. Since
  `CheckIOS` (`modules/nwtc-library/src/NWTC_IO.f90:1330-1400`, unchanged) returns `ErrID_Fatal` on
  end-of-file, this design relies on EOF being the only realistic failure mode for a `CHARACTER` read.
- Use the `SYSTEM` intrinsic rather than a portable process-spawn routine already in the NWTC library: no
  alternative is discussed in the commit body (none recorded) or local notes.

## Changes by file
| File | +/- | What changed |
|---|---|---|
| `modules/nwtc-library/src/NWTC_IO.f90` | +47 | Adds `ExecutePostCompletionHook` subroutine |
| `modules/nwtc-library/src/NWTC_Library_Types.f90` | +51 | Adds `PostHookType` and its Copy/Destroy/Pack/Unpack routines |
| `modules/nwtc-library/src/Registry_NWTC_Library.txt` | +4 | Registry entry defining `PostHookType` |
| `modules/nwtc-library/src/Registry_NWTC_Library_base.txt` | +4 | Same registry entry, base-variant file |
| `modules/openfast-library/src/FAST_Registry.txt` | +3 | Adds `PostHooks` field (type `PostHookType`) to `FAST_ParameterType` |
| `modules/openfast-library/src/FAST_Subs.f90` | +34 | Reads `PostSuccessCmd`/`PostFailureCmd`; calls the hook from `ExitThisProgram_T` |
| `modules/openfast-library/src/FAST_Types.f90` | +8 | Generated `PostHooks` field and its copy/pack/unpack calls in `FAST_ParameterType` |

### `modules/nwtc-library/src/NWTC_IO.f90`
`ExecutePostCompletionHook(PostHooks, IsSuccess, ErrStat, ErrMsg)` (lines 4417-4456): no-op if
`PostHooks%HasPostHooks` is false or the selected command string is blank; otherwise echoes the command to
the screen and runs it with `CALL SYSTEM( TRIM(Hook), stat )`, mapping a non-zero `stat` to `ErrID_Warn`.

### `modules/openfast-library/src/FAST_Subs.f90`
- `FAST_ReadPrimaryFile` (lines 3346-3379): initializes `p%PostHooks` to "no hooks", then calls `ReadStr`
  for `PostSuccessCmd`; if that succeeds, calls `ReadStr` for `PostFailureCmd`. Sets `HasPostHooks = .TRUE.`
  if either string is non-blank, and echoes both strings to the echo file (`UnEc`) when enabled.
- `ExitThisProgram_T` (lines 6857, 6878): calls `ExecutePostCompletionHook` twice — once on the
  `StopTheProgram` abort path right before `ProgAbort`, and once unconditionally later in the same
  subroutine, after the summary file is closed. `IsSuccess` is passed as `(ErrorLevel < AbortErrLev)`.

## Interface changes
| Field | File (primary input) | Type | Default | Allowed values |
|---|---|---|---|---|
| `PostSuccessCmd` | trailing line after the VTK-output block | `CHARACTER(1024)` string | blank (no hook) | any OS command string |
| `PostFailureCmd` | trailing line after `PostSuccessCmd` | `CHARACTER(1024)` string | blank (no hook) | any OS command string |

No output channels, file-format version markers, or registry/API signatures outside `PostHookType` and
`FAST_ParameterType%PostHooks` change. Backward compatible: decks without the two trailing lines parse
exactly as before, because both reads are treated as optional (see Design decisions). Migration: none
required; the two fields are additive and unlabeled in the input file (see Caveats on label checking).

## Results
Not recorded. The commit adds the mechanism; no run log or benchmark is present in the branch or local
notes.

## Testing
Not recorded. The commit does not add or modify any test files.

## Caveats and open items
- Single commit on top of `dev-tc`; no PR exists yet for review.
- `SYSTEM` is a GNU/Intel Fortran extension, not standard Fortran. A reviewer should check portability
  across the compilers OpenFAST supports.
- The hook command string is read from input without documented sanitization. A reviewer should check
  for shell-injection risk if the hook string can come from an untrusted deck.
- `PostSuccessCmd`/`PostFailureCmd` are read positionally, not by keyword: `ReadStr` reads whatever the
  next line in the file is and never checks it against the `"PostSuccessCmd"`/`"PostFailureCmd"` name
  (`modules/nwtc-library/src/NWTC_IO.f90:6524-6559`, unchanged). A deck with any extra trailing text after
  the VTK block — a stray comment line, for example — is silently read into `SuccessHook`/`FailureHook`
  and may later be executed as a command.
- `ExitThisProgram_T` calls `ExecutePostCompletionHook` twice on the abort path: once before `ProgAbort`
  (`FAST_Subs.f90:6857`) and once again, unconditionally, later in the same subroutine
  (`FAST_Subs.f90:6878`). On that path the hook command can run twice for a single program exit.
- Both `ReadStr` calls discard their own `ErrStat2`/`ErrMsg2` without forwarding them to the routine's
  `ErrStat`/`ErrMsg`. Any read failure other than end-of-file (not expected for a `CHARACTER` read, per
  `CheckIOS`) would be silently dropped rather than surfaced to the caller.
- A file named `post_completion_commands_example.md` and several `test_*.fst` files exist in the working
  checkout but are not part of commit `69d33f190`; they are local, uncommitted scratch files, not in-branch
  documentation or tests.

## Commits
| SHA | Subject |
|---|---|
| `69d33f190` | added post-completion hook for fail and success |

## References
- No in-branch docs reference this feature (not found under `docs/` in the diff).
- No local workspace or memory entry found for `postCommands` or "post-completion hook."

---

## Glossary
- **EOF** — end of file; this branch's design relies on EOF being the only realistic failure mode for the optional hook-command reads.
- **VTK** — Visualization Toolkit, the OpenFAST 3-D output format whose input block the new hook lines are read after; unchanged by this branch.
