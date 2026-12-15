#pragma once

#include "minigit/model/branch.hpp"
#include "minigit/model/commit.hpp"
#include "minigit/model/branch.hpp"

#include <functional>
#include <memory>

namespace minigit {

class Repository;

/**
 * @brief Read-only sorted views implemented with project sorting algorithms.
 * Implementations are caller-owned concrete subclasses. Each operation receives
 * its repository explicitly, so one service can safely serve multiple instances.
 * Empty visitors are invalid; callback exceptions propagate without modifying
 * the repository.
 */
class SortingService {
public:
    /** @brief Callback for a branch listing entry. */
    using BranchVisitor = std::function<void(const BranchInfo&)>;
    /** @brief Callback for a commit history entry. */
    using CommitVisitor = std::function<void(const CommitInfo&)>;
    /** @brief Callback for a tracked file entry. */
    using FileVisitor = std::function<void(const FileRecord&)>;

    /** @brief Destroy the sorting service interface. */
    virtual ~SortingService() = default;
    /**
     * @brief Sort all branches in the supplied repository by ascending name.
     * Ties are impossible because branch names are unique.
     */
    virtual void for_each_branch_sorted(
        const Repository& repository, const BranchVisitor& visitor) const = 0;
    /**
     * @brief Sort commits reachable from the repository's active tip by timestamp,
     * then by commit ID for deterministic ties.
     */
    virtual void for_each_commit_date_ordered(
        const Repository& repository, const CommitVisitor& visitor) const = 0;
    /**
     * @brief Sort the active tip's complete tracked-file snapshot by size, then path.
     */
    virtual void for_each_file_size_sorted(
        const Repository& repository, const FileVisitor& visitor) const = 0;
};

/** @brief Construct the default SortingService backed by project sorting algorithms. */
std::unique_ptr<SortingService> make_sorting_service();

} // namespace minigit
