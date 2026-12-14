#include "common.hpp"

#include <cstddef>

#include "sorting/detail/counting_sort.hpp"
#include "sorting/detail/insertion_sort.hpp"
#include "sorting/detail/merge_sort.hpp"
#include "sorting/detail/quick_sort.hpp"
#include "sorting/detail/radix_sort.hpp"
#include "sorting/detail/selection_sort.hpp"



namespace {
    const int sortCount = 6;
    using SortFunction = void (*)(int*, std::size_t);
    SortFunction sort[sortCount] = {
        counting_sort<int>,
        insertion_sort<int>,
        merge_sort<int>,
        quick_sort<int>,
        radix_sort<int>,
        selection_sort<int>
    };

    template <typename T>
    bool is_sorted(const T* values, std::size_t count) {
        for (std::size_t i = 1; i < count; ++i) {
            if (values[i] < values[i - 1]) {
                return false;
            }
        }
        return true;
    }

    template <typename T>
    void expect_sorted(T* values, std::size_t count, const char* message) {
        expect(is_sorted(values, count), message);
    }
}

int main() {
    try {
        for (std::size_t j = 0; j < sortCount; ++j) {
            int test_values[] = {7, -3, 7, 0, -12, 3, -3};
            sort[j](test_values, 7);
            expect_sorted(test_values, 7,
                          "each sorting algorithm should produce ascending output");
            expect(test_values[0] == -12 && test_values[6] == 7,
                   "sorting edge case should preserve and position boundary values");
        }

        int empty[1] = {};
        for (std::size_t j = 0; j < sortCount; ++j) {
            sort[j](empty, 0);
        }

        std::cout << "All sort integration tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Sort integration test failed: " << ex.what() << std::endl;
        return 1;
    }
}