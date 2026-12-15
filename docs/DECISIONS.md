# MiniGit — Technical Decision Log

Record decisions that affect architecture, persistence, public interfaces or cross-module behavior. Keep accepted decisions here so asynchronous work does not rely on undocumented conversations.

## Decision status

- **Proposed:** Needs discussion.
- **Accepted:** Both members agreed.
- **Member A-agreed:** Amin's position; not jointly accepted until Member B confirms.
- **Superseded:** Replaced by a later decision.

---

## D-001 — Preserve module ownership boundaries

**Status:** Accepted  
**Owners:** Amin and Yasin

### Decision

Member A owns model, repository, persistence, checkout and CLI integration. Member B owns staging, stash/undo and sorting.

### Rationale

The current public interfaces allow the modules to be implemented independently without sharing internal node/container details.

### Consequences

- Each implementation file has one primary owner.
- Shared header changes require agreement.
- Integration proceeds through public interfaces.

---

## D-002 — Staged-file consistency

**Status:** Accepted
**Owners:** Yasin (staging), Amin (repository)

### Context

FileRecord stores path, size and checksum, not file bytes. A file may change after `add` and before `commit`.

### Decision

Staging records the path, size and 16-character lowercase FNV-1a 64 checksum of the raw file bytes at `add`. Repository reads the file at commit time and verifies that its current size and checksum match the staged record. If they differ, commit fails and the user must stage the file again.

### Rationale

This keeps the public staging value small and avoids silently committing a version different from the one staged.

### Consequences

- Both modules must use the same checksum definition.
- Repository must validate paths again before reading.
- A changed file must be re-added.

---

## D-003 — Full snapshots for the MVP

**Status:** Accepted
**Owner:** Amin

### Decision

Store complete file contents for each commit snapshot. Do not implement delta storage.

### Rationale

The assignment permits simple persistence and lists delta storage as an advanced feature. Full snapshots reduce implementation and recovery complexity.

### Consequences

- Each commit snapshot stores actual file bytes.
- FileRecord metadata alone is insufficient for checkout.
- .minigit must be excluded from snapshots.

---

## D-004 — Checkout semantics

**Status:** Accepted
**Owners:** Both

### Context

The Repository header says checkout moves the active branch tip. The assignment describes moving HEAD to a target commit, which may imply detached HEAD behavior.

### Options

1. Simplified model: move the active branch tip to the target commit.
2. Detached HEAD: allow HEAD to reference a commit independently of a branch.

### Recommendation

For the MVP, use the simplified model if it is consistent with the assignment interpretation and both members agree.

### Consequences

The chosen behavior must be reflected in Repository tests, persistence and CLI documentation.

---

## D-005 — Sorting order

**Status:** Accepted unless changed by both members

### Decision

Use ascending order for branch names, commit timestamps and file sizes, matching the current SortingService interface.

### Consequences

Tests and command output must use the same order.

---

## D-006 — Undo scope and representation

**Status:** Proposed — blocking decision
**Owner:** Yasin; Amin reviews command integration

### Context

The public `UndoRecord` currently stores `previous_state`, `branch_name`,
`previous_tip` and a scope. The stash manager can serialize these records, but
the data shape does not establish which commands are reversible or how each
inverse is applied.

### Required decision

List the exact commands that undo will support in the MVP and define the prior state required for each inverse operation.

### Rule

Do not record a command as undoable until its inverse has been implemented and tested. Do not advertise complete undo support if only a subset is implemented.

The CLI remains unsupported for Undo until this joint decision is accepted and
the corresponding inverses are implemented and tested.

---

## D-007 — Stash snapshot boundary

**Status:** Accepted
**Owner:** Yasin

### Proposed decision

A working snapshot captures the intended working files and staging queue, but never captures or restores the `.minigit` metadata directory.

### Consequences

Path validation and restoration must prevent writes outside the repository root. Stash pop removes its stack entry only after successful restoration.

---

## D-008 — Counter-style commit IDs

**Status:** Accepted
**Owner:** Amin

### Decision

Use counter-style commit IDs such as `c1`, `c2`, and `c3`. These are commit identifiers only; they are separate from the FNV-1a 64 digest used to name stored file contents.

### Consequences

- Persist loaded IDs and ensure newly generated IDs do not collide after restart.
- Persist the next counter value or derive it safely from the loaded IDs.
- Do not describe this as a team-wide decision until Member B confirms.

---

## D-009 — FNV-1a 64 names for stored file contents

**Status:** Accepted
**Owners:** Amin and Yasin

### Decision

Name each stored file-content payload using the 16-character lowercase hexadecimal FNV-1a 64 digest of its raw bytes, followed by `.bin`, for example `files/<16-character-fnv1a-digest>.bin`. Keep commit IDs counter-style. Commit metadata maps each repository-relative path to its content digest. Use this same digest as the staged file checksum.

The repository config identifies the algorithm with `payload-digest fnv1a-64`. This is a hash of the raw file bytes, not a Git-compatible object ID. With the per-commit `files/` directories, this naming does not deduplicate content across different commits.

### Consequences

- Store the payload bytes unchanged; `.bin` is only a storage filename convention.
- Use the same precisely defined checksum algorithm wherever staging and repository code compare file contents.
- Existing repositories marked with the legacy SHA-256 digest format are unsupported; no automatic migration is performed.

---

## Decision template

## D-XXX — [Short title]

**Status:** Proposed / Accepted / Superseded  
**Date:** YYYY-MM-DD  
**Owners:** [Names]

### Context

[What problem needs a decision?]

### Options

1. [Option A]
2. [Option B]

### Decision

[What was agreed?]

### Rationale

[Why?]

### Consequences

- [Affected modules]
- [Required implementation changes]
- [Tests or documentation to update]
