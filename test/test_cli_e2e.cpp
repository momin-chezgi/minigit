#include "common.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        static std::atomic<unsigned long long> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("minigit_e2e_" + label + "_" + std::to_string(stamp) + "_" +
                 std::to_string(++counter));
        fs::create_directories(path_);
    }

    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }

    const fs::path& path() const noexcept {
        return path_;
    }

private:
    fs::path path_;
};

void write_file(const fs::path& root, const fs::path& relative,
                const std::string& content) {
    const fs::path path = root / relative;
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    expect(output.is_open(), "failed to create file: " + path.string());
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    expect(output.good(), "failed to write file: " + path.string());
}

std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    expect(input.is_open(), "failed to open file: " + path.string());
    std::ostringstream content;
    content << input.rdbuf();
    return content.str();
}

struct CommandResult {
    int status;
    std::string output;
    std::string error;
};

CommandResult run_cli(const fs::path& executable, const fs::path& working_root,
                      const fs::path& output_root, const std::string& label,
                      const std::string& arguments) {
    const fs::path stdout_path = output_root / (label + ".out");
    const fs::path stderr_path = output_root / (label + ".err");
    const fs::path original_directory = fs::current_path();
    fs::current_path(working_root);

    std::ostringstream command;
    command << '"' << executable.string() << "\" " << arguments
            << " > \"" << stdout_path.string()
            << "\" 2> \"" << stderr_path.string() << '"';
    const int status = std::system(command.str().c_str());
    fs::current_path(original_directory);

    expect(status != -1, "failed to launch minigit " + arguments);
    return {status, read_file(stdout_path), read_file(stderr_path)};
}

void expect_success(const CommandResult& result, const std::string& command) {
    expect(result.status == 0,
           command + " should succeed; stderr: " + result.error);
    expect(result.error.empty(),
           command + " should not write to stderr: " + result.error);
}

void test_real_cli_persistence_sorting_checkout_and_stash(
    const fs::path& executable) {
    TempDir temp("workflow");
    const fs::path working_root = temp.path() / "repo";
    const fs::path output_root = temp.path() / "output";
    fs::create_directories(working_root);
    fs::create_directories(output_root);
    expect_success(run_cli(executable, working_root, output_root, "init", "init"),
                   "init");
    write_file(working_root, "b.txt", "12345");
    write_file(working_root, "a.txt", "x");

    expect_success(run_cli(executable, working_root, output_root, "add-b",
                           "add b.txt"), "add b.txt");
    const CommandResult status_after_restart =
        run_cli(executable, working_root, output_root, "status-after-add",
                "status");
    expect_success(status_after_restart, "status after restarting");
    expect(status_after_restart.output == "U b.txt\n",
           "staged b.txt should survive a process restart");

    expect_success(run_cli(executable, working_root, output_root, "add-a",
                           "add a.txt"), "add a.txt");
    const CommandResult staged_status =
        run_cli(executable, working_root, output_root, "staged-status", "status");
    expect_success(staged_status, "status with two staged files");
    expect(staged_status.output == "U b.txt\nU a.txt\n",
           "status should preserve staging order across process restarts");

    expect_success(run_cli(executable, working_root, output_root, "commit-one",
                           "commit -m \"initial\""), "initial commit");
    const CommandResult empty_status =
        run_cli(executable, working_root, output_root, "empty-status", "status");
    expect_success(empty_status, "status after commit");
    expect(empty_status.output.empty(), "commit should persist an empty staging area");

    write_file(working_root, "b.txt", "updated");
    expect_success(run_cli(executable, working_root, output_root, "add-update",
                           "add b.txt"), "add updated b.txt");
    expect_success(run_cli(executable, working_root, output_root, "commit-two",
                           "commit -m \"update\""), "second commit");

    const CommandResult branches =
        run_cli(executable, working_root, output_root, "branches", "branch");
    expect_success(branches, "branch");
    expect(branches.output == "* main\n", "branch should list the active main branch");

    const CommandResult log =
        run_cli(executable, working_root, output_root, "log", "log --date-order");
    expect_success(log, "log --date-order");
    const std::size_t first_commit = log.output.find("c1 initial");
    const std::size_t second_commit = log.output.find("c2 update");
    expect(first_commit != std::string::npos && second_commit != std::string::npos,
           "date-ordered log should include both reachable commits");

    const CommandResult files =
        run_cli(executable, working_root, output_root, "files",
                "ls-files --sort=size");
    expect_success(files, "ls-files --sort=size");
    expect(files.output == "1 a.txt\n7 b.txt\n",
           "tracked files should be listed in ascending size order");

    expect_success(run_cli(executable, working_root, output_root, "checkout",
                           "checkout c1"), "checkout c1");
    expect(read_file(working_root / "b.txt") == "12345",
           "checkout should restore the first commit's file bytes");

    expect_success(run_cli(executable, working_root, output_root, "stage-stash",
                           "add b.txt"), "stage b.txt before stash");
    expect_success(run_cli(executable, working_root, output_root, "stash",
                           "stash"), "stash");
    write_file(working_root, "b.txt", "dirty");
    write_file(working_root, "untracked.txt", "temporary");
    expect_success(run_cli(executable, working_root, output_root, "stash-pop",
                           "stash pop"), "stash pop");
    expect(read_file(working_root / "b.txt") == "12345",
           "stash pop should restore working-file bytes after process restart");
    expect(!fs::exists(working_root / "untracked.txt"),
           "stash pop should remove files absent from the saved snapshot");

    const CommandResult restored_status =
        run_cli(executable, working_root, output_root, "restored-status", "status");
    expect_success(restored_status, "status after stash pop");
    expect(restored_status.output == "U b.txt\n",
           "stash pop should restore staging state after process restart");
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        expect(argc == 2, "usage: test_cli_e2e <minigit-executable>");
        const fs::path executable = fs::canonical(fs::absolute(argv[1]));
        test_real_cli_persistence_sorting_checkout_and_stash(executable);
        std::cout << "All MiniGit CLI end-to-end tests passed.\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "MiniGit CLI end-to-end test failed: "
                  << exception.what() << "\n";
        return 1;
    }
}
