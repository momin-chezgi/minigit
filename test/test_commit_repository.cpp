#include "minigit/model/commit.hpp"
#include "minigit/repository/repository.hpp"

#include <cassert>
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
}

int main() {
    EmptyFiles empty_files;
    CommitHistory history;
    assert(history.empty() && history.size() == 0 && !history.head());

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

    CommitHistory copied(history);
    CommitHistory assigned;
    assigned = history;
    assert(copied.size() == 2 && copied.head()->id == second);
    assert(assigned.find(first)->id == first);
    CommitHistory moved(std::move(copied));
    assert(moved.size() == 2 && copied.empty());
    assigned = std::move(moved);
    assert(assigned.size() == 2 && moved.empty());

    Repository repository(".");
    assert(repository.current_branch() == "main" && repository.current_tip().empty());
    OneFile staged({"tracked.txt", 7, "checksum"});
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
    repository.commit_staged("feature commit", empty_files);
    assert(repository.current_tip() != commit);
    repository.switch_branch("main");
    assert(repository.current_tip() == commit);

    bool rejected = false;
    try { history.append("", empty_files); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
}
