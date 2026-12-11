#pragma once

#include "minigit/model/commit.hpp"
#include "minigit/model/branch.hpp"

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

/**
 * @file
 * @brief Repository-private persistence storage and the value types it moves
 *        between the in-memory repository and the `.minigit` metadata tree.
 *
 * Nothing in this namespace is part of the public API. The on-disk contract is
 * described in docs/superpowers/specs/2026-12-09-repository-persistence-design.md.
 */

namespace minigit::repository_detail {

/**
 * @brief Owning singly linked list used by repository-private storage.
 * @tparam T Element type; elements are stored by value.
 *
 * The list owns every node. Copying deep-copies all elements; moving transfers
 * ownership and leaves the source empty but valid. Every mutating operation
 * (push_back, pop_back, erase_if) invalidates all iterators and element
 * pointers previously obtained from the list.
 *
 * @note This is a deliberately small internal container, not a general-purpose
 *       replacement for std::list.
 */
template<typename T>
class ValueList {
    /** @brief Internal owning node; @c next is null for the last node. */
    struct Node {
        T value;
        Node* next = nullptr;
        /** @brief Copy @p item into a new node. */
        explicit Node(const T& item) : value(item) {}
        /** @brief Move @p item into a new node. */
        explicit Node(T&& item) : value(std::move(item)) {}
    };

    Node* head_ = nullptr;  ///< First node, or null when the list is empty.
    Node* tail_ = nullptr;  ///< Last node, or null when the list is empty.
    std::size_t size_ = 0;  ///< Number of stored elements.

    /** @brief Append a deep copy of every element in @p other. */
    void copy_from(const ValueList& other) {
        for (Node* node = other.head_; node; node = node->next)
            push_back(node->value);
    }

    /** @brief Delete every node and reset the list to empty. */
    void clear() noexcept {
        while (head_) {
            Node* removed = head_;
            head_ = head_->next;
            delete removed;
        }
        tail_ = nullptr;
        size_ = 0;
    }

public:
    /**
     * @brief Mutable forward iterator over the list.
     *
     * Only increment, dereference, and equality comparison are provided; there
     * is no decrement, random access, or conversion to ConstIterator. The end
     * iterator holds a null node, so dereferencing it is undefined.
     */
    class Iterator {
        Node* node_;
    public:
        /** @brief Wrap @p node; null denotes the end iterator. */
        explicit Iterator(Node* node) : node_(node) {}
        /** @brief Return a reference to the current element. */
        auto operator*() const noexcept -> T& { return node_->value; }
        /** @brief Return a pointer to the current element. */
        auto operator->() const noexcept -> T*{ return &node_->value; }
        /** @brief Advance to the next element and return @c *this. */
        auto operator++() noexcept -> Iterator& { node_ = node_->next; return *this; }
        /** @brief Return whether two iterators refer to different nodes. */
        auto operator!=(const Iterator& other) const noexcept -> bool{ return node_ != other.node_; }
        /** @brief Return whether two iterators refer to the same node. */
        auto operator==(const Iterator& other) const noexcept -> bool { return node_ == other.node_; }
    };

    /**
     * @brief Read-only forward iterator over the list.
     *
     * Mirrors Iterator but yields const references; the same invalidation and
     * end-dereference rules apply.
     */
    class ConstIterator {
        const Node* node_;
    public:
        /** @brief Wrap @p node; null denotes the end iterator. */
        explicit ConstIterator(const Node* node) : node_(node) {}
        /** @brief Return a const reference to the current element. */
        auto operator*() const noexcept -> const T& { return node_->value; }
        /** @brief Return a const pointer to the current element. */
        auto operator->() const noexcept -> const T*{ return &node_->value; }
        /** @brief Advance to the next element and return @c *this. */
        auto operator++() noexcept -> ConstIterator& { node_ = node_->next; return *this; }
        /** @brief Return whether two iterators refer to different nodes. */
        auto operator!=(const ConstIterator& other) const noexcept -> bool { return node_ != other.node_; }
        /** @brief Return whether two iterators refer to the same node. */
        auto operator==(const ConstIterator& other) const noexcept -> bool { return node_ == other.node_; }
    };

    /** @brief Construct an empty list. */
    ValueList() = default;
    /** @brief Destroy the list and every owned node. */
    ~ValueList() { clear(); }
    /** @brief Deep-copy @p other, including all of its elements. */
    ValueList(const ValueList& other) { copy_from(other); }
    /**
     * @brief Replace the contents with a deep copy of @p other.
     * @return @c *this.
     * @note Self-assignment is a no-op.
     */
    auto operator=(const ValueList& other) -> ValueList&{
        if (this != &other) {
            ValueList copy(other);
            *this = std::move(copy);
        }
        return *this;
    }
    /** @brief Transfer ownership from @p other, leaving @p other empty. */
    ValueList(ValueList&& other) noexcept
        : head_(other.head_), tail_(other.tail_), size_(other.size_) {
        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }
    /**
     * @brief Replace the contents by moving from @p other.
     * @return @c *this.
     * @note @p other is left empty; self-assignment is a no-op.
     */
    auto operator=(ValueList&& other) noexcept -> ValueList&  {
        if (this != &other) {
            clear();
            head_ = other.head_;
            tail_ = other.tail_;
            size_ = other.size_;
            other.head_ = nullptr;
            other.tail_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    /**
     * @brief Append a copy of @p value.
     * @param value Element to copy.
     * @note O(1); invalidates iterators.
     */
    void push_back(const T& value) {
        Node* node = new Node(value);
        if (tail_) tail_->next = node;
        else head_ = node;
        tail_ = node;
        ++size_;
    }
    /**
     * @brief Append @p value by moving it.
     * @param value Element to move from; left in a valid but unspecified state.
     * @note O(1); invalidates iterators.
     */
    void push_back(T&& value) {
        Node* node = new Node(std::move(value));
        if (tail_) tail_->next = node;
        else head_ = node;
        tail_ = node;
        ++size_;
    }
    /**
     * @brief Remove the last element, if any.
     *
     * Does nothing when the list is empty. Because the list is singly linked,
     * locating the new tail costs O(n).
     * @note Invalidates iterators and pointers to the removed element.
     */
    void pop_back() noexcept {
        if (!head_) return;
        if (head_ == tail_) {
            delete head_;
            head_ = nullptr;
            tail_ = nullptr;
        } else {
            Node* previous = head_;
            while (previous->next != tail_)
                previous = previous->next;
            delete tail_;
            tail_ = previous;
            tail_->next = nullptr;
        }
        --size_;
    }

    /** @brief Return the number of stored elements. */
    [[nodiscard]] auto size() const noexcept -> std::size_t{ return size_; }
    /** @brief Return whether the list stores no elements. */
    [[nodiscard]] auto empty() const noexcept -> bool { return size_ == 0; }
    /** @brief Return the first element. @pre The list is not empty. */
    auto front() noexcept -> T& { return head_->value; }
    /** @brief Return the first element. @pre The list is not empty. */
    [[nodiscard]] auto front() const noexcept -> const T& { return head_->value; }
    /** @brief Return the last element. @pre The list is not empty. */
    auto back() noexcept -> T& { return tail_->value; }
    /** @brief Return the last element. @pre The list is not empty. */
    [[nodiscard]] auto back() const noexcept -> const T& { return tail_->value; }
    /**
     * @brief Return the first element satisfying @p predicate.
     * @param predicate Non-owning function pointer; must not be null.
     * @return Pointer to the matching element, or null if none matches.
     * @note Linear time. The returned pointer is invalidated by mutation.
     *       Unlike erase_if(), this accepts a plain function pointer rather
     *       than an arbitrary callable.
     */
    auto find_if(bool (*predicate)(const T&)) noexcept -> T*{
        for (Node* node = head_; node; node = node->next)
            if (predicate(node->value)) return &node->value;
        return nullptr;
    }
    /** @brief Const overload of find_if(). */
    auto find_if(bool (*predicate)(const T&) ) const noexcept -> const T*{
        for (const Node* node = head_; node; node = node->next)
            if (predicate(node->value)) return &node->value;
        return nullptr;
    }

    /**
     * @brief Remove every element for which @p predicate is true.
     * @tparam Predicate Callable taking `const T&` and returning `bool`.
     * @param predicate Predicate evaluated once per element.
     * @note Linear time. Surviving elements keep their relative order.
     *       Invalidates iterators and pointers to removed elements.
     */
    template<typename Predicate>
    void erase_if(Predicate predicate) {
        Node** position = &head_;
        while (*position) {
            if (predicate((*position)->value)) {
                Node* removed = *position;
                *position = removed->next;
                if (removed == tail_) {
                    tail_ = head_;
                    if (tail_) {
                        while (tail_->next)
                            tail_ = tail_->next;
                    }
                }
                delete removed;
                --size_;
            } else {
                position = &(*position)->next;
            }
        }
        if (head_ == nullptr) tail_ = nullptr;
    }

    /**
     * @brief Access the element at zero-based @p index with bounds checking.
     * @param index Position to access.
     * @return Reference to the element.
     * @throws std::out_of_range If @p index is not less than size().
     * @note Linear time; the list has no random access.
     */
    auto at(std::size_t index) -> T& {
        Node* node = head_;
        for (std::size_t i = 0; i < index && node; ++i) node = node->next;
        if (!node) throw std::out_of_range("ValueList index out of range");
        return node->value;
    }
    /** @brief Const overload of at(). */
    [[nodiscard]] auto at(std::size_t index) const -> const T&{
        const Node* node = head_;
        for (std::size_t i = 0; i < index && node; ++i) node = node->next;
        if (!node) throw std::out_of_range("ValueList index out of range");
        return node->value;
    }
    /**
     * @brief Access the element at @p index.
     * @throws std::out_of_range If @p index is out of range.
     * @note Unlike std containers there is no unchecked fast path; this simply
     *       forwards to at().
     */
    auto operator[](std::size_t index) -> T& { return at(index); }
    /** @brief Const overload of operator[](). */
    [[nodiscard]] auto operator[](std::size_t index) const -> const T& { return at(index); }

    /** @brief Return a mutable iterator to the first element. */
    auto begin() noexcept -> Iterator { return Iterator(head_); }
    /** @brief Return the mutable end iterator (past the last element). */
    auto end() noexcept -> Iterator { return Iterator(nullptr); }
    /** @brief Return a read-only iterator to the first element. */
    [[nodiscard]] auto begin() const noexcept -> ConstIterator { return ConstIterator(head_); }
    /** @brief Return the read-only end iterator (past the last element). */
    [[nodiscard]] auto end() const noexcept -> ConstIterator { return ConstIterator(nullptr); }
};

/**
 * @brief One file's complete contents inside a commit snapshot.
 *
 * Payloads are stored raw and uncompressed; @c bytes is the authoritative copy
 * used by save() and checkout. The checksum is the FNV-1a 64 digest of
 * @c bytes, rendered as 16 lowercase hexadecimal characters, and doubles as the
 * on-disk payload file name (`files/<digest>.bin`).
 */
struct StoredFile {
    /** @brief File metadata; @c change is always upsert in a stored snapshot. */
    minigit::FileRecord record;
    /** @brief Raw file bytes; size equals record.size_bytes. */
    std::string bytes;
};

/**
 * @brief A commit together with its complete materialized file snapshot.
 *
 * Unlike the incremental FileRecord list accepted by CommitHistory::append(),
 * @c files is a full snapshot: one upsert entry per file present at this commit
 * and no remove entries. Paths are unique within @c files.
 */
struct StoredCommit {
    /** @brief Commit metadata; @c info.id matches the commit directory name. */
    minigit::CommitInfo info;
    /** @brief Complete file snapshot for this commit. */
    ValueList<StoredFile> files;
};

/**
 * @brief Validated in-memory repository catalog persisted under `.minigit`.
 *
 * @invariant @c commits is in creation order; every parent appears before its
 *            children, and the first commit, if any, is the root.
 * @invariant @c branches is in creation order with non-empty unique names.
 * @invariant @c active_branch names an entry in @c branches.
 * @invariant @c next_commit_number is greater than the numeric suffix of every
 *            persisted counter-style commit ID, so a restart cannot reuse one.
 */
struct RepositoryState {
    /** @brief Commit history with complete snapshots, parents before children. */
    ValueList<StoredCommit> commits;
    /** @brief Branches in creation order; an empty tip_id denotes an unborn branch. */
    ValueList<minigit::BranchInfo> branches;
    /** @brief Name of the checked-out branch; must exist in @c branches. */
    minigit::BranchName active_branch;
    /** @brief Next counter-style commit number to assign (c1, c2, ...). */
    std::uint64_t next_commit_number = 1;
};

/**
 * @brief Create the on-disk metadata layout in @p metadata_directory.
 * @param metadata_directory Directory to populate; callers pass a fresh
 *        `.minigit` or a temporary directory that is renamed into place.
 *
 * Writes `config`, `state`, and the `commits/` and `tmp/` directories. The
 * initial state has an unborn `main` branch, no commits, and a counter of 1.
 *
 * @throws std::runtime_error If a metadata file cannot be written.
 * @throws std::filesystem::filesystem_error If a directory cannot be created.
 * @note This does not check whether a repository already exists; the caller is
 *       responsible for deciding when initialization is appropriate.
 */
void initialize(const std::filesystem::path& metadata_directory);

/**
 * @brief Load and fully validate a repository catalog from disk.
 * @param metadata_directory Repository metadata directory, typically `.minigit`.
 * @return Fully validated state, including every commit's payload bytes.
 *
 * Reads `config` and `state`, then every referenced commit metadata file and
 * payload. Validation covers format versions, UTF-8, IDs, paths, branch and
 * parent references, the commit counter, and payload size/checksum agreement.
 * Loading either succeeds completely or throws; it never returns a partially
 * populated or silently empty repository.
 *
 * @throws std::runtime_error If metadata is missing, truncated, corrupt,
 *         unsupported, or internally inconsistent.
 * @throws std::filesystem::filesystem_error If a metadata file cannot be opened.
 */
auto load(const std::filesystem::path& metadata_directory) -> RepositoryState;

/**
 * @brief Publish @p state to disk.
 * @param metadata_directory Repository metadata directory, typically `.minigit`.
 * @param state Validated in-memory state to persist.
 *
 * New commit directories are written under `tmp/` and renamed into `commits/`;
 * the `state` file is written last and atomically replaced. If anything fails,
 * the previously published `state` stays authoritative and any unreferenced
 * complete commit directories are ignored by load(), so the caller can fix the
 * cause and retry save() without discarding the in-memory commit.
 *
 * @pre @p metadata_directory is an initialized repository with a `tmp/` directory.
 * @pre Every commit ID in @p state is valid and unique.
 * @throws std::runtime_error If validation fails or a metadata file cannot be written.
 * @throws std::filesystem::filesystem_error If a file operation fails.
 * @note A pre-existing commit directory must match @p state exactly; otherwise
 *       the save is rejected as a conflict rather than overwriting it.
 */
void save(
    const std::filesystem::path& metadata_directory,
    const RepositoryState& state);

} // namespace minigit::repository_detail
