# Mini-Git Architecture (Phase 0)

## System overview

Mini-Git is a small C++17 command-line application built around educational data structures. The commit history is a singly linked list, staging is a FIFO queue, and stash and undo use separate LIFO stacks. A repository facade owns durable repository state. The command dispatcher parses arguments and delegates operations through public interfaces; it contains no data-structure, persistence, or file-restoration logic.

The project specification prohibits standard-library containers such as `std::vector`, `std::list`, `std::queue`, and `std::stack`. Implement these structures from scratch. Public interfaces use values, callbacks, opaque implementation pointers, and stable identifiers so each member can work behind a fixed boundary.

## Data structures and ownership

| Component | ADT / representation | Owner | Responsibility |
|---|---|---|---|
| Commit history | Singly linked list; parent links use `CommitId` | Member A | Append commits and traverse ancestors |
| Branches | Named references to commit IDs | Member A | Track branch tips |
| Persistence and repository | Repository facade, serialized stable IDs | Member A | Initialize, load, save, and checkout |
| Staging area | Custom FIFO queue of file records | Member B | Verify paths, stage files, inspect and dequeue |
| Stash | Custom stack of working-tree and staging snapshots | Member B | Capture and restore temporary state |
| Undo | Separate custom stack of reversible command records | Member B | Record supported command effects for reversal |
| Sorting | Custom sorting algorithms and temporary storage | Member B | Sorted branch, commit, and file views |
| Dispatcher | Argument parsing and service routing | Shared; integration by Member A | Invoke public APIs and format CLI output |

Public APIs may use standard-library value types such as `std::string`, `std::filesystem::path`, `std::chrono` types, and `std::function`; the restriction applies to container data structures and sorting implementations.

## Module boundaries

- `model` defines commit and branch values and the commit-history interface.
- `repository` owns repository lifecycle, persistence, branch references, and checkout.
- `staging` owns the queue and file-system validation for staging operations.
- `stash` owns stash snapshots and undo records/stacks.
- `sorting` exposes sorted read operations, implemented with the project's own algorithms.
- `cli` parses commands, delegates to the public interfaces, and formats output. It must not manipulate internal nodes, serialized files, queue links, or stack entries.

The repository, staging, stash, sorting, and dispatcher APIs are independent public boundaries. Repository visitor methods expose read-only branch, commit, and tracked-file values; Member B can build sorted views from them without depending on Member A's internal nodes or serialized representation.

## Dispatcher flow

The dispatcher receives `argc` and `argv`, validates the command shape, calls the appropriate API, formats output, and translates module exceptions into command errors. For example, `add` calls `StagingArea::add`; `commit` passes the staging range to `Repository::commit_staged`; `checkout` calls `Repository::checkout`; stash commands call `StashManager`; and sorted listings call `SortingService`. It does not perform these operations itself.

The dispatcher receives references to service objects in `CommandServices`; the caller owns them and keeps them alive for each dispatch call.

## Persistence outline

The repository root contains `.minigit/`. This is a layout sketch only; it does not lock a byte-level or text serialization format.

```text
.minigit/
├── config                 # format version and repository metadata
├── HEAD                   # active branch name or detached commit ID
├── refs/
│   └── branches/          # branch name -> commit ID
├── commits/
│   └── <commit-id>        # metadata and file snapshot references
├── index                  # ordered staging queue records
├── stash/                 # serialized stash entries
└── undo/                  # serialized undo records
```

Commit parent links and branch tips use stable IDs, never memory addresses. Initial commits can store full snapshots; merge DAGs, delta storage, and garbage collection are out of scope for this phase.

## Directory layout and source ownership

```text
include/minigit/
├── model/commit.hpp
├── repository/repository.hpp
├── staging/staging_area.hpp
├── stash/stash_manager.hpp
├── sorting/sorting_service.hpp
└── cli/command_dispatcher.hpp

src/
├── model/commit.cpp                  # Member A
├── repository/repository.cpp         # Member A
├── staging/staging_area.cpp          # Member B
├── stash/stash_manager.cpp           # Member B
├── sorting/sorting_service.cpp       # Member B
└── cli/command_dispatcher.cpp        # Member A integration

docs/ARCHITECTURE.md
```

