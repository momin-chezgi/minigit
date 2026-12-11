#include "minigit/cli/command_dispatcher.hpp"
#include "minigit/repository/repository.hpp"
#include "minigit/sorting/sorting_service.hpp"
#include "minigit/staging/staging_area.hpp"
#include "minigit/stash/stash_manager.hpp"

#include "common.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace minigit;

namespace {

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("minigit_sort_" + label + "_" + std::to_string(stamp));
        std::filesystem::create_directories(path_);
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

    // Unborn repo: 1 branch ("main"), 0 commits, 0 tracked files.
    std::string branches;
    sorting->for_each_branch_sorted(repo, [&](const BranchInfo& b) {
        if (!branches.empty()) branches += ",";
        branches += b.name;
    });
    expect(branches == "main", "new repo should list only main branch");

    std::size_t commit_count = 0;
    sorting->for_each_commit_date_ordered(repo, [&](const CommitInfo&) { ++commit_count; });
    expect(commit_count == 0, "unborn repo should visit 0 commits");

    std::size_t file_count = 0;
    sorting->for_each_file_size_sorted(repo, [&](const FileRecord&) { ++file_count; });
    expect(file_count == 0, "unborn repo should visit 0 tracked files");

    // Single commit with single file.
    dir.write_file("solo.txt", "only");
    StagingArea staging(dir.path());
    (void)staging.add("solo.txt");
    const CommitId c1 = repo.commit_staged("first", staging);
    staging.clear();

    std::string single_commit;
    sorting->for_each_commit_date_ordered(repo, [&](const CommitInfo& c) {
        single_commit += c.id;
    });
    expect(single_commit == c1, "single commit should be visited");

    std::string single_file;
    sorting->for_each_file_size_sorted(repo, [&](const FileRecord& f) {
        single_file += f.path;
    });
    expect(single_file == "solo.txt", "single tracked file should be visited");
}

void test_branch_alphabetical_sorting() {
    TempDir dir("branches");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    repo.create_branch("zeta");
    repo.create_branch("alpha");
    repo.create_branch("feature-2");
    repo.create_branch("beta");
    repo.create_branch("feature-1");

    auto sorting = make_sorting_service();
    std::string order;
    sorting->for_each_branch_sorted(repo, [&](const BranchInfo& b) {
        if (!order.empty()) order += ",";
        order += b.name;
    });
    expect(order == "alpha,beta,feature-1,feature-2,main,zeta",
           "branches must be sorted in ascending alphabetical order");
}

void test_commit_date_ordering_and_tie_breaking() {
    TempDir dir("commits");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    StagingArea staging(dir.path());

    dir.write_file("a.txt", "1");
    (void)staging.add("a.txt");
    const CommitId c1 = repo.commit_staged("first", staging);
    staging.clear();

    // Sleep briefly so timestamps advance deterministically across commits.
    std::this_thread::sleep_for(std::chrono::milliseconds(15));

    dir.write_file("a.txt", "22");
    (void)staging.add("a.txt");
    const CommitId c2 = repo.commit_staged("second", staging);
    staging.clear();

    std::this_thread::sleep_for(std::chrono::milliseconds(15));

    dir.write_file("a.txt", "333");
    (void)staging.add("a.txt");
    const CommitId c3 = repo.commit_staged("third", staging);
    staging.clear();

    auto sorting = make_sorting_service();
    std::string order;
    std::chrono::system_clock::time_point prev_time = std::chrono::system_clock::time_point::min();
    bool has_prev = false;

    sorting->for_each_commit_date_ordered(repo, [&](const CommitInfo& c) {
        if (has_prev) {
            expect(!(c.timestamp < prev_time), "commit timestamps must be non-decreasing");
        }
        prev_time = c.timestamp;
        has_prev = true;
        if (!order.empty()) order += ",";
        order += c.id;
    });

    // Repository::for_each_commit traverses newest -> oldest, so SortingService must
    // order them ascending (oldest -> newest).
    expect(order == c1 + "," + c2 + "," + c3,
           "commits must be sorted in ascending timestamp order (oldest to newest)");
}

void test_file_size_radix_sorting_and_path_tie_breaking() {
    TempDir dir("files");
    expect(Repository::init(dir.path()), "init should succeed");

    Repository repo(dir.path());
    StagingArea staging(dir.path());

    // Create files out of size order, including 0 bytes, equal-size ties, and >65535 bytes
    // (exercises multiple radix byte passes cleanly).
    dir.write_file("large.bin", std::string(70000, 'L'));
    dir.write_file("zeta.txt", "12345");
    dir.write_file("medium.bin", std::string(300, 'M'));
    dir.write_file("alpha.txt", "abcde");
    dir.write_file("empty.txt", "");
    dir.write_file("mid.txt", "12345");
    dir.write_file("tiny.txt", "x");

    (void)staging.add("large.bin");
    (void)staging.add("zeta.txt");
    (void)staging.add("medium.bin");
    (void)staging.add("alpha.txt");
    (void)staging.add("empty.txt");
    (void)staging.add("mid.txt");
    (void)staging.add("tiny.txt");
    (void)repo.commit_staged("mixed sizes", staging);
    staging.clear();

    auto sorting = make_sorting_service();
    std::string order;
    std::size_t prev_size = 0;
    bool has_prev = false;

    sorting->for_each_file_size_sorted(repo, [&](const FileRecord& f) {
        if (has_prev) {
            expect(f.size_bytes >= prev_size, "file sizes must be non-decreasing");
        }
        prev_size = f.size_bytes;
        has_prev = true;
        if (!order.empty()) order += ",";
        order += f.path;
    });

    expect(order == "empty.txt,tiny.txt,alpha.txt,mid.txt,zeta.txt,medium.bin,large.bin",
           "files must be sorted ascending by size, then by path for ties");
}

void test_multi_repo_reuse_exception_propagation_and_dispatcher_wiring() {
    TempDir dir1("repo1");
    TempDir dir2("repo2");
    expect(Repository::init(dir1.path()), "init repo1");
    expect(Repository::init(dir2.path()), "init repo2");

    Repository repo1(dir1.path());
    Repository repo2(dir2.path());
    repo1.create_branch("b-one");
    repo2.create_branch("a-two");

    auto sorting = make_sorting_service();

    std::string r1_branches;
    sorting->for_each_branch_sorted(repo1, [&](const BranchInfo& b) {
        if (!r1_branches.empty()) r1_branches += ",";
        r1_branches += b.name;
    });
    expect(r1_branches == "b-one,main", "repo1 sorted branches should match");

    std::string r2_branches;
    sorting->for_each_branch_sorted(repo2, [&](const BranchInfo& b) {
        if (!r2_branches.empty()) r2_branches += ",";
        r2_branches += b.name;
    });
    expect(r2_branches == "a-two,main", "single SortingService should serve multiple repositories");

    // Visitor exception must propagate cleanly.
    bool propagated = false;
    try {
        sorting->for_each_branch_sorted(repo1, [](const BranchInfo&) {
            throw std::runtime_error("stop traversal");
        });
    } catch (const std::runtime_error&) {
        propagated = true;
    }
    expect(propagated, "visitor exceptions must propagate out of SortingService");

    // Verify concrete service binds cleanly into CommandServices for CLI integration.
    StagingArea staging(dir1.path());
    StashManager stash;
    CommandServices services{repo1, staging, stash, *sorting};
    (void)services;
}

} // namespace

int main() {
    try {
        test_empty_and_single_element_repository();
        test_branch_alphabetical_sorting();
        test_commit_date_ordering_and_tie_breaking();
        test_file_size_radix_sorting_and_path_tie_breaking();
        test_multi_repo_reuse_exception_propagation_and_dispatcher_wiring();
        std::cout << "All SortingService tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "SortingService test failed: " << ex.what() << std::endl;
        return 1;
    }
}
