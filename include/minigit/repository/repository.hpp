#pragma once

#include "minigit/model/commit.hpp"
#include "minigit/model/branch.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace minigit {

/** @brief In-memory commit and branch model with repository lifecycle operations. */
class Repository {
public:
    /**
     * @brief Load a valid initialized repository rooted at the given directory.
     * @throws std::runtime_error If the repository is missing or corrupt.
     */
    explicit Repository(std::filesystem::path working_directory);
    /** @brief Release loaded state. */
    ~Repository();
    /** @brief Repository ownership cannot be copied. */
    Repository(const Repository&) = delete;
    /** @brief Repository ownership cannot be copy-assigned. */
    Repository& operator=(const Repository&) = delete;
    /** @brief Transfer repository ownership. */
    Repository(Repository&& other) noexcept;
    /** @brief Move-assign repository ownership. */
    auto operator=(Repository&& other) noexcept -> Repository&;

    /**
     * @brief Create the `.minigit` directory in an existing working directory.
     * @return True if created, false if `.minigit` already exists as a directory.
     * @throws std::filesystem::filesystem_error If creation fails.
     */
    static auto init(const std::filesystem::path& working_directory) -> bool;
    /** @brief Return whether `.minigit` is an existing directory at the root. */
    static auto is_initialized(const std::filesystem::path& working_directory) -> bool;
    /** @brief Return the active branch name. */
    auto current_branch() -> const BranchName;
    /** @brief Return the active branch tip ID, empty if unborn. */
    auto current_tip() -> const CommitId;

    /** @brief Callback for one branch value in repository iteration. */
    using BranchVisitor = std::function<void(const BranchInfo&)>;
    /** @brief Callback for one commit value in repository iteration. */
    using CommitVisitor = std::function<void(const CommitInfo&)>;
    /** @brief Callback for one tracked file value in repository iteration. */
    using FileVisitor = std::function<void(const FileRecord&)>;

    /**
     * @brief Visit every branch in branch creation order.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; repository state is unchanged.
     */
    void for_each_branch(const BranchVisitor& visitor) const;
    /**
     * @brief Visit commits from current branch tip toward older parents.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; repository state is unchanged.
     */
    void for_each_commit(const CommitVisitor& visitor) const;
    /**
     * @brief Visit files in the current branch tip's complete snapshot, if one exists.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; repository state is unchanged.
     */
    void for_each_tracked_file(const FileVisitor& visitor) const;

    /**
     * @brief Create an in-memory commit from caller-owned incremental staged changes.
     * @param message Non-empty commit message.
     * @param staged_files Range remains owned by the caller; remove changes delete paths.
     * @return New commit ID.
     * @throws std::invalid_argument If message or file paths are invalid.
     * Commits are not persisted until save() succeeds.
     * The caller clears staging only after this operation succeeds. A later save
     * failure leaves this in-memory commit intact; retry save(), not this method.
     */
    auto commit_staged(
        const std::string& message,
        const FileRecordRange& staged_files)
        -> CommitId;

    /**
     * @brief Create a unique branch at the current tip.
     * @throws std::invalid_argument If the name is invalid.
     * @throws std::runtime_error If the name is already in use.
     */
    void create_branch(const BranchName& name);
    /**
     * @brief Switch the active branch without changing the working tree.
     * @throws std::out_of_range If absent.
     */
    void switch_branch(const BranchName& name);
    /**
     * @brief Restore a commit snapshot and move the active branch tip to it.
     * This follows the simplified branch-tip model; it does not create a detached HEAD.
     * @throws std::out_of_range If target ID is absent.
     * @throws std::runtime_error If the worktree conflicts or restoration fails.
     * @throws std::filesystem::filesystem_error If path or filesystem validation fails.
     * The caller must ensure staging is clean. Unlike switch_branch, checkout
     * changes the active branch's tip and restores the commit's files. Existing
     * modifications to tracked files and untracked target collisions are rejected
     * before mutation. Restoration and persistence errors attempt worktree rollback
     * and surface rollback failures explicitly.
     */
    void checkout(const CommitId& target_id);
    /**
     * @brief Persist repository state.
     * @throws std::runtime_error On metadata or payload publication failure.
     */
    void save();
    /** @brief Return the working-directory root. */
    [[nodiscard]] auto root() const noexcept -> const std::filesystem::path&;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
