# MiniGit — Task Board

This file is the detailed task register. Update task status in this file or in the linked GitHub issue whenever work changes.

**Statuses:** Todo · In Progress · Blocked · Review · Done  
**Priorities:** P0 = required for submission; P1 = useful if time remains; P2 = stretch.

## Shared interface tasks

### X1 — Freeze persistence and snapshot contract

- **Owner:** Both
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** Existing public headers
- **Deliverable:** Accepted decisions in `INTERFACE_CONTRACT.md` and `DECISIONS.md`.
- **Acceptance criteria:**
  - [ ] Staged-file consistency behavior is defined.
  - [ ] Commit snapshot layout is defined.
  - [ ] HEAD and checkout semantics are defined.
  - [ ] Stash/undo persistence boundaries are defined.

### X2 — Agree concrete SortingService construction

- **Owner:** Yasin (implementation); Amin (integration review)
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** Repository visitor API
- **Deliverable:** A concrete implementation and a public construction mechanism.
- **Acceptance criteria:**
  - [ ] The dispatcher can receive a concrete SortingService.
  - [ ] No Repository private internals are accessed.
  - [ ] Required sort orders and algorithms are documented.

### X3 — Agree undo operation scope and record format

- **Owner:** Both
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** Existing UndoRecord and command behavior
- **Deliverable:** A defined set of reversible operations and sufficient prior-state data.
- **Acceptance criteria:**
  - [ ] Each supported undo operation has a defined inverse.
  - [ ] The record contains sufficient data to perform that inverse.
  - [ ] Failed commands do not create misleading undo records.
  - [ ] Persistence format is agreed.

## Track A — Amin: model, repository, persistence and CLI

### A1 — Complete CommitHistory and Branch behavior

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** `src/model/commit.cpp`, `include/minigit/model/commit.hpp`, `test/test_commit_branch_repository.cpp`
- **Dependencies:** Phase 0 interfaces
- **Deliverable:** Stable in-memory commit chain and branch value behavior.
- **Acceptance criteria:**
  - [ ] Empty and single-commit histories work.
  - [ ] Multiple commits link to the correct parent.
  - [ ] Parent traversal is newest-to-oldest.
  - [ ] Copy/move behavior is tested.
  - [ ] Invalid messages and paths are rejected.

### A2 — Complete in-memory Repository behavior

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** `src/repository/repository.cpp`, `include/minigit/repository/repository.hpp`, `test/test_commit_branch_repository.cpp`
- **Dependencies:** A1
- **Deliverable:** Correct in-memory branch and commit operations.
- **Acceptance criteria:**
  - [ ] Commit creation advances the active branch tip.
  - [ ] Branch creation starts at the current tip.
  - [ ] Branch switching changes the active branch correctly.
  - [ ] Visitor methods expose correct read-only values.
  - [ ] Invalid branch operations fail without corrupting state.

### A3 — Implement repository initialization

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** `src/repository/repository.cpp`, repository tests
- **Dependencies:** X1
- **Deliverable:** `Repository::init` and `Repository::is_initialized`.
- **Acceptance criteria:**
  - [ ] Creates .minigit and required metadata directories/files.
  - [ ] Repeated init returns the documented already-initialized result.
  - [ ] Filesystem errors are reported.
  - [ ] Other commands can detect an uninitialized directory.

### A4 — Implement commit and branch persistence

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** repository implementation and new repository detail files
- **Dependencies:** A1, A2, X1
- **Deliverable:** Versioned serialization and loading of commits, parent IDs, branches and HEAD.
- **Acceptance criteria:**
  - [ ] IDs, messages and timestamps round-trip.
  - [ ] Parent relationships are reconstructed using IDs.
  - [ ] Branch tips and active branch are restored.
  - [ ] Malformed or unsupported metadata fails safely.
  - [ ] A new process can load the same history.

### A5 — Persist full commit file snapshots

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** repository implementation and snapshot helper files
- **Dependencies:** X1, A4
- **Deliverable:** Actual file bytes stored for each commit snapshot.
- **Acceptance criteria:**
  - [ ] Files can be restored after source files are changed or removed.
  - [ ] Repository-relative paths are validated.
  - [ ] .minigit is never included as snapshot content.
  - [ ] Failed snapshot writes do not publish a partially successful commit.

### A6 — Implement checkout

- **Owner:** Amin
- **Priority:** P0
- **Status:** Review
- **Files:** `src/repository/repository.cpp`, repository tests
- **Dependencies:** A4, A5, X1
- **Deliverable:** Restore a selected commit snapshot and update HEAD/branch state according to the accepted contract.
- **Acceptance criteria:**
  - [ ] Existing commit IDs restore the correct file contents.
  - [ ] Missing IDs fail cleanly.
  - [ ] Repository metadata remains intact.
  - [ ] Staging cleanliness precondition is enforced by the caller or documented API.
  - [ ] Partial restoration failures are handled safely.

### A7 — Implement application composition and CLI dispatch

- **Owner:** Amin
- **Priority:** P0
- **Status:** Todo
- **Files:** `main.cpp`, `src/cli/command_dispatcher.cpp`, related headers
- **Dependencies:** A2–A6, B1, B3, B4, B5
- **Deliverable:** Application startup and command routing.
- **Acceptance criteria:**
  - [ ] init is handled before opening an existing repository.
  - [ ] Other commands reject uninitialized directories.
  - [ ] All required services are constructed with valid lifetimes.
  - [ ] Dispatcher delegates rather than implementing module logic.
  - [ ] Invalid arguments and operation failures produce nonzero exit codes.

### A8 — Link full application and add CLI tests

- **Owner:** Amin
- **Priority:** P0
- **Status:** Todo
- **Files:** `Makefile`, new CLI/integration tests
- **Dependencies:** A7 and all required service implementations
- **Deliverable:** Fully linked executable and command-level tests.
- **Acceptance criteria:**
  - [ ] minigit target links every required implementation file.
  - [ ] A clean build succeeds.
  - [ ] Tests launch commands against temporary repositories.
  - [ ] The run target's documented behavior matches what it actually runs.

## Track B — Yasin: staging, stash, undo and sorting

### B1 — Implement StagingArea

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** `src/staging/staging_area.cpp`, `include/minigit/staging/staging_area.hpp`, `test/test_staging_area.cpp`
- **Dependencies:** Existing Queue and X1
- **Deliverable:** FIFO staging service.
- **Acceptance criteria:**
  - [ ] add validates a regular file below the working root.
  - [ ] Absolute and escaping paths are rejected.
  - [ ] Duplicate paths follow the header contract.
  - [ ] remove_oldest is FIFO.
  - [ ] for_each is non-destructive.
  - [ ] Empty operations fail safely.
  - [ ] Unit tests cover invalid and boundary cases.

### B2 — Implement staging serialization

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** `src/staging/staging_area.cpp`, staging tests
- **Dependencies:** B1, X1
- **Deliverable:** Implement `write_to` and `read_from`.
- **Acceptance criteria:**
  - [ ] Queue order is preserved.
  - [ ] Empty queues round-trip.
  - [ ] Malformed input is rejected.
  - [ ] Failed reads do not leave a partially replaced queue.

### B3 — Implement WorkingSnapshot

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** `src/stash/stash_manager.cpp`, stash tests
- **Dependencies:** B1, X1
- **Deliverable:** Capture and restore working files plus staging state.
- **Acceptance criteria:**
  - [ ] File contents and relative paths are captured.
  - [ ] Staging order is preserved.
  - [ ] .minigit is excluded.
  - [ ] Restore validates paths and reports failures.
  - [ ] Tests cover nested directories and empty state.

### B4 — Implement stash and stash pop

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** `src/stash/stash_manager.cpp`, stash tests
- **Dependencies:** B3, X1
- **Deliverable:** LIFO stash behavior.
- **Acceptance criteria:**
  - [ ] stash captures and pushes a snapshot.
  - [ ] pop restores the newest snapshot.
  - [ ] Entry is removed only after successful restoration.
  - [ ] Empty stash fails safely.
  - [ ] Stack order is tested.

### B5 — Implement undo records and supported inverses

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** stash manager and undo tests
- **Dependencies:** X3
- **Deliverable:** Undo stack and record serialization for the agreed supported operation set.
- **Acceptance criteria:**
  - [ ] Each supported operation has a tested inverse.
  - [ ] Records contain sufficient previous state.
  - [ ] Failed commands are not recorded as successful operations.
  - [ ] Undo is LIFO.
  - [ ] Empty undo fails safely.

### B6 — Implement concrete SortingService

- **Owner:** Yasin Saeedi
- **Priority:** P0
- **Status:** Todo
- **Files:** `src/sorting/sorting_service.cpp`, `include/minigit/sorting/sorting_service.hpp`, sorting service tests
- **Dependencies:** Repository visitor API, X2
- **Deliverable:** Concrete service using the existing custom sorting algorithms.
- **Acceptance criteria:**
  - [ ] Branch listing uses an allowed comparison sort.
  - [ ] Commit date ordering uses Merge Sort or Quick Sort.
  - [ ] File size ordering uses Counting, Radix or Bucket Sort.
  - [ ] Empty and single-element cases work.
  - [ ] Service tests verify the order, not only the underlying algorithms.
  - [ ] Dispatcher can construct or receive the concrete service.

## Shared integration and delivery

### I1 — Incremental integration

- **Owner:** Amin (integrator); Yasin (reviewer/contributor)
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** Completed independent tasks as they become available
- **Deliverable:** Continuously buildable integration branch.
- **Acceptance criteria:**
  - [ ] First completed modules are integrated early.
  - [ ] No unresolved interface mismatch remains.
  - [ ] Each merge is followed by relevant tests.

### I2 — End-to-end regression suite

- **Owner:** Both
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** A8 and B1–B6
- **Deliverable:** Tests for the required user workflows.
- **Acceptance criteria:**
  - [ ] init → add → status → commit works.
  - [ ] Restart reloads repository and staging state.
  - [ ] Checkout restores committed file contents.
  - [ ] Sorted commands produce required ordering.
  - [ ] Stash/pop restores working and staging state.
  - [ ] Supported undo operations reverse their effects.

### I3 — Documentation and submission

- **Owner:** Both
- **Priority:** P0
- **Status:** Todo
- **Dependencies:** I2
- **Deliverable:** Accurate README, technical notes and submission ZIP.
- **Acceptance criteria:**
  - [ ] Build and usage instructions are tested.
  - [ ] Data structures and algorithms are explained.
  - [ ] ZIP includes required source and documentation.
  - [ ] Both members rehearse the oral defence.

## Deferred tasks

- **P1:** Branch creation/switch CLI commands if time remains beyond required branch listing.
- **P2:** Delta storage, merge/DAG, .minigitignore, garbage collection and unrelated refactoring.
