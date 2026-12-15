# MiniGit — Interface Contract

**Purpose:** Keep Member A and Member B independently productive while preventing incompatible implementations.

This document records current public boundaries and the agreements that must be frozen before dependent implementation. The public headers remain the source of truth for exact C++ declarations.

## 1. General rules

1. Shared declarations live in `include/minigit/`.
2. Internal node and container details remain private to their owning module.
3. No module may access another module's private implementation.
4. Stable IDs and repository-relative paths cross module boundaries; raw memory addresses do not.
5. A public interface change requires both members' agreement and a corresponding update here.
6. A task is not integration-ready until its public behavior and failure behavior are tested.

## 2. Ownership

| Module | Public header | Implementation | Owner |
|---|---|---|---|
| Commit model/history | `model/commit.hpp` | `src/model/commit.cpp` | Amin |
| Repository | `repository/repository.hpp` | `src/repository/repository.cpp` | Amin |
| Staging | `staging/staging_area.hpp` | `src/staging/staging_area.cpp` | Yasin |
| Stash and undo | `stash/stash_manager.hpp` | `src/stash/stash_manager.cpp` | Yasin |
| Sorting | `sorting/sorting_service.hpp` | `src/sorting/sorting_service.cpp` | Yasin |
| CLI | `cli/command_dispatcher.hpp` | `src/cli/command_dispatcher.cpp` | Amin; shared review |

## 3. Existing cross-module value types

### FileRecord

Declared in `model/commit.hpp`.

- `path`: repository-relative path.
- `size_bytes`: file size in bytes.
- `checksum`: checksum representation selected by implementation.

It is metadata, not file content. Do not assume a FileRecord alone can restore a file.

### CommitInfo

Contains stable commit ID, message, timestamp and parent ID. It is a read-only value view; it does not expose internal commit nodes.

### BranchInfo

Contains branch name and stable tip commit ID.

### FileRecordRange

Provides non-destructive read-only traversal through `for_each`. StagingArea implements this interface.

## 4. Repository contract

The existing Repository public API includes:

- `init(working_directory)`
- `is_initialized(working_directory)`
- `current_branch()`
- `current_tip()`
- `for_each_branch(visitor)`
- `for_each_commit(visitor)`
- `for_each_tracked_file(visitor)`
- `commit_staged(message, staged_files)`
- `create_branch(name)`
- `switch_branch(name)`
- `checkout(target_id)`
- `save()`
- `root()`

### Commit/staging boundary

- Repository receives a caller-owned FileRecordRange.
- Repository must not own or clear the staging queue.
- The caller clears staging only after `commit_staged` succeeds.
- If commit creation or persistence fails, staging must remain available.
- Repository visitors expose values; they do not expose private linked-list nodes.

### Staged-file consistency

StagingArea records path, size and the 16-character lowercase FNV-1a 64 checksum of the raw file bytes at `add`. At commit time, Repository reads each file below the working root and verifies that its current size and checksum match the staged record. If they differ, commit fails and the user must stage it again.

This avoids silently committing bytes different from the version that was staged while keeping file bytes out of the public FileRecord value.

## 5. StagingArea contract

The existing public API includes:

- `add(relative_path)`
- `remove_oldest()`
- `clear()`
- `size()`
- `empty()`
- `for_each(visitor)`
- `write_to(output)`
- `read_from(input)`

Rules:

- FIFO order is preserved.
- `for_each` does not dequeue.
- Duplicate paths are ignored and retain their current queue position, as stated by the header.
- Absolute paths and paths escaping the working root are rejected.
- Serialization preserves queue order.
- A failed read must not leave a partially replaced queue.

## 6. Persistence contract

### Repository metadata

Member A owns persistence for:

- Format version/configuration.
- HEAD / active branch.
- Branch name-to-tip references.
- Commit metadata and stable parent IDs.
- Per-commit file snapshots containing actual file bytes.

### Implemented Member A format

- Commit IDs use the counter style (`c1`, `c2`, ...), distinct from content hashes.
- Each commit has versioned metadata mapping repository-relative paths to stored payloads.
- The config identifies the digest algorithm as `payload-digest fnv1a-64`.
- Payloads are stored unchanged under `commits/<commit-id>/files/<16-character-fnv1a-digest>.bin`, where the digest is FNV-1a 64 of the raw payload bytes.
- The same 16-character lowercase FNV-1a 64 digest is used for the staged-file checksum, so staging and repository validation use identical bytes and algorithm.
- Payloads remain per-commit snapshots; shared blob storage and cross-commit deduplication are not included.

The exact metadata encoding and atomic state publication strategy are implemented and tested. Repositories using the legacy SHA-256 format are unsupported and are rejected; there is no automatic migration.

### Staging

Member B owns serialization of the ordered staging records. The application must load the staging state after opening the repository and persist it after successful staging mutations.

### Stash and undo

Member B owns the in-memory stacks and snapshot representation. The members must agree how those values are stored under `.minigit/stash` and `.minigit/undo` and how they are loaded on startup.

### Format rules

- Use a format version so incompatible formats can be detected.
- Use a documented encoding and escaping strategy; do not parse arbitrary filenames by naïvely splitting on an unescaped delimiter.
- Persist stable IDs, not pointers.
- Write to a temporary file/directory and replace the previous metadata only after a successful write where practical.
- Never include `.minigit` in working-tree or stash snapshots.

## 7. Checkout contract

Checkout uses the simplified branch-tip model: it restores the target commit snapshot and moves the active branch tip to that commit. Detached HEAD is not implemented.

The caller must ensure staging is clean before checkout. Conflicts leave the worktree and branch tip unchanged; restoration failures attempt rollback and surface rollback failures explicitly.

## 8. SortingService contract

The existing interface provides:

- `for_each_branch_sorted(repository, visitor)`
- `for_each_commit_date_ordered(repository, visitor)`
- `for_each_file_size_sorted(repository, visitor)`

Required algorithm mapping:

| View | Allowed implementation |
|---|---|
| Branch names | Insertion Sort, Selection Sort or Bubble Sort |
| Commit timestamps | Merge Sort or Quick Sort |
| File sizes | Counting Sort, Radix Sort or Bucket Sort |

The current interface specifies ascending order for all three views. Preserve this unless the members explicitly agree to change it.

`SortingService` is an abstract interface with a provided concrete implementation. The application obtains it using the declared no-argument factory:

```cpp
std::unique_ptr<SortingService> make_sorting_service();
```

The caller owns the returned service and keeps it alive while `CommandDispatcher` uses its reference. The concrete implementation uses Insertion Sort for branches, Merge Sort for commits and Radix Sort for file sizes.

## 9. Stash and undo contract

The current `WorkingSnapshot` API captures and restores working files and staging state. It must exclude `.minigit`.

The current `UndoRecord` contains:

- `previous_state`: a `WorkingSnapshot`.
- `branch_name`: the branch to restore when the record scope includes branch state.
- `previous_tip`: the previous branch tip ID.
- `scope`: either `working_state` or `branch_and_working_state`.

The stash manager serializes and restores these records. This data shape does not define the commands that may be undone or their inverse semantics. The joint decision on the reversible command set remains open; the CLI deliberately reports Undo as unsupported until that decision and its tested inverses are complete. Never claim full undo support when only a subset is reversible.

For `stash pop`, remove the stack entry only after restoration succeeds, matching the existing header contract.

## 10. CLI contract

`CommandServices` holds references to Repository, StagingArea, StashManager and SortingService. The caller owns all four services and keeps them alive during dispatch.

The dispatcher:

- Validates command shape and arguments.
- Delegates to public service APIs.
- Formats output.
- Translates module exceptions into concise error messages.
- Returns zero on success and nonzero on syntax or operation errors.

It must not manipulate queue links, stack entries, repository metadata files or commit nodes directly.

## 11. Branch and integration contract

The repository has the following integration roles:

- `main`: stable integration and final submission branch. It must contain an end-to-end build with no temporary sorting or undo stubs.
- `momin`: Track A branch owned by Amin. It implements CommitHistory, Repository, persistence, snapshots, checkout, application composition and CommandDispatcher integration.
- `yasin`: Track B branch owned by Yasin Saeedi. It owns StagingArea, stash/WorkingSnapshot, undo records/inverses and the concrete SortingService.

Track A may be integrated before Track B. Sorted CLI behavior is implemented only when a concrete Track B implementation is linked into the executable and passes command-level tests. Undo remains separate until the reversible command set and inverses are agreed.

The application constructs the concrete SortingService through `make_sorting_service()` and passes it to the dispatcher. The sorted commands are integrated and covered by service, dispatcher and fresh-process CLI tests. The dispatcher returns a nonzero result for `undo` until the supported inverses are jointly defined and wired.

Before merging a Track A or Track B implementation into `main`, both members must:

1. Confirm that public headers and behavior match this contract.
2. Run the relevant unit and CLI suites.
3. Keep the concrete service wired in `main`; do not replace it with a blocker stub.
4. Keep repository persistence, sorting, staging, stash and real-process CLI tests in the aggregate Makefile targets.
5. Record verified integration results in the task board. Leave Undo open until its joint decision and implementation are complete.

## 12. Change request template

Before changing a shared interface, record:

- **Proposed change:**
- **Reason:**
- **Current declaration:**
- **New declaration:**
- **Affected modules/files:**
- **Migration work:**
- **Owner:**
- **Approval from both members:** Pending / Accepted

No dependent implementation should assume a proposed interface until it is accepted.
