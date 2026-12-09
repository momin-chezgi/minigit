#include "minigit/repository/repository.hpp"
#include "src/repository/detail/repository_storage.hpp"
#include "src/repository/detail/sha256.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>

namespace minigit {
namespace {
bool valid_repository_relative_path(const std::string& value) {
    if (value.empty()) return false;
    const std::filesystem::path path(value);
    if (path.is_absolute()) return false;
    for (const auto& component : path)
        if (component == "." || component == "..") return false;
    return true;
}

struct CheckoutWrite {
    std::filesystem::path relative_path;
    std::string bytes;
};

struct CheckoutBackup {
    std::filesystem::path relative_path;
    bool existed = false;
    std::string bytes;
};

struct CheckoutPlan {
    std::vector<CheckoutWrite> target_files;
    std::vector<std::filesystem::path> removals;
    std::vector<CheckoutBackup> backups;
};

bool path_is_within(const std::filesystem::path& root,
                    const std::filesystem::path& candidate) {
    auto root_it = root.begin();
    auto candidate_it = candidate.begin();
    for (; root_it != root.end(); ++root_it, ++candidate_it) {
        if (candidate_it == candidate.end() || *root_it != *candidate_it)
            return false;
    }
    return true;
}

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
    std::vector<repository_detail::StoredCommit> commits;
    std::uint64_t next_commit_number = 1;

    explicit Impl(std::filesystem::path path,
                  repository_detail::RepositoryState persisted);
    const repository_detail::StoredCommit* find_commit(const CommitId& id) const;
    ~Impl() { destroy_branches(branches); }
};

class SnapshotRange final : public FileRecordRange {
public:
    explicit SnapshotRange(const std::vector<repository_detail::StoredFile>& files)
        : files_(files) {}
    void for_each(const Visitor& visitor) const override {
        for (const auto& file : files_)
            visitor(file.record);
    }
private:
    const std::vector<repository_detail::StoredFile>& files_;
};

Repository::Impl::Impl(std::filesystem::path path,
                       repository_detail::RepositoryState persisted)
    : root(std::move(path)),
      commits(std::move(persisted.commits)),
      next_commit_number(persisted.next_commit_number) {
    for (const auto& stored : commits) {
        SnapshotRange files(stored.files);
        history.append(
            stored.info.message,
            files,
            stored.info.parent_id,
            stored.info.timestamp,
            stored.info.id);
    }

    BranchNode** tail = &branches;
    for (const auto& branch : persisted.branches) {
        auto node = std::make_unique<BranchNode>(
            Branch(branch.name, branch.tip_id));
        *tail = node.release();
        tail = &(*tail)->next;
    }
    for (auto* branch = branches; branch; branch = branch->next) {
        if (branch->value.name() == persisted.active_branch) {
            active = branch;
            break;
        }
    }
    if (!active)
        throw std::runtime_error("repository has no active branch");
}

const repository_detail::StoredCommit* Repository::Impl::find_commit(
    const CommitId& id) const {
    if (id.empty()) return nullptr;
    for (const auto& commit : commits)
        if (commit.info.id == id) return &commit;
    return nullptr;
}

Repository::Repository(std::filesystem::path working_directory)
    : impl_(nullptr) {
    std::error_code error;
    if (!std::filesystem::is_directory(working_directory, error) || error)
        throw std::filesystem::filesystem_error(
            "repository working directory is missing",
            working_directory,
            std::make_error_code(std::errc::no_such_file_or_directory));
    const auto metadata = working_directory / ".minigit";
    if (!std::filesystem::is_directory(metadata))
        throw std::runtime_error("repository is not initialized");
    auto persisted = repository_detail::load(metadata);
    impl_ = std::make_unique<Impl>(
        std::move(working_directory),
        std::move(persisted));
}
Repository::~Repository() = default;
Repository::Repository(Repository&& other) noexcept = default;
auto Repository::operator=(Repository&& other) noexcept -> Repository& = default;

bool Repository::init(const std::filesystem::path& working_directory) {
    std::error_code root_error;
    if (!std::filesystem::is_directory(working_directory, root_error) || root_error)
        throw std::filesystem::filesystem_error(
            "working directory is missing or invalid",
            working_directory,
            root_error ? root_error :
                std::make_error_code(std::errc::not_a_directory));

    const auto metadata_directory = working_directory / ".minigit";
    if (std::filesystem::exists(metadata_directory)) {
        if (std::filesystem::is_directory(metadata_directory)) return false;
        throw std::filesystem::filesystem_error(
            "repository metadata path exists and is not a directory",
            metadata_directory,
            std::make_error_code(std::errc::not_a_directory));
    }

    static std::atomic<std::uint64_t> counter{1};
    std::filesystem::path temporary;
    for (;;) {
        const auto tick = std::chrono::steady_clock::now()
                              .time_since_epoch().count();
        temporary = working_directory /
            (".minigit-init-" + std::to_string(tick) + "-" +
             std::to_string(counter.fetch_add(1, std::memory_order_relaxed)));
        if (!std::filesystem::exists(temporary)) break;
    }
    try {
        std::filesystem::create_directory(temporary);
        repository_detail::initialize(temporary);
        std::filesystem::rename(temporary, metadata_directory);
        return true;
    } catch (...) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(temporary, cleanup_error);
        throw;
    }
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
    if (message.empty())
        throw std::invalid_argument("commit message must not be empty");
    if (!impl_->active)
        throw std::logic_error("repository has no active branch");

    if (impl_->next_commit_number ==
        std::numeric_limits<std::uint64_t>::max())
        throw std::runtime_error("commit ID counter exhausted");

    const CommitId parent_id = impl_->active->value.tip_id();
    const repository_detail::StoredCommit* parent =
        impl_->find_commit(parent_id);
    if (!parent_id.empty() && !parent)
        throw std::invalid_argument("commit parent does not exist");

    repository_detail::StoredCommit prepared;
    prepared.info.id = "c" + std::to_string(impl_->next_commit_number);
    prepared.info.message = message;
    prepared.info.timestamp = std::chrono::system_clock::now();
    prepared.info.parent_id = parent_id;

    if (parent)
        prepared.files = parent->files;

    staged_files.for_each([&](const FileRecord& change) {
        if (!valid_repository_relative_path(change.path))
            throw std::invalid_argument(
                "file path must be a non-empty repository-relative path");

        if (change.change == FileRecord::Change::remove) {
            prepared.files.erase(
                std::remove_if(prepared.files.begin(), prepared.files.end(),
                    [&](const repository_detail::StoredFile& file) {
                        return file.record.path == change.path;
                    }),
                prepared.files.end());
            return;
        }

        if (change.change != FileRecord::Change::upsert)
            throw std::invalid_argument("unsupported staged file change");

        const auto worktree_path = impl_->root / change.path;
        std::ifstream input(worktree_path, std::ios::binary);
        if (!input)
            throw std::invalid_argument(
                "unable to read staged worktree file: " + change.path);
        std::string bytes((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());
        if (input.bad())
            throw std::runtime_error(
                "failed to read staged worktree file: " + change.path);
        if (bytes.size() != change.size_bytes ||
            repository_detail::sha256_hex(bytes) != change.checksum)
            throw std::invalid_argument(
                "staged file size or checksum mismatch: " + change.path);

        for (auto& file : prepared.files) {
            if (file.record.path == change.path) {
                file.record = change;
                file.record.change = FileRecord::Change::upsert;
                file.bytes = bytes;
                return;
            }
        }
        repository_detail::StoredFile file;
        file.record = change;
        file.record.change = FileRecord::Change::upsert;
        file.bytes = std::move(bytes);
        prepared.files.push_back(std::move(file));
    });

    impl_->commits.reserve(impl_->commits.size() + 1);
    impl_->commits.push_back(prepared);
    try {
        SnapshotRange files(impl_->commits.back().files);
        impl_->history.append(
            message,
            files,
            parent_id,
            prepared.info.timestamp,
            prepared.info.id);
    } catch (...) {
        impl_->commits.pop_back();
        throw;
    }
    impl_->active->value.set_tip(prepared.info.id);
    ++impl_->next_commit_number;
    return impl_->active->value.tip_id();
}

void Repository::create_branch(const BranchName& name) {
    if (!impl_) throw std::logic_error("repository is moved from");
    Branch validated(name, impl_->active->value.tip_id());
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        if (branch->value.name() == name)
            throw std::runtime_error("branch name is already in use");

    auto branch = std::make_unique<BranchNode>(std::move(validated));
    BranchNode** insertion = &impl_->branches;
    while (*insertion)
        insertion = &(*insertion)->next;
    *insertion = branch.release();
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
    const auto* target = impl_->find_commit(target_id);
    if (!target)
        throw std::out_of_range("commit does not exist: " + target_id);

    const CommitId old_tip = impl_->active->value.tip_id();
    const auto* current = impl_->find_commit(old_tip);

    std::error_code root_error;
    const auto canonical_root = std::filesystem::canonical(impl_->root, root_error);
    if (root_error)
        throw std::filesystem::filesystem_error(
            "unable to resolve repository working root",
            impl_->root,
            root_error);

    CheckoutPlan plan;

    auto validate_relative = [&](const std::string& relative) {
        if (!valid_repository_relative_path(relative))
            throw std::invalid_argument("invalid checkout path");
        std::filesystem::path relative_path(relative);
        if (!relative_path.empty() && relative_path.begin() != relative_path.end() &&
            *relative_path.begin() == ".minigit")
            throw std::invalid_argument("checkout cannot restore .minigit");
        std::error_code candidate_error;
        const auto candidate = std::filesystem::weakly_canonical(
            impl_->root / relative_path, candidate_error);
        if (candidate_error)
            throw std::filesystem::filesystem_error(
                "unable to resolve checkout path",
                impl_->root / relative_path,
                candidate_error);
        if (!path_is_within(canonical_root, candidate))
            throw std::invalid_argument("checkout path escapes working root");
    };

    auto read_existing = [&](const std::filesystem::path& path,
                             std::string& bytes) -> bool {
        std::error_code exists_error;
        if (!std::filesystem::exists(path, exists_error) || exists_error) {
            if (exists_error)
                throw std::filesystem::filesystem_error(
                    "unable to inspect checkout path", path, exists_error);
            return false;
        }
        if (std::filesystem::is_directory(path))
            throw std::runtime_error("checkout target path is a directory");
        std::ifstream input(path, std::ios::binary);
        if (!input)
            throw std::runtime_error(
                "unable to read checkout path: " + path.string());
        bytes.assign(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
        if (input.bad())
            throw std::runtime_error(
                "failed to read checkout path: " + path.string());
        return true;
    };

    if (current) {
        for (const auto& current_file : current->files) {
            validate_relative(current_file.record.path);
            std::string bytes;
            if (read_existing(impl_->root / current_file.record.path, bytes)) {
                if (bytes.size() != current_file.record.size_bytes ||
                    repository_detail::sha256_hex(bytes) !=
                        current_file.record.checksum)
                    throw std::runtime_error(
                        "conflict: locally modified tracked file " +
                        current_file.record.path);
            }
        }
    }

    for (const auto& target_file : target->files) {
        validate_relative(target_file.record.path);
        bool tracked_by_current = false;
        if (current) {
            for (const auto& current_file : current->files)
                if (current_file.record.path == target_file.record.path)
                    tracked_by_current = true;
        }
        if (!tracked_by_current) {
            std::string bytes;
            if (read_existing(impl_->root / target_file.record.path, bytes))
                throw std::runtime_error(
                    "conflict: untracked file would be overwritten " +
                    target_file.record.path);
        }
        plan.target_files.push_back(
            {target_file.record.path, target_file.bytes});
    }

    if (current) {
        for (const auto& current_file : current->files) {
            bool present_in_target = false;
            for (const auto& target_file : target->files)
                if (target_file.record.path == current_file.record.path)
                    present_in_target = true;
            if (!present_in_target)
                plan.removals.push_back(current_file.record.path);
        }
    }

    for (const auto& write : plan.target_files) {
        CheckoutBackup backup;
        backup.relative_path = write.relative_path;
        backup.existed = read_existing(
            impl_->root / write.relative_path, backup.bytes);
        plan.backups.push_back(std::move(backup));
    }
    for (const auto& removal : plan.removals) {
        CheckoutBackup backup;
        backup.relative_path = removal;
        backup.existed = read_existing(impl_->root / removal, backup.bytes);
        plan.backups.push_back(std::move(backup));
    }

    try {
        for (const auto& write : plan.target_files) {
            const auto destination = impl_->root / write.relative_path;
            std::filesystem::create_directories(destination.parent_path());
            const auto temporary = destination.parent_path() /
                (".minigit-checkout-" + std::to_string(
                    std::chrono::steady_clock::now().time_since_epoch().count()));
            {
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                if (!output)
                    throw std::runtime_error(
                        "unable to prepare checkout file");
                output.write(write.bytes.data(),
                             static_cast<std::streamsize>(write.bytes.size()));
                if (!output)
                    throw std::runtime_error(
                        "failed to prepare checkout file");
            }
            std::error_code rename_error;
            std::filesystem::rename(temporary, destination, rename_error);
            if (rename_error)
                throw std::filesystem::filesystem_error(
                    "unable to apply checkout file",
                    temporary,
                    destination,
                    rename_error);
        }
        for (const auto& removal : plan.removals) {
            std::error_code remove_error;
            std::filesystem::remove(impl_->root / removal, remove_error);
            if (remove_error)
                throw std::filesystem::filesystem_error(
                    "unable to remove checkout file",
                    impl_->root / removal,
                    remove_error);
        }

        impl_->active->value.set_tip(target_id);
        save();
    } catch (...) {
        impl_->active->value.set_tip(old_tip);
        std::exception_ptr rollback_error;
        try {
            for (const auto& backup : plan.backups) {
                const auto destination = impl_->root / backup.relative_path;
                if (!backup.existed) {
                    std::error_code remove_error;
                    std::filesystem::remove(destination, remove_error);
                    if (remove_error)
                        throw std::filesystem::filesystem_error(
                            "unable to rollback checkout removal",
                            destination,
                            remove_error);
                    continue;
                }
                std::filesystem::create_directories(destination.parent_path());
                std::ofstream output(destination,
                                     std::ios::binary | std::ios::trunc);
                if (!output)
                    throw std::runtime_error(
                        "unable to reopen checkout rollback file");
                output.write(backup.bytes.data(),
                             static_cast<std::streamsize>(backup.bytes.size()));
                if (!output)
                    throw std::runtime_error(
                        "failed to restore checkout rollback file");
            }
        } catch (...) {
            rollback_error = std::current_exception();
        }
        if (rollback_error)
            std::rethrow_exception(rollback_error);
        throw;
    }
}

void Repository::save() {
    if (!impl_) throw std::logic_error("repository is moved from");
    repository_detail::RepositoryState state;
    state.commits = impl_->commits;
    state.active_branch = impl_->active->value.name();
    state.next_commit_number = impl_->next_commit_number;
    for (auto* branch = impl_->branches; branch; branch = branch->next)
        state.branches.push_back(
            {branch->value.name(), branch->value.tip_id()});
    repository_detail::save(impl_->root / ".minigit", state);
}

const std::filesystem::path& Repository::root() const noexcept {
    static const std::filesystem::path empty_root;
    return impl_ ? impl_->root : empty_root;
}
} // namespace minigit
