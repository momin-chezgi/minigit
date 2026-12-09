#pragma once

#include <string>
#include <string_view>

namespace minigit::repository_detail {

std::string sha256_hex(std::string_view bytes);

} // namespace minigit::repository_detail
