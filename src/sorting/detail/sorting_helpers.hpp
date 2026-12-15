#pragma once

#include "minigit/model/branch.hpp"
#include "minigit/model/commit.hpp"

#include <cstddef>
#include <utility>

namespace minigit::sorting_detail {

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

} // namespace minigit::sorting_detail
