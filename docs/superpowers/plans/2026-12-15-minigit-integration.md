# MiniGit Integration Completion Implementation Plan

> **For agentic workers:** Use the approved integration design in `docs/INTEGRATION_PLAN.md` section 9. Execute task-by-task and verify each deliverable before marking its checklist item complete.

**Goal:** Integrate the implemented repository, staging, stash and sorting modules in the actual executable and satisfy all code-verifiable joint exit criteria, leaving Undo and team-only delivery tasks pending.

**Architecture:** Keep `main` responsible for service composition and persistence loading/saving. Construct the existing concrete `SortingService` through its factory and pass a reference to the dispatcher. Verify persistence and commands both through existing unit tests and through fresh invocations of the real executable.

**Tech Stack:** C++23, GNU Make, standard filesystem and streams, existing project-owned data structures and sorting algorithms.

## Global Constraints

- Preserve the current module boundaries and public APIs except for documentation corrections.
- Do not implement or redefine Undo.
- Do not add optional commands or unrelated refactors.
- Mark criteria complete only after the exact associated tests pass.
- Do not use standard-library containers that replace required custom data structures.

---

### Task 1: Wiring the concrete sorting service

**Files:**
- Modify: `main.cpp`
- Modify: `Makefile`
- Modify: `test/test_cli.cpp`
- Create: `test/test_cli_e2e.cpp`

**Interfaces:**
- Consumes: `std::unique_ptr<minigit::SortingService> minigit::make_sorting_service()`
- Produces: `CommandDispatcher` receives a reference to the factory-created service, whose owner outlives the dispatcher.

- [x] **Step 1: Add a failing real-executable sorting smoke test**

Add a small end-to-end harness that canonicalizes the executable path before
changing directories, creates a temporary repository, and invokes the
executable as a fresh process. Initialize the repository and invoke
`branch`, `log --date-order`, and `ls-files --sort=size`; expect all three to
exit successfully. The branch output must contain `* main`.

Build and run it against the current executable:

```cpp
const auto executable = std::filesystem::canonical(argv[1]);
const auto original_directory = std::filesystem::current_path();
std::filesystem::current_path(temp_root);
const int status = std::system(("\"" + executable.string() +
                                "\" branch > branch.out 2> branch.err").c_str());
std::filesystem::current_path(original_directory);
expect(status == 0, "branch command should succeed");
```

Add a Make rule so the test runs against the actual application:

```make
test_cli_e2e: test/test_cli_e2e.cpp minigit
	$(CXX) $(CXXFLAGS) $< -o $@
	./test_cli_e2e ./minigit
```

- [x] **Step 2: Run the smoke test and confirm it fails against the current stub**

Run: `make test_cli_e2e && ./test_cli_e2e ./minigit`

Expected: The `branch` process exits nonzero and reports the Track B sorting blocker.

- [x] **Step 3: Wire the concrete factory in application composition**

In `main.cpp`, remove `UnimplementedSortingService` and replace its construction with:

```cpp
auto sorting = minigit::make_sorting_service();
```

Pass `*sorting` in `CommandServices`; keep `sorting` in the same scope as the dispatcher so the referenced object remains alive throughout `run`.

- [x] **Step 4: Replace blocker assertions with real dispatcher expectations**

Update the CLI test fixture to construct the factory service:

```cpp
auto sorting = make_sorting_service();
CommandDispatcher dispatcher({repo, staging, stash, *sorting});
```

Replace blocker assertions with success assertions for `branch`, `log --date-order`, and `ls-files --sort=size`. Include a branch and a staged commit with files of different sizes so the CLI output demonstrates the sorted views.

- [x] **Step 5: Run focused sorting, CLI and application tests**

Run: `make test_cli test_sorting_service test_cli_e2e && ./test_cli && ./test_sorting_service && ./test_cli_e2e ./minigit`

Expected: All three suites report success, and no sorting command reports a Track B blocker.

### Task 2: Adding real-process integration coverage and persistence targets

**Files:**
- Modify: `Makefile`
- Test: `test/test_fnv1a.cpp`
- Test: `test/test_repository_storage.cpp`
- Test: `test/test_repository_persistence.cpp`

**Interfaces:**
- Consumes: The `minigit` executable built by the `minigit` Make target.
- Produces: `test_cli_e2e` launches independent CLI processes in a temporary repository and checks exit codes, output files, repository contents and restored working files.

- [x] **Step 1: Extend the harness to cover persistence and stash workflows**

Extend the smoke harness to run each command with the temporary directory as the process working directory. For each invocation, redirect stdout and stderr to files in the temporary directory, assert a zero exit status for valid commands, and read those files for expected output.

Exercise this sequence with separate executable invocations:

1. `init`; create `b.txt` with five bytes and `a.txt` with one byte.
2. `add b.txt`, then a later `status`; assert `U b.txt` remains staged after process exit.
3. `add a.txt`, `status`, and `commit -m initial`; verify the stage file is empty after commit.
4. Start another process with `status`, verify it is empty; add/commit an update to `b.txt`, then `checkout c1` and verify `b.txt` contains its original bytes.
5. Run `branch`, `log --date-order`, and `ls-files --sort=size`; verify successful status and expected CLI output. Exact ordering and timestamp tie-breaks are asserted by `test_sorting_service`.
6. Create and stage a working file, run `stash`, change the file, run `stash pop`, and verify both file bytes and staged status are restored.
7. Remove the temporary directory and restore the original process working directory on both success and exception paths.

Build and run the test with the existing executable:

```make
test_cli_e2e: test/test_cli_e2e.cpp minigit
	$(CXX) $(CXXFLAGS) $< -o $@
	./test_cli_e2e ./minigit
```

Run: `make test_cli_e2e`

Expected: The real executable preserves staged state between invocations, restores checkout bytes, prints sorted views, and restores stash plus staging state.

- [x] **Step 2: Add existing persistence and checksum tests to the Makefile**

Add targets compiling the existing sources:

```make
test_fnv1a: test/test_fnv1a.cpp src/repository/detail/fnv1a.cpp src/repository/detail/fnv1a.hpp
	$(CXX) $(CXXFLAGS) $< src/repository/detail/fnv1a.cpp -o $@

test_repository_storage: test/test_repository_storage.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_repository_persistence: test/test_repository_persistence.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@
```

List the checksum and persistence targets and `test_cli_e2e` in `.PHONY` and prerequisites of `all`. Add their test executables to the `run` recipes.

- [x] **Step 3: Run persistence and real-process tests**

Run: `make test_fnv1a test_repository_storage test_repository_persistence test_cli_e2e && ./test_fnv1a && ./test_repository_storage && ./test_repository_persistence && ./test_cli_e2e ./minigit`

Expected: The checksum, repository storage and restart programs exit successfully; the restart test confirms persisted repository state in a separate process; the end-to-end harness passes.

### Task 3: Making clean-build verification portable

**Files:**
- Modify: `Makefile`

- [x] **Step 1: Make clean remove the project’s generated binaries**

Use GNU Make’s `$(RM)` rather than the Windows-only `del` command. Remove both extensionless executable names used on Linux and `.exe` names used by Windows builds, including all test targets added in Task 2.

- [x] **Step 2: Verify cleanup and a complete rebuild**

Run: `make clean && make run`

Expected: `clean` removes generated binaries without shell errors; all unit, persistence, CLI, header and module checks build and pass from a clean state.

### Task 4: Reconciling contracts and completion records

**Files:**
- Modify: `docs/INTERFACE_CONTRACT.md`
- Modify: `docs/DECISIONS.md`
- Modify: `docs/ARCHITECTURE.md`
- Modify: `README.md`
- Modify: `docs/EXECUTION_PLAN.md`
- Modify: `docs/TASK_BOARD.md`
- Modify: `docs/Phases.md`
- Modify: `docs/INTEGRATION_PLAN.md`

- [x] **Step 1: Align documentation with public declarations and runtime behavior**

Document the no-argument `make_sorting_service()` factory and the actual `UndoRecord` fields. State that Undo semantics and CLI behavior remain deferred. Correct the README and architecture descriptions to show that sorting commands use the concrete service and list the actual aggregate test coverage.

- [x] **Step 2: Update execution and task statuses from test evidence**

Record results for independent staging/repository tests, persistence after restart, stash LIFO restoration, `.minigit` exclusion, sorting algorithm choices, executable integration, and the clean build. Keep Undo and its dependent criteria pending. Keep submission ZIP creation and oral rehearsal pending as team-only items.

- [x] **Step 3: Check documentation consistency**

Run: `git diff --check`

Expected: No whitespace errors; README, architecture, interface contract, task board, execution plan and integration plan describe the same implemented behavior and remaining Undo blocker.
