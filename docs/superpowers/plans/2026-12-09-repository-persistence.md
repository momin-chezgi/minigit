# Repository Persistence and Checkout Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task with verification checkpoints.

**Goal:** Implement Member A's repository initialization, load/save persistence, full commit snapshots, stable commit IDs, and safe simplified checkout.

**Architecture:** Add a private repository-storage component that encodes versioned text metadata and per-commit raw payload files. `Repository` owns an in-memory model plus full snapshot bytes, delegates disk transactions to the storage component, and publishes one root state manifest last. Checkout preflights conflicts, prepares backups and target files, restores the working tree, and persists the new branch tip with rollback on failure.

**Tech Stack:** C++17, `std::filesystem`, OpenSSL EVP SHA-256, Makefile, assertion-based C++ tests.

## Global Constraints

- Persist repository metadata and file payloads only inside `.minigit`.
- Commit IDs are counter-style (`c1`, `c2`, ...); SHA-256 is only for raw file bytes and payload names.
- `save()` is the explicit persistence boundary; the destructor does not save.
- Save must publish the new state atomically without replacing valid on-disk state with partial state.
- Store complete snapshots; do not add compression, delta storage, SQL, merge, or cross-commit blob deduplication.
- Checkout restores the target snapshot and moves the active branch tip; it is not detached HEAD.
- Reject checkout conflicts that would overwrite modified tracked files or conflicting untracked files.
- Do not implement Member B's staging serialization, stash/undo persistence, or sorting.
- The project currently builds with `-std=c++17`; use the existing Makefile and public API patterns.

---

## File Map

| File | Responsibility |
|---|---|
| `src/repository/detail/sha256.hpp` | Private SHA-256 function declaration. |
| `src/repository/detail/sha256.cpp` | OpenSSL EVP hashing and lowercase hex formatting. |
| `src/repository/detail/repository_storage.hpp` | Private persistence value types and storage API. |
| `src/repository/detail/repository_storage.cpp` | Versioned metadata codec, validation, initialization, load, and atomic save. |
| `src/repository/repository.cpp` | Repository lifecycle, in-memory snapshot composition, branch/ID state, and checkout transaction. |
| `include/minigit/repository/repository.hpp` | Update constructor, init, save, and checkout API documentation to match Phase 2. |
| `test/test_sha256.cpp` | Known-vector and binary-input hash tests. |
| `test/test_repository_storage.cpp` | Storage-format, corruption, and atomic-publication tests. |
| `test/test_commit_branch_repository.cpp` | Adapt existing Repository tests to initialized temporary repositories and real file bytes; retain CommitHistory tests. |
| `test/test_repository_persistence.cpp` | Public API round trips, checkout behavior, and a fresh-process reload check. |
| `Makefile` | Link `libcrypto`, compile new modules, and run the new targeted tests. |
| `docs/ARCHITECTURE.md` | Record the implemented Member A format while keeping Member B's checksum confirmation explicit. |
| `docs/INTERFACE_CONTRACT.md` | Update only Member A's implemented persistence details; do not mark shared checksum behavior jointly accepted without Member B confirmation. |

## Private Interfaces

Add these declarations to `src/repository/detail/sha256.hpp`:

```cpp
#pragma once

#include <string>
#include <string_view>

namespace minigit::repository_detail {

std::string sha256_hex(std::string_view bytes);

} // namespace minigit::repository_detail
```

Add these persistence values and functions to `src/repository/detail/repository_storage.hpp`:

```cpp
#pragma once

#include "minigit/model/commit_branch.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace minigit::repository_detail {

struct StoredFile {
    FileRecord record;
    std::string bytes;
};

struct StoredCommit {
    CommitInfo info;
    std::vector<StoredFile> files;
};

struct RepositoryState {
    std::vector<StoredCommit> commits;
    std::vector<BranchInfo> branches;
    BranchName active_branch;
    std::uint64_t next_commit_number = 1;
};

void initialize(const std::filesystem::path& metadata_directory);
auto load(const std::filesystem::path& metadata_directory) -> RepositoryState;
void save(
    const std::filesystem::path& metadata_directory,
    const RepositoryState& state);

} // namespace minigit::repository_detail
```

`StoredCommit::files` is a complete snapshot, not an incremental change list. Every stored `FileRecord` has `change == FileRecord::Change::upsert`, and its checksum is the lowercase SHA-256 digest of `StoredFile::bytes`.

## Task 1: Add OpenSSL SHA-256 Utility

**Files:**
- Create: `src/repository/detail/sha256.hpp`
- Create: `src/repository/detail/sha256.cpp`
- Create: `test/test_sha256.cpp`
- Modify: `Makefile`

**Interfaces:**
- Produces `minigit::repository_detail::sha256_hex(std::string_view) -> std::string`.
- Returns exactly 64 lowercase hexadecimal characters for SHA-256.
- Throws `std::runtime_error` if OpenSSL cannot allocate or complete the digest operation.

- [ ] **Step 1: Write failing digest-vector tests**

Add assertions for the empty string, `"abc"`, and a three-byte string containing a zero byte. Use these known results:

```cpp
assert(sha256_hex("") ==
       "e3b0c44298fc1c149afbf4c8996fb924"
       "27ae41e4649b934ca495991b7852b855");
assert(sha256_hex("abc") ==
       "ba7816bf8f01cfea414140de5dae2223"
       "b00361a396177a9cb410ff61f20015ad");
assert(sha256_hex(std::string("a\0b", 3)).size() == 64);
```

- [ ] **Step 2: Run the new test target and confirm it fails to compile**

Add `LDLIBS ?= -lcrypto` and a `test_sha256` Makefile target that compiles `test/test_sha256.cpp` with `src/repository/detail/sha256.cpp` and links `$(LDLIBS)`.

Run: `make test_sha256`

Expected: compilation fails because the SHA-256 header/source do not exist yet.

- [ ] **Step 3: Implement the OpenSSL EVP digest**

Use `EVP_MD_CTX_new`, `EVP_DigestInit_ex(..., EVP_sha256(), ...)`, `EVP_DigestUpdate`, and `EVP_DigestFinal_ex`. Manage `EVP_MD_CTX` with a `std::unique_ptr` custom deleter; convert each output byte to two lowercase hex digits. Check each OpenSSL return value and throw on failure. Do not use deprecated low-level SHA functions.

The implementation must follow this byte-preserving shape:

```cpp
struct EvpContextDeleter {
    void operator()(EVP_MD_CTX* context) const noexcept {
        EVP_MD_CTX_free(context);
    }
};

std::string sha256_hex(std::string_view bytes) {
    std::unique_ptr<EVP_MD_CTX, EvpContextDeleter> context(EVP_MD_CTX_new());
    if (!context)
        throw std::runtime_error("unable to allocate SHA-256 context");
    if (EVP_DigestInit_ex(context.get(), EVP_sha256(), nullptr) != 1 ||
        (!bytes.empty() &&
         EVP_DigestUpdate(context.get(), bytes.data(), bytes.size()) != 1))
        throw std::runtime_error("unable to compute SHA-256");

    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_size = 0;
    if (EVP_DigestFinal_ex(context.get(), digest, &digest_size) != 1)
        throw std::runtime_error("unable to compute SHA-256");

    static constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(digest_size * 2);
    for (unsigned int index = 0; index < digest_size; ++index) {
        result.push_back(digits[digest[index] >> 4]);
        result.push_back(digits[digest[index] & 0x0f]);
    }
    return result;
}
```

Include `<memory>`, `<stdexcept>`, and `<openssl/evp.h>` in the implementation file.

- [ ] **Step 4: Run the digest test**

Run: `make test_sha256 && ./test_sha256`

Expected: the test builds and exits with status 0.

- [ ] **Step 5: Commit the isolated utility**

```bash
git add src/repository/detail/sha256.hpp src/repository/detail/sha256.cpp test/test_sha256.cpp Makefile
git commit -m "feat: add OpenSSL SHA-256 helper" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 2: Define and Test the Persistence Metadata Codec

**Files:**
- Create: `src/repository/detail/repository_storage.hpp`
- Create: `src/repository/detail/repository_storage.cpp`
- Create: `test/test_repository_storage.cpp`
- Modify: `Makefile`

**Interfaces:**
- Consumes the value types in the Private Interfaces section and `sha256_hex`.
- Produces strict readers/writers for config, state, and per-commit metadata.
- The state file field order is: version marker, active branch, next ID, branch count and ordered branch records, commit count and ordered commit IDs.
- Commit metadata field order is: version marker, commit ID, parent ID, timestamp nanoseconds, message, file count, ordered full-snapshot entries.

- [ ] **Step 1: Add round-trip and malformed-input tests**

Create a `RepositoryState` fixture with an unborn `main`, `next_commit_number == 1`, and no commits. Add a committed fixture containing a message with spaces/newline and a file path containing spaces, plus raw bytes containing `'\0'`. Verify `load` returns equal values after writing. Add malformed cases for unsupported version, truncated length-prefixed string, invalid UTF-8, invalid digest, duplicate path, duplicate ID, and trailing non-whitespace data. Add the `test_repository_storage` target with the storage and SHA source files so Step 2 has a target to run.

- [ ] **Step 2: Run the storage test before implementation**

Run: `make test_repository_storage`

Expected: compilation fails because the private storage API does not exist.

- [ ] **Step 3: Implement checked text-field helpers**

In `repository_storage.cpp`, implement internal helpers that:

```cpp
void write_string(std::ostream& out, std::string_view value);
auto read_string(std::istream& in) -> std::string;
void write_count(std::ostream& out, std::size_t count);
auto read_count(std::istream& in) -> std::size_t;
```

Write a decimal byte length and newline, the exact UTF-8 bytes, then one newline. Parse decimal values with `std::from_chars`; reject empty, overflowing, malformed, truncated, or invalid UTF-8 fields. Set `kMaxMetadataStringBytes` to 16 MiB and `kMaxCollectionCount` to 1,000,000; reject larger lengths/counts before allocating containers. Reject non-whitespace trailing data.

Implement the field writer this way:

```cpp
void write_string(std::ostream& out, std::string_view value) {
    out << value.size() << '\n';
    if (!value.empty())
        out.write(value.data(), static_cast<std::streamsize>(value.size()));
    out.put('\n');
    if (!out)
        throw std::runtime_error("failed to write repository metadata");
}
```

For `read_string`, read one decimal-length line with `std::getline`, parse the entire line using `std::from_chars`, allocate exactly the declared number of bytes, call `read`, require the following byte to be `'\n'`, then reject invalid UTF-8. Test overlong UTF-8, surrogate encodings, and code points above U+10FFFF.

- [ ] **Step 4: Implement versioned config, state, and commit codecs**

Write explicit version markers for config, root state, and commit metadata. Serialize branches in creation order and commits parent-first. Serialize each full snapshot record as path, decimal byte size, and lowercase SHA-256 digest. Reject duplicate branches, duplicate commits, duplicate paths, unsupported changes, invalid IDs, invalid digests, invalid timestamps, and parent IDs not already loaded.

Use these exact headers and field order:

```text
MINIGIT-CONFIG 1\n
counter-id-format 1\n
payload-digest sha256\n

MINIGIT-STATE 1\n
<active branch string>\n
<next counter decimal>\n
<branch count decimal>\n
<branch name string><branch tip string>   repeated branch count times
<commit count decimal>\n
<commit ID string>                        repeated commit count times

MINIGIT-COMMIT 1\n
<commit ID string><parent ID string>
<timestamp nanoseconds decimal>\n
<message string>
<file count decimal>\n
<path string><size decimal>\n<64-char lowercase digest>\n  repeated file count times
```

Each `<string>` uses the byte-length encoding from Step 3. Empty strings are permitted only for an unborn branch tip and a root commit's parent ID. After the declared records, accept only whitespace.

- [ ] **Step 5: Run codec tests**

Run: `make test_repository_storage && ./test_repository_storage`

Expected: round-trip and malformed-input tests pass; no parser accepts truncated or trailing non-whitespace data.

- [ ] **Step 6: Commit the codec**

```bash
git add src/repository/detail/repository_storage.hpp src/repository/detail/repository_storage.cpp test/test_repository_storage.cpp Makefile
git commit -m "feat: add repository metadata codec" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 3: Persist Payloads and Publish State Atomically

**Files:**
- Modify: `src/repository/detail/repository_storage.cpp`
- Modify: `test/test_repository_storage.cpp`
- Modify: `Makefile`

**Interfaces:**
- `initialize(metadata_directory)` creates config, an empty state with unborn `main`, `commits/`, and `tmp/`.
- `load(metadata_directory)` reads only commit IDs listed in `state`, then validates each commit metadata and payload.
- `save(metadata_directory, state)` writes complete commit directories before atomically replacing root `state`.

- [ ] **Step 1: Add filesystem behavior tests**

Test initialization and reload, a full commit snapshot with multiple payloads, same-content payload reuse inside one commit, missing payload rejection, size/hash mismatch rejection, and a save failure that leaves the prior state loadable. For a deterministic pre-publication failure, replace the expected `.minigit/tmp` directory with a regular file before saving a new commit.

- [ ] **Step 2: Implement atomic initialization**

Have `Repository::init` create a unique temporary sibling directory, call `initialize` there, and rename it to `.minigit` only after config and empty state are complete. Preserve `false` for an existing `.minigit` directory. On error, remove only the temporary directory created by this invocation and propagate the original filesystem error.

Use this operation order so a failed init never exposes a partial `.minigit`:

```cpp
const auto temporary = root / unique_temp_name(".minigit-init");
try {
    std::filesystem::create_directory(temporary);
    repository_detail::initialize(temporary);
    std::filesystem::rename(temporary, root / ".minigit");
    return true;
} catch (...) {
    std::error_code cleanup_error;
    std::filesystem::remove_all(temporary, cleanup_error);
    throw;
}
```

`unique_temp_name(prefix)` combines a steady-clock tick and process-local atomic counter, then checks that the sibling path does not exist. `init` first verifies the working root is a directory and checks `.minigit` with the existing already-initialized semantics. The cleanup path is only the exact temporary directory created by this invocation.

- [ ] **Step 3: Implement payload validation and loading**

For each state-listed commit, read its metadata and each referenced `files/<digest>.bin` in binary mode. Verify the digest has 64 lowercase hex characters, recompute SHA-256 over the exact bytes, verify byte size, and reject missing, mismatched, or escaping files. Ignore unreferenced commit directories and temporary files.

Read payload bytes without text conversion:

```cpp
std::ifstream input(payload_path, std::ios::binary);
if (!input)
    throw std::runtime_error("unable to open repository payload");
std::string bytes(
    std::istreambuf_iterator<char>(input),
    std::istreambuf_iterator<char>());
if (input.bad() || bytes.size() != stored_file.record.size_bytes ||
    sha256_hex(bytes) != stored_file.record.checksum)
    throw std::runtime_error("repository payload validation failed");
```

- [ ] **Step 4: Implement transaction publication**

Write each new commit to a unique temporary directory under `.minigit/tmp/`; flush and close all streams, validate the completed directory, then rename it to `commits/<id>/` on the same filesystem. Write the new complete catalog to a unique temporary file beside `state`. Publish it last with a platform-appropriate atomic replacement helper; never delete the old `state` first. If an unreferenced complete commit directory already exists from a prior failed save, verify it matches and reuse it.

Keep the root state as the sole publication point:

```cpp
for (const auto& commit : state.commits)
    write_or_verify_commit_directory(metadata_directory, commit);

const auto temporary_state = write_state_temp(metadata_directory, state);
atomic_replace_file(temporary_state, metadata_directory / "state");
```

`write_or_verify_commit_directory` writes payloads and metadata into a unique directory under `tmp/`, closes and validates all files, then renames that directory to `commits/<id>/`. If the final directory already exists, compare its commit metadata and referenced payload hashes with the in-memory commit; reuse it only when it exactly matches, otherwise report corruption. This also handles a complete unreferenced directory from a prior failed save. `write_state_temp` uses a unique sibling filename. On POSIX, `atomic_replace_file` calls `rename()` with source and destination on the same filesystem. On Windows, use `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`. Convert either platform's failure into an explicit filesystem error and leave the previous `state` untouched. Concurrent writers to one repository are not supported.

- [ ] **Step 5: Verify failure preserves the previous state**

Run: `make test_repository_storage && ./test_repository_storage`

Expected: after the forced failure, loading the repository still returns exactly the previously published state; a later successful save publishes the new state.

- [ ] **Step 6: Commit the storage layer**

```bash
git add src/repository/detail/repository_storage.cpp test/test_repository_storage.cpp Makefile
git commit -m "feat: persist repository snapshots atomically" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 4: Integrate Repository Initialization and Loading

**Files:**
- Modify: `src/repository/repository.cpp`
- Modify: `include/minigit/repository/repository.hpp`
- Modify: `test/test_commit_branch_repository.cpp`
- Modify: `Makefile`

**Interfaces:**
- `Repository(root)` requires a valid initialized `.minigit` and loads all persisted state.
- `Repository::init(root)` delegates metadata creation to the storage layer.
- `is_initialized(root)` retains its current directory-existence behavior.
- `Repository::save()` delegates to storage after constructing a complete `RepositoryState`.
- A private `SnapshotRange` adapts `std::vector<StoredFile>` to `FileRecordRange`.

- [ ] **Step 1: Update tests to use initialized temporary roots**

Add a test-only RAII temporary-directory helper. In the existing Repository tests, create a working root, call `Repository::init(root)`, then construct Repository from that root. Keep direct `CommitHistory` tests independent of filesystem state.

- [ ] **Step 2: Add failing lifecycle tests**

Test that init creates a valid root with unborn `main`, repeated init returns false, constructor loads the empty repository, uninitialized construction throws, malformed state throws, and moves preserve the loaded repository.

- [ ] **Step 3: Implement the Repository constructor and init**

Replace the in-memory-only `Impl` constructor with loading from `repository_detail::load(root / ".minigit")`. Reconstruct commits in saved parent-first order using explicit IDs, parent IDs, timestamps, and full-snapshot `FileRecordRange` adapters. Reconstruct branches in creation order and restore the active branch by name. Build temporary state first and publish it to `Impl` only after all validation succeeds.

The reconstruction loop must use the persisted ID and parent rather than generating a new ID:

```cpp
class SnapshotRange final : public FileRecordRange {
public:
    explicit SnapshotRange(const std::vector<StoredFile>& files) : files_(files) {}
    void for_each(const Visitor& visitor) const override {
        for (const auto& file : files_)
            visitor(file.record);
    }
private:
    const std::vector<StoredFile>& files_;
};

for (const auto& stored : persisted.commits) {
    SnapshotRange files(stored.files);
    history.append(
        stored.info.message,
        files,
        stored.info.parent_id,
        stored.info.timestamp,
        stored.info.id);
}
```

- [ ] **Step 4: Preserve branch creation order**

Change `create_branch()` to append its node after the existing branch list rather than prepending. Add a test that visits branches in creation order before and after reload.

Use a pointer-to-link traversal so the empty and non-empty cases share one insertion path:

```cpp
auto node = std::make_unique<BranchNode>(std::move(validated));
BranchNode** insertion = &impl_->branches;
while (*insertion)
    insertion = &(*insertion)->next;
*insertion = node.release();
```

Update the existing `test_commit_repository` recipe to compile `src/repository/detail/repository_storage.cpp` and `src/repository/detail/sha256.cpp`, and append `$(LDLIBS)` after the output path so the adapted Repository tests link.

- [ ] **Step 5: Run lifecycle and existing model tests**

Run: `make test_commit_repository && ./test_commit_repository`

Expected: existing CommitHistory behavior passes, and Repository lifecycle/load tests pass with temporary initialized repositories.

- [ ] **Step 6: Commit lifecycle integration**

```bash
git add src/repository/repository.cpp include/minigit/repository/repository.hpp test/test_commit_branch_repository.cpp Makefile
git commit -m "feat: load initialized repositories" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 5: Capture Full Snapshots and Implement Save

**Files:**
- Modify: `src/repository/repository.cpp`
- Modify: `test/test_commit_branch_repository.cpp`
- Create or modify: `test/test_repository_persistence.cpp`
- Modify: `Makefile`

**Interfaces:**
- `commit_staged(message, staged_files)` remains in-memory and returns a repository-local `cN`.
- Upserts read actual worktree bytes and compare size plus SHA-256 with the staged `FileRecord`.
- Removals do not read a worktree file.
- `save()` serializes all commits, branch tips, active branch, and next ID counter.
- `find_commit(id)` returns a pointer to a stored commit or null for the empty parent.
- `snapshot_with_changes(parent, message, staged_files, id, timestamp)` returns a validated full-snapshot `StoredCommit`.

- [ ] **Step 1: Add failing public API tests**

Use real temporary files and SHA-256 values. Test a root commit, inherited file, modified upsert, removal, branch creation/switching, save, destruction, and reload. Assert restored IDs, parents, timestamps, branch tips, active branch, file metadata, and exact file bytes. Add a `test_repository_persistence` target compiling the test, model, Repository, storage, and SHA sources, linked with `$(LDLIBS)`.

- [ ] **Step 2: Run the persistence test before implementation**

Run: `make test_repository_persistence`

Expected: tests fail because `save()` still throws and committed bytes are not retained.

- [ ] **Step 3: Add repository-private snapshot state**

Store commits in creation order as `repository_detail::StoredCommit` values. Each `StoredCommit` holds its `CommitInfo` and complete `StoredFile` snapshot. Maintain `next_commit_number` in `Impl`; generate `cN` locally and check overflow before use. Do not change the standalone `CommitHistory` generated-ID behavior.

Add these fields to `Repository::Impl`:

```cpp
std::vector<repository_detail::StoredCommit> commits;
std::uint64_t next_commit_number = 1;
```

Add `find_commit(const CommitId&) const -> const StoredCommit*`; it returns `nullptr` for an empty parent ID and scans `commits` by `StoredCommit::info.id`.

- [ ] **Step 4: Implement exception-safe `commit_staged()`**

Copy the parent `StoredCommit` snapshot, apply each staged upsert/removal, validate each upsert's actual bytes, and recompute size/SHA-256. Build a full-snapshot `FileRecordRange` and append to a temporary stored commit using the explicit-parent `CommitHistory::append` overload. If the history append throws, remove the prepared stored commit and leave branch tip/counter unchanged. After all throwing operations succeed, advance the active tip and next counter.

Use a prepare-then-publish sequence. `snapshot_with_changes(parent, message, staged_files, id, timestamp)` returns a complete `StoredCommit`, reading and validating each upsert before it returns:

```cpp
if (next_commit_number == std::numeric_limits<std::uint64_t>::max())
    throw std::runtime_error("commit ID counter exhausted");
auto candidate_id = "c" + std::to_string(next_commit_number);
const auto timestamp = std::chrono::system_clock::now();
const auto parent_id = active->value.tip_id();
const auto* parent = find_commit(parent_id);
auto prepared = snapshot_with_changes(
    parent, message, staged_files, candidate_id, timestamp);
commits.reserve(commits.size() + 1);
commits.push_back(std::move(prepared));
try {
    SnapshotRange files(commits.back().files);
    history.append(message, files, parent_id, timestamp, candidate_id);
} catch (...) {
    commits.pop_back();
    throw;
}
active->value.set_tip(std::move(candidate_id));
++next_commit_number;
```

`find_commit` and `snapshot_with_changes` are private `Repository::Impl` helpers. `snapshot_with_changes` copies the parent snapshot (or starts empty for a root commit), replaces each upsert's record and bytes, erases removal paths, and returns a `StoredCommit` with a complete upsert-only file list. `SnapshotRange` visits those full-snapshot records. No throwing work may remain after the history append succeeds.

- [ ] **Step 5: Implement `save()`**

Convert the in-memory commit list, branches in creation order, active branch, and counter to `RepositoryState`, then call `repository_detail::save`. Do not save from the destructor. If storage save throws, retain the in-memory commit and counter so callers can retry `save()` without creating another commit.

Build the complete value before any disk operation:

```cpp
repository_detail::RepositoryState state;
state.commits = impl_->commits;
state.active_branch = impl_->active->value.name();
state.next_commit_number = impl_->next_commit_number;
for (auto* branch = impl_->branches; branch; branch = branch->next)
    state.branches.push_back({branch->value.name(), branch->value.tip_id()});
repository_detail::save(impl_->root / ".minigit", state);
```

- [ ] **Step 6: Verify commit mismatch and retry behavior**

Test that a staged size/checksum mismatch fails without advancing the tip; that a successful in-memory commit survives a forced save failure; that a second `save()` succeeds; and that a fresh Repository loads exactly one copy of the commit.

Run: `make test_repository_persistence && ./test_repository_persistence`

Expected: all commit/save/reload assertions pass.

- [ ] **Step 7: Commit commit/save support**

```bash
git add src/repository/repository.cpp test/test_commit_branch_repository.cpp test/test_repository_persistence.cpp Makefile
git commit -m "feat: persist repository commits and snapshots" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 6: Implement Safe Checkout

**Files:**
- Modify: `src/repository/repository.cpp`
- Modify: `test/test_repository_persistence.cpp`
- Modify: `include/minigit/repository/repository.hpp`

**Interfaces:**
- `checkout(target_id)` validates an existing commit, restores its snapshot, advances the active branch tip, and persists that tip.
- The caller ensures staging is empty.
- A conflict leaves the worktree and branch tip unchanged.
- `path_is_within(root, candidate)` compares canonical path components, not string prefixes.

- [ ] **Step 1: Add failing checkout tests**

Test switching to an older target, restoring exact bytes, deleting only clean tracked files absent from the target, preserving unrelated untracked files, refusing modified tracked files, refusing untracked target-path collisions, and leaving tip/files unchanged on conflict.

- [ ] **Step 2: Run the checkout tests and confirm they fail**

Run: `make test_repository_persistence && ./test_repository_persistence`

Expected: checkout tests fail because checkout still throws the Phase 1 unavailable error.

- [ ] **Step 3: Implement worktree path preflight**

Compare current on-disk bytes against the active branch snapshot before replacing/removing tracked files. Reject modifications. For target paths not tracked by the current snapshot, reject an existing conflicting file. Verify normalized paths and existing symlink components remain below the canonical working root; explicitly reject `.minigit`.

For every persisted relative path, reject empty, absolute, `.` and `..` components and `.minigit`; then validate the resolved path:

```cpp
const auto canonical_root = std::filesystem::canonical(root);
const auto candidate = std::filesystem::weakly_canonical(root / relative_path);
if (!path_is_within(canonical_root, candidate))
    throw std::invalid_argument("repository path escapes working root");
```

`path_is_within` iterates path components and returns true only when every root component matches the candidate prefix. Treat filesystem lookup errors as checkout errors, not as permission to proceed.

- [ ] **Step 4: Implement backup, restore, state publication, and rollback**

Prepare target bytes and backups before applying any changes. Apply replacements using temporary files and same-directory renames; remove only clean tracked files absent from the target. Update the active branch tip and save the new state after restoration. If a write or save fails, restore the old tip and worktree from backups; propagate rollback failures instead of hiding them.

Define these private values and helper interfaces in `Repository::Impl`:

```cpp
struct CheckoutWrite {
    std::filesystem::path relative_path;
    std::string bytes;
};

struct CheckoutBackup {
    std::filesystem::path relative_path;
    bool existed = false;
    std::string bytes;
};

struct CheckoutPlan {
    std::vector<CheckoutWrite> target_files;
    std::vector<std::filesystem::path> removals;
    std::vector<CheckoutBackup> backups;
};

CheckoutPlan prepare_checkout(const CommitId& target_id);
void apply_checkout(const CheckoutPlan& plan);
void rollback_checkout(const CheckoutPlan& plan);
```

`prepare_checkout` validates target metadata, hashes current files to find modifications, detects untracked collisions, validates symlink/path containment, and creates backups before any worktree mutation. The transaction boundary then follows this order:

```cpp
const auto old_tip = active->value.tip_id();
const auto plan = prepare_checkout(target_id); // validates conflicts and creates backups
try {
    apply_checkout(plan);
    active->value.set_tip(target_id);
    save();
} catch (...) {
    active->value.set_tip(old_tip);
    rollback_checkout(plan); // surface rollback errors
    throw;
}
```

Implement `prepare_checkout`, `apply_checkout`, and `rollback_checkout` as private helpers in `Repository::Impl`; their plan/backup values must own all bytes and paths needed for rollback and must not reference temporary stack buffers.

- [ ] **Step 5: Run checkout tests**

Run: `make test_repository_persistence && ./test_repository_persistence`

Expected: restore, conflict, preservation, and unknown-ID tests pass.

- [ ] **Step 6: Update the public checkout documentation and commit**

Document simplified branch-tip semantics, conflict behavior, staging precondition, and surfaced rollback errors in `repository.hpp`.

```bash
git add src/repository/repository.cpp include/minigit/repository/repository.hpp test/test_repository_persistence.cpp
git commit -m "feat: restore commit snapshots on checkout" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```

## Task 7: Prove Fresh-Process Reload and Final Integration

**Files:**
- Modify: `test/test_repository_persistence.cpp`
- Modify: `Makefile`
- Modify: `docs/ARCHITECTURE.md`
- Modify: `docs/INTERFACE_CONTRACT.md`

**Interfaces:**
- The persistence test executable supports a child verification mode that opens a repository created by a separate process.
- Makefile test targets link `-lcrypto`; `module-check` includes both repository detail translation units.

- [ ] **Step 1: Add a fresh-process reload test**

Make the persistence test executable accept `--verify-reload <root>`. The normal test run creates and saves a repository, launches the same executable with that mode using a quoted executable path and temporary root, checks the child exit status, then removes only its unique temporary root.

Use this entry-point dispatch:

```cpp
int verify_reloaded_repository(const std::filesystem::path& root);
int create_save_and_spawn_reload_test(const std::filesystem::path& executable);

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--verify-reload")
        return verify_reloaded_repository(argv[2]);
    return create_save_and_spawn_reload_test(
        std::filesystem::absolute(argv[0]));
}
```

- [ ] **Step 2: Add new test targets to Makefile**

Add `test_sha256`, `test_repository_storage`, and `test_repository_persistence` to `.PHONY`, `all`, and `run`. Ensure `LDLIBS ?= -lcrypto` is defined once and link `$(LDLIBS)` to targets using OpenSSL. Add `src/repository/detail/sha256.cpp` and `repository_storage.cpp` to the appropriate compile recipes and `module-check`.

Use these recipes, retaining the existing test target dependencies:

```make
LDLIBS ?= -lcrypto

test_sha256: test/test_sha256.cpp src/repository/detail/sha256.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

test_repository_storage: test/test_repository_storage.cpp src/repository/detail/repository_storage.cpp src/repository/detail/sha256.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

test_repository_persistence: test/test_repository_persistence.cpp src/model/commit_branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/sha256.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)
```

- [ ] **Step 3: Run targeted and project checks**

Run:

```bash
make test_sha256 test_repository_storage test_commit_repository test_repository_persistence header-check module-check
./test_sha256
./test_repository_storage
./test_commit_repository
./test_repository_persistence
```

Expected: all commands exit with status 0. If a compile or test fails, fix the root cause and rerun the failing target before continuing.

- [ ] **Step 4: Update documentation without implying joint checksum agreement**

Update `ARCHITECTURE.md` with the implemented on-disk layout and atomic publication behavior. Update `INTERFACE_CONTRACT.md` with the Repository persistence behavior and retain an explicit note that Member B must confirm the shared SHA-256 staging checksum contract. Do not change the decision status to jointly accepted.

- [ ] **Step 5: Review final diff and commit**

Run `git diff --check` and inspect `git diff --stat` plus the complete repository implementation diff. Confirm no staging, stash, sorting, CLI, or detached-HEAD code was added.

```bash
git add Makefile include/minigit/repository/repository.hpp src/repository test docs/ARCHITECTURE.md docs/INTERFACE_CONTRACT.md
git commit -m "feat: complete repository persistence phase" -m "Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>"
```
