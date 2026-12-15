# minigit

An educational project aimed at building a minimal Git-like version control system in C++23.

MiniGit is built around project-owned data structures: a custom singly linked commit
history, a FIFO staging queue, LIFO stash and undo stacks, and custom sorting
algorithms. Repository metadata and file snapshots are persisted under `.minigit/`.

The project uses C++23 for the official implementation and build targets.

## Build and test

Requirements:
- C++23 compiler (GCC 13+ or Clang 16+ recommended)
- GNU Make

```sh
make all   # build test executables, run header/module checks, build ./minigit
make run   # build everything and run the test suites configured in the Makefile
```

`make run` executes the stack, queue, sorting-algorithm, commit/branch
repository, staging-area and stash-manager suites. It does not launch the
`minigit` executable.

The CLI integration suite is available on `momin`:

```sh
make test_cli
./test_cli
```

## CLI reference

```text
minigit <command> [arguments]
```

Run every command except `init` from a directory that contains `.minigit`. The
default branch is `main`.

| Command | Purpose | Availability |
|---|---|---|
| `minigit init` | Create `.minigit` in the current directory. | Implemented |
| `minigit add <file>` | Stage a regular file below the repository root. | Implemented |
| `minigit rm <file>` | Stage removal of a tracked path. | Implemented |
| `minigit status` | Show staged changes without removing them. | Implemented |
| `minigit commit -m "<message>"` | Create a commit from the staged changes. | Implemented |
| `minigit checkout <commit-id>` | Restore a commit snapshot and move the active branch tip. | Implemented |
| `minigit branch` | List branches in ascending alphabetical order. | Not integrated: concrete SortingService is pending |
| `minigit log --date-order` | List reachable commits by ascending timestamp. | Not integrated: concrete SortingService is pending |
| `minigit ls-files --sort=size` | List tracked files by ascending size. | Not integrated: concrete SortingService is pending |
| `minigit stash` | Push the working tree and staging state onto the stash stack. | Implemented |
| `minigit stash pop` | Restore and remove the newest stash entry. | Implemented |
| `minigit undo` | Reverse the most recent supported command. | Not integrated: undo scope and inverses are pending |
| `minigit gc` | Remove unreachable commits. | Optional; not implemented |

### Command behavior

- `init` creates `.minigit` and reports when the repository already exists. All
  other commands fail clearly when the current directory is not initialized.
- `add` validates a regular file below the working root, records its size and
  FNV-1a 64 checksum, and rejects absolute, escaping or `.minigit` paths. Re-adding
  an already staged upsert keeps its queue position.
- `rm` stages a removal marker without requiring the file to exist. Staging the
  same path again replaces its queued change at the same position.
- `status` prints `U <path>` for staged upserts and `R <path>` for staged removals.
- `commit -m` consumes the staged changes only after commit creation and persistence
  succeed. If a staged file changed after `add`, the commit fails and the file must
  be staged again. The new commit's parent is the active branch tip.
- `checkout` requires an empty staging area. It restores the target snapshot and
  moves the active branch tip to that commit; detached HEAD is not supported.
  Existing tracked modifications and untracked target collisions are rejected
  before the working tree is changed.
- `branch` marks the active branch with `*`. Branch names will be sorted with an
  allowed comparison sort when the concrete SortingService is integrated.
- `log --date-order` prints commits oldest to newest by timestamp, with commit ID as
  the deterministic tie-breaker.
- `ls-files --sort=size` prints the active tip's tracked files by ascending size,
  with path as the deterministic tie-breaker.
- `stash` captures working files and the staging queue, excluding `.minigit`.
  `stash pop` restores the newest entry and removes it only after restoration
  succeeds.
- `undo` uses a separate LIFO command-history stack. A supported inverse operation
  set and CLI wiring are still pending.
- Exit status is `0` on success and nonzero for syntax, validation or operation
  errors. A repeated `init` is a warning but still exits `0`.

### Example workflow

```sh
mkdir demo
cd demo

minigit init
printf 'hello\n' > hello.txt
minigit add hello.txt
minigit status
minigit commit -m "Initial commit"

# Sorting commands are defined in the CLI but remain Track B integration blockers.
minigit log --date-order
minigit ls-files --sort=size
minigit branch

minigit stash
minigit stash pop
```

## Branch and integration contract

The repository uses three integration roles:

- `main` is the stable integration branch and final merge target.
- `momin` is the Track A implementation branch for CommitHistory, Repository,
  persistence, snapshots, checkout and CLI composition.
- `yasin` is the Track B implementation branch for StagingArea, stash/undo and
  the concrete SortingService.

Track A is implemented on `momin`, including repository persistence, checkout,
the dispatcher and CLI tests. Track B staging and stash implementation is present
and tested, but the concrete SortingService and undo inverses are not integrated.
The executable may therefore build and run repository/staging/stash workflows while
reporting a nonzero error for sorting and undo commands that remain unimplemented.

Before changes are merged into `main`, public interface changes must be reflected
in `docs/INTERFACE_CONTRACT.md` and accepted by both members. `main` must contain
the concrete SortingService and all required command implementations before the
sorted commands or undo are described as supported.
