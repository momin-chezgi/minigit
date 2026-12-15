# MiniGit — Four-Day Execution Plan

**Planned deadline:** 12 December 2026 (passed)
**Team:** Amin (Member A) and Yasin (Member B)  
**Current implementation phase:** Integration verified for Days 1–3 and code-verifiable Day 4 criteria; Undo is deferred by joint scope
**Status baseline:** Repository reviewed on 15 December 2026

## Objective

Deliver the mandatory MiniGit requirements in `docs/SPEC.md` by the deadline. Prioritize correctness, integration and demonstrable custom data structures over optional features.

## Day 1 — Interface freeze and in-memory workflow

### Member A — Amin

- [x] Review CommitHistory edge cases and tests.
- [x] Complete in-memory Repository behavior.
- [x] Verify branch tip semantics.
- [x] Agree on commit snapshot and staged-file consistency contracts.
- [x] Start the in-memory dispatcher path.

### Member B — Yasin 

- [x] Implement StagingArea using the existing Queue.
- [x] Implement path validation and duplicate-path behavior.
- [x] Implement non-destructive traversal.
- [x] Add StagingArea tests.
- [x] Confirm the staging serialization contract.

### Joint exit criteria

- [x] Public interface decisions needed by both tracks are recorded; Undo semantics remain explicitly deferred.
- [x] StagingArea and Repository can be tested independently.
- [x] Basic add/status/commit path is demonstrated through the real CLI.

## Day 2 — Persistence

### Member A — Amin

- [x] Implement Repository::init and is_initialized.
- [x] Implement repository load/save.
- [x] Persist commit metadata and parent IDs.
- [x] Persist branch references and HEAD.
- [x] Persist actual file contents for commit snapshots.
- [x] Add process-restart tests.

### Member B — Yasin

- [x] Implement StagingArea write_to/read_from.
- [x] Implement WorkingSnapshot capture/restore.
- [x] Implement stash stack persistence.
- [x] Implement and test undo-record serialization; command semantics remain deferred.
- [x] Add round-trip tests.
- [ ] Agree on the supported Undo operations and their inverse behavior (deferred).

### Joint exit criteria

- [x] Repository state survives process restart.
- [x] Staging state survives process restart.
- [x] Stash state can be restored in LIFO order.
- [x] Snapshot operations exclude .minigit.

## Day 3 — Commands and integration

### Member A — Amin

- [x] Implement checkout.
- [x] Implement main.cpp application composition.
- [x] Implement CommandDispatcher.
- [x] Link every required module into the application.
- [x] Add command-level tests.

### Member B — Yasin 

- [x] Implement concrete SortingService.
- [x] Implement stash and stash pop.
- [ ] Implement agreed undo behavior.
- [x] Complete sorting-service tests.
- [x] Verify required algorithm choices.

### Joint exit criteria

- [x] All required commands except deferred Undo are integrated; the Undo blocker is documented.
- [x] The integration build succeeds.
- [ ] The team declares feature freeze.

## Day 4 — Stabilisation and delivery

### Both members

- [x] Build from a clean worktree with `make clean && make run`.
- [x] Run all configured unit and integration tests.
- [x] Run end-to-end tests in a temporary repository using fresh CLI processes.
- [x] Test init, add, status, commit, restart and checkout.
- [x] Test branch listing, sorted log and sorted file listing.
- [x] Test stash and stash pop.
- [ ] Test Undo (explicitly deferred).
- [x] No critical defects surfaced by the configured test suites.
- [x] Update README and technical documentation.
- [ ] Create and inspect the submission ZIP.
- [ ] Rehearse the oral demonstration.

Undo remains a mandatory assignment requirement but is intentionally outside this
integration task. The project is not fully submission-complete until the team
agrees its scope and implements and tests its inverses.

## Daily asynchronous update

Each member updates their task status after every work session:

- Completed:
- In progress:
- Blocked:
- Next action:
- Branch / PR:
- Test command and result:

## Scope rule

No merge/DAG, delta storage, .minigitignore, garbage collection or unrelated refactoring until every mandatory requirement is implemented, integrated and tested.
