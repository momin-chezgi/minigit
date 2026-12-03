#pragma once

#include "minigit/model/commit.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace minigit {

/** @brief Repository-specific diagnostic suitable for CLI reporting. */
struct RepositoryError {
    /** @brief Human-readable failure description. */
    std::string message;
};

/** @brief Persistence, branch-reference, and checkout facade. */
class Repository {
public:
    /** @brief Open and load an initialized repository at the given root. */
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
    Repository& operator=(Repository&& other) noexcept;

    /**
     * @brief Initialize a repository in the working directory.
     * @return True if created, false if it already exists.
     * @throws std::filesystem::filesystem_error If creation fails.
     */
    static bool init(const std::filesystem::path& working_directory);
    /** @brief Return whether an initialized repository exists at the root. */
    static bool is_initialized(const std::filesystem::path& working_directory);
    /** @brief Return the active branch name. */
    BranchName current_branch() const;
    /** @brief Return the active branch tip ID, empty if unborn. */
    CommitId current_tip() const;

    /** @brief Callback for one branch value in repository iteration. */
    using BranchVisitor = std::function<void(const BranchInfo&)>;
    /** @brief Callback for one commit value in repository iteration. */
    using CommitVisitor = std::function<void(const CommitInfo&)>;
    /** @brief Callback for one tracked file value in repository iteration. */
    using FileVisitor = std::function<void(const FileRecord&)>;

    /** @brief Visit every branch in repository-defined order. */
    void for_each_branch(const BranchVisitor& visitor) const;
    /** @brief Visit commits from current branch tip toward older parents. */
    void for_each_commit(const CommitVisitor& visitor) const;
    /** @brief Visit files in the current commit snapshot, if one exists. */
    void for_each_tracked_file(const FileVisitor& visitor) const;

    /**
     * @brief Create and persist a commit from a caller-owned staged range.
     * @param message Non-empty commit message.
     * @param staged_files Range remains owned by the caller.
     * @return New commit ID.
     * @throws std::invalid_argument If message or file paths are invalid.
     * @throws std::runtime_error If creating or persisting the commit fails.
     * The caller clears staging only after this call succeeds.
     */
    CommitId commit_staged(
        const std::string& message,
        const FileRecordRange& staged_files);

    /**
     * @brief Create a unique branch at the current tip.
     * @throws std::invalid_argument If the name is invalid.
     * @throws std::runtime_error If the name is already in use.
     */
    void create_branch(const BranchName& name);
    /** @brief Switch active branch; throws std::out_of_range if absent. */
    void switch_branch(const BranchName& name);
    /**
     * @brief Restore a commit snapshot and move the active branch tip.
     * @throws std::out_of_range If target ID is absent.
     * @throws std::runtime_error If restoration or persistence fails.
     * Caller must ensure the staging area is clean before checkout.
     */
    void checkout(const CommitId& target_id);
    /** @brief Persist loaded repository metadata and references. */
    void save();
    /** @brief Return the working-directory root. */
    const std::filesystem::path& root() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
