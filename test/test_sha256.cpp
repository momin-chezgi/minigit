#include "src/repository/detail/sha256.hpp"

#include <cassert>
#include <string>

int main() {
    assert(minigit::repository_detail::sha256_hex("") ==
           "e3b0c44298fc1c149afbf4c8996fb924"
           "27ae41e4649b934ca495991b7852b855");
    assert(minigit::repository_detail::sha256_hex("abc") ==
           "ba7816bf8f01cfea414140de5dae2223"
           "b00361a396177a9cb410ff61f20015ad");
    assert(minigit::repository_detail::sha256_hex(std::string("a\0b", 3)).size() == 64);
}
