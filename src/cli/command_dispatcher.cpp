// Member A: thin command dispatcher integration.

#include "minigit/cli/command_dispatcher.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace minigit {

CommandDispatcher::CommandDispatcher(CommandServices services)
    : services_(services) {
}

int CommandDispatcher::run(int argc, const char* const argv[],
                           std::ostream& output,
                           std::ostream& error) const {
    if (argc < 2) {
        error << "usage: minigit <command> [arguments]\n";
        return 1;
    }

    const std::string command = argv[1];
    if (command == "init") {
        if (argc != 2) {
            error << "usage: minigit init\n";
            return 1;
        }
        try {
            if (Repository::init(services_.repository.root())) {
                output << "Initialized empty MiniGit repository.\n";
            } else {
                error << "warning: repository already initialized\n";
            }
            return 0;
        } catch (const std::exception& exception) {
            error << "init: " << exception.what() << "\n";
            return 1;
        }
    }

    try {
        if (!Repository::is_initialized(services_.repository.root())) {
            error << "fatal: not a MiniGit repository\n";
            return 1;
        }

        if (command == "branch") {
            if (argc == 2) {
                services_.repository.for_each_branch(
                    [&](const BranchInfo& branch) {
                        output << (branch.name == services_.repository.current_branch()
                                       ? "* " : "  ")
                               << branch.name << "\n";
                    });
                return 0;
            }
            if (argc == 3) {
                services_.repository.create_branch(argv[2]);
                output << "Created branch " << argv[2] << "\n";
                return 0;
            }
            error << "usage: minigit branch [name]\n";
            return 1;
        }

        if (command == "add") {
            if (argc != 3) {
                error << "usage: minigit add <path>\n";
                return 1;
            }
            const auto record = services_.staging.add(argv[2]);
            output << "Added " << record.path << "\n";
            return 0;
        }

        if (command == "rm") {
            if (argc != 3) {
                error << "usage: minigit rm <path>\n";
                return 1;
            }
            const auto record = services_.staging.remove(argv[2]);
            output << "Removed " << record.path << "\n";
            return 0;
        }

        if (command == "status") {
            if (argc != 2) {
                error << "usage: minigit status\n";
                return 1;
            }
            services_.staging.for_each([&](const FileRecord& record) {
                output << (record.change == FileRecord::Change::upsert ? "U " : "R ")
                       << record.path << "\n";
            });
            return 0;
        }

        if (command == "commit") {
            if (argc != 4 || std::string(argv[2]) != "-m") {
                error << "usage: minigit commit -m <message>\n";
                return 1;
            }
            const CommitId id =
                services_.repository.commit_staged(argv[3], services_.staging);
            services_.staging.clear();
            output << "Committed " << id << "\n";
            return 0;
        }

        if (command == "log") {
            if (argc != 2 && !(argc == 3 && std::string(argv[2]) == "--date-order")) {
                error << "usage: minigit log [--date-order]\n";
                return 1;
            }
            services_.repository.for_each_commit([&](const CommitInfo& commit) {
                output << commit.id << " " << commit.message << "\n";
            });
            return 0;
        }
    } catch (const std::invalid_argument& exception) {
        error << command << ": " << exception.what() << "\n";
        return 1;
    } catch (const std::out_of_range& exception) {
        error << command << ": " << exception.what() << "\n";
        return 1;
    } catch (const std::filesystem::filesystem_error& exception) {
        error << command << ": " << exception.what() << "\n";
        return 1;
    } catch (const std::exception& exception) {
        error << command << ": " << exception.what() << "\n";
        return 1;
    }

    error << "unknown command: " << command << "\n";
    return 1;
}

} // namespace minigit
