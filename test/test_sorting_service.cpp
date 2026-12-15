#include "minigit/cli/command_dispatcher.hpp"
#include "minigit/repository/repository.hpp"
#include "minigit/sorting/sorting_service.hpp"
#include "minigit/staging/staging_area.hpp"
#include "minigit/stash/stash_manager.hpp"

#include "common.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>

using namespace minigit;

namespace {

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        static std::atomic<std::uint64_t> unique_counter{0};
        const std::uint64_t id = ++unique_counter;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("minigit_sort_" + label + "_" + std::to_string(stamp) + "_" + std::to_string(id));
        const bool created = std::filesystem::create_directories(path_);
        expect(created, "failed to create unique temporary directory: " + path_.string());
    }

    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    const std::filesystem::path& path() const noexcept {
        return path_;
    }

    void write_file(const std::filesystem::path& relative, const std::string& content) const {
        const std::filesystem::path full = path_ / relative;
        if (full.has_parent_path()) {
            std::filesystem::create_directories(full.parent_path());
        }
        std::ofstream out(full, std::ios::binary | std::ios::trunc);
        expect(out.is_open(), "failed to create test file: " + full.string());
        if (!content.empty()) {
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
        expect(out.good(), "failed to write test file: " + full.string());
    }

private:
    std::filesystem::path path_;
};

// Rewrite the persisted nanosecond timestamp (line 6) in .minigit/commits/<id>/metadata
// so tests can construct deterministic timestamps without wall-clock sleeps.
void set_commit_timestamp_nanos(
    const std::filesystem::path& repo_root,
    const CommitId& commit_id,
    std::int64_t nanos) {

    const std::filesystem::path meta_path =
        repo_root / ".minigit" / "commits" / commit_id / "metadata";

    std::ifstream in(meta_path, std::ios::binary);
    expect(in.is_open(), "failed to open commit metadata: " + meta_path.string());

    std::ostringstream rewritten;
    std::string line;
    int line_number = 0;
    bool replaced = false;
    while (std::getline(in, line)) {
        ++line_number;
        if (line_number == 6) {
            rewritten << nanos << '\n';
            replaced = true;
        } else {
            rewritten << line << '\n';
        }
    }
    in.close();
    expect(replaced, "commit metadata did not contain expected timestamp line");

    std::ofstream out(meta_path, std::ios::binary | std::ios::trunc);
    expect(out.is_open(), "failed to rewrite commit metadata: " + meta_path.string());
    const std::string content = rewritten.str();
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    expect(out.good(), "failed while writing commit metadata: " + meta_path.string());
}

std::chrono::system_clock::time_point time_from_nanos(std::int64_t nanos) {
    return std::chrono::system_clock::time_point(
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::nanoseconds(nanos)));
}

void test_empty_and_single_element_repository() {
    TempDir dir("empty_single");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    auto sorting = make_sorting_service();
    expect(sorting != nullptr, "make_sorting_service should return a valid instance");

    // Empty visitor checks.
    bool threw_branch = false;
    try {
        sorting->for_each_branch_sorted(repo, SortingService::BranchVisitor{});
    } catch (const std::invalid_argument&) {
        threw_branch = true;
    }
    expect(threw_branch, "empty branch visitor should throw invalid_argument");

    bool threw_commit = false;
    try {
        sorting->for_each_commit_date_ordered(repo, SortingService::CommitVisitor{});
    } catch (const std::invalid_argument&) {
        threw_commit = true;
    }
    expect(threw_commit, "empty commit visitor should throw invalid_argument");

    bool threw_file = false;
    try {
        sorting->for_each_file_size_sorted(repo, SortingService::FileVisitor{});
    } catch (const std::invalid_argument&) {
        threw_file = true;
    }
    expect(threw_file, "empty file visitor should throw invalid_argument");

    // Unborn repo: 1 branch ("main" with empty tip), 0 commits, 0 tracked files.
    std::size_t branch_count = 0;
    sorting->for_each_branch_sorted(repo, [&](const BranchInfo& b) {
        expect(b.name == "main", "new repo should list only main branch");
        expect(b.tip_id.empty(), "unborn main branch should have empty tip_id");
        ++branch_count;
    });
    expect(branch_count == 1, "unborn repo should visit exactly 1 branch");

    std::size_t commit_count = 0;
    sorting->for_each_commit_date_ordered(repo, [&](const CommitInfo&) { ++commit_count; });
    expect(commit_count == 0, "unborn repo should visit 0 commits");

    std::size_t file_count = 0;
    sorting->for_each_file_size_sorted(repo, [&](const FileRecord&) { ++file_count; });
    expect(file_count == 0, "unborn repo should visit 0 tracked files");

    // Single commit with single file: verify full struct forwarding.
    dir.write_file("solo.txt", "only");
    StagingArea staging(dir.path());
    const FileRecord staged_solo = staging.add("solo.txt");
    const CommitId c1 = repo.commit_staged("first message", staging);
    staging.clear();

    sorting->for_each_branch_sorted(repo, [&](const BranchInfo& b) {
        expect(b.name == "main" && b.tip_id == c1,
               "main branch should forward updated tip_id");
    });

    std::size_t visited_commits = 0;
    sorting->for_each_commit_date_ordered(repo, [&](const CommitInfo& c) {
        expect(c.id == c1, "single commit id should match");
        expect(c.message == "first message", "single commit message should be forwarded");
        expect(c.parent_id.empty(), "root commit parent_id should be empty");
        ++visited_commits;
    });
    expect(visited_commits == 1, "single commit should be visited once");

    std::size_t visited_files = 0;
    sorting->for_each_file_size_sorted(repo, [&](const FileRecord& f) {
        expect(f.path == "solo.txt", "single file path should match");
        expect(f.size_bytes == 4, "single file size should match");
        expect(f.checksum == staged_solo.checksum, "single file checksum should be forwarded");
        expect(f.change == FileRecord::Change::upsert, "tracked file change should be upsert");
        ++visited_files;
    });
    expect(visited_files == 1, "single tracked file should be visited once");
}

void test_branch_sorting_growth_and_full_fields() {
    TempDir dir("branches_growth");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    // Create one branch while unborn (empty tip_id).
    repo.create_branch("unborn-br");

    // Create commit c1 on main, then create 10 more branches (12 total > initial DynamicArray capacity 8).
    dir.write_file("a.txt", "hello");
    StagingArea staging(dir.path());
    (void)staging.add("a.txt");
    const CommitId c1 = repo.commit_staged("base", staging);
    staging.clear();

    const char* branch_names[] = {
        "zeta", "alpha", "theta", "beta", "iota",
        "gamma", "delta", "epsilon", "eta", "kappa"
    };
    for (const char* name : branch_names) {
        repo.create_branch(name);
    }

    // Advance main to c2 so branches have three distinct tip_ids ("", c1, c2).
    dir.write_file("a.txt", "updated");
    (void)staging.add("a.txt");
    const CommitId c2 = repo.commit_staged("advance main", staging);
    staging.clear();

    const char* expected_names[12] = {
        "alpha", "beta", "delta", "epsilon", "eta", "gamma",
        "iota", "kappa", "main", "theta", "unborn-br", "zeta"
    };

    auto sorting = make_sorting_service();
    std::size_t index = 0;
    sorting->for_each_branch_sorted(repo, [&](const BranchInfo& b) {
        expect(index < 12, "unexpected extra branch");
        expect(b.name == expected_names[index],
               "branch order mismatch at index " + std::to_string(index));
        if (b.name == "unborn-br") {
            expect(b.tip_id.empty(), "unborn-br should forward empty tip_id");
        } else if (b.name == "main") {
            expect(b.tip_id == c2, "main should forward tip_id c2");
        } else {
            expect(b.tip_id == c1, "feature branch should forward tip_id c1");
        }
        ++index;
    });
    expect(index == 12, "all 12 branches (exercising DynamicArray growth) must be visited");
}

void test_commit_date_ordering_controlled_timestamps_and_tie_break() {
    TempDir dir("commits_controlled");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    StagingArea staging(dir.path());

    dir.write_file("a.txt", "1");
    (void)staging.add("a.txt");
    const CommitId c1 = repo.commit_staged("msg-1", staging);
    staging.clear();

    dir.write_file("a.txt", "22");
    (void)staging.add("a.txt");
    const CommitId c2 = repo.commit_staged("msg-2", staging);
    staging.clear();

    dir.write_file("a.txt", "333");
    (void)staging.add("a.txt");
    const CommitId c3 = repo.commit_staged("msg-3", staging);
    staging.clear();

    dir.write_file("a.txt", "4444");
    (void)staging.add("a.txt");
    const CommitId c4 = repo.commit_staged("msg-4", staging);
    staging.clear();

    repo.save();

    // Assign deterministic timestamps that are NOT aligned with commit IDs,
    // plus an exact timestamp tie between c3 and c4:
    //   c2: 1s (earliest)
    //   c3: 2s (tied -> smaller ID comes first)
    //   c4: 2s (tied -> larger ID comes second)
    //   c1: 3s (latest, even though ID is c1)
    constexpr std::int64_t kT1 = 1000000000LL;
    constexpr std::int64_t kT2 = 2000000000LL;
    constexpr std::int64_t kT3 = 3000000000LL;
    set_commit_timestamp_nanos(dir.path(), c1, kT3);
    set_commit_timestamp_nanos(dir.path(), c2, kT1);
    set_commit_timestamp_nanos(dir.path(), c3, kT2);
    set_commit_timestamp_nanos(dir.path(), c4, kT2);

    Repository reloaded(dir.path());
    auto sorting = make_sorting_service();

    const CommitId expected_ids[4] = {c2, c3, c4, c1};
    const char* expected_msgs[4] = {"msg-2", "msg-3", "msg-4", "msg-1"};
    const CommitId expected_parents[4] = {c1, c2, c3, ""};
    const std::int64_t expected_nanos[4] = {kT1, kT2, kT2, kT3};

    std::size_t index = 0;
    sorting->for_each_commit_date_ordered(reloaded, [&](const CommitInfo& c) {
        expect(index < 4, "unexpected extra commit");
        expect(c.id == expected_ids[index],
               "commit order mismatch at index " + std::to_string(index) + ": got " + c.id);
        expect(c.message == expected_msgs[index], "commit message must be forwarded accurately");
        expect(c.parent_id == expected_parents[index], "commit parent_id must be forwarded accurately");
        expect(c.timestamp == time_from_nanos(expected_nanos[index]),
               "commit timestamp must be forwarded accurately");
        ++index;
    });
    expect(index == 4, "all 4 commits must be visited");
}

void test_file_size_radix_sorting_growth_ties_and_full_fields() {
    TempDir dir("files_growth");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    StagingArea staging(dir.path());

    // 10 files (> DynamicArray initial capacity 8), out of size order, including:
    // - 0-byte empty file
    // - 3-way tie at size 5 (zeta.txt, alpha.txt, mid.txt)
    // - 2-way tie at size 10 (b10.txt, a10.txt)
    // - multi-byte sizes (300, 70000) to exercise LSD radix byte passes
    struct FileSpec {
        const char* path;
        std::string content;
        std::string expected_checksum;
    };

    FileSpec inputs[10] = {
        {"large.bin", std::string(70000, 'L'), ""},
        {"zeta.txt", "12345", ""},
        {"b10.txt", "0123456789", ""},
        {"medium.bin", std::string(300, 'M'), ""},
        {"alpha.txt", "abcde", ""},
        {"empty.txt", "", ""},
        {"a10.txt", "abcdefghij", ""},
        {"mid.txt", "54321", ""},
        {"tiny.txt", "x", ""},
        {"two.txt", "xy", ""}
    };

    for (std::size_t i = 0; i < 10; ++i) {
        dir.write_file(inputs[i].path, inputs[i].content);
        const FileRecord staged = staging.add(inputs[i].path);
        inputs[i].expected_checksum = staged.checksum;
    }

    (void)repo.commit_staged("mixed sizes", staging);
    staging.clear();

    const char* expected_order[10] = {
        "empty.txt", "tiny.txt", "two.txt",
        "alpha.txt", "mid.txt", "zeta.txt",
        "a10.txt", "b10.txt",
        "medium.bin", "large.bin"
    };

    auto find_spec = [&](const std::string& path) -> const FileSpec& {
        for (std::size_t i = 0; i < 10; ++i) {
            if (path == inputs[i].path) {
                return inputs[i];
            }
        }
        throw std::runtime_error("unexpected file path: " + path);
    };

    auto sorting = make_sorting_service();
    std::size_t index = 0;
    std::size_t prev_size = 0;
    sorting->for_each_file_size_sorted(repo, [&](const FileRecord& f) {
        expect(index < 10, "unexpected extra file");
        expect(f.path == expected_order[index],
               "file order mismatch at index " + std::to_string(index) + ": got " + f.path);
        const FileSpec& spec = find_spec(f.path);
        expect(f.size_bytes == spec.content.size(), "file size_bytes must be forwarded accurately");
        expect(f.checksum == spec.expected_checksum, "file checksum must be forwarded accurately");
        expect(f.change == FileRecord::Change::upsert, "tracked file change must be upsert");
        if (index > 0) {
            expect(f.size_bytes >= prev_size, "file sizes must be non-decreasing");
        }
        prev_size = f.size_bytes;
        ++index;
    });
    expect(index == 10, "all 10 tracked files (exercising DynamicArray growth) must be visited");
}

void test_multi_repo_exceptions_and_command_dispatcher_execution() {
    TempDir dir1("repo1");
    TempDir dir2("repo2");
    expect(Repository::init(dir1.path()), "init repo1");
    expect(Repository::init(dir2.path()), "init repo2");

    Repository repo1(dir1.path());
    Repository repo2(dir2.path());
    StagingArea staging1(dir1.path());

    dir1.write_file("big.txt", "123456");
    dir1.write_file("small.txt", "ab");
    (void)staging1.add("big.txt");
    (void)staging1.add("small.txt");
    const CommitId r1_c1 = repo1.commit_staged("commit one", staging1);
    staging1.clear();
    repo1.create_branch("a-branch");
    repo1.save();

    repo2.create_branch("z-branch");

    auto sorting = make_sorting_service();

    // Verify one SortingService instance serves multiple independent repositories.
    std::string r1_branches;
    sorting->for_each_branch_sorted(repo1, [&](const BranchInfo& b) {
        if (!r1_branches.empty()) r1_branches += ",";
        r1_branches += b.name;
    });
    expect(r1_branches == "a-branch,main", "repo1 sorted branches should match");

    std::string r2_branches;
    sorting->for_each_branch_sorted(repo2, [&](const BranchInfo& b) {
        if (!r2_branches.empty()) r2_branches += ",";
        r2_branches += b.name;
    });
    expect(r2_branches == "main,z-branch", "single SortingService should serve multiple repositories");

    // Verify visitor exceptions propagate across ALL three views and leave repo unchanged.
    bool threw_branch = false;
    try {
        sorting->for_each_branch_sorted(repo1, [](const BranchInfo&) {
            throw std::runtime_error("stop branch");
        });
    } catch (const std::runtime_error&) {
        threw_branch = true;
    }
    expect(threw_branch, "branch visitor exception must propagate");

    bool threw_commit = false;
    try {
        sorting->for_each_commit_date_ordered(repo1, [](const CommitInfo&) {
            throw std::runtime_error("stop commit");
        });
    } catch (const std::runtime_error&) {
        threw_commit = true;
    }
    expect(threw_commit, "commit visitor exception must propagate");

    bool threw_file = false;
    try {
        sorting->for_each_file_size_sorted(repo1, [](const FileRecord&) {
            throw std::runtime_error("stop file");
        });
    } catch (const std::runtime_error&) {
        threw_file = true;
    }
    expect(threw_file, "file visitor exception must propagate");

    expect(repo1.current_branch() == "main" && repo1.current_tip() == r1_c1,
           "repository state must remain unchanged after visitor exceptions");

    // End-to-end CommandDispatcher execution with our concrete SortingService.
    StashManager stash;
    CommandDispatcher dispatcher({repo1, staging1, stash, *sorting});

    {
        const char* argv[] = {"minigit", "branch"};
        std::ostringstream out, err;
        expect(dispatcher.run(2, argv, out, err) == 0, "minigit branch should succeed");
        expect(err.str().empty(), "minigit branch should not write to stderr");
        expect(out.str() == "  a-branch\n* main\n",
               "minigit branch output should be sorted alphabetically");
    }
    {
        const char* argv[] = {"minigit", "log", "--date-order"};
        std::ostringstream out, err;
        expect(dispatcher.run(3, argv, out, err) == 0, "minigit log --date-order should succeed");
        expect(err.str().empty(), "minigit log --date-order should not write to stderr");
        expect(out.str() == r1_c1 + " commit one\n",
               "minigit log --date-order should print sorted commits");
    }
    {
        const char* argv[] = {"minigit", "ls-files", "--sort=size"};
        std::ostringstream out, err;
        expect(dispatcher.run(3, argv, out, err) == 0, "minigit ls-files --sort=size should succeed");
        expect(err.str().empty(), "minigit ls-files --sort=size should not write to stderr");
        expect(out.str() == "2 small.txt\n6 big.txt\n",
               "minigit ls-files --sort=size should print files ordered by ascending size");
    }
}

} // namespace

int main() {
    try {
        test_empty_and_single_element_repository();
        test_branch_sorting_growth_and_full_fields();
        test_commit_date_ordering_controlled_timestamps_and_tie_break();
        test_file_size_radix_sorting_growth_ties_and_full_fields();
        test_multi_repo_exceptions_and_command_dispatcher_execution();
        std::cout << "All SortingService tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "SortingService test failed: " << ex.what() << std::endl;
        return 1;
    }
}
