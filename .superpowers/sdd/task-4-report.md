# Task 4 Report: FNV-1a Build and Documentation Alignment

## Status

Completed.

## Changes

- Updated repository storage, persistence, commit, and module-check recipes to use `fnv1a.cpp`; removed `LDLIBS` and OpenSSL linkage.
- Updated the active decisions, architecture, interface contract, and repository-persistence design/plan to document FNV-1a 64 and 16-character lowercase digests.
- Kept explicit rejection of legacy SHA-256 repositories without automatic migration.
- Deleted `sha256.hpp` and `sha256.cpp`. `test/test_sha256.cpp` was already absent at the starting revision; the FNV-1a test and target were already in place.

## Verification

Passed:

- `make all`
- `make run`
- `make header-check module-check`
- `git diff --check`

The stale-reference search found no SHA-256 implementation or build references. Remaining matches are intentional legacy-format rejection documentation, config assertions, and the historical FNV replacement design/plan.

## Concerns

No implementation or verification concerns.
