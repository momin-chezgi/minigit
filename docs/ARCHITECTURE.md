# Mini-Git Architecture

## System overview

Mini-Git is a C++17 command-line application built around educational data
structures. The commit store is a singly linked list of commit nodes; each node
has at most one parent ID. Branches point to commits in that store. This is a
branching commit graph (a tree or forest), not one globally linear chain and not
a merge DAG. Staging is a custom FIFO queue, and stash and undo use separate
custom LIFO stacks.

The project specification prohibits standard-library containers such as
`std::vector`, `std::list`, `std::queue`, and `std::stack`. Public interfaces may
use value types, callbacks, opaque implementation pointers, and stable IDs.

## Commit and snapshot model

- Each branch owns its own tip ID. A commit created on a branch explicitly names
  that branch's current tip as its parent; it never uses the newest commit in the
  global store as an implicit parent.
- A commit accepts incremental staged file changes. Each change is an upsert or
  a removal. Its complete tracked-file snapshot is materialized by copying the
  parent's snapshot and applying the changes. A root commit starts with an empty
  snapshot.
- `CommitHistory` owns both commit metadata and each resulting file snapshot.
  `for_each_file(commit_id, visitor)` exposes that snapshot; repositories do not
  maintain a second private copy.
- Commit IDs are unique within one history. They are values, not addresses.
  Persistence restores each stored ID explicitly, then generated IDs are checked
  against the loaded history before use.
- Branch names use ASCII letters, digits, `.`, `_`, and `-`; they cannot start with
  `-` or `.`, end with `.`, or contain `..`. `Branch::set_tip` is a value-level
  setter; repository operations enforce that non-empty tips refer to stored
  commits.

## Data structures and ownership

| Component | ADT / representation | Owner | Responsibility |
|---|---|---|---|
| Commit history | Singly linked commit store; parent links use `CommitId` | Member A | Append to explicit parent, materialize snapshots, traverse ancestry |
| Branches | Named references to commit IDs | Member A | Track independent branch tips |
| Repository | Lifecycle facade and in-memory model | Member A | Initialize, expose read-only views, change branch references |
| Persistence | Versioned serialization using stable IDs | Member A, Phase 2 | Load and save repository state |
| Staging area | Custom FIFO queue of file changes | Member B | Verify paths, stage upserts/removals, inspect and dequeue |
| Stash | Custom stack of working-tree and staging snapshots | Member B | Capture and restore temporary state |
| Undo | Separate custom stack of typed prior-state records | Member B | Apply inverses through a caller-supplied handler |
| Sorting | Custom algorithms and temporary storage | Member B | Sort repository branches, active ancestry, or active snapshot |
| Dispatcher | Argument parsing and service routing | Shared; integration by Member A | Invoke public APIs and format CLI output |

Phase 1 is in-memory. `Repository::init` creates `.minigit`; constructing a
`Repository` creates an in-memory model rooted at a path and does not reload
commit data. `commit_staged` updates that model only. `save`, process reload,
and file-restoring checkout belong to Phase 2 and are not implemented yet.
The dispatcher must check `Repository::is_initialized` before commands other
than `init`; direct phase-1 model construction is intentionally usable in tests.

## Worktree, branch switching, and checkout

`switch_branch` changes only which existing branch is active; it does not restore
or rewrite working files. `checkout(commit_id)` is distinct: in Phase 2 it will
restore the selected commit's complete file snapshot and move the active
branch's tip to that commit. It must reject missing commits and preserve both
the working tree and the branch tip if restoration or persistence fails.
Untracked files are preserved; if a target tracked path would overwrite an
untracked file, checkout fails without making changes. Callers must ensure
staging is clean before checkout.

The phase-1 file snapshots contain `FileRecord` metadata (path, size, checksum),
not file bytes. Phase 2 must persist file contents as well as metadata before
checkout can restore working files.

## Module boundaries and visitor contracts

- `model` defines commit and branch values, the commit store, ancestry traversal,
  and complete snapshot access.
- `repository` owns branch references and exposes read-only branch, commit, and
  tracked-file values.
- `staging` owns queue semantics, file-system validation, removals, and queue
  serialization. Its stream format is versioned (`MINIGIT-STAGING 1`) and reads
  replace the queue only after the complete input has been validated.
- `stash` owns full working-tree/staging snapshots and typed undo records.
- `sorting` receives a `Repository` for every operation: all branches, commits
  reachable from its active tip, or files in its active tip's full snapshot.
  Equal commit timestamps are ordered by ID; equal file sizes by path.
- `cli` parses commands, delegates to public interfaces, and formats output. It
  does not manipulate internal nodes, queue links, stack entries, or serialized
  files.

Public visitor APIs reject empty callbacks with `std::invalid_argument`.
Exceptions thrown by callbacks propagate, and read-only traversal does not
modify the visited data. A caller-owned concrete `SortingService` implementation
is passed through `CommandServices`; it can serve multiple repositories because
the repository is an explicit argument to each sorted operation.

## Persistence outline

The repository root contains `.minigit/`. The following Phase-2 layout is a
logical outline, not a byte-level format specification:

```text
.minigit/
├── config                 # format version and repository metadata
├── HEAD                   # active branch name
├── refs/
│   └── branches/          # branch name -> commit ID
├── commits/
│   └── <commit-id>        # metadata, parent ID, complete file snapshot
├── index                  # ordered staging queue changes
├── stash/                 # serialized stash entries
└── undo/                  # serialized typed undo records
```

Default branch name is `main`. Commit links and branch tips use stable IDs, never
memory addresses. Each saved commit has a complete snapshot; staging remains an
incremental change set. Merge commits with two parents, delta storage, and
garbage collection are outside the current phase.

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
```
