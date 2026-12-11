#include "minigit/sorting/sorting_service.hpp"

#include "minigit/repository/repository.hpp"

#include "sorting/detail/insertion_sort.h"
#include "sorting/detail/merge_sort.h"
#include "sorting/detail/radix_sort.h"

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

namespace minigit {
namespace {

// Minimal RAII dynamic array implemented from scratch (no standard containers).
template <typename T>
class DynamicArray {
public:
    DynamicArray() = default;

    ~DynamicArray() {
        delete[] data_;
    }

    DynamicArray(const DynamicArray&) = delete;
    DynamicArray& operator=(const DynamicArray&) = delete;

    void push_back(const T& value) {
        if (size_ == capacity_) {
            grow();
        }
        data_[size_++] = value;
    }

    T* data() noexcept { return data_; }
    const T* data() const noexcept { return data_; }
    std::size_t size() const noexcept { return size_; }

private:
    void grow() {
        const std::size_t next_capacity = (capacity_ == 0) ? 8 : capacity_ * 2;
        T* next_data = new T[next_capacity];
        try {
            for (std::size_t i = 0; i < size_; ++i) {
                next_data[i] = std::move(data_[i]);
            }
        } catch (...) {
            delete[] next_data;
            throw;
        }
        delete[] data_;
        data_ = next_data;
        capacity_ = next_capacity;
    }

    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

// Wrapper defining ascending alphabetical order for branches (used with Insertion Sort).
struct SortableBranch {
    BranchInfo info;

    bool operator<(const SortableBranch& other) const noexcept {
        return info.name < other.info.name;
    }
};

// Wrapper defining ascending timestamp order with commit ID tie-breaker (used with Merge Sort).
struct SortableCommit {
    CommitInfo info;

    bool operator<(const SortableCommit& other) const noexcept {
        if (info.timestamp != other.info.timestamp) {
            return info.timestamp < other.info.timestamp;
        }
        return info.id < other.info.id;
    }
};

// Wrapper defining ascending path order for equal-size file ties after Radix Sort.
struct PathOrderedFile {
    FileRecord record;

    bool operator<(const PathOrderedFile& other) const noexcept {
        return record.path < other.record.path;
    }
};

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
