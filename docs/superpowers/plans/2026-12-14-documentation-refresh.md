# Documentation Refresh Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Update MiniGit documentation so it describes C++23, the real three-branch integration state, the implemented CLI, and accurate task status.

**Architecture:** Documentation-only changes in existing README and planning/interface documents. Preserve project terminology and branch ownership while replacing obsolete statuses and language-version references.

**Tech Stack:** Markdown, Git, C++23, Make

## Global Constraints

- The official language standard is C++23 at every documentation location.
- `main` is the integration target, `momin` owns Track A implementation, and `yasin` owns Track B implementation.
- Task status must match the current branch code and test evidence.
- Do not advertise `undo`, sorting commands, branch creation/switch, or garbage collection as implemented unless the implementation exists.

---

### Task 1: Refresh README and C++23 references

**Files:**
- Modify: `README.md`
- Modify: `docs/SPEC.md`
- Modify: `docs/PROJECT_PLAN.md`
- Modify: `docs/ARCHITECTURE.md`
- Modify: `docs/Phases.md`
- Modify: `docs/phases/PHASE0_COMPLETION.md`
- Modify: `docs/superpowers/plans/2026-12-09-fnv1a-hash-replacement.md`
- Modify: `docs/superpowers/plans/2026-12-09-repository-persistence.md`
- Modify: `docs/superpowers/specs/2026-12-09-fnv1a-hash-replacement-design.md`
- Modify: `docs/superpowers/specs/2026-12-09-repository-persistence-design.md`
- Modify: `compile_flags.txt`
- Test: `rg "C\\+\\+(11|14|17|20)" README.md docs compile_flags.txt`

- [x] **Step 1:** Replace obsolete C++ language-version references with C++23.
- [x] **Step 2:** Revise README to distinguish implemented commands from Track B pending commands and document the exact branch/interface contract.
- [x] **Step 3:** Search documentation and verification files for obsolete language versions.

### Task 2: Refresh interface and task status

**Files:**
- Modify: `docs/INTERFACE_CONTRACT.md`
- Modify: `docs/TASK_BOARD.md`
- Modify: `docs/EXECUTION_PLAN.md`
- Modify: `docs/DECISIONS.md`
- Test: `make all`
- Test: `make test_cli && ./test_cli`

- [x] **Step 1:** Update the interface contract with the implemented responsibilities and integration state for `main`, `momin`, and `yasin`.
- [x] **Step 2:** Mark task-board items Done/Review/Todo based on implementations and tests, including sorting and undo blockers.
- [x] **Step 3:** Update execution and decision documents so they no longer describe implemented decisions or completed Track A work as pending.
- [x] **Step 4:** Run the smallest available build and CLI test covering the documented behavior.
