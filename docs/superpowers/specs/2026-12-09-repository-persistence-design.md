# Repository Persistence and Checkout Design

**Date:** 2026-12-09
**Scope:** Member A's repository persistence work, including checkout
**Status:** Implemented using the accepted FNV-1a 64 format

## Goals

- Persist repository metadata, branch references, commit history, and complete file snapshots under `.minigit`.
- Load the persisted repository when constructing `Repository`.
- Keep `save()` as the explicit persistence boundary; the destructor does not save.
- Preserve the existing public value interfaces and keep file bytes in repository-private storage.
- Implement checkout using the current branch-tip model and avoid silently overwriting local work.

Staging queue serialization, stash/undo persistence, sorting, CLI integration, detached HEAD, compression, delta storage, and cross-commit blob deduplication are outside this design.

## Considered approaches

1. **One combined text state file.** This makes publication straightforward, but binary payloads need encoding and every save rewrites the complete repository.
2. **Per-commit metadata and raw content files, with a root state manifest published last.** This matches the proposed `.minigit/commits/<id>/files/` layout, preserves file bytes, and keeps one authoritative point for branch and commit reachability. This is the selected approach.
3. **SQL storage.** Transactions are useful, but a database dependency and schema are unnecessary for the current file-based MVP.

## On-disk layout

```text
.minigit/
├── config
├── state
├── commits/
│   └── c1/
│       ├── metadata
│       └── files/
│           └── <16-character-fnv1a-digest>.bin
└── tmp/
```

`config`, `state`, and each commit's `metadata` begin with a format-version marker. `config` then identifies the counter-style commit ID format and the `payload-digest fnv1a-64` algorithm. The `state` fields appear in this order:

1. The active branch name (HEAD).
2. The next repository-local commit counter.
3. A branch count, followed by branch names and tip IDs in branch creation order.
4. A commit count, followed by commit IDs in creation order, with parents appearing before children.

Each commit's `metadata` stores its ID, parent ID, timestamp, message, a file count, and that many complete snapshot entries, in that order. Every snapshot entry stores a repository-relative path, byte size, and 16-character lowercase FNV-1a 64 digest. Its payload is stored unchanged at `files/<digest>.bin`. Identical payloads within one commit may share a file; each commit has its own files directory, so this design does not deduplicate across commits.

Metadata is versioned text. Variable-length strings are encoded as a decimal byte length, newline, exactly that many UTF-8 bytes, and a terminating newline. This allows paths and messages to contain whitespace, delimiters, and newlines without ambiguous splitting. Counts and numeric values are decimal. Timestamps are signed nanoseconds since the Unix epoch. Readers reject truncated fields, invalid lengths, invalid UTF-8, and non-whitespace trailing data. Payload bytes are not compressed or interpreted as text.

## IDs and checksums

Commit IDs remain counter-style (`c1`, `c2`, ...). The next value is repository-local and persisted in `state`; loading verifies it is greater than every persisted counter-style ID so a new ID cannot collide after restart.

FNV-1a 64 is separate from commit IDs. Hash the raw file bytes with the shared FNV-1a helper. The 16-character lowercase hexadecimal digest is both the payload filename and the `FileRecord::checksum`; StagingArea and Repository use this same checksum contract. The config marker is `payload-digest fnv1a-64`. Legacy SHA-256 repositories are unsupported and are rejected rather than migrated.

## Initialization and loading

`Repository::init(root)` creates an initialized repository with an unborn `main` branch. It creates metadata in a temporary sibling directory and publishes `.minigit` only after all initialization files are complete. An already-existing `.minigit` directory retains the documented `false` result. A failure during creation removes only the temporary directory created by this call.

Constructing `Repository(root)` requires a valid initialized repository. It loads into temporary in-memory state, validates the entire catalog and commit store, and only then exposes the loaded state. A missing or corrupt `state`, unsupported format version, invalid ID or parent reference, invalid or escaping path, missing payload, or size/hash mismatch is reported as an error; loading never silently creates an empty repository.

Commits are loaded in creation order using their persisted IDs and explicit parent IDs. Commit snapshots are reconstructed from their complete file entries. The loader validates branch references and ensures HEAD names an existing branch.

## Commit and save flow

`commit_staged(message, staged_files)` remains an in-memory operation:

1. Validate every staged path and change.
2. For each upsert, read the current file below the working root and verify its size and FNV-1a 64 checksum against the staged record.
3. Copy the parent snapshot's private path-to-content mapping, apply upserts and removals, and append the commit with its explicit parent and repository-local ID.
4. Retain the complete snapshot bytes in repository-private state for `save()` and checkout.

If validation or commit construction fails, the active branch tip and history remain unchanged. After a successful in-memory commit, a later save failure does not remove that commit; callers retry `save()`, not `commit_staged()`. The caller owns staging and clears it only after both commit creation and persistence succeed.

`save()` publishes repository state in this order:

1. Write new commit metadata and payloads into a unique temporary directory under `.minigit/tmp/`.
2. Validate the completed directory, then rename it into its immutable `commits/<id>/` location on the same filesystem.
3. Write the new complete catalog to a temporary file beside `.minigit/state`.
4. Atomically replace `state` with the temporary catalog using a same-filesystem atomic replacement primitive. Never remove the old `state` before publishing the replacement.

`state` is published last. If any earlier write or rename fails, the old `state` remains authoritative; complete commit directories not referenced by it are ignored. Temporary files/directories are also ignored during loading. Retrying a save must safely recognize or replace a complete unreferenced commit directory without changing the prior catalog. The atomic-replacement helper must preserve the old state on failure and use the platform's replacement primitive where the C++ filesystem operation does not replace an existing file atomically.

`create_branch()` and `switch_branch()` remain in-memory operations; the caller explicitly invokes `save()` for persistence. Branch iteration preserves creation order as specified by the public API.

## Checkout

Checkout follows the existing simplified branch-tip model: restore the target commit's complete snapshot and move the active branch's tip to that commit. It does not implement detached HEAD. The caller must ensure staging is empty.

Before making changes, checkout validates the target and preflights every affected worktree path, including checking that existing symlink components do not redirect operations outside the working root:

- A locally modified tracked file that would be replaced or removed is a conflict.
- An untracked file that would be replaced by a target file is a conflict.
- Unrelated untracked files are preserved.
- Paths must remain below the working root; `.minigit` is never restored or removed.

On a conflict, checkout fails before changing the worktree or branch tip. For a valid checkout, affected current files are backed up under temporary repository metadata, target payloads are prepared, and only then are worktree updates applied. The branch tip is persisted after restoration. If restoration or state publication fails, checkout restores the prior worktree and branch tip and reports the failure; rollback errors are surfaced explicitly.

## Failure behavior

- Initialization, parsing, filesystem, and hashing errors are reported; they do not produce success-shaped fallback state.
- Corrupt or unsupported repository data fails loading without exposing partially reconstructed state.
- A failed `save()` leaves the last published on-disk catalog usable and preserves the successful in-memory commit for retry.
- Checkout conflicts are detected before mutation. Failures during checkout attempt rollback and surface any rollback failure explicitly.
- No operation recursively copies, deletes, or restores `.minigit` as worktree content.

## Validation

Focused tests will cover:

- Init, repeated init, initialized-state detection, and construction of an empty initialized repository.
- Commit save/reload of IDs, messages, timestamps, parent relationships, full snapshots, branches, HEAD, and the next counter value.
- A fresh process loading state created by an earlier process.
- Empty, text, binary, and nested-path files; known FNV-1a 64 vectors; and payload size/hash verification.
- Rejection of malformed, truncated, unsupported, or inconsistent metadata and missing/corrupt payloads.
- A failed save leaving the previous on-disk catalog loadable and the in-memory commit retryable.
- Checkout moving the active branch tip and restoring exact bytes.
- Checkout conflicts leaving both worktree and branch tip unchanged, while unrelated untracked files remain untouched.

The Member B staging serializer and stash/undo persistence have their own ownership and tests and are not implemented by this design.
