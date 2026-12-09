#include "minigit/model/commit_branch.hpp"
#include "minigit/repository/repository.hpp"
#include "src/repository/detail/sha256.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

using namespace minigit;

namespace {
class OneFile final : public FileRecordRange {
public:
    explicit OneFile(FileRecord value) : value_(std::move(value)) {}
    void for_each(const Visitor& visitor) const override { visitor(value_); }
private:
    FileRecord value_;
};

class EmptyFiles final : public FileRecordRange {
public:
    void for_each(const Visitor&) const override {}
};

class TwoChanges final : public FileRecordRange {
public:
    TwoChanges(FileRecord first, FileRecord second)
        : first_(std::move(first)), second_(std::move(second)) {}
    void for_each(const Visitor& visitor) const override {
        visitor(first_);
        visitor(second_);
    }
private:
    FileRecord first_;
    FileRecord second_;
};
}

int main() {
    EmptyFiles empty_files;
    CommitHistory history;
    assert(history.empty() && history.size() == 0 && !history.head());

    bool current_directory_path_rejected = false;
    try {
        OneFile invalid_dot({".", 0, "invalid"});
        history.append("invalid path", invalid_dot);
    } catch (const std::invalid_argument&) {
        current_directory_path_rejected = true;
    }
    assert(current_directory_path_rejected);

    OneFile first_file({"one.txt", 3, "a"});
    const auto first = history.append("first", first_file);
    assert(!first.empty() && history.size() == 1);
    assert(history.head()->id == first && history.head()->parent_id.empty());

    const auto second = history.append("second", empty_files);
    assert(history.size() == 2);
    CommitId seen;
    assert(history.for_each_parent({}, [&](const CommitInfo& info) {
        if (seen.empty()) { assert(info.id == second); seen = info.id; }
        else { assert(info.id == first); seen = info.id; }
        return true;
    }));
    assert(seen == first);
    assert(!history.for_each_parent("missing", [](const CommitInfo&) { return true; }));
    std::size_t inherited_files = 0;
    assert(history.for_each_file(second, [&](const FileRecord& file) {
        assert(file.path == "one.txt");
        ++inherited_files;
    }));
    assert(inherited_files == 1);

    TwoChanges feature_changes(
        {"feature.txt", 5, "b"},
        {"one.txt", 0, "", FileRecord::Change::remove});
    const auto feature = history.append("feature", feature_changes, first, {},
                                        "feature-commit");
    const auto feature_info = history.find(feature);
    assert(feature_info && feature_info->parent_id == first);
    std::size_t snapshot_files = 0;
    assert(history.for_each_file(feature, [&](const FileRecord& file) {
        assert(file.path == "feature.txt");
        assert(file.change == FileRecord::Change::upsert);
        ++snapshot_files;
    }));
    assert(snapshot_files == 1);
    CommitId feature_parent;
    assert(history.for_each_parent(feature, [&](const CommitInfo& info) {
        if (feature_parent.empty()) {
            assert(info.id == feature);
            feature_parent = info.parent_id;
        } else {
            assert(info.id == first);
            return false;
        }
        return true;
    }));
    assert(feature_parent == first);

    bool duplicate_id_rejected = false;
    try { history.append("duplicate", empty_files, first, {}, feature); }
    catch (const std::invalid_argument&) { duplicate_id_rejected = true; }
    assert(duplicate_id_rejected);

    bool empty_visitor_rejected = false;
    try { history.for_each_parent({}, {}); }
    catch (const std::invalid_argument&) { empty_visitor_rejected = true; }
    assert(empty_visitor_rejected);

    CommitHistory copied(history);
    CommitHistory assigned;
    assigned = history;
    assert(copied.size() == 3 && copied.head()->id == feature);
    assert(assigned.find(first)->id == first);
    CommitHistory moved(std::move(copied));
    assert(moved.size() == 3 && copied.empty());
    assigned = std::move(moved);
    assert(assigned.size() == 3 && moved.empty());

    const auto temp = std::filesystem::temp_directory_path() /
                      ("minigit-lifecycle-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(temp);
    assert(Repository::init(temp));
    assert(!Repository::init(temp));
    assert(Repository::is_initialized(temp));
    Repository repository(temp);
    assert(repository.current_branch() == "main");
    assert(repository.current_tip().empty());

    bool uninitialized_rejected = false;
    const auto uninitialized = temp / "uninitialized";
    std::filesystem::create_directory(uninitialized);
    try {
        Repository invalid(uninitialized);
    } catch (const std::runtime_error&) {
        uninitialized_rejected = true;
    }
    assert(uninitialized_rejected);

    assert(repository.current_branch() == "main" && repository.current_tip().empty());
    {
        std::ofstream tracked(temp / "tracked.txt", std::ios::binary);
        tracked << "1234567";
    }
    OneFile staged({
        "tracked.txt",
        7,
        minigit::repository_detail::sha256_hex("1234567")
    });
    const auto commit = repository.commit_staged("snapshot", staged);
    assert(repository.current_tip() == commit);
    std::size_t commits = 0;
    repository.for_each_commit([&](const CommitInfo& info) { assert(info.id == commit); ++commits; });
    assert(commits == 1);
    std::size_t files = 0;
    repository.for_each_tracked_file([&](const FileRecord& file) {
        assert(file.path == "tracked.txt" && file.size_bytes == 7);
        ++files;
    });
    assert(files == 1);
    repository.create_branch("feature");
    repository.switch_branch("feature");
    assert(repository.current_branch() == "feature" && repository.current_tip() == commit);
    const auto feature_tip = repository.commit_staged("feature commit", empty_files);
    assert(repository.current_tip() != commit);
    std::size_t feature_history_count = 0;
    repository.for_each_commit([&](const CommitInfo& info) {
        if (feature_history_count == 0) assert(info.parent_id == commit);
        ++feature_history_count;
    });
    assert(feature_history_count == 2);
    repository.switch_branch("main");
    assert(repository.current_tip() == commit);
    {
        std::ofstream main_file(temp / "main.txt", std::ios::binary);
        main_file << "main";
    }
    OneFile main_change({
        "main.txt",
        4,
        minigit::repository_detail::sha256_hex("main")
    });
    const auto main_tip = repository.commit_staged("main follow-up", main_change);
    assert(main_tip != feature_tip);
    std::size_t main_history_count = 0;
    repository.for_each_commit([&](const CommitInfo& info) {
        if (main_history_count == 0) assert(info.parent_id == commit);
        ++main_history_count;
    });
    assert(main_history_count == 2);

    bool rejected = false;
    try { history.append("", empty_files); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    rejected = false;
    try { repository.create_branch("feature/invalid"); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);

    const auto tip_before_checkout = repository.current_tip();
    repository.checkout(main_tip);
    assert(repository.current_tip() == tip_before_checkout);

    bool missing_checkout_rejected = false;
    try { repository.checkout("missing"); }
    catch (const std::out_of_range&) { missing_checkout_rejected = true; }
    assert(missing_checkout_rejected && repository.current_tip() == tip_before_checkout);

    std::filesystem::remove_all(temp);
}
