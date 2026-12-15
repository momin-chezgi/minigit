#include "minigit/sorting/sorting_service.hpp"

#include "minigit/repository/repository.hpp"

#include "sorting/detail/insertion_sort.hpp"
#include "sorting/detail/merge_sort.hpp"
#include "sorting/detail/radix_sort.hpp"
#include "sorting/detail/sorting_helpers.hpp"

#include <cstddef>
#include <memory>
#include <stdexcept>

namespace minigit {
namespace {

using sorting_detail::DynamicArray;
using sorting_detail::PathOrderedFile;
using sorting_detail::SortableBranch;
using sorting_detail::SortableCommit;

// Concrete SortingService backed by custom project sorting algorithms:
// - Branches: Insertion Sort (comparison sort, ascending by name)
// - Commits:  Merge Sort (O(N log N), ascending by timestamp then ID)
// - Files:    Radix Sort (O(N), ascending by size_bytes then path)
class ProjectSortingService final : public SortingService {
public:
    void for_each_branch_sorted(
        const Repository& repository, const BranchVisitor& visitor) const override {
        if (!visitor) {
            throw std::invalid_argument("branch visitor must not be empty");
        }

        DynamicArray<SortableBranch> branches;
        repository.for_each_branch([&](const BranchInfo& branch) {
            branches.push_back(SortableBranch{branch});
        });

        insertion_sort(branches.data(), branches.size());

        for (std::size_t i = 0; i < branches.size(); ++i) {
            visitor(branches.data()[i].info);
        }
    }

    void for_each_commit_date_ordered(
        const Repository& repository, const CommitVisitor& visitor) const override {
        if (!visitor) {
            throw std::invalid_argument("commit visitor must not be empty");
        }

        DynamicArray<SortableCommit> commits;
        repository.for_each_commit([&](const CommitInfo& commit) {
            commits.push_back(SortableCommit{commit});
        });

        merge_sort(commits.data(), commits.size());

        for (std::size_t i = 0; i < commits.size(); ++i) {
            visitor(commits.data()[i].info);
        }
    }

    void for_each_file_size_sorted(
        const Repository& repository, const FileVisitor& visitor) const override {
        if (!visitor) {
            throw std::invalid_argument("file visitor must not be empty");
        }

        DynamicArray<PathOrderedFile> files;
        repository.for_each_tracked_file([&](const FileRecord& file) {
            files.push_back(PathOrderedFile{file});
        });

        // Primary linear-time O(N) sort by file size using LSD Radix Sort.
        radix_sort_by_key(
            files.data(),
            files.data() + files.size(),
            [](const PathOrderedFile& entry) { return entry.record.size_bytes; });

        // Deterministic tie-breaker: sort any equal-size run by ascending path.
        std::size_t run_start = 0;
        while (run_start < files.size()) {
            std::size_t run_end = run_start + 1;
            while (run_end < files.size() &&
                   files.data()[run_end].record.size_bytes ==
                       files.data()[run_start].record.size_bytes) {
                ++run_end;
            }
            if (run_end - run_start > 1) {
                insertion_sort(files.data() + run_start, files.data() + run_end);
            }
            run_start = run_end;
        }

        for (std::size_t i = 0; i < files.size(); ++i) {
            visitor(files.data()[i].record);
        }
    }
};

} // namespace

std::unique_ptr<SortingService> make_sorting_service() {
    return std::make_unique<ProjectSortingService>();
}

} // namespace minigit
