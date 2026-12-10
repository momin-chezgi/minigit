#pragma once

#include <string>
#include <string_view>

namespace minigit::repository_detail {

auto fnv1a_hex(std::string_view bytes) -> std::string;

} // namespace minigit::repository_detail
