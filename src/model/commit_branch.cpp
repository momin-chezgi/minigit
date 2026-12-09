#include "minigit/model/commit_branch.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <utility>

namespace minigit {
namespace {
struct FileNode {
    FileRecord record;
    FileNode* next {nullptr};
    explicit FileNode(FileRecord value) : record(std::move(value)) {}
};

struct CommitNode {
    CommitInfo info;
    FileNode* files = nullptr;
    CommitNode* next = nullptr;
    explicit CommitNode(CommitInfo value) : info(std::move(value)) {}
    ~CommitNode() {
        while (files) { auto* old = files; files = files->next; delete old; }
    }
};

void destroy(CommitNode* node) noexcept {
    while (node) {
        auto* old = node;
        node = node->next;
        delete old;
    }
}

std::atomic<std::uint64_t> next_id{1};

auto make_id() -> CommitId {
    auto id = next_id.load(std::memory_order_relaxed);
    for (;;) {
        if (id == std::numeric_limits<std::uint64_t>::max())
            throw std::runtime_error("commit ID space exhausted");
        if (next_id.compare_exchange_weak(id, id + 1, std::memory_order_relaxed))
            return "c" + std::to_string(id);
    }
}

auto valid_relative_path(const std::string& value) -> bool{
    if (value.empty()) return false;
    const std::filesystem::path path(value);
    if (path.is_absolute()) return false;
    for (const auto& component : path)
        if (component == ".." || component == ".") return false;
    return true;
}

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

auto copy_files(const FileNode* source) -> FileNode* {
    FileNode* first = nullptr;
    FileNode** tail = &first;
    try {
        while (source) { *tail = new FileNode(source->record); tail = &((*tail)->next); source = source->next; }
    } catch (...) {
        while (first) { auto* old = first; first = first->next; delete old; }
        throw;
    }
    return first;
}

void apply_change(FileNode*& files, const FileRecord& change) {
    FileNode** position = &files;
    while (*position && (*position)->record.path != change.path)
        position = &((*position)->next);

    if (change.change == FileRecord::Change::remove) {
        if (*position) {
            auto* removed = *position;
            *position = removed->next;
            delete removed;
        }
        return;
    }

    FileRecord snapshot_record = change;
    snapshot_record.change = FileRecord::Change::upsert;
    if (*position) {
        (*position)->record = std::move(snapshot_record);
    } else {
        *position = new FileNode(snapshot_record);
    }
}
} // namespace

struct CommitHistory::Impl {
    CommitNode* head = nullptr;
    std::size_t count = 0;
};

namespace {
template <typename Node>
auto find_node(Node* head, const CommitId& id) -> Node*{
    for (auto* node = head; node; node = node->next)
        if (node->info.id == id) return node;
    return nullptr;
}

} // namespace

CommitHistory::CommitHistory() : impl_(std::make_unique<Impl>()) {}
CommitHistory::~CommitHistory() {
    if (impl_) destroy(impl_->head);
}
CommitHistory::CommitHistory(const CommitHistory& other) : CommitHistory() {
    if (!other.impl_) return;
    CommitNode** tail = &impl_->head;
    try {
        for (auto* source = other.impl_->head; source; source = source->next) {
            auto node = std::make_unique<CommitNode>(source->info);
            node->files = copy_files(source->files);
            *tail = node.release();
            tail = &((*tail)->next);
            ++impl_->count;
        }
    } catch (...) {
        destroy(impl_->head);
        impl_->head = nullptr;
        throw;
    }
}
auto CommitHistory::operator=(const CommitHistory& other) -> CommitHistory&{
    if (this != &other) {
        CommitHistory copy(other);
        *this = std::move(copy);
    }
    return *this;
}
CommitHistory::CommitHistory(CommitHistory&& other) noexcept
    : impl_(std::move(other.impl_)) {}
auto CommitHistory::operator=(CommitHistory&& other) noexcept -> CommitHistory&{
    if (this != &other) { if (impl_) destroy(impl_->head); impl_ = std::move(other.impl_); }
    return *this;
}

auto CommitHistory::append(std::string message, const FileRecordRange& files,
    std::chrono::system_clock::time_point timestamp) -> CommitId{
    const CommitId parent_id = impl_ && impl_->head ? impl_->head->info.id : CommitId{};
    return append(std::move(message), files, parent_id, timestamp);
}

auto CommitHistory::append(
    std::string message,
    const FileRecordRange& files,
    const CommitId& parent_id,
    std::chrono::system_clock::time_point timestamp,
    const CommitId& requested_id)
    -> CommitId {
    if (message.empty()) throw std::invalid_argument("commit message must not be empty");
    if (!impl_) impl_ = std::make_unique<Impl>();

    const CommitNode* parent = nullptr;
    if (!parent_id.empty()) {
        parent = find_node(impl_->head, parent_id);
        if (!parent) throw std::invalid_argument("commit parent does not exist");
    }

    CommitId id = requested_id;
    if (id.empty()) {
        do {
            id = make_id();
        } while (find_node(impl_->head, id));
    } else if (find_node(impl_->head, id)) {
        throw std::invalid_argument("commit ID already exists");
    }

    auto node = std::make_unique<CommitNode>(
        CommitInfo{id, std::move(message), timestamp, parent_id});
    if (parent) node->files = copy_files(parent->files);

    files.for_each([&](const FileRecord& change) {
        if (!valid_relative_path(change.path))
            throw std::invalid_argument(
                "file path must be a non-empty repository-relative path");
        apply_change(node->files, change);
    });

    node->next = impl_->head;
    impl_->head = node.release();
    ++impl_->count;
    return id;
}

auto CommitHistory::find(const CommitId& id) const -> std::optional<CommitInfo> {
    if (!impl_) return std::nullopt;
    const auto* node = find_node(impl_->head, id);
    if (!node) return std::nullopt;
    return node->info;
}

auto CommitHistory::head() const -> std::optional<CommitInfo> {
    if (!impl_ || !impl_->head) return std::nullopt;
    return impl_->head->info;
}

auto CommitHistory::for_each_parent(
    const CommitId& start_id,
    const std::function<bool(const CommitInfo&)>& visitor) 
    const -> bool {
    if (!visitor) throw std::invalid_argument("commit visitor must not be empty");
    if (!impl_) return start_id.empty();

    const CommitNode* node = start_id.empty()
        ? impl_->head
        : find_node(impl_->head, start_id);
    if (!start_id.empty() && !node) return false;

    while (node) {
        if (!visitor(node->info)) break;
        if (node->info.parent_id.empty()) break;
        node = find_node(impl_->head, node->info.parent_id);
    }
    return true;
}

auto CommitHistory::for_each_file(
    const CommitId& id,
    const std::function<void(const FileRecord&)>& visitor) 
    const -> bool {
    if (!visitor) throw std::invalid_argument("file visitor must not be empty");
    if (!impl_) return false;
    const auto* node = find_node(impl_->head, id);
    if (!node) return false;
    for (auto* file = node->files; file; file = file->next)
        visitor(file->record);
    return true;
}

auto CommitHistory::size() const noexcept -> std::size_t{
    return impl_ ? impl_->count : 0;
}
auto CommitHistory::empty() const noexcept -> bool { return size() == 0; }

Branch::Branch(BranchName name, CommitId tip_id)
    : name_(std::move(name)), tip_id_(std::move(tip_id)) {
    if (!valid_branch_name(name_))
        throw std::invalid_argument("branch name must use letters, digits, '_' or '-'");
}
auto Branch::name() const noexcept -> const BranchName& { return name_; }
auto Branch::tip_id() const noexcept -> const CommitId& { return tip_id_; }
void Branch::set_tip(CommitId tip_id) { tip_id_ = std::move(tip_id); }
} // namespace minigit
