# Task 2 Report

## Scope

Task 2 replaces the repository persistence payload format and validation with FNV-1a 64.

## Changes

- Updated `test/test_repository_storage.cpp` to use `fnv1a_hex`, assert 16-character digests, and verify the FNV config marker.
- Updated `test/test_repository_persistence.cpp` to use `fnv1a_hex` payload digests and verify the FNV config marker and 16-character digests.
- Updated `src/repository/detail/repository_storage.cpp` to:
  - include `fnv1a.hpp`;
  - require exactly 16-character lowercase hexadecimal digests;
  - write and accept `payload-digest fnv1a-64`;
  - use `fnv1a_hex` for snapshot and payload validation.
- Updated persistence Make targets to link `fnv1a.cpp`.

## Test-First Evidence

- Red: `make test_repository_storage test_repository_persistence` built successfully after adding the FNV test setup, and `./test_repository_storage` failed because the initialized config still contained `payload-digest sha256`.
- Green for storage: `./test_repository_storage` passes after the storage migration.

## Validation

- `make test_repository_storage test_repository_persistence` passes.
- `./test_repository_storage` passes.
- `./test_repository_persistence` does not complete successfully: it reaches staged-file validation and throws `staged file size or checksum mismatch: tracked.txt`.

## Concern

The persistence executable uses FNV-1a test digests, while existing `src/repository/repository.cpp` call sites still validate staged and tracked worktree payloads with `sha256_hex`. Task 2 scope explicitly excludes modifying Repository call sites, so no call-site change was made here. Completing the full persistence test requires that separate scope to migrate its call sites to FNV-1a.
