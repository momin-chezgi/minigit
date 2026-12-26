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
    auto sorting = make_sorting_service();
    CommandDispatcher dispatcher({repo, staging, stash, *sorting});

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
    auto sorting = make_sorting_service();
    CommandDispatcher dispatcher({repo, staging, stash, *sorting});
    std::string out, err;

    expect(run_cmd(dispatcher, {"stash"}, out, err) == 0, "stash should succeed: " + err);
    dir.write_file("f.txt", "v2");
    expect(run_cmd(dispatcher, {"stash", "pop"}, out, err) == 0, "stash pop should succeed: " + err);
    expect(dir.read_file("f.txt") == "v1", "stash pop should restore snapshot");

    const int code = run_cmd(dispatcher, {"undo"}, out, err);
    expect(code != 0, "undo should report unresolved Track B dependency");
    expect(err.find("Track B") != std::string::npos, "undo error should mention Track B dependency");
}

void test_branch_creation_creates_independent_persisted_branch() {
    TempDir dir("branch_create");
    expect(Repository::init(dir.path()), "init");
    dir.write_file("a.txt", "one");

    Repository repo(dir.path());
    StagingArea staging(dir.path());
    StashManager stash;
    auto sorting = make_sorting_service();
    CommandDispatcher dispatcher({repo, staging, stash, *sorting});
    std::string out, err;

    expect(run_cmd(dispatcher, {"add", "a.txt"}, out, err) == 0,
           "add should succeed: " + err);
    expect(run_cmd(dispatcher, {"commit", "-m", "first"}, out, err) == 0,
           "first commit should succeed: " + err);
    const CommitId first_tip = repo.current_tip();
    expect(!first_tip.empty(), "first commit should advance main");

    int code = run_cmd(dispatcher, {"branch", "-c", "feature"}, out, err);
    expect(code == 0, "branch creation should succeed: " + err);
    expect(err.empty(), "branch creation should not write stderr");
    expect(out.find("feature") != std::string::npos,
           "branch creation should name the created branch");

    code = run_cmd(dispatcher, {"branch"}, out, err);
    expect(code == 0 && out == "  feature\n* main\n",
           "created branch should be listed in sorted order");

    code = run_cmd(dispatcher, {"branch", "-c", "feature"}, out, err);
    expect(code != 0, "duplicate branch creation should fail");
    code = run_cmd(dispatcher, {"branch", "-c", "bad/name"}, out, err);
    expect(code != 0, "invalid branch creation should fail");

    dir.write_file("a.txt", "two");
    expect(run_cmd(dispatcher, {"add", "a.txt"}, out, err) == 0,
           "add updated file should succeed: " + err);
    expect(run_cmd(dispatcher, {"commit", "-m", "second"}, out, err) == 0,
           "second commit should succeed: " + err);
    const CommitId second_tip = repo.current_tip();
    expect(second_tip != first_tip, "main should advance to a new commit");

    code = run_cmd(dispatcher, {"branch", "-s", "feature"}, out, err);
    expect(code == 0, "branch switch should succeed: " + err);
    expect(out == "Switched to branch feature\n", "branch switch output");
    expect(repo.current_branch() == "feature" &&
               repo.current_tip() == first_tip,
           "switching via CLI should activate feature at its fork tip");

    code = run_cmd(dispatcher, {"branch"}, out, err);
    expect(code == 0 && out == "* feature\n  main\n",
           "branch listing should mark feature active after switch");

    code = run_cmd(dispatcher, {"switch", "missing"}, out, err);
    expect(code != 0, "switching to a missing branch should fail");
    expect(repo.current_branch() == "feature",
           "failed switch should not change the active branch");

    code = run_cmd(dispatcher, {"switch", "main"}, out, err);
    expect(code == 0 && out == "Switched to branch main\n",
           "switch command should return to main");
    expect(repo.current_tip() == second_tip,
           "switching back to main should restore its independent tip");

    // Leave feature active so reload below also proves active-branch persistence.
    expect(run_cmd(dispatcher, {"branch", "-s", "feature"}, out, err) == 0,
           "switch back to feature should succeed: " + err);

    {
        Repository reloaded(dir.path());
        expect(reloaded.current_branch() == "feature" &&
                   reloaded.current_tip() == first_tip,
               "active branch should persist after restart");
        CommitId main_tip;
        CommitId feature_tip;
        reloaded.for_each_branch([&](const BranchInfo& branch) {
            if (branch.name == "main") main_tip = branch.tip_id;
            if (branch.name == "feature") feature_tip = branch.tip_id;
        });
        expect(main_tip == second_tip, "main tip should persist after restart");
        expect(feature_tip == first_tip,
               "created branch should persist its original fork tip");

        reloaded.switch_branch("feature");
        expect(reloaded.current_branch() == "feature" &&
                   reloaded.current_tip() == first_tip,
               "switching to the created branch should activate its own tip");
        reloaded.switch_branch("main");
        expect(reloaded.current_tip() == second_tip,
               "main should keep its independent tip");
    }
}

void test_sorting_commands_on_empty_repository() {
    TempDir dir("sort");
    expect(Repository::init(dir.path()), "init");
    Repository repo(dir.path());
    StagingArea staging(dir.path());
    StashManager stash;
    auto sorting = make_sorting_service();
    CommandDispatcher dispatcher({repo, staging, stash, *sorting});
    std::string out, err;

    int code = run_cmd(dispatcher, {"branch"}, out, err);
    expect(code == 0 && err.empty(), "branch should succeed: " + err);
    expect(out == "* main\n", "branch should list the active main branch");

    code = run_cmd(dispatcher, {"log", "--date-order"}, out, err);
    expect(code == 0 && err.empty(), "empty log should succeed: " + err);
    expect(out.empty(), "empty repository should have an empty log");

    code = run_cmd(dispatcher, {"ls-files", "--sort=size"}, out, err);
    expect(code == 0 && err.empty(), "empty file listing should succeed: " + err);
    expect(out.empty(), "empty repository should have no tracked files");
}

} // namespace

int main() {
    try {
        test_uninitialized_rejected();
        test_add_status_commit_checkout_flow();
        test_stash_pop_and_undo_blocker();
        test_branch_creation_creates_independent_persisted_branch();
        test_sorting_commands_on_empty_repository();
        std::cout << "All CLI tests passed.\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "CLI test failed: " << ex.what() << "\n";
        return 1;
    }
}
