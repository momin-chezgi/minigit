# FNV-1a Hash Replacement Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace repository SHA-256 content hashing with the 64-bit FNV-1a format used by the `yasin` staging implementation.

**Architecture:** Add one private `fnv1a_hex(std::string_view) -> std::string` helper, change all persisted/configured digest markers to `fnv1a-64`, and make repository, storage, and tests share that 16-character lowercase hex contract. Preserve commit IDs and the existing repository layout except for digest names and format markers.

**Tech Stack:** C++17, custom FNV-1a implementation, Makefile, assertion-based C++ tests.

## Global Constraints

- FNV-1a uses offset basis `14695981039346656037ULL`.
- FNV-1a uses prime `1099511628211ULL`.
- Every input byte is XORed as `unsigned char`, then multiplied by the 64-bit prime.
- Every digest is exactly 16 lowercase hexadecimal characters.
- Commit IDs remain counter-style and unrelated to content hashing.
- Legacy SHA-256 repositories are unsupported and must fail validation explicitly.
- OpenSSL is not required for content hashing after this replacement.
- The shared hash helper must match `yasin` StagingArea behavior.

**Files:**
- Rename: `src/repository/detail/sha256.hpp` -> `src/repository/detail/fnv1a.hpp`
- Rename: `src/repository/detail/sha256.cpp` -> `src/repository/detail/fnv1a.cpp`
- Rename: `test/test_sha256.cpp` -> `test/test_fnv1a.cpp`
- Modify: `src/repository/detail/repository_storage.cpp`
- Modify: `src/repository/repository.cpp`
- Modify: `test/test_repository_storage.cpp`
- Modify: `test/test_repository_persistence.cpp`
- Modify: `test/test_commit_branch_repository.cpp`
- Modify: `Makefile`
- Modify: `docs/DECISIONS.md`
- Modify: `docs/ARCHITECTURE.md`
- Modify: `docs/INTERFACE_CONTRACT.md`
- Modify: historical superpowers specs/plans that describe SHA-256 if they remain active workspace documentation

---

### Task 1: Add FNV-1a helper with known-vector tests

**Files:**
- Rename: `src/repository/detail/sha256.hpp` -> `src/repository/detail/fnv1a.hpp`
- Rename: `src/repository/detail/sha256.cpp` -> `src/repository/detail/fnv1a.cpp`
- Rename: `test/test_sha256.cpp` -> `test/test_fnv1a.cpp`
- Modify: `Makefile`

**Interfaces:**
- Produces `minigit::repository_detail::fnv1a_hex(std::string_view) -> std::string`.
- Produces exactly 16 lowercase hexadecimal characters.

- [ ] **Step 1: Update the hash test first**

Replace `test/test_sha256.cpp` with:

```cpp
#include "src/repository/detail/fnv1a.hpp"

#include <cassert>
#include <cctype>
#include <string>

int main() {
    const auto empty = minigit::repository_detail::fnv1a_hex("");
    assert(empty == "cbf29ce484222325");

    const auto abc = minigit::repository_detail::fnv1a_hex("abc");
    assert(abc == "e71fa2190541574b");

    const auto hello = minigit::repository_detail::fnv1a_hex("hello");
    assert(hello == "a430d84680aabd0b");

    const auto binary =
        minigit::repository_detail::fnv1a_hex(std::string("a\0b", 3));
    assert(binary.size() == 16);
    for (char digit : binary)
        assert(std::isdigit(static_cast<unsigned char>(digit)) ||
               (digit >= 'a' && digit <= 'f'));
}
```

- [ ] **Step 2: Rename and update build targets to expect the missing FNV helper**

Update the Makefile hash target:

```make
.PHONY: all test_stack test_queue test_sort test_commit_repository test_fnv1a test_repository_storage test_repository_persistence header-check module-check run clean

all: test_stack test_queue test_sort test_commit_repository test_fnv1a test_repository_storage test_repository_persistence header-check module-check minigit

test_fnv1a: test/test_fnv1a.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@
```

Rename the source/header/test paths and remove `-lcrypto` from every linked target.

Run:

```sh
make test_fnv1a
```

Expected: FAIL because `src/repository/detail/fnv1a.hpp` or `fnv1a.cpp` does not exist or test calls a missing symbol.

- [ ] **Step 3: Implement the shared FNV-1a helper**

Create `src/repository/detail/fnv1a.hpp`:

```cpp
#pragma once

#include <string>
#include <string_view>

namespace minigit::repository_detail {

std::string fnv1a_hex(std::string_view bytes);

} // namespace minigit::repository_detail
```

Create `src/repository/detail/fnv1a.cpp`:

```cpp
#include "src/repository/detail/fnv1a.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace minigit::repository_detail {

std::string fnv1a_hex(std::string_view bytes) {
    static constexpr std::uint64_t kOffsetBasis = 14695981039346656037ULL;
    static constexpr std::uint64_t kPrime = 1099511628211ULL;
    static constexpr char kDigits[] = "0123456789abcdef";

    std::uint64_t hash = kOffsetBasis;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        hash ^= static_cast<unsigned char>(bytes[index]);
        hash *= kPrime;
    }

    std::string result(16, '0');
    for (std::size_t index = result.size(); index > 0; --index) {
        result[index - 1] = kDigits[hash & 0x0fULL];
        hash >>= 4;
    }
    return result;
}

} // namespace minigit::repository_detail
```

- [ ] **Step 4: Run the hash test**

Run:

```sh
make test_fnv1a && ./test_fnv1a
```

Expected: PASS with no output.

### Task 2: Replace persistence format and validation

**Files:**
- Modify: `src/repository/detail/repository_storage.cpp`
- Modify: `test/test_repository_storage.cpp`
- Modify: `test/test_repository_persistence.cpp`

- [ ] **Step 1: Add failing persistence-format assertions**

In `test/test_repository_storage.cpp`, replace SHA helper setup and payload digests with `fnv1a_hex`.
In `test/test_repository_persistence.cpp`, replace all `sha256_hex(...)` calls with `fnv1a_hex(...)`.
Add assertions that the config text contains `payload-digest fnv1a-64`, not `sha256`, and that each digest has 16 characters.

- [ ] **Step 2: Run persistence tests and verify they fail**

Run:

```sh
make test_repository_storage test_repository_persistence
```

Expected: FAIL until storage and tests use the FNV helper and format marker.

- [ ] **Step 3: Implement FNV persistence**

In `src/repository/detail/repository_storage.cpp`:

1. Replace the include with `#include "src/repository/detail/fnv1a.hpp"`.
2. Change `valid_digest` to require exactly 16 characters and lowercase hex.
3. Change `write_config` to emit `payload-digest fnv1a-64`.
4. Change `read_config` to accept only `payload-digest fnv1a-64`.
5. Replace all `sha256_hex(...)` calls with `fnv1a_hex(...)`.

The digest check is:

```cpp
ensure(file.record.checksum == fnv1a_hex(file.bytes),
       "snapshot checksum mismatch");
```

- [ ] **Step 4: Run persistence tests**

Run:

```sh
make test_repository_storage test_repository_persistence
./test_repository_storage
./test_repository_persistence
```

Expected: PASS.

### Task 3: Replace Repository validation call sites and tests

**Files:**
- Modify: `src/repository/repository.cpp`
- Modify: `test/test_commit_branch_repository.cpp`
- Modify: `test/test_repository_persistence.cpp`

- [ ] **Step 1: Update repository tests first**

Replace SHA helper includes and calls in `test/test_commit_branch_repository.cpp` and
`test/test_repository_persistence.cpp` with `fnv1a_hex`.

- [ ] **Step 2: Run repository tests and verify they fail correctly**

Run:

```sh
make test_commit_repository test_repository_persistence
```

Expected: FAIL on missing FNV include/call names or old digest sizes.

- [ ] **Step 3: Replace production call sites**

In `src/repository/repository.cpp`:

```cpp
#include "src/repository/detail/fnv1a.hpp"
```

Replace every `sha256_hex(bytes)` call with `fnv1a_hex(bytes)`.

- [ ] **Step 4: Run repository tests**

Run:

```sh
make test_commit_repository test_repository_persistence
./test_commit_repository
./test_repository_persistence
```

Expected: PASS.

### Task 4: Align build, docs, and stale SHA references

**Files:**
- Modify: `Makefile`
- Modify: `docs/DECISIONS.md`
- Modify: `docs/ARCHITECTURE.md`
- Modify: `docs/INTERFACE_CONTRACT.md`
- Modify: active superpowers hash/persistence specs and plans
- Delete: `src/repository/detail/sha256.hpp`
- Delete: `src/repository/detail/sha256.cpp`
- Delete: `test/test_sha256.cpp`

- [x] **Step 1: Update build recipes**

Use `fnv1a.cpp` in every repository storage, persistence, commit, and module recipe.
Remove `LDLIBS` from targets and remove all `-lcrypto` references.
Rename `test_sha256` to `test_fnv1a` in `.PHONY`, `all`, and `run`.

- [x] **Step 2: Update docs and interface contracts**

Replace active SHA-256 naming with FNV-1a 64:

- Config: `payload-digest fnv1a-64`
- Payload: `files/<16-character-fnv1a-digest>.bin`
- Staging/commit: 16-character lowercase FNV-1a checksum
- Decision status: jointly replace SHA-256 rather than pending Member B confirmation

Do not change commit ID semantics.

- [x] **Step 3: Search and remove stale repository hash names**

Run:

```sh
rg -n "sha256|SHA-256|SHA256|64-character|OpenSSL EVP" Makefile src test docs include README.md
```

Expected: No active implementation/build/config result. Historical text may remain only
if explicitly labeled as legacy SHA-256 repositories unsupported by the current format.

- [x] **Step 4: Run full verification**

Run:

```sh
make clean
make all
make run
make header-check module-check
git diff --check
git --no-pager status --short --branch
```

Expected: Build and test binaries exit successfully, no whitespace errors, and only
intended FNV-1a changes remain.
