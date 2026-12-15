# Mini-Git Architecture

## 1. System overview

MiniGit is a C++23 command-line application built around educational data structures. The commit history uses a custom singly linked list, staging uses a custom FIFO queue, and stash and undo use custom LIFO stacks. A Repository facade owns repository state and persistence. The command dispatcher validates command arguments and delegates operations through public interfaces; it must not implement data structures, persistence, or file restoration itself.

The project specification prohibits standard-library containers such as `std::vector`, `std::list`, `std::queue`, and `std::stack`. Required structures, traversers, and sorting algorithms must be implemented from scratch. Standard-library value types, streams, filesystem utilities, callbacks, and smart pointers may be used where they do not replace a required data structure.

## 2. Data structures and ownership

| Component      | ADT / representation                                                 | Owner                   | Responsibility                                   |
| -------------- | -------------------------------------------------------------------- | ----------------------- | ------------------------------------------------ |
| Commit history | Custom singly linked list; parent links use stable `CommitId` values | Member A                | Append commits and traverse ancestors            |
| Branches       | Named references to commit IDs                                       | Member A                | Track branch tips                                |
| Repository     | Facade over model, filesystem and serialized state                   | Member A                | Initialize, load, save and checkout              |
| StagingArea    | Custom FIFO queue of `FileRecord` values                             | Member B                | Validate paths, stage files, inspect and dequeue |
| Stash          | Custom stack of working-tree and staging snapshots                   | Member B                | Capture and restore temporary state              |
| Undo           | Separate custom stack of reversible command records                  | Member B                | Record agreed supported command effects          |
| SortingService | Custom sorting algorithms over temporary custom storage              | Member B                | Produce sorted branch, commit and file views     |
| Dispatcher     | Argument parsing and service routing                                 | Member A; shared review | Invoke public APIs and format CLI output         |

## 3. Module boundaries

- `model` defines commit and branch values and the commit-history abstraction.
- `repository` owns repository lifecycle, persistence, branch references, commit creation and checkout.
- `staging` owns the queue and file-system validation for staging operations.
- `stash` owns working snapshots, stash operations and undo records/stacks.
- `sorting` exposes sorted read operations implemented with project-owned algorithms.
- `cli` parses commands, delegates to public interfaces and formats output.

Repository visitor methods expose read-only branch, commit and tracked-file values. Sorting must consume these visitors rather than access Repository's private linked-list nodes or serialized files.

The dispatcher receives references to service objects through `CommandServices`. The caller owns those services and must keep them alive during dispatch.

## 4. Current source layout and ownership

```text
include/minigit/
├── model/commit.hpp
├── model/branch.hpp
├── repository/repository.hpp
├── staging/staging_area.hpp
├── stash/stash_manager.hpp
├── sorting/sorting_service.hpp
└── cli/command_dispatcher.hpp

src/
├── model/commit.cpp                  # Member A
├── model/branch.cpp                  # Member A
├── repository/repository.cpp         # Member A
├── repository/detail/repository_storage.cpp  # Member A
├── repository/detail/repository_storage.hpp  # Member A
├── repository/detail/fnv1a.cpp       # Member A
├── repository/detail/fnv1a.hpp       # Member A
├── staging/staging_area.cpp          # Member B
├── stash/stash_manager.cpp           # Member B
├── sorting/sorting_service.cpp       # Member B
└── cli/command_dispatcher.cpp        # Member A integration

src/staging/detail/                   # Queue implementation
src/stash/detail/                     # Stack implementation
src/sorting/detail/                   # Sorting implementations

test/
├── public_headers_compile.cpp
├── test_commit_branch_repository.cpp
├── test_fnv1a.cpp
├── test_repository_storage.cpp
├── test_repository_persistence.cpp
├── test_queue.cpp
├── test_stack.cpp
├── test_sort.cpp
├── test_sorting_service.cpp
├── test_cli.cpp
└── test_cli_e2e.cpp
```

## 5. Runtime command flow

The intended flow is:

1. `main` validates whether the invocation is `init` or a repository command.
2. For `init`, the application initializes the repository without trying to open an existing one.
3. For other commands, the application opens Repository and loads persisted state.
4. The application constructs StagingArea, StashManager and a concrete SortingService.
5. CommandDispatcher validates arguments and delegates to the relevant service.
6. A mutating service persists its state according to the agreed contract.
7. The dispatcher formats success or error output and returns an exit code.

Examples:

- `add` calls `StagingArea::add`.
- `status` visits the staging queue without dequeuing entries.
- `commit` passes the staged range to `Repository::commit_staged`; staging is cleared only after the repository operation succeeds.
- `checkout` calls `Repository::checkout`.
- `stash` and `stash pop` call StashManager.
- Sorted listings call SortingService.

## 6. Persistence layout

The repository root contains `.minigit/`. Member A implements this versioned, file-based layout, and the shared staging/repository checksum contract uses FNV-1a 64.

```text
.minigit/
├── config
├── state
├── commits/
│   └── <commit-id>/
│       ├── metadata
│       └── files/
│           └── <16-character-fnv1a-digest>.bin
└── tmp/
```

The repository uses counter-style commit IDs such as `c1` and `c2`; these are distinct from file-content digests. Its config declares `payload-digest fnv1a-64`. Each commit's versioned metadata maps repository-relative paths to files named by the 16-character lowercase FNV-1a 64 digest of their raw bytes. The payload bytes are stored unchanged. With per-commit `files/` directories, this does not deduplicate identical content across commits.

Stable IDs, not memory addresses, are persisted for commits and branch references. Full file snapshots are used for the MVP. Delta storage, merge DAGs and garbage collection are outside the MVP.

A `FileRecord` contains a repository-relative path, size and checksum; it does not contain file bytes. Staging records a 16-character lowercase FNV-1a 64 checksum of raw file bytes, and commit creation verifies the current file matches that checksum before storing its bytes. If a staged file has changed since `add`, commit fails and asks the user to stage it again.

The `.minigit` directory must never be included in working-tree or stash snapshots.

## 7. Build and test status

The Makefile uses `-std=c++23`. The `header-check` target checks public-header syntax, and `module-check` checks module translation units for syntax. These checks do not prove that the complete application links or that CLI behavior works.

`main` constructs the concrete sorting service with `make_sorting_service()` and passes it to the dispatcher. Branch listing uses Insertion Sort, date-ordered log uses Merge Sort, and file-size listing uses Radix Sort. Undo remains explicitly unsupported while its reversible command set and inverse behavior are undecided.

`make all` builds the application and test executables and runs header/module syntax checks. `make run` executes the data-structure, sorting, FNV-1a, repository storage and restart, staging, stash, sorting-service, dispatcher CLI and `test_cli_e2e` suites; the latter invokes the actual `minigit` executable in a temporary repository across separate processes. `make clean` removes generated executables with GNU Make's `$(RM)`.

## 8. Design constraints

- Do not expose internal node pointers across module boundaries.
- Use stable IDs for persisted references.
- Do not clear staging before a commit is successfully created and persisted.
- Do not restore or recursively copy `.minigit` as working-tree content.
- Keep sorting implementations within the custom-algorithm requirement.
- Avoid adding optional Git features before the mandatory command set works.

For task-level ownership and current completion status, see `docs/TASK_BOARD.md` and `docs/EXECUTION_PLAN.md`.
