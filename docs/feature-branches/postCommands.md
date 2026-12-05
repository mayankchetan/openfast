# `postCommands`

Topic group: Tight coupling (2025). Snapshot dated 2026-12-04. Part of the [feature-branch record](README.md); short codes are in its [glossary](README.md#glossary).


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

## Approach
- Adds `PostHookType` to `modules/nwtc-library/src/NWTC_Library_Types.f90`: a `HasPostHooks` flag plus
  `SuccessHook` and `FailureHook` command strings, with copy/pack/unpack routines generated through the
  registry (`Registry_NWTC_Library.txt`, `Registry_NWTC_Library_base.txt`).
- Adds `ExecutePostCompletionHook` to `modules/nwtc-library/src/NWTC_IO.f90`. It selects the success or
  failure hook, skips if empty, and runs it with the Fortran `SYSTEM` intrinsic.
- Wires the new type into `modules/openfast-library/src/FAST_Registry.txt` and
  `modules/openfast-library/src/FAST_Types.f90`, and calls the hook from
  `modules/openfast-library/src/FAST_Subs.f90` (the single commit touches all seven files together).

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
- No field in the input-file reader is shown changing in this diff, so how `PostHookType` gets populated
  from user input is not covered by this commit. Check the rest of `dev-tc` or a follow-up commit.

## Commits
| SHA | Subject |
|---|---|
| `69d33f190` | added post-completion hook for fail and success |

## References
- No in-branch docs reference this feature (not found under `docs/` in the diff).
- No local workspace or memory entry found for `postCommands` or "post-completion hook."

---
