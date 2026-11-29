#pragma once

#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <utility>

template <typename T>
class Stack {
private:
    struct Node {
        T data;
        Node* next;

        Node(const T& value, Node* nxt = nullptr)
            : data(value), next(nxt) {}
    };

    Node* head = nullptr;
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

    Stack() = default;

    Stack(const Stack& other) {
        if (other.is_empty()) {
            return;
        }

        Node* source = other.head;
        Node* tail = nullptr;
        while (source != nullptr) {
            Node* copy = new Node(source->data);
            if (tail == nullptr) {
                head = copy;
            } else {
                tail->next = copy;
            }
            tail = copy;
            source = source->next;
        }
        count = other.count;
    }

    Stack& operator=(const Stack& other) {
        if (this != &other) {
            Stack copied(other);
            *this = std::move(copied);
        }
        return *this;
    }

    Stack(Stack&& other) noexcept
        : head(other.head), count(other.count) {
        other.head = nullptr;
        other.count = 0;
    }

    Stack& operator=(Stack&& other) noexcept {
        if (this != &other) {
            popAll();
            head = other.head;
            count = other.count;
            other.head = nullptr;
            other.count = 0;
        }
        return *this;
    }

    ~Stack() {
        popAll();
    }

    void push(const T& newData) {
        head = new Node(newData, head);
        count++;
    }

    T pop() {
        if (is_empty()) {
            throw std::runtime_error("Stack overflow: cannot pop from an empty stack");
        }

        Node* old = head;
        head = old->next;
        T value = std::move(old->data);
        delete old;
        count--;
        return value;
    }

    T& top() {
        if (is_empty()) {
            throw std::runtime_error("Stack is empty: can't access top element");
        }
        return head->data;
    }

    const T& top() const {
        if (is_empty()) {
            throw std::runtime_error("Stack is empty: can't access top element");
        }
        return head->data;
    }

    bool is_empty() const noexcept {
        return head == nullptr;
    }

    std::size_t size() const noexcept {
        return count;
    }

    void popAll() {
        while (!is_empty()) {
            pop();
        }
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
