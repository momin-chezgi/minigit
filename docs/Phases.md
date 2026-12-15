# MiniGit — Revised Project Phases

This document defines the development phases and their exit criteria. The current four-day execution schedule and named task assignments are maintained in `docs/EXECUTION_PLAN.md` and `docs/TASK_BOARD.md`.

The assignment requirements in `docs/SPEC.md` remain authoritative.

## Phase 0 — Architecture and public interfaces

**Status: Completed as an architecture milestone.**

### Objective

Establish module boundaries, public interfaces, data-structure choices, ownership and a build/test foundation so implementation can proceed in parallel.

### Completed foundation

- Public headers for model, repository, staging, stash, sorting and CLI.
- Architecture and directory ownership documentation.
- Custom Queue, Stack and sorting algorithm foundations.
- Public-header and module syntax-check targets.
- Initial CommitHistory and Repository implementation and tests added after the initial interface checkpoint.

### Exit criteria

- Public interfaces are available and understood by both members.
- Module ownership is recorded.
- Foundational data-structure tests exist.
- Architecture checkpoint is merged.

See `docs/phases/PHASE0_COMPLETION.md` for the completion report and caveats.

## Phase 1 — In-memory model and staging workflow

**Status: Completed.**

### Objective

Complete the in-memory commit/branch model and staging service, then connect the basic workflow.

### Member A — Amin

- Review and complete CommitHistory edge cases.
- Complete in-memory Repository behavior.
- Verify branch creation and switching.
- Ensure `commit_staged` is atomic from the caller's perspective: staging is cleared only after successful commit creation.
- Add tests for branch tips, commit chains and invalid operations.

### Member B — Yasin Saeedi

- Implement StagingArea over the existing custom Queue.
- Validate repository-relative paths.
- Implement duplicate-path behavior consistently with the header contract.
- Implement non-destructive FIFO traversal.
- Add staging service tests.

### Shared

- Agree on staged-file consistency semantics.
- Connect `add`, `status` and `commit` through the dispatcher.
- Keep the service boundaries in `INTERFACE_CONTRACT.md` stable.

### Exit criteria

- Staging add/list/remove behavior works.
- Commit creation consumes staged records only after successful persistence at the later persistence phase; in this phase, the in-memory flow must still be tested.
- Commit parent links and branch tips are correct.
- Unit tests for both modules pass.
- Basic in-memory workflow can be demonstrated.

## Phase 2 — Persistence and reload

**Status: Repository, staging and stash persistence are verified. Undo record serialization exists; Undo command semantics remain pending.**

### Objective

Persist repository state and supporting data structures so a new process can reconstruct the required state.

### Member A — Amin

- Finalize and implement repository metadata layout.
- Implement repository initialization and initialized-state detection.
- Serialize commit metadata, stable IDs, parent IDs and branch references.
- Persist actual file bytes for each commit snapshot.
- Load repository state in a new process.
- Implement checkout and persistence-safe branch/HEAD updates.

### Member B — Yasin Saeedi

- Implement StagingArea stream serialization and restoration.
- Implement WorkingSnapshot capture and restore.
- Persist stash entries and preserve LIFO order.
- Record serialization is implemented and tested; defer agreement on Undo commands and inverse behavior.
- Add round-trip tests for staging and stash state.

### Shared

- Freeze the on-disk format and version marker.
- Agree how the application handles corrupt or incomplete metadata.
- Verify that `.minigit` is excluded from working-tree and stash snapshots.

### Exit criteria

- Repository metadata and commit snapshots survive process restart.
- Staging state can be serialized and restored.
- Stash state can be restored in LIFO order.
- Supported undo records survive restart if undo is persisted as required.
- Round-trip tests pass.

## Phase 3 — Mandatory command implementation

**Status: Sorting and stash commands are integrated and tested. Undo remains deferred pending a joint behavior decision.**

### Objective

Expose the required functionality through the command-line application.

### Member A — Amin

- Implement `main.cpp` and application composition.
- Implement command dispatch and error translation.
- Connect Repository and StagingArea for `init`, `add`, `status` and `commit`.
- Implement and integrate `checkout`.
- Ensure all module translation units are linked into the executable.

### Member B — Yasin Saeedi

- Implement a concrete SortingService using existing project sorting algorithms.
- Implement and test stash and stash pop.
- Defer Undo command integration until the reversible-command set and inverses are agreed.
- Verify sorted branch, commit and file views.
- Support command-level tests for owned services.

### Required command acceptance

- `minigit init`
- `minigit add <filename>`
- `minigit status`
- `minigit commit -m "<message>"`
- `minigit checkout <commit_id>`
- `minigit branch` (alphabetical listing)
- `minigit log --date-order`
- `minigit ls-files --sort=size`
- `minigit stash`
- `minigit stash pop`
- `minigit undo`

Branch creation and switching may be included if the existing Repository API and remaining time permit; the specification's explicit sorting requirement is the alphabetical branch listing.

### Exit criteria

- Every mandatory command except the explicitly deferred Undo command is reachable through the CLI.
- Command behavior is tested against a temporary repository.
- Sorting commands use the required custom algorithms.
- Errors are reported without corrupting repository or staging state.

The assignment-wide Phase 3 exit criterion remains open until Undo is implemented.

## Phase 4 — Integration, documentation and delivery

**Status: Code-verifiable build, tests and documentation are complete; submission and oral-defense tasks remain pending.**

### Objective

Produce a reproducible, tested project and prepare both members for the oral defence.

### Tasks

- Integrate all completed feature branches into `main`.
- Run a clean build that links the full application.
- Run all unit and end-to-end tests.
- Test a fresh repository from initialization through commit, restart and checkout.
- Verify stash, stash pop and sorted listings. Undo remains deferred.
- Update README, architecture and command documentation.
- Prepare the required ZIP archive.
- Rehearse the demonstration and ensure both members can explain the interfaces and data-structure choices.

### Exit criteria

- Clean build succeeds.
- All mandatory tests pass.
- README build and usage instructions are accurate.
- Submission archive contains the required source and documentation.
- Both members can explain the complete workflow.

## Cross-cutting rules

- Every task has one owner and acceptance criteria.
- Public interface changes require agreement and documentation.
- Feature branches must be small and focused.
- Integration begins as soon as the first independent module is ready.
- Optional features are deferred until the mandatory MVP is complete.
