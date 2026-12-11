#include "minigit/model/branch.hpp"

#include <stdexcept>
#include <utility>

namespace minigit{

namespace{

auto valid_branch_name(const std::string& name) -> bool{
    if (name.empty() || name.front() == '-' || name.front() == '.') return false;
    if (name.back() == '.' || name.find("..") != std::string::npos) return false;
    for (const unsigned char character : name) {
        const bool valid = (character >= 'a' && character <= 'z') ||
                           (character >= 'A' && character <= 'Z') ||
                           (character >= '0' && character <= '9') ||
                           character == '_' || character == '-' || character == '.';
        if (!valid) return false;
    }
    return true;
}

}

Branch::Branch(BranchName name, CommitId tip_id)
    : name_(std::move(name)), tip_id_(std::move(tip_id)) {
    if (!valid_branch_name(name_))
        throw std::invalid_argument("branch name must use letters, digits, '_' or '-'");
}
auto Branch::name() const noexcept -> const BranchName& { return name_; }
auto Branch::tip_id() const noexcept -> const CommitId& { return tip_id_; }
void Branch::set_tip(CommitId tip_id) { tip_id_ = std::move(tip_id); }


} // namespace minigit