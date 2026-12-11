# Mini-Git Project Specification  
**Course:** Data Structures  
**Title:** Mini-Git – Version Control System Based on Fundamental Data Structures and Persistent Memory  

---

## 1. Critical Rules and Constraints

- Any form of copying, cheating, code sharing between students, or high similarity detected by automated plagiarism systems will result in a **score of −100** for the involved students.
- Implementation is permitted **only** in **C++** or **Java**.
- Use of standard library data structures is **strictly forbidden**:
  - C++: `std::vector`, `std::list`, `std::queue`, `std::stack`
  - Java: `java.util.ArrayList`, `LinkedList`, `Queue`, `Stack`
- The student **must implement from scratch** (Scratch):
  - Node structures
  - Stack
  - Queue
  - Linked List
  - Iterators / Traversers
  - All sorting algorithms

The implementation standard for this project is **C++17**.

---

## 2. Core Functional Requirements

### 2.1 Initialization
**Command:** `minigit init`

- Creates a hidden directory named `.minigit` in the current working directory root.
- This directory serves as the local database and stores:
  - Metadata files
  - Queue files
  - Stacks
  - Commits
  - Branch tracking information
- If the directory already exists, display an appropriate warning message indicating that the repository has already been initialized.
- All other commands must be blocked with a clear error message if `init` has not been executed.

### 2.2 Staging Area (Queue – FIFO)
**Commands:**
- `minigit add [filename]`
  - Verify that the file exists in the working directory.
  - If it exists, enqueue the filename (or its metadata: size + checksum) into a custom Queue.
  - The Queue must be implemented dynamically (preferably using linked nodes or a resizable circular array) from scratch.
- `minigit rm [filename]`
  - Enqueue a removal marker for a tracked path; the file need not still exist.
  - Staging one path twice keeps one queue position. Re-staging a path as a
    different operation replaces its queued change at that position.
- `minigit status`
  - Display the contents of the Staging Area **without** dequeuing elements.
  - Implement a dedicated **Iterator** (Iterator Pattern) that traverses the queue from front to rear and prints the contents in order.

### 2.3 Commit History and Branches (Singly Linked Commit Store + Parent IDs)
**Commands:**
- `minigit commit -m "message"`
  - Dequeue all files currently in the Staging Area.
  - Create a new **Commit Node** containing:
    - Unique identifier within the repository history, preserved across reloads
    - Commit message
    - Timestamp
    - Complete tracked-file snapshot
    - Parent ID (the active branch's previous tip, or empty for a root commit)
  - The staging queue contains incremental upsert/removal changes. Applying those
    changes to the parent snapshot produces the new complete snapshot; removing a
    path that is not present is a no-op.
  - The linked list stores all commit nodes. Its storage order is independent of
    ancestry, so branches may diverge. Every commit has zero or one parent; merge
    commits with multiple parents are an optional future extension.
- **Branches**
  - The default branch is named `main`.
  - Each branch is a reference to a commit ID in the commit store, or empty when
    unborn. The repository validates that non-empty references exist.
  - A commit's parent is the active branch tip, not the most recently inserted
    commit in the global store.
- **Branch switching**
  - Switching selects an existing branch and does not change working files.
- `minigit checkout [commit_id]`
  - Find the requested commit in the repository history.
  - Restore the target snapshot and move the active branch tip to that commit;
    unlike branch switching, this operation changes a branch reference.
  - Preserve untracked working files. If restoring a tracked path would overwrite
    an untracked file, fail without changing the working tree or branch tip.
  - Restore transactionally: a failure leaves the working tree and branch tip
    unchanged. The caller must have an empty staging area.

### 2.4 Stash and Undo (Stack – LIFO)
**Commands:**
- `minigit stash`
  - Save the current state of modified files and the Staging Area onto a custom Stack (Push) **without** creating a formal commit.
- `minigit stash pop`
  - Pop the top state from the Stack and restore it to the working directory and Staging Area.
- `minigit undo`
  - Maintain a separate command-history Stack.
  - On `undo`, reverse the effect of the most recent command.

### 2.5 Sorting Algorithms (Must be implemented from scratch)
- `minigit branch`  
  List all active branch names in alphabetical order using one of:  
  **Insertion Sort**, **Selection Sort**, or **Bubble Sort**.

- `minigit log --date-order`  
  Display the commit history sorted by timestamp using one of:  
  **Merge Sort** or **Quick Sort**.

- `minigit ls-files --sort=size`  
  List tracked files sorted by size using a linear-time algorithm:  
  **Counting Sort**, **Radix Sort**, or **Bucket Sort**.

### 2.6 Persistence / Serialization
- All in-memory data structures (Queue, Stacks, Linked List of commits) must be saved to text or binary files inside the `.minigit` directory.
- Memory addresses become invalid after program termination.
- Therefore, commits must have stable IDs unique within the repository history.
- On reload, restore stored IDs and parent IDs before creating new commits; new IDs
  must not collide with IDs already loaded.
- `commit_staged` creates a commit in the in-memory model. `save` is the explicit
  persistence boundary. A save failure leaves the in-memory model unchanged from
  its pre-save state (including any successful in-memory commit); callers retry
  `save`, not `commit_staged`. The staging queue remains caller-owned and is not
  modified by either operation.
- Persistence must write repository state atomically: a failed save must not
  replace the last valid on-disk state with a partial one.

### 2.7 Advanced Features (Optional / Challenge)
- **Delta Storage**: Store only line-by-line differences between file versions instead of full copies in every commit.
- **Merge**: Extend the linear linked list into a Directed Acyclic Graph (DAG). Create commit nodes with two parents and traverse the commit tree using DFS.
- **`.minigitignore`**: Maintain a sorted list of ignored patterns and perform **Binary Search** during `add` operations.

---

## 3. Command Reference Table

| Command                        | Description                                      | Data Structure / Algorithm          |
|--------------------------------|--------------------------------------------------|-------------------------------------|
| `minigit init`                 | Create local repository and default branch       | File system                         |
| `minigit add [file]`            | Stage a verified file upsert                     | Queue (FIFO)                        |
| `minigit rm [file]`             | Stage removal of a tracked path                  | Queue (FIFO)                        |
| `minigit status`               | Show Staging Area contents (no dequeue)          | Iterator Pattern                    |
| `minigit commit -m "..."`      | Create permanent commit and clear Staging Area   | Linked List                         |
| `minigit checkout [id]`        | Restore project files to a specific commit       | Linked List traversal               |
| `minigit branch`               | List all branch names alphabetically             | Insertion / Selection / Bubble Sort |
| `minigit log --date-order`     | Show commits sorted by timestamp                 | Quick Sort / Merge Sort             |
| `minigit ls-files --sort=size` | List tracked files sorted by size                | Counting / Radix / Bucket Sort      |
| `minigit stash`                | Push current working state onto temporary stack  | Stack (LIFO)                        |
| `minigit stash pop`            | Restore and remove top stash entry               | Stack Pop                           |
| `minigit undo`                 | Reverse the effect of the last command           | Command History Stack               |
| `minigit gc`                   | Remove unreachable (orphaned) commit nodes       | Graph traversal + Garbage Collection|

---

## 4. Delivery Requirements

- **Modular Implementation**: Code must be properly modularized. Do not place all code in a single file. Separate classes, data structures, and command modules cleanly.
- **Documentation**: A complete, precise, and well-structured technical report or `README` is mandatory. It must describe:
  - Class architecture
  - Implementation details of custom data structures
  - How each structure and algorithm works
- **Submission Format**: All source files + documentation must be packaged in a single `.zip` archive.
- **Individual or Group Work**: Maximum 2 students. If done in a group, the project **must** be hosted on GitHub with clear commit history showing the contribution of each member.
- **Oral Defense**: Full mastery of the code, data structure concepts, and program behavior is required during the in-person presentation.

---

## 5. Support Contacts
For questions or clarifications:  
`@a_lrez_a` | `@ehsan_esf0`

---