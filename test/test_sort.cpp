#include "../include/classes/fehrest.h"
#include "common.h"

#include <cstddef>

#include "../include/algos/counting_sort.h"
#include "../include/algos/insertion_sort.h"
#include "../include/algos/merge_sort.h"
#include "../include/algos/quick_sort.h"
#include "../include/algos/radix_sort.h"
#include "../include/algos/selection_sort.h"



namespace {
    const int testCount = 6;
    const int sortCount = 6;
    Fehrest<int> testingFeh[testCount] = {
        Fehrest<int>(1), Fehrest<int>(2), Fehrest<int>(5), Fehrest<int>(10), Fehrest<int>(100), Fehrest<int>(1000)
    };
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
        for (std::size_t i = 0; i<testCount; ++i){
            testingFeh[i].randomize();
        }

        for (std::size_t i = 0; i < testCount; ++i){
            for (std::size_t j = 0; j < sortCount; ++j){
                Fehrest<int> newFeh = testingFeh[i].clone();
                SortFunction sortingFunc = sort[j];
                sortingFunc(newFeh.begin(), newFeh.size());
                expect_sorted(newFeh.begin(), newFeh.size(), "each sorting algorithm should produce ascending output");
            }
        }

        for (std::size_t j = 0; j < sortCount; ++j) {
            int values[] = {7, -3, 7, 0, -12, 3, -3};
            sort[j](values, 7);
            expect_sorted(values, 7, "sorting edge case should handle negatives and duplicates");
            expect(values[0] == -12 && values[6] == 7,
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