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
- `minigit status`
  - Display the contents of the Staging Area **without** dequeuing elements.
  - Implement a dedicated **Iterator** (Iterator Pattern) that traverses the queue from front to rear and prints the contents in order.

### 2.3 Commit History and Branches (Singly Linked List + Pointers)
**Commands:**
- `minigit commit -m "message"`
  - Dequeue all files currently in the Staging Area.
  - Create a new **Commit Node** containing:
    - Unique identifier (numeric ID or simple hash)
    - Commit message
    - Timestamp
    - List of files
    - Parent pointer (to the previous commit)
  - Append the new node to the linked list of commits.
- **Branches**
  - Each branch (e.g., `master` or user-defined branches) is simply a reference/pointer to the tip (latest) commit node in the linked list.
- `minigit checkout [commit_id]`
  - Traverse parent pointers starting from the current HEAD or branch tip until the requested commit ID is found.
  - Restore the working directory files to the state of that commit.
  - Move the HEAD pointer to the target commit node.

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
- Therefore, every node must be assigned a unique identifier.
- On reload, the graph and all parent/child links must be reconstructed using these identifiers.

### 2.7 Advanced Features (Optional / Challenge)
- **Delta Storage**: Store only line-by-line differences between file versions instead of full copies in every commit.
- **Merge**: Extend the linear linked list into a Directed Acyclic Graph (DAG). Create commit nodes with two parents and traverse the commit tree using DFS.
- **`.minigitignore`**: Maintain a sorted list of ignored patterns and perform **Binary Search** during `add` operations.

---

## 3. Command Reference Table

| Command                        | Description                                      | Data Structure / Algorithm          |
|--------------------------------|--------------------------------------------------|-------------------------------------|
| `minigit init`                 | Create local repository and default branch       | File system                         |
| `minigit add [file]`           | Add verified file to Staging Area                | Queue (FIFO)                        |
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