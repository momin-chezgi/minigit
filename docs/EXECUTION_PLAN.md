# MiniGit — Four-Day Execution Plan

**Deadline:** 12 December 2026  
**Team:** Amin (Member A) and Yasin (Member B)  
**Current implementation phase:** Phase 2 (repository persistence implemented; Track B services and CLI integration pending)  
**Status baseline:** Repository reviewed on 11 December 2026

## Objective

Deliver the mandatory MiniGit requirements in `docs/SPEC.md` by the deadline. Prioritize correctness, integration and demonstrable custom data structures over optional features.

## Day 1 — Interface freeze and in-memory workflow

### Member A — Amin

- [ ] Review CommitHistory edge cases and tests.
- [ ] Complete in-memory Repository behavior.
- [ ] Verify branch tip semantics.
- [ ] Agree on commit snapshot and staged-file consistency contracts.
- [ ] Start the in-memory dispatcher path.

### Member B — Yasin 

- [ ] Implement StagingArea using the existing Queue.
- [ ] Implement path validation and duplicate-path behavior.
- [ ] Implement non-destructive traversal.
- [ ] Add StagingArea tests.
- [ ] Confirm the staging serialization contract.

### Joint exit criteria

- [ ] Public interface decisions needed by both tracks are recorded.
- [ ] StagingArea and Repository can be tested independently.
- [ ] Basic in-memory add/status/commit path is demonstrable or its remaining blocker is recorded.

## Day 2 — Persistence

### Member A — Amin

- [ ] Implement Repository::init and is_initialized.
- [ ] Implement repository load/save.
- [ ] Persist commit metadata and parent IDs.
- [ ] Persist branch references and HEAD.
- [ ] Persist actual file contents for commit snapshots.
- [ ] Add process-restart tests.

### Member B — Yasin

- [ ] Implement StagingArea write_to/read_from.
- [ ] Implement WorkingSnapshot capture/restore.
- [ ] Implement stash stack persistence.
- [ ] Agree and implement undo record serialization.
- [ ] Add round-trip tests.

### Joint exit criteria

- [ ] Repository state survives process restart.
- [ ] Staging state survives process restart.
- [ ] Stash state can be restored in LIFO order.
- [ ] Snapshot operations exclude .minigit.

## Day 3 — Commands and integration

### Member A — Amin

- [ ] Implement checkout.
- [ ] Implement main.cpp application composition.
- [ ] Implement CommandDispatcher.
- [ ] Link every required module into the application.
- [ ] Add command-level tests.

### Member B — Yasin 

- [ ] Implement concrete SortingService.
- [ ] Implement stash and stash pop.
- [ ] Implement agreed undo behavior.
- [ ] Complete sorting-service tests.
- [ ] Verify required algorithm choices.

### Joint exit criteria

- [ ] All mandatory commands are integrated or a blocker and fallback are documented.
- [ ] Integration branch builds.
- [ ] Feature freeze begins at the end of the day.

## Day 4 — Stabilisation and delivery

### Both members

- [ ] Build from a clean checkout.
- [ ] Run all unit tests.
- [ ] Run end-to-end tests in a temporary repository.
- [ ] Test init, add, status, commit, restart and checkout.
- [ ] Test branch listing, sorted log and sorted file listing.
- [ ] Test stash, stash pop and undo.
- [ ] Fix critical defects only.
- [ ] Update README and technical documentation.
- [ ] Create and inspect the submission ZIP.
- [ ] Rehearse the oral demonstration.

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
