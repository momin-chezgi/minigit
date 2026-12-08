# Contributing to MiniGit

## 1. Development Workflow

We use short-lived feature branches.

The integration branch is the source of truth for the latest integrated implementation.

### Branch naming

Use the following conventions:

- `feature/<task-name>` — New functionality.
- `fix/<issue-name>` — Bug fixes.
- `docs/<document-name>` — Documentation changes.
- `test/<test-name>` — Test-related changes.

## 2. Starting a Task

Before starting implementation:

1. Read the corresponding task in `docs/EXECUTION_PLAN.md`.
2. Check the interfaces in `docs/INTERFACE_CONTRACT.md`.
3. Check whether another component is required.
4. Create a dedicated branch.

Example:

```bash
git switch integration
git pull origin integration
git switch -c feature/task-name
```

Replace `integration` with the actual agreed integration branch name if different.

## 3. Development Rules

- Keep changes focused on one task.
- Avoid modifying unrelated files.
- Do not change shared interfaces without agreement.
- Write tests alongside implementation.
- Build and test before committing.
- Commit frequently.

## 4. Commit Convention

Use descriptive commit messages:

```text
feat: implement object storage
fix: handle invalid object identifiers
test: add commit serialization tests
docs: document repository structure
refactor: simplify command dispatching
```

## 5. Pull Request Requirements

Every pull request must contain:

### Description
What was implemented?

### Related task
Which task does this complete?

### Changes
Which files and modules were modified?

### Testing
Which tests were executed, and what were their results?

### Integration notes
Are there any dependencies or interface changes?

### Checklist
- [ ] Code compiles.
- [ ] Relevant tests pass.
- [ ] No unrelated changes.
- [ ] Shared interfaces remain compatible.
- [ ] Documentation updated where necessary.

## 6. Integration Rules

- Only the designated integration owner merges pull requests.
- Integration must happen incrementally.
- Run the build and relevant tests after each integration.
- Resolve conflicts deliberately; never blindly accept one side.
- Never merge a pull request that introduces an unexplained compilation failure.

## 7. Communication

If blocked, create or update the relevant GitHub issue.

Every update should include:

- Current situation.
- Exact blocker.
- Affected component.
- What is needed to proceed.

All technical decisions affecting shared implementation must be recorded in `docs/DECISIONS.md`.

## 8. Final Rule

The integration branch must always represent the latest known working version of MiniGit.