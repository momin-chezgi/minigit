#include "minigit/cli/command_dispatcher.hpp"

#include "common.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace minigit;

namespace {

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("minigit_cli_" + label + "_" + std::to_string(stamp));
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    const std::filesystem::path& path() const noexcept { return path_; }

    void write_file(const std::filesystem::path& relative, const std::string& content) const {
        const auto full = path_ / relative;
        if (full.has_parent_path()) std::filesystem::create_directories(full.parent_path());
        std::ofstream out(full, std::ios::binary);
        expect(out.is_open(), "failed to create file: " + full.string());
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

    std::string read_file(const std::filesystem::path& relative) const {
        std::ifstream in(path_ / relative, std::ios::binary);
        expect(in.is_open(), "failed to open file: " + (path_ / relative).string());
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

private:
    std::filesystem::path path_;
};

class StubSortingService final : public SortingService {
public:
    void for_each_branch_sorted(const Repository&, const BranchVisitor&) const override {
        throw std::runtime_error("branch sorting is not implemented (Track B dependency: SortingService)");
    }
    void for_each_commit_date_ordered(const Repository&, const CommitVisitor&) const override {
        throw std::runtime_error("date-ordered log is not implemented (Track B dependency: SortingService)");
    }
    void for_each_file_size_sorted(const Repository&, const FileVisitor&) const override {
        throw std::runtime_error("file size sorting is not implemented (Track B dependency: SortingService)");
    }
};

int run_cmd(CommandDispatcher& dispatcher, const std::vector<std::string>& args,
            std::string& out, std::string& err) {
    std::vector<const char*> argv;
    argv.push_back("minigit");
    for (const auto& a : args) argv.push_back(a.c_str());
    std::ostringstream os;
    std::ostringstream es;
    const int code = dispatcher.run(static_cast<int>(argv.size()), argv.data(), os, es);
    out = os.str();
    err = es.str();
    return code;
}

void test_uninitialized_rejected() {
    TempDir dir("uninit");
    expect(!Repository::is_initialized(dir.path()), "fresh dir should not be initialized");
}

void test_add_status_commit_checkout_flow() {
    TempDir dir("flow");
    expect(Repository::init(dir.path()), "init");
    dir.write_file("a.txt", "hello");

    Repository repo(dir.path());
    StagingArea staging(dir.path());
    StashManager stash;
    StubSortingService sorting;
    CommandDispatcher dispatcher({repo, staging, stash, sorting});

    std::string out, err;
    int code = run_cmd(dispatcher, {"add", "a.txt"}, out, err);
    expect(code == 0, "add should succeed: " + err);
    expect(out.find("Added a.txt") != std::string::npos, "add output");

    code = run_cmd(dispatcher, {"status"}, out, err);
    expect(code == 0 && out.find("U a.txt") != std::string::npos, "status should show staged file");

    code = run_cmd(dispatcher, {"commit", "-m", "first"}, out, err);
    expect(code == 0, "commit should succeed: " + err);
    expect(out.find("Committed ") != std::string::npos, "commit output");
    expect(staging.empty(), "staging should be cleared after commit");

    dir.write_file("a.txt", "changed");
    code = run_cmd(dispatcher, {"add", "a.txt"}, out, err);
    expect(code == 0, "stage changed file");
    code = run_cmd(dispatcher, {"checkout", "c1"}, out, err);
    expect(code != 0, "checkout should fail when staging not empty");

    // Caller clears staging and resolves local modification before checkout.
    staging.clear();
    dir.write_file("a.txt", "hello");
    code = run_cmd(dispatcher, {"checkout", "c1"}, out, err);
    expect(code == 0, "checkout should succeed: " + err);
    expect(dir.read_file("a.txt") == "hello", "checkout should restore file");
}

void test_stash_pop_and_undo_blocker() {
    TempDir dir("stash");
    expect(Repository::init(dir.path()), "init");
    dir.write_file("f.txt", "v1");

    Repository repo(dir.path());
    StagingArea staging(dir.path());
    StashManager stash;
    StubSortingService sorting;
    CommandDispatcher dispatcher({repo, staging, stash, sorting});
    std::string out, err;

    expect(run_cmd(dispatcher, {"stash"}, out, err) == 0, "stash should succeed: " + err);
    dir.write_file("f.txt", "v2");
    expect(run_cmd(dispatcher, {"stash", "pop"}, out, err) == 0, "stash pop should succeed: " + err);
    expect(dir.read_file("f.txt") == "v1", "stash pop should restore snapshot");

    const int code = run_cmd(dispatcher, {"undo"}, out, err);
    expect(code != 0, "undo should report unresolved Track B dependency");
    expect(err.find("Track B") != std::string::npos, "undo error should mention Track B dependency");
}

void test_sorting_commands_report_blocker() {
    TempDir dir("sort");
    expect(Repository::init(dir.path()), "init");
    Repository repo(dir.path());
    StagingArea staging(dir.path());
    StashManager stash;
    StubSortingService sorting;
    CommandDispatcher dispatcher({repo, staging, stash, sorting});
    std::string out, err;

    int code = run_cmd(dispatcher, {"branch"}, out, err);
    expect(code != 0 && err.find("Track B dependency") != std::string::npos,
           "branch should report sorting blocker: " + err);

    code = run_cmd(dispatcher, {"log", "--date-order"}, out, err);
    expect(code != 0 && err.find("Track B dependency") != std::string::npos,
           "log --date-order should report sorting blocker: " + err);

    code = run_cmd(dispatcher, {"ls-files", "--sort=size"}, out, err);
    expect(code != 0 && err.find("Track B dependency") != std::string::npos,
           "ls-files --sort=size should report sorting blocker: " + err);
}

} // namespace

int main() {
    try {
        test_uninitialized_rejected();
        test_add_status_commit_checkout_flow();
        test_stash_pop_and_undo_blocker();
        test_sorting_commands_report_blocker();
        std::cout << "All CLI tests passed.\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "CLI test failed: " << ex.what() << "\n";
        return 1;
    }
}
