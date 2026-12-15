# MiniGit — Integration Plan

## 1. Integration objective

Keep the integration branch buildable while Member A and Member B develop independently. Integrate small, tested components as soon as their public contracts are stable.

## 2. Branch model

- `main`: stable integration branch.
- `docs/independent_tracks`: current planning/documentation branch.
- Feature branches: short-lived branches for coherent implementation tasks.

Suggested feature branches:

| Owner | Branch                           | Scope                                                      |
| ----- | -------------------------------- | ---------------------------------------------------------- |
| Amin  | `feature/repository-persistence` | Repository lifecycle, commit serialization, file snapshots |
| Amin  | `feature/checkout-cli`           | Checkout, application composition and dispatcher           |
| Yasin | `feature/staging-area`           | StagingArea and staging persistence                        |
| Yasin | `feature/stash-undo`             | WorkingSnapshot, stash and undo                            |
| Yasin | `feature/sorting-service`        | Concrete sorting service and tests                         |

A branch may be split further if it becomes too large, but avoid creating a branch for every tiny change.

## 3. Pull request requirements

Every PR must state:

- Task IDs completed.
- Public headers changed.
- Implementation files changed.
- Dependencies on the other track.
- Build command and result.
- Tests run and result.
- Known limitations.
- Whether a decision-log or interface-contract update is included.

Do not merge a PR with an unexplained interface change or a failing relevant test.

## 4. Integration order

### Integration 1 — In-memory core

1. Integrate CommitHistory/Repository tests.
2. Integrate StagingArea and its tests.
3. Compile all public headers and module translation units.
4. Connect the basic in-memory add/status/commit workflow.

### Integration 2 — Persistence

1. Integrate repository metadata and commit snapshot persistence.
2. Integrate staging serialization.
3. Integrate stash snapshot and stack persistence.
4. Verify restart and round-trip behavior.

### Integration 3 — Commands and services

1. Integrate concrete SortingService.
2. Integrate stash and stash pop.
3. Defer Undo integration until the joint reversible-command decision is accepted.
4. Integrate checkout and CLI dispatch.
5. Link every required implementation file into the executable.

### Integration 4 — Release candidate

1. Run clean build.
2. Run unit tests.
3. Run end-to-end tests.
4. Fix critical defects.
5. Update README and submission documentation.
6. Create the submission ZIP.

## 5. Conflict prevention

- One primary owner per implementation file.
- Do not edit the same source file concurrently.
- Shared headers are changed only after agreement.
- Prefer changes to separate modules over large cross-module refactors.
- Rebase or merge the latest integration branch before opening a dependent PR.
- Resolve conflicts by understanding both changes; never accept one side blindly.

## 6. Build verification

The current Makefile has separate test targets, `header-check` and `module-check`. These are useful but insufficient as final acceptance.

Before delivery:

- The `minigit` target must compile and link all application implementation files.
- The build must be tested from a clean checkout.
- The `run` target documentation must accurately describe whether it runs tests, launches the CLI, or both.
- Cleanup commands must work in the intended development environment.
- Tests must use temporary repositories and must not modify the developer's real working repository.

## 7. Minimum end-to-end scenarios

1. Initialize a fresh repository.
2. Verify that a second init reports the already-initialized condition.
3. Add an existing file.
4. Verify status lists it without removing it.
5. Modify a staged file and verify the agreed changed-file behavior.
6. Commit staged files.
7. Exit and restart the program.
8. Verify branch and commit history reload.
9. Modify or remove a tracked file and checkout the commit.
10. Verify restored bytes match the committed snapshot.
11. Verify branch listing, date-sorted log and size-sorted file listing.
12. Stash working and staging state, change files, then pop and verify restoration.
13. Verify errors for uninitialized repositories, missing files, invalid paths and unknown commit IDs.

Undo scenarios remain open until the team agrees the supported inverse operations.

## 8. Final delivery checklist

- [ ] All mandatory commands are implemented.
- [ ] Full application links.
- [ ] Unit tests pass.
- [ ] End-to-end tests pass.
- [ ] No known critical data-loss or path-traversal defect.
- [ ] README commands have been verified.
- [ ] Technical documentation matches the code.
- [ ] Submission ZIP includes source, tests and required documentation.
- [ ] Both members can explain their modules and the shared interfaces.

## 9. Approved integration scope — 15 December 2026

Complete the executable and persistence integration for Days 1–3 and the
code-verifiable Day 4 checks. Undo remains explicitly out of scope until the
team agrees its reversible-command set and inverse behavior. Submission ZIP
creation and oral rehearsal remain team responsibilities.

### Runtime and persistence wiring

- Construct the concrete sorting service with `make_sorting_service()` in
  `main.cpp` and keep it alive for the lifetime of `CommandDispatcher`.
- Preserve the existing repository, staging and stash ownership boundaries.
- Do not change Undo behavior or its public semantics.

### Verification

- Run repository-storage and repository-restart tests from the aggregate
  Makefile targets.
- Exercise the built `minigit` executable in fresh processes using a temporary
  repository. Cover init, staged-state persistence, status, commit, restart,
  checkout, sorted commands, and stash/pop restoration.
- Verify sorted CLI output through the concrete service; do not treat a stub
  that reports a dependency blocker as successful integration.
- Make the clean target remove generated binaries with the supported GNU Make
  environment.

### Contract and status updates

- Keep the documented SortingService factory and UndoRecord data shape aligned
  with their public headers. Record Undo semantics as unresolved.
- Update README and architecture build/runtime descriptions to match the
  executable and aggregate test targets.
- Mark execution and task-board criteria complete only after their corresponding
  tests pass. Leave Undo, ZIP creation and oral rehearsal pending.
