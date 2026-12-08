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
struct SnapshotFile {
    FileRecord value;
    SnapshotFile* next = nullptr;
    explicit SnapshotFile(const FileRecord& record) : value(record) {}
};
struct SnapshotNode {
    CommitId id;
    SnapshotFile* files = nullptr;
    SnapshotNode* next = nullptr;
    ~SnapshotNode() { while (files) { auto* old = files; files = files->next; delete old; } }
};
void destroy_branches(BranchNode* node) noexcept {
    while (node) { auto* old = node; node = node->next; delete old; }
}
void destroy_snapshots(SnapshotNode* node) noexcept {
    while (node) { auto* old = node; node = node->next; delete old; }
}
}

struct Repository::Impl {
    std::filesystem::path root;
    CommitHistory history;
    BranchNode* branches = nullptr;
    BranchNode* active = nullptr;
    SnapshotNode* snapshots = nullptr;
    explicit Impl(std::filesystem::path path) : root(std::move(path)) {
        branches = new BranchNode(Branch("main"));
        active = branches;
    }
    ~Impl() { destroy_branches(branches); destroy_snapshots(snapshots); }
};

Repository::Repository(std::filesystem::path working_directory)
    : impl_(std::make_unique<Impl>(std::move(working_directory))) {}
Repository::~Repository() = default;
Repository::Repository(Repository&& other) noexcept = default;
Repository& Repository::operator=(Repository&& other) noexcept = default;

bool Repository::init(const std::filesystem::path&) {
    throw std::runtime_error("repository persistence is not implemented in Phase 1");
}
bool Repository::is_initialized(const std::filesystem::path&) {
    throw std::runtime_error("repository persistence is not implemented in Phase 1");
}
BranchName Repository::current_branch() const {
    if (!impl_ || !impl_->active) throw std::logic_error("repository has no active branch");
    return impl_->active->value.name();
}
CommitId Repository::current_tip() const {
    if (!impl_ || !impl_->active) throw std::logic_error("repository has no active branch");
    return impl_->active->value.tip_id();
}
void Repository::for_each_branch(const BranchVisitor& visitor) const {
    if (!impl_) return;
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        visitor(BranchInfo{branch->value.name(), branch->value.tip_id()});
}
void Repository::for_each_commit(const CommitVisitor& visitor) const {
    if (!impl_ || !impl_->active || impl_->active->value.tip_id().empty()) return;
    impl_->history.for_each_parent(impl_->active->value.tip_id(),
        [&](const CommitInfo& commit) { visitor(commit); return true; });
}
void Repository::for_each_tracked_file(const FileVisitor& visitor) const {
    if (!impl_ || !impl_->active || impl_->active->value.tip_id().empty()) return;
    for (auto* snapshot = impl_->snapshots; snapshot; snapshot = snapshot->next) {
        if (snapshot->id == impl_->active->value.tip_id()) {
            for (auto* file = snapshot->files; file; file = file->next) visitor(file->value);
            return;
        }
    }
}
CommitId Repository::commit_staged(const std::string& message, const FileRecordRange& staged_files) {
    if (!impl_ || !impl_->active) throw std::logic_error("repository has no active branch");
    auto snapshot = std::make_unique<SnapshotNode>();
    SnapshotFile** tail = &snapshot->files;
    staged_files.for_each([&](const FileRecord& file) {
        if (file.path.empty()) throw std::invalid_argument("file path must not be empty");
        *tail = new SnapshotFile(file);
        tail = &((*tail)->next);
    });
    auto id = impl_->history.append(message, staged_files);
    snapshot->id = id;
    snapshot->next = impl_->snapshots;
    impl_->snapshots = snapshot.release();
    impl_->active->value.set_tip(id);
    return id;
}
void Repository::create_branch(const BranchName& name) {
    if (name.empty()) throw std::invalid_argument("branch name must not be empty");
    if (!impl_) throw std::logic_error("repository is moved from");
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        if (branch->value.name() == name) throw std::runtime_error("branch name is already in use");
    auto branch = std::make_unique<BranchNode>(Branch(name, impl_->active->value.tip_id()));
    branch->next = impl_->branches;
    impl_->branches = branch.release();
}
void Repository::switch_branch(const BranchName& name) {
    if (!impl_) throw std::logic_error("repository is moved from");
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        if (branch->value.name() == name) { impl_->active = branch; return; }
    throw std::out_of_range("branch does not exist: " + name);
}
void Repository::checkout(const CommitId&) {
    throw std::runtime_error("checkout is not implemented in Phase 1");
}
void Repository::save() {
    throw std::runtime_error("repository persistence is not implemented in Phase 1");
}
const std::filesystem::path& Repository::root() const noexcept {
    static const std::filesystem::path empty_root;
    return impl_ ? impl_->root : empty_root;
}
} // namespace minigit
