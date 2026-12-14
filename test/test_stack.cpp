// To run this test:
// g++ -std=c++23 test/test_stack.cpp -o /tmp/test_stack && /tmp/test_stack

#include "stash/detail/stack.hpp"
#include "common.hpp"

namespace {
void test_is_empty_stack_behaves_correctly() {
    Stack<int> stack;
    expect(stack.is_empty(), "new stack should be is_empty");
    expect(stack.size() == 0, "new stack should have size 0");

    bool threwTop = false;
    try {
        (void)stack.top();
    } catch (const std::runtime_error&) {
        threwTop = true;
    }
    expect(threwTop, "top() on is_empty stack should throw");

    bool threwPop = false;
    bool popMessageOK = false;
    try {
        stack.pop();
    } catch (const std::runtime_error& e) {
        threwPop = true;
        const std::string message = e.what();
        popMessageOK = message.find("is empty") != std::string::npos;
    }
    expect(threwPop, "pop() on is_empty stack should throw");
    expect(popMessageOK, "pop() should say the stack is empty");
}

void test_lifo_push_and_pop() {
    Stack<int> stack;
    stack.push(10);
    stack.push(20);
    stack.push(30);

    expect(!stack.is_empty(), "stack should not be is_empty after pushes");
    expect(stack.size() == 3, "stack size should match number of pushed elements");
    expect(stack.top() == 30, "top() should return the most recently pushed value");

    stack.pop();
    expect(stack.top() == 20, "pop() should remove the most recent item");
    expect(stack.size() == 2, "size should decrease after pop");

    stack.pop();
    expect(stack.top() == 10, "second pop() should reveal the next item");

    stack.pop();
    expect(stack.is_empty(), "stack should be is_empty after all values are popped");
    expect(stack.size() == 0, "size should be 0 after clearing the stack");
}

void test_pop_all_clears_stack() {
    Stack<std::string> stack;
    stack.push("alpha");
    stack.push("beta");
    stack.push("gamma");

    stack.popAll();

    expect(stack.is_empty(), "popAll() should clear the stack");
    expect(stack.size() == 0, "popAll() should leave size at 0");
}

void test_stack_supports_other_types() {
    Stack<double> stack;
    stack.push(1.5);
    stack.push(2.5);

    expect(stack.top() == 2.5, "stack should support floating-point values");
    stack.pop();
    expect(stack.top() == 1.5, "stack should continue to work after popping");
}

void test_pop_returns_the_removed_value() {
    Stack<int> stack;
    stack.push(10);
    stack.push(20);

    expect(stack.pop() == 20, "pop() should return the removed top value");
    expect(stack.top() == 10, "pop() should leave the next value at the top");
}

void test_stack_copy_move_and_iteration() {
    Stack<int> original;
    original.push(10);
    original.push(20);
    original.push(30);

    Stack<int> copy(original);
    copy.top() = 200;
    expect(original.top() == 30, "copy should not share values with the original");
    expect(copy.top() == 200, "copy should be independently mutable");

    copy.popAll();
    copy.push(40);
    copy = original;
    expect(copy.top() == 30, "copy assignment should replace stack contents");

    Stack<int> moved(std::move(copy));
    expect(moved.top() == 30, "move constructor should preserve the top value");
    expect(copy.is_empty(), "moved-from stack should be empty");

    int product = 1;
    for (int value : moved) {
        product *= value;
    }
    expect(product == 6000, "stack iterator should traverse from top to bottom");

    const Stack<int>& constMoved = moved;
    int traversed = 0;
    for (const int& value : constMoved) {
        (void)value;
        ++traversed;
    }
    expect(traversed == 3, "const stack iterator should traverse every element");
}

}  // namespace

int main() {
    try {
        test_is_empty_stack_behaves_correctly();
        test_lifo_push_and_pop();
        test_pop_all_clears_stack();
        test_stack_supports_other_types();
        test_pop_returns_the_removed_value();
        test_stack_copy_move_and_iteration();
        std::cout << "All Stack tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Stack test failed: " << ex.what() << std::endl;
        return 1;
    }
}
