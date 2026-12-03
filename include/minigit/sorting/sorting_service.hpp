#pragma once

#include "minigit/model/commit.hpp"

#include <functional>

namespace minigit {

/** @brief Read-only sorted views implemented with project sorting algorithms. */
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
    /** @brief Visit branches in ascending alphabetical name order. */
    virtual void for_each_branch_sorted(const BranchVisitor& visitor) const = 0;
    /** @brief Visit commits in ascending timestamp order. */
    virtual void for_each_commit_date_ordered(const CommitVisitor& visitor) const = 0;
    /** @brief Visit tracked files in ascending size order. */
    virtual void for_each_file_size_sorted(const FileVisitor& visitor) const = 0;
};

} // namespace minigit
