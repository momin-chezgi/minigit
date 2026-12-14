#pragma once

#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <utility>

template <typename T>
class Queue {
private:
    struct Node {
        T data;
        Node* next;

        explicit Node(const T& value, Node* nxt = nullptr)
            : data(value), next(nxt) {}
    };

    Node* head = nullptr;
    Node* tail = nullptr;
    std::size_t count = 0;

public:
    class Iterator {
    private:
        Node* current;

    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = T*;
        using reference = T&;

        explicit Iterator(Node* node = nullptr) noexcept : current(node) {}

        reference operator*() const noexcept { return current->data; }
        pointer operator->() const noexcept { return &current->data; }

        Iterator& operator++() noexcept {
            current = current->next;
            return *this;
        }

        Iterator operator++(int) noexcept {
            Iterator copy = *this;
            ++(*this);
            return copy;
        }

        bool operator==(const Iterator& other) const noexcept {
            return current == other.current;
        }

        bool operator!=(const Iterator& other) const noexcept {
            return !(*this == other);
        }
    };

    class ConstIterator {
    private:
        const Node* current;

    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = const T*;
        using reference = const T&;

        explicit ConstIterator(const Node* node = nullptr) noexcept : current(node) {}

        reference operator*() const noexcept { return current->data; }
        pointer operator->() const noexcept { return &current->data; }

        ConstIterator& operator++() noexcept {
            current = current->next;
            return *this;
        }

        ConstIterator operator++(int) noexcept {
            ConstIterator copy = *this;
            ++(*this);
            return copy;
        }

        bool operator==(const ConstIterator& other) const noexcept {
            return current == other.current;
        }

        bool operator!=(const ConstIterator& other) const noexcept {
            return !(*this == other);
        }
    };

    using iterator = Iterator;
    using const_iterator = ConstIterator;

    Queue() = default;

    Queue(const Queue& other) {
        for (ConstIterator it = other.cbegin(); it != other.cend(); ++it) {
            enqueue(*it);
        }
    }

    Queue& operator=(const Queue& other) {
        if (this != &other) {
            Queue copied(other);
            *this = std::move(copied);
        }
        return *this;
    }

    Queue(Queue&& other) noexcept
        : head(other.head), tail(other.tail), count(other.count) {
        other.head = nullptr;
        other.tail = nullptr;
        other.count = 0;
    }

    Queue& operator=(Queue&& other) noexcept {
        if (this != &other) {
            dequeue_all();
            head = other.head;
            tail = other.tail;
            count = other.count;
            other.head = nullptr;
            other.tail = nullptr;
            other.count = 0;
        }
        return *this;
    }

    ~Queue() {
        dequeue_all();
    }

    void enqueue(const T& value) {
        Node* newNode = new Node(value);

        if (tail == nullptr) {
            head = tail = newNode;
        } else {
            tail->next = newNode;
            tail = newNode;
        }

        ++count;
    }

    T dequeue() {
        if (is_empty()) {
            throw std::runtime_error("Queue error: Queue is empty and you can't dequeue");
        }

        Node* old = head;
        head = head->next;
        if (head == nullptr) {
            tail = nullptr;
        }
        T value = std::move(old->data);
        delete old;
        --count;
        return value;
    }

    T& front() {
        if (is_empty()) {
            throw std::runtime_error("Queue is empty: can't access front element");
        }
        return head->data;
    }

    const T& front() const {
        if (is_empty()) {
            throw std::runtime_error("Queue is empty: can't access front element");
        }
        return head->data;
    }

    bool is_empty() const noexcept {
        return head == nullptr;
    }

    void dequeue_all() {
        while (!is_empty()) {
            dequeue();
        }
    }

    std::size_t size() const noexcept {
        return count;
    }

    iterator begin() noexcept {
        return iterator(head);
    }

    iterator end() noexcept {
        return iterator();
    }

    const_iterator begin() const noexcept {
        return const_iterator(head);
    }

    const_iterator end() const noexcept {
        return const_iterator();
    }

    const_iterator cbegin() const noexcept {
        return const_iterator(head);
    }

    const_iterator cend() const noexcept {
        return const_iterator();
    }
};