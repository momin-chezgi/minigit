#include "src/repository/detail/fnv1a.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace minigit::repository_detail {

std::string fnv1a_hex(std::string_view bytes) {
    static constexpr std::uint64_t kOffsetBasis = 14695981039346656037ULL;
    static constexpr std::uint64_t kPrime = 1099511628211ULL;
    static constexpr char kDigits[] = "0123456789abcdef";

    std::uint64_t hash = kOffsetBasis;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        hash ^= static_cast<unsigned char>(bytes[index]);
        hash *= kPrime;
    }

    std::string result(16, '0');
    for (std::size_t index = result.size(); index > 0; --index) {
        result[index - 1] = kDigits[hash & 0x0fULL];
        hash >>= 4;
    }
    return result;
}

} // namespace minigit::repository_detail
