#include "minigit/model/commit.hpp"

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
    FileNode* next = nullptr;
    explicit FileNode(const FileRecord& value) : record(value) {}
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
    while (node) { auto* old = node; node = node->next; delete old; }
}

std::atomic<std::uint64_t> next_id{1};
CommitId make_id() {
    auto id = next_id.load(std::memory_order_relaxed);
    for (;;) {
        if (id == std::numeric_limits<std::uint64_t>::max())
            throw std::runtime_error("commit ID space exhausted");
        if (next_id.compare_exchange_weak(id, id + 1, std::memory_order_relaxed)) break;
    }
    // IDs are monotonic process-wide strings; persistence can serialize them unchanged.
    return "c" + std::to_string(id);
}

bool valid_relative_path(const std::string& value) {
    if (value.empty()) return false;
    const std::filesystem::path path(value);
    if (path.is_absolute()) return false;
    for (const auto& component : path)
        if (component == "..") return false;
    return true;
}

FileNode* copy_files(const FileNode* source) {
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
} // namespace

struct CommitHistory::Impl {
    CommitNode* head = nullptr;
    std::size_t count = 0;
};

CommitHistory::CommitHistory() : impl_(std::make_unique<Impl>()) {}
CommitHistory::~CommitHistory() { if (impl_) destroy(impl_->head); }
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
    } catch (...) { destroy(impl_->head); impl_->head = nullptr; throw; }
}
CommitHistory& CommitHistory::operator=(const CommitHistory& other) {
    if (this != &other) { CommitHistory copy(other); *this = std::move(copy); }
    return *this;
}
CommitHistory::CommitHistory(CommitHistory&& other) noexcept : impl_(std::move(other.impl_)) {}
CommitHistory& CommitHistory::operator=(CommitHistory&& other) noexcept {
    if (this != &other) { if (impl_) destroy(impl_->head); impl_ = std::move(other.impl_); }
    return *this;
}

CommitId CommitHistory::append(std::string message, const FileRecordRange& files,
                               std::chrono::system_clock::time_point timestamp) {
    if (message.empty()) throw std::invalid_argument("commit message must not be empty");
    if (!impl_) impl_ = std::make_unique<Impl>();
    auto node = std::make_unique<CommitNode>(CommitInfo{make_id(), std::move(message), timestamp,
                                      impl_->head ? impl_->head->info.id : CommitId{}});
    FileNode** tail = &node->files;
    try {
        files.for_each([&](const FileRecord& record) {
            if (!valid_relative_path(record.path))
                throw std::invalid_argument("file path must be a non-empty repository-relative path");
            *tail = new FileNode(record);
            tail = &((*tail)->next);
        });
    } catch (...) { throw; }
    auto id = node->info.id;
    node->next = impl_->head;
    impl_->head = node.release();
    ++impl_->count;
    return id;
}
std::unique_ptr<CommitInfo> CommitHistory::find(const CommitId& id) const {
    if (!impl_) return {};
    for (auto* node = impl_->head; node; node = node->next)
        if (node->info.id == id) return std::make_unique<CommitInfo>(node->info);
    return {};
}
std::unique_ptr<CommitInfo> CommitHistory::head() const {
    return impl_ && impl_->head ? std::make_unique<CommitInfo>(impl_->head->info) : nullptr;
}
bool CommitHistory::for_each_parent(const CommitId& start_id,
                                    const std::function<bool(const CommitInfo&)>& visitor) const {
    if (!impl_) return start_id.empty();
    CommitNode* node = impl_->head;
    if (!start_id.empty()) {
        while (node && node->info.id != start_id) node = node->next;
        if (!node) return false;
    }
    while (node) {
        if (!visitor(node->info)) break;
        if (node->info.parent_id.empty()) break;
        auto* parent = impl_->head;
        while (parent && parent->info.id != node->info.parent_id) parent = parent->next;
        node = parent;
    }
    return true;
}
std::size_t CommitHistory::size() const noexcept { return impl_ ? impl_->count : 0; }
bool CommitHistory::empty() const noexcept { return size() == 0; }

Branch::Branch(BranchName name, CommitId tip_id) : name_(std::move(name)), tip_id_(std::move(tip_id)) {
    if (name_.empty()) throw std::invalid_argument("branch name must not be empty");
}
const BranchName& Branch::name() const noexcept { return name_; }
const CommitId& Branch::tip_id() const noexcept { return tip_id_; }
void Branch::set_tip(CommitId tip_id) { tip_id_ = std::move(tip_id); }
} // namespace minigit
