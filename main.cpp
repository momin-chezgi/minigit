#include "minigit/cli/command_dispatcher.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

class UnimplementedSortingService final : public minigit::SortingService {
public:
    void for_each_branch_sorted(
        const minigit::Repository&,
        const BranchVisitor&) const override {
        throw std::runtime_error(
            "branch sorting is not implemented (Track B dependency: SortingService)");
    }

    void for_each_commit_date_ordered(
        const minigit::Repository&,
        const CommitVisitor&) const override {
        throw std::runtime_error(
            "date-ordered log is not implemented (Track B dependency: SortingService)");
    }

    void for_each_file_size_sorted(
        const minigit::Repository&,
        const FileVisitor&) const override {
        throw std::runtime_error(
            "file size sorting is not implemented (Track B dependency: SortingService)");
    }
};

void load_staging_if_present(const std::filesystem::path& staging_path,
                             minigit::StagingArea& staging) {
    std::error_code ec;
    if (!std::filesystem::exists(staging_path, ec) || ec) {
        return;
    }
    std::ifstream input(staging_path, std::ios::binary);
    if (!input.is_open()) {
        throw std::runtime_error("unable to open staging state: " + staging_path.string());
    }
    staging.read_from(input);
}

void save_staging(const std::filesystem::path& staging_path,
                  const minigit::StagingArea& staging) {
    const std::filesystem::path temp_path = staging_path.string() + ".tmp";
    {
        std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
        if (!output.is_open()) {
            throw std::runtime_error("unable to open staging state for writing: " + temp_path.string());
        }
        staging.write_to(output);
        output.flush();
        if (!output.good()) {
            throw std::runtime_error("failed to write staging state: " + temp_path.string());
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp_path, staging_path, ec);
    if (ec) {
        std::error_code remove_ec;
        std::filesystem::remove(temp_path, remove_ec);
        throw std::runtime_error("failed to persist staging state: " + staging_path.string());
    }
}

bool command_may_mutate_state(const std::string& command) {
    return command == "add" || command == "rm" || command == "commit" ||
           command == "checkout" || command == "stash" || command == "undo";
}

bool command_may_mutate_stash(const std::string& command) {
    return command == "stash" || command == "undo";
}

} // namespace

int main(int argc, const char* const argv[]) {
    const std::filesystem::path root = std::filesystem::current_path();
    try {
        if (argc >= 2 && std::string(argv[1]) == "init") {
            if (argc != 2) {
                std::cerr << "usage: minigit init\n";
                return 1;
            }
            if (minigit::Repository::init(root)) {
                std::cout << "Initialized empty MiniGit repository.\n";
                return 0;
            }
            std::cerr << "warning: repository already initialized\n";
            return 0;
        }

        if (!minigit::Repository::is_initialized(root)) {
            std::cerr << "fatal: not a MiniGit repository\n";
            return 1;
        }

        minigit::Repository repository(root);
        minigit::StagingArea staging(root);
        minigit::StashManager stash;
        UnimplementedSortingService sorting;

        const std::filesystem::path minigit_dir = root / ".minigit";
        const std::filesystem::path staging_path = minigit_dir / "staging";
        load_staging_if_present(staging_path, staging);
        stash.load_from(minigit_dir);

        minigit::CommandDispatcher dispatcher({repository, staging, stash, sorting});
        const int code = dispatcher.run(argc, argv, std::cout, std::cerr);

        if (code == 0 && argc >= 2) {
            const std::string command = argv[1];
            if (command_may_mutate_state(command)) {
                save_staging(staging_path, staging);
            }
            if (command_may_mutate_stash(command)) {
                stash.save_to(minigit_dir);
            }
        }
        return code;
    } catch (const std::exception& exception) {
        std::cerr << "fatal: " << exception.what() << "\n";
        return 1;
    }
}