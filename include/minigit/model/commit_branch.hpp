#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace minigit {

/**
 * @brief Commit identifier, unique within one history.
 * Reconstructing a history requires passing each persisted ID to append(); generated
 * IDs are checked against the loaded history before use.
 */
using CommitId = std::string;

/** @brief Stable identifier for a branch, represented by its name. */
using BranchName = std::string;

/** @brief File metadata or an incremental upsert/removal applied at commit time. */
struct FileRecord {
    /** @brief Repository-relative path. */
    std::string path;
    /** @brief File size measured in bytes. */
    std::size_t size_bytes = 0;
    /** @brief Checksum representation selected by the implementation. */
    std::string checksum;
    /** @brief Change applied to the parent snapshot by a staged record. */
    enum class Change { upsert, remove } change = Change::upsert;
};

/** @brief Immutable value view of a commit and its parent relationship. */
struct CommitInfo {
    /** @brief Stable commit identifier. */
    CommitId id;
    /** @brief User-provided commit message. */
    std::string message;
    /** @brief Commit creation time. */
    std::chrono::system_clock::time_point timestamp;
    /** @brief Parent commit ID, empty for a root commit. */
    CommitId parent_id;
};

/** @brief Branch value holding a name and stable tip identifier. */
struct BranchInfo {
    /** @brief Branch name. */
    BranchName name;
    /** @brief Tip commit ID, empty for a branch without commits. */
    CommitId tip_id;
};

/** @brief Read-only range of file records, without a container dependency. */
class FileRecordRange {
public:
    /** @brief Callback used to visit a file record. */
    using Visitor = std::function<void(const FileRecord&)>;

    /** @brief Destroy the range interface. */
    virtual ~FileRecordRange() = default;

    /**
     * @brief Visit every record once in the range's defined order.
     * Empty visitors are invalid; callback exceptions propagate to the caller.
     */
    virtual void for_each(const Visitor& visitor) const = 0;
};

/** @brief Owning commit graph with one parent per commit and snapshot traversal. */
class CommitHistory {
public:
    /** @brief Construct an empty history. */
    CommitHistory();
    /** @brief Destroy this history and its owned records. */
    ~CommitHistory();
    /** @brief Copy a history and its records. */
    CommitHistory(const CommitHistory& other);
    /** @brief Replace this history with a copy. */
    auto operator=(const CommitHistory& other) -> CommitHistory&;
    /** @brief Transfer ownership of another history. */
    CommitHistory(CommitHistory&& other) noexcept;
    /** @brief Replace this history by transferring ownership. */
    auto operator=(CommitHistory&& other) noexcept -> CommitHistory&;

    /**
     * @brief Append a commit as a child of the current insertion head.
     * @param message Non-empty commit message.
     * @param files Incremental file changes; removals delete paths from the snapshot.
     * @param timestamp Commit time; defaults to the current system time.
     * @return Stable ID assigned to the new commit.
     * @throws std::invalid_argument If the message or any path is invalid.
     * @throws std::runtime_error If an ID cannot be allocated.
     * The parent is the current insertion head, or empty for the first commit.
     * The resulting snapshot is the parent snapshot plus these changes.
     */
    auto append(
        std::string message,
        const FileRecordRange& files,
        std::chrono::system_clock::time_point timestamp =
            std::chrono::system_clock::now()) -> CommitId;

    /**
     * @brief Append a commit with an explicit parent, including an empty root parent.
     * @param parent_id Empty for a root commit, otherwise an ID already in this history.
     * @param id Optional caller-supplied ID used when reconstructing history.
     * @throws std::invalid_argument If message, ID, parent, or a filepath is invalid.
     * @throws std::runtime_error If an ID cannot be allocated.
     */
    auto append(
        std::string message,
        const FileRecordRange& files,
        const CommitId& parent_id,
        std::chrono::system_clock::time_point timestamp =
            std::chrono::system_clock::now(),
        const CommitId& id = {}) -> CommitId;

    /** @brief Find a commit by ID; return an empty optional if it does not exist. */
    [[nodiscard]] auto find(const CommitId& id) const -> std::optional<CommitInfo>;
    /** @brief Return the most recently appended commit, if any. */
    [[nodiscard]] auto head() const -> std::optional<CommitInfo>;
    /**
     * @brief Visit a commit and its parents, newest to oldest.
     * @param start_id Starting ID; empty means start at the history head.
     * @param visitor Return false to stop traversal.
     * @return False if a non-empty start ID is absent; true otherwise.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; traversal does not modify the history.
     */
    auto for_each_parent(
        const CommitId& start_id,
        const std::function<bool(const CommitInfo&)>& visitor) const -> bool;
    /**
     * @brief Visit a commit's complete materialized file snapshot.
     * @return False if id is absent; true otherwise.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; traversal does not modify the history.
     */
    auto for_each_file(
        const CommitId& id,
        const std::function<void(const FileRecord&)>& visitor) 
        const -> bool;
    /** @brief Return the number of commits. */
    [[nodiscard]] auto size() const noexcept -> std::size_t;
    /** @brief Return whether the history has no commits. */
    [[nodiscard]] auto empty() const noexcept -> bool;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * @brief Branch value holding a name and a tip identifier.
 * The value type does not verify that a non-empty tip exists; Repository enforces
 * that reference invariant when it changes a branch tip.
 */
class Branch {
public:
    /**
     * @brief Construct a branch; names use ASCII letters, digits, '.', '_' and '-'.
     * Names cannot start with '-' or '.', end with '.', or contain '..'.
     * An empty tip denotes no commits.
     */
    Branch(BranchName name, CommitId tip_id = {});
    /** @brief Return the branch name. */
    [[nodiscard]] auto name() const noexcept -> const BranchName&;
    /** @brief Return the tip ID, empty if the branch is unborn. */
    [[nodiscard]] auto tip_id() const noexcept -> const CommitId&;
    /**
     * @brief Set the tip ID; empty is allowed for an unborn branch.
     * This value-level setter does not resolve IDs; Repository validates references.
     */
    void set_tip(CommitId tip_id);

private:
    BranchName name_;
    CommitId tip_id_;
};

} // namespace minigit
