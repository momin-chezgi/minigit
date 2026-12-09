#include "../src/repository/detail/fnv1a.hpp"

#include <cassert>
#include <cctype>
#include <string>

int main() {
    const auto empty = minigit::repository_detail::fnv1a_hex("");
    assert(empty == "cbf29ce484222325");

    const auto abc = minigit::repository_detail::fnv1a_hex("abc");
    assert(abc == "e71fa2190541574b");

    const auto hello = minigit::repository_detail::fnv1a_hex("hello");
    assert(hello == "a430d84680aabd0b");

    const auto binary =
        minigit::repository_detail::fnv1a_hex(std::string("a\0b", 3));
    assert(binary.size() == 16);
    for (char digit : binary)
        assert(std::isdigit(static_cast<unsigned char>(digit)) ||
               (digit >= 'a' && digit <= 'f'));
}
