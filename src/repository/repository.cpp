#include "minigit/repository/repository.hpp"

#include <stdexcept>
#include <utility>

namespace minigit {
namespace {
struct BranchNode {
    Branch value;
    BranchNode* next = nullptr;
    explicit BranchNode(Branch branch) : value(std::move(branch)) {}
};

void destroy_branches(BranchNode* node) noexcept {
    while (node) { auto* old = node; node = node->next; delete old; }
}
} // namespace

struct Repository::Impl {
    std::filesystem::path root;
    CommitHistory history;
    BranchNode* branches = nullptr;
    BranchNode* active = nullptr;

    explicit Impl(std::filesystem::path path) : root(std::move(path)) {
        branches = new BranchNode(Branch("main"));
        active = branches;
    }
    ~Impl() { destroy_branches(branches); }
};

Repository::Repository(std::filesystem::path working_directory)
    : impl_(std::make_unique<Impl>(std::move(working_directory))) {}
Repository::~Repository() = default;
Repository::Repository(Repository&& other) noexcept = default;
auto Repository::operator=(Repository&& other) noexcept -> Repository& = default;

bool Repository::init(const std::filesystem::path& working_directory) {
    const auto metadata_directory = working_directory / ".minigit";
    if (std::filesystem::exists(metadata_directory)) {
        if (std::filesystem::is_directory(metadata_directory)) return false;
        throw std::filesystem::filesystem_error(
            "repository metadata path exists and is not a directory",
            metadata_directory,
            std::make_error_code(std::errc::not_a_directory));
    }
    return std::filesystem::create_directory(metadata_directory);
}

bool Repository::is_initialized(const std::filesystem::path& working_directory) {
    const auto metadata_directory = working_directory / ".minigit";
    return std::filesystem::exists(metadata_directory) &&
           std::filesystem::is_directory(metadata_directory);
}

auto Repository::current_branch() -> const BranchName {
    if (!impl_ || !impl_->active)
        throw std::logic_error("repository has no active branch");
    return impl_->active->value.name();
}

auto Repository::current_tip() -> const CommitId {
    if (!impl_ || !impl_->active)
        throw std::logic_error("repository has no active branch");
    return impl_->active->value.tip_id();
}

void Repository::for_each_branch(const BranchVisitor& visitor) const {
    if (!visitor) throw std::invalid_argument("branch visitor must not be empty");
    if (!impl_) return;
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        visitor(BranchInfo{branch->value.name(), branch->value.tip_id()});
}

void Repository::for_each_commit(const CommitVisitor& visitor) const {
    if (!visitor) throw std::invalid_argument("commit visitor must not be empty");
    if (!impl_ || !impl_->active || impl_->active->value.tip_id().empty()) return;
    impl_->history.for_each_parent(
        impl_->active->value.tip_id(),
        [&](const CommitInfo& commit) {
            visitor(commit);
            return true;
        });
}

void Repository::for_each_tracked_file(const FileVisitor& visitor) const {
    if (!visitor) throw std::invalid_argument("file visitor must not be empty");
    if (!impl_ || !impl_->active || impl_->active->value.tip_id().empty()) return;
    impl_->history.for_each_file(impl_->active->value.tip_id(), visitor);
}

auto Repository::commit_staged (
    const std::string& message,
    const FileRecordRange& staged_files) 
    -> CommitId {
    if (!impl_ || !impl_->active)
        throw std::logic_error("repository has no active branch");

    const CommitId parent_id = impl_->active->value.tip_id();
    CommitId id = impl_->history.append(message, staged_files, parent_id);
    impl_->active->value.set_tip(std::move(id));
    return impl_->active->value.tip_id();
}

void Repository::create_branch(const BranchName& name) {
    if (!impl_) throw std::logic_error("repository is moved from");
    Branch validated(name, impl_->active->value.tip_id());
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        if (branch->value.name() == name)
            throw std::runtime_error("branch name is already in use");

    auto branch = std::make_unique<BranchNode>(std::move(validated));
    branch->next = impl_->branches;
    impl_->branches = branch.release();
}

void Repository::switch_branch(const BranchName& name) {
    if (!impl_) throw std::logic_error("repository is moved from");
    for (auto* branch = impl_->branches; branch; branch = branch->next) {
        if (branch->value.name() == name) {
            impl_->active = branch;
            return;
        }
    }
    throw std::out_of_range("branch does not exist: " + name);
}

void Repository::checkout(const CommitId& target_id) {
    if (!impl_) throw std::logic_error("repository is moved from");
    if (!impl_->history.find(target_id))
        throw std::out_of_range("commit does not exist: " + target_id);
    throw std::logic_error("checkout is not available until the persistence phase");
}

void Repository::save() {
    if (!impl_) throw std::logic_error("repository is moved from");
    throw std::logic_error("repository persistence is not available in Phase 1");
}

const std::filesystem::path& Repository::root() const noexcept {
    static const std::filesystem::path empty_root;
    return impl_ ? impl_->root : empty_root;
}
} // namespace minigit
