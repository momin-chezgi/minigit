# MiniGit Project Plan

**Course:** Data Structures — Midterm Project  
**Team:** 2 members  
**Language:** C++23  
**Repository:** https://github.com/momin-chezgi/minigit  
**Planning branch:** `docs/independent_tracks`  
**Deadline:** 12 December 2026

## 1. Project objective

Deliver the mandatory functionality in `docs/SPEC.md` as a modular, persistent command-line application. The implementation must demonstrate the required custom data structures and sorting algorithms.

The immediate priority is a correct, integrated minimum viable product (MVP). Optional Git features must not delay it.

## 2. Guiding principles

- `docs/SPEC.md` is the authoritative source for assignment requirements.
- `docs/ARCHITECTURE.md` describes module responsibilities and boundaries.
- `docs/INTERFACE_CONTRACT.md` records agreements required for parallel implementation.
- `docs/TASK_BOARD.md` is the actionable task register.
- Every task has one directly responsible owner, a deliverable, and acceptance criteria.
- Public interfaces are agreed before dependent work begins.
- Developers work independently behind public interfaces; internal implementation details remain module-owned.
- Every completed task is committed on a focused feature branch and tested before integration.
- All committed code must be understood by its contributor and explainable during the oral defence.

## 3. Module ownership

### Member A — Amin

- Commit history and branch model.
- Repository lifecycle and persistence.
- Commit snapshots and checkout.
- Application composition and command-dispatcher integration.
- Final application linking and end-to-end integration.

### Member B — Yasin Saeedi

- StagingArea and Queue integration.
- Staging serialization.
- Stash and WorkingSnapshot.
- Undo stack and its agreed record contract.
- SortingService and sorting-related tests.
- Documentation updates for owned interfaces.

### Shared responsibilities

- Agree on public interface changes and persistence contracts.
- Review cross-module pull requests.
- Run integration and regression tests.
- Prepare the final demonstration and submission archive.

One person may help review or test another module, but each implementation task has exactly one owner.

## 4. Branching and integration

- `main` is the stable integration branch and final merge target.
- `momin` is the Track A implementation branch for model, repository, persistence, checkout and CLI composition.
- `yasin` is the Track B implementation branch for staging, stash/undo and sorting.
- `docs/independent_tracks` is the planning/documentation branch.
- Use short-lived feature branches for implementation.
- Only the designated integration owner merges completed pull requests into `main`.
- Do not commit directly to `main`.
- Keep the integration branch buildable.
- A public-interface change requires an update to the interface contract and approval from both members.

Suggested feature branches:

- Member A: `feature/repository-persistence`, `feature/checkout-cli`
- Member B: `feature/staging-area`, `feature/stash-undo`, `feature/sorting-service`

## 5. Revised phases

| Phase | Objective | Exit condition |
|---|---|---|
| 0 — Architecture and interfaces | Establish module boundaries, public headers, custom ADT foundations and build checks | Public interfaces and architecture are agreed; foundational ADT tests pass |
| 1 — In-memory functionality | Complete CommitHistory/Repository and StagingArea; connect basic workflow | In-memory add, status and commit work with tests |
| 2 — Persistence | Persist repository, commit snapshots, staging, stash and supported undo state | A new process can reload required state |
| 3 — Mandatory commands | Complete checkout, branch listing, sorted log/files, stash, stash pop and undo | Mandatory commands are integrated against persistent state |
| 4 — Integration and delivery | Clean build, regression tests, documentation and demonstration | Submission archive is reproducible and both members can explain the design |

Phases 2 and 3 may overlap where dependencies permit. The phase labels do not require one developer to wait for the other.

## 6. Four-day execution window

The plan assumes four calendar days remain before the stated deadline. Re-evaluate task status at the end of each work session.

### Day 1 — Stabilize interfaces and finish in-memory workflow

- Freeze the file snapshot, staging, sorting and undo contracts.
- Complete CommitHistory/Repository edge cases.
- Implement StagingArea and its tests.
- Start the in-memory add/status/commit path.

**Milestone:** Both core tracks have independently testable implementations.

### Day 2 — Persistence

- Implement repository metadata, commit and file snapshot persistence.
- Implement staging serialization.
- Implement stash snapshot capture/restore and stack persistence.
- Add reload and round-trip tests.

**Milestone:** Repository and supporting state can be restored after process restart.

### Day 3 — Commands and integration

- Complete checkout and CLI composition.
- Integrate stash, undo and SortingService.
- Run command-level tests.
- Stop adding features at the end of the day.

**Milestone:** Every mandatory command has an integrated implementation or a clearly documented blocker and fallback.

### Day 4 — Stabilization and delivery

- Clean build from a fresh checkout.
- Run all unit and integration tests.
- Fix critical defects only.
- Update README and technical documentation.
- Prepare and inspect the submission ZIP.
- Rehearse the demonstration.

**Milestone:** Submission-ready project.

## 7. Definition of Done

A task is done only when:

- Its implementation is committed.
- The relevant target builds.
- Its acceptance criteria are met.
- Relevant tests pass.
- Public interface or persistence changes are documented.
- The owner has provided a concise completion note.
- The integration owner has reviewed and integrated it, where integration is required.

## 8. Scope control

### Mandatory scope

The commands and constraints in `docs/SPEC.md` are the acceptance baseline.

### Deferred scope

Do not start these until all mandatory functionality is integrated and tested:

- Delta storage.
- Merge and multi-parent DAG history.
- `.minigitignore`.
- Garbage collection.
- General-purpose refactoring unrelated to a blocker.

## 9. Asynchronous progress protocol

At the end of each work session, each member updates their assigned tasks in `docs/TASK_BOARD.md` or the corresponding GitHub issue with:

- Completed:
- Current work:
- Blocker:
- Next action:
- Branch / pull request:
- Test result:

A blocker that affects the other track must also be recorded in `docs/DECISIONS.md` or `docs/INTERFACE_CONTRACT.md`, as appropriate.

---

**Ownership agreement:** Member A — Amin; Member B — Yasin Saeedi.  
**Status:** Execution plan for the remaining implementation and delivery window.
