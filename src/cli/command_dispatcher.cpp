// Member A: thin command dispatcher integration.

#include "minigit/cli/command_dispatcher.hpp"

#include <filesystem>
#include <string>

namespace minigit {
namespace {

void print_usage(std::ostream& error) {
    error << "usage: minigit <command> [arguments]\n";
}

} // namespace

CommandDispatcher::CommandDispatcher(CommandServices services)
    : services_(services) {
}

int CommandDispatcher::run(int argc, const char* const argv[],
                           std::ostream& output,
                           std::ostream& error) const {
    if (argc < 2) {
        print_usage(error);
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

        if (command == "add") {
            if (argc != 3) {
                error << "usage: minigit add [file]\n";
                return 1;
            }
            const auto record = services_.staging.add(argv[2]);
            output << "Added " << record.path << "\n";
            return 0;
        }

        if (command == "rm") {
            if (argc != 3) {
                error << "usage: minigit rm [file]\n";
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
                error << "usage: minigit commit -m \"message\"\n";
                return 1;
            }
            if (services_.staging.empty()) {
                error << "commit: nothing staged\n";
                return 1;
            }
            const CommitId id =
                services_.repository.commit_staged(argv[3], services_.staging);
            services_.repository.save();
            services_.staging.clear();
            output << "Committed " << id << "\n";
            return 0;
        }

        if (command == "checkout") {
            if (argc != 3) {
                error << "usage: minigit checkout [commit_id]\n";
                return 1;
            }
            if (!services_.staging.empty()) {
                error << "checkout: staging area must be empty before checkout\n";
                return 1;
            }
            services_.repository.checkout(argv[2]);
            output << "Checked out " << argv[2] << "\n";
            return 0;
        }

        if (command == "branch") {
            if (argc == 2) {
                services_.sorting.for_each_branch_sorted(
                    services_.repository,
                    [&](const BranchInfo& branch) {
                        output << (branch.name == services_.repository.current_branch()
                                       ? "* "
                                       : "  ")
                               << branch.name << "\n";
                    });
                return 0;
            }
            if (argc == 4 && std::string(argv[2]) == "-c") {
                services_.repository.create_branch(argv[3]);
                services_.repository.save();
                output << "Created branch " << argv[3] << "\n";
                return 0;
            }
            if (argc == 4 && std::string(argv[2]) == "-s") {
                services_.repository.switch_branch(argv[3]);
                services_.repository.save();
                output << "Switched to branch " << argv[3] << "\n";
                return 0;
            }
            error << "usage: minigit branch\n"
                     "       minigit branch -c [branchname]\n"
                     "       minigit branch -s [branchname]\n";
            return 1;
        }

        if (command == "switch") {
            if (argc != 3) {
                error << "usage: minigit switch [branchname]\n";
                return 1;
            }
            services_.repository.switch_branch(argv[2]);
            services_.repository.save();
            output << "Switched to branch " << argv[2] << "\n";
            return 0;
        }

        if (command == "log") {
            if (argc != 3 || std::string(argv[2]) != "--date-order") {
                error << "usage: minigit log --date-order\n";
                return 1;
            }
            services_.sorting.for_each_commit_date_ordered(
                services_.repository,
                [&](const CommitInfo& commit) {
                    output << commit.id << " " << commit.message << "\n";
                });
            return 0;
        }

        if (command == "ls-files") {
            if (argc != 3 || std::string(argv[2]) != "--sort=size") {
                error << "usage: minigit ls-files --sort=size\n";
                return 1;
            }
            services_.sorting.for_each_file_size_sorted(
                services_.repository,
                [&](const FileRecord& record) {
                    output << record.size_bytes << " " << record.path << "\n";
                });
            return 0;
        }

        if (command == "stash") {
            if (argc == 2) {
                services_.stash.stash(services_.repository.root(), services_.staging);
                services_.staging.clear();
                output << "Stashed working state.\n";
                return 0;
            }
            if (argc == 3 && std::string(argv[2]) == "pop") {
                services_.stash.pop_stash(services_.repository.root(), services_.staging);
                output << "Restored stashed state.\n";
                return 0;
            }
            error << "usage: minigit stash\n       minigit stash pop\n";
            return 1;
        }

        if (command == "undo") {
            if (argc != 2) {
                error << "usage: minigit undo\n";
                return 1;
            }
            error << "undo: not integrated (Track B dependency: undo scope/inverse semantics are unresolved)\n";
            return 1;
        }

        if (command == "gc") {
            if (argc != 2) {
                error << "usage: minigit gc\n";
                return 1;
            }
            error << "gc: not implemented (optional feature)\n";
            return 1;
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
