**Extended Project Phases and Detailed Tasks**

The original timeline provides overlapping windows to accommodate differing schedules. The following expansion decomposes each phase into concrete, attributable tasks aligned with the agreed module ownership. Each task includes a clear deliverable, the responsible member, and explicit acceptance criteria consistent with the Definition of Done.

### Phase 0 – Architecture & Public Interfaces (Days 1–2)

**Objective**  
Lock the high-level design so that subsequent work can proceed in parallel without interface conflicts.

**Detailed Tasks**

1. Draft and agree the public interfaces for the core modules (Member A leads, Member B reviews):
   - Commit linked-list and Branch reference API
   - Staging Area (Queue) API
   - Stash / Undo (Stack) API
   - Persistence / serialization boundary
   - Minimal command-dispatcher contract

2. Produce a short architecture note (both members contribute) that documents:
   - Directory layout and module boundaries
   - Data-structure choices and their ADT mappings
   - Ownership of each public header and corresponding source file

3. Create the initial set of GitHub issues with acceptance criteria for Phases 1–3.

4. Establish the repository skeleton (main branch + first feature branches) and a minimal CMake or Makefile that compiles an empty dispatcher.

**Exit Criterion**  
Architecture note merged to `main`; all public headers compile and are documented; issues exist for the next phase.

---

### Phase 1 – Core Data Model + Staging Area (In-Memory) (Days 2–5)

**Objective**  
Implement the fundamental in-memory data structures and the staging-area workflow without persistence.

**Detailed Tasks**

**Member A**
- Implement the Commit node and the singly-linked (or doubly-linked) commit history.
- Provide Branch objects that hold a pointer/reference to a Commit.
- Expose a minimal traversal API (walk history, obtain parent, obtain message/timestamp).

**Member B**
- Implement the Staging Area as a Queue (or queue-like ADT) that interacts with the local file system (add / remove / list staged paths).
- Integrate basic file-system helpers required by the Staging Area (read file contents, compute simple checksum if needed for later persistence).
- Write unit tests covering enqueue, dequeue, and listing of staged entries.

**Shared**
- Thin command dispatcher that can invoke the public Staging Area and Commit/Branch interfaces for a few smoke-test commands (`add`, `status`, `commit` in memory only).

**Exit Criterion**  
In-memory commit creation and staging of files succeed; unit tests for Staging Area pass; public interfaces remain stable.

---

### Phase 2 – Persistence Layer (Days 5–8)

**Objective**  
Make the in-memory model durable by serialising commits, branches, and the staging area to the `.minigit` directory.

**Detailed Tasks**

**Member A (primary ownership)**
- Design and implement the on-disk layout (objects directory, refs, HEAD, index/staging file).
- Provide serialisation / deserialisation for Commit nodes and Branch references.
- Implement `checkout` and basic history traversal that read from disk.
- Ensure the dispatcher can load repository state on start-up and write it after mutating commands.

**Member B**
- Persist and restore the Staging Area (Queue) state.
- Support the interaction between the Staging Area and the newly written commit objects.
- Add unit tests that verify round-trip serialisation of staged content and of a short commit chain.

**Exit Criterion**  
A repository can be initialised, commits can be written to disk, and a subsequent process can reload the same history and staging state; all owned unit tests pass.

---

### Phase 3 – Mandatory CLI Commands (Days 7–11)

**Objective**  
Deliver a functional command-line interface that exercises every required data-structure feature.

**Detailed Tasks**

**Member A**
- Complete integration of the command dispatcher with the Commit/Branch and Persistence layers.
- Implement `checkout`, history traversal commands, and any remaining commit-related operations.
- Ensure clean error handling at the public interface boundaries.

**Member B**
- Implement Stash and Undo using Stack-based structures.
- Implement sorting-related commands:
  - `branch` (list / create / switch, with optional sorting)
  - `log --date-order`
  - `ls-files --sort=size`
- Finalise basic CLI argument parsing and the remaining unit tests for owned modules.
- Maintain the documentation structure (README outline, architecture note updates).

**Shared**
- End-to-end smoke tests that exercise the full set of mandatory commands against a temporary repository.

**Exit Criterion**  
All mandatory commands execute correctly on a persistent repository; unit tests for both members’ modules pass; the architecture note reflects the final public interfaces.

---

### Phase 4 – Integration, Documentation & Defence Preparation (Days 11–14)

**Objective**  
Produce a coherent, demonstrable product and prepare for evaluation.

**Detailed Tasks**

1. Merge all completed feature branches into `main` after final review.
2. Resolve any remaining integration issues at the dispatcher or interface boundaries.
3. Complete documentation:
   - Architecture overview and data-structure justifications
   - Public API reference
   - User-facing command summary
   - Build and test instructions
4. Prepare a short demonstration script that exercises the key ADTs (linked-list history, queue staging, stack stash/undo, sorting).
5. Conduct a joint walk-through of the code so each member can explain the public interfaces of the other’s modules (deep internal knowledge is not required).
6. Freeze the repository and tag a release candidate.

**Exit Criterion**  
Repository builds cleanly, all tests pass, documentation is complete, and both members can demonstrate and defend the system’s design and data-structure choices.

---

### Cross-Cutting Practices (All Phases)

- Every task is performed on a short-lived feature branch.
- Unit tests must accompany the owned module before a merge request is opened.
- Interface changes require an update to the architecture note.
- Progress is recorded asynchronously via GitHub issues; a blocked task is marked so the other member can continue independently.
- Stretch goals (delta storage, merge/DAG, `.minigitignore`, garbage collection) are deferred until the MVP defined by Phases 0–4 is complete and stable.
