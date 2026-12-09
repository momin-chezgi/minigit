#pragma once

#include "minigit/model/commit.hpp"
#include "minigit/model/branch.hpp"

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

namespace minigit::repository_detail {

template<typename T>
class ValueList {
    struct Node {
        T value;
        Node* next = nullptr;
        explicit Node(const T& item) : value(item) {}
        explicit Node(T&& item) : value(std::move(item)) {}
    };

    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;

    void copy_from(const ValueList& other) {
        for (Node* node = other.head_; node; node = node->next)
            push_back(node->value);
    }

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
    class Iterator {
        Node* node_;
    public:
        explicit Iterator(Node* node) : node_(node) {}
        T& operator*() const noexcept { return node_->value; }
        T* operator->() const noexcept { return &node_->value; }
        Iterator& operator++() noexcept { node_ = node_->next; return *this; }
        bool operator!=(const Iterator& other) const noexcept { return node_ != other.node_; }
        bool operator==(const Iterator& other) const noexcept { return node_ == other.node_; }
    };

    class ConstIterator {
        const Node* node_;
    public:
        explicit ConstIterator(const Node* node) : node_(node) {}
        const T& operator*() const noexcept { return node_->value; }
        const T* operator->() const noexcept { return &node_->value; }
        ConstIterator& operator++() noexcept { node_ = node_->next; return *this; }
        bool operator!=(const ConstIterator& other) const noexcept { return node_ != other.node_; }
        bool operator==(const ConstIterator& other) const noexcept { return node_ == other.node_; }
    };

    ValueList() = default;
    ~ValueList() { clear(); }
    ValueList(const ValueList& other) { copy_from(other); }
    ValueList& operator=(const ValueList& other) {
        if (this != &other) {
            ValueList copy(other);
            *this = std::move(copy);
        }
        return *this;
    }
    ValueList(ValueList&& other) noexcept
        : head_(other.head_), tail_(other.tail_), size_(other.size_) {
        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }
    ValueList& operator=(ValueList&& other) noexcept {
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

    void push_back(const T& value) {
        Node* node = new Node(value);
        if (tail_) tail_->next = node;
        else head_ = node;
        tail_ = node;
        ++size_;
    }
    void push_back(T&& value) {
        Node* node = new Node(std::move(value));
        if (tail_) tail_->next = node;
        else head_ = node;
        tail_ = node;
        ++size_;
    }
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

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    T& front() noexcept { return head_->value; }
    const T& front() const noexcept { return head_->value; }
    T& back() noexcept { return tail_->value; }
    const T& back() const noexcept { return tail_->value; }
    T* find_if(bool (*predicate)(const T&)) noexcept {
        for (Node* node = head_; node; node = node->next)
            if (predicate(node->value)) return &node->value;
        return nullptr;
    }
    const T* find_if(bool (*predicate)(const T&) ) const noexcept {
        for (const Node* node = head_; node; node = node->next)
            if (predicate(node->value)) return &node->value;
        return nullptr;
    }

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

    T& at(std::size_t index) {
        Node* node = head_;
        for (std::size_t i = 0; i < index && node; ++i) node = node->next;
        if (!node) throw std::out_of_range("ValueList index out of range");
        return node->value;
    }
    const T& at(std::size_t index) const {
        const Node* node = head_;
        for (std::size_t i = 0; i < index && node; ++i) node = node->next;
        if (!node) throw std::out_of_range("ValueList index out of range");
        return node->value;
    }
    T& operator[](std::size_t index) { return at(index); }
    const T& operator[](std::size_t index) const { return at(index); }

    Iterator begin() noexcept { return Iterator(head_); }
    Iterator end() noexcept { return Iterator(nullptr); }
    ConstIterator begin() const noexcept { return ConstIterator(head_); }
    ConstIterator end() const noexcept { return ConstIterator(nullptr); }
};

struct StoredFile {
    minigit::FileRecord record;
    std::string bytes;
};

struct StoredCommit {
    minigit::CommitInfo info;
    ValueList<StoredFile> files;
};

struct RepositoryState {
    ValueList<StoredCommit> commits;
    ValueList<minigit::BranchInfo> branches;
    minigit::BranchName active_branch;
    std::uint64_t next_commit_number = 1;
};

void initialize(const std::filesystem::path& metadata_directory);
auto load(const std::filesystem::path& metadata_directory) -> RepositoryState;
void save(
    const std::filesystem::path& metadata_directory,
    const RepositoryState& state);

} // namespace minigit::repository_detail
