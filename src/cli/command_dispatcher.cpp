// Member A: thin command dispatcher integration.

#include "minigit/cli/command_dispatcher.hpp"

#include <iostream>
#include <string>

namespace minigit {

CommandDispatcher::CommandDispatcher(CommandServices services)
    : services_(services) {
}

int CommandDispatcher::run(int argc, const char* const argv[],
                           std::ostream& output,
                           std::ostream& error) const {
    (void)output;
    (void)error;
    (void)services_;

    if (argc < 2) {
        error << "usage: minigit <command> [arguments]\n";
        return 1;
    }

    const std::string command = argv[1];
    if (command == "init" ||
        command == "add" ||
        command == "status" ||
        command == "commit" ||
        command == "checkout" ||
        command == "branch" ||
        command == "log" ||
        command == "ls-files" ||
        command == "stash" ||
        command == "undo") {
        error << "command not implemented in Phase 0: " << command << "\n";
        return 2;
    }

    error << "unknown command: " << command << "\n";
    return 1;
}

} // namespace minigit
