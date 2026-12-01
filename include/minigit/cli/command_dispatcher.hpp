#pragma once

#include "minigit/repository/repository.hpp"
#include "minigit/sorting/sorting_service.hpp"
#include "minigit/staging/staging_area.hpp"
#include "minigit/stash/stash_manager.hpp"

#include <iosfwd>

namespace minigit {

/** @brief Caller-owned services required to route CLI commands. */
struct CommandServices {
    /** @brief Repository service; must outlive dispatch. */
    Repository& repository;
    /** @brief Staging service; must outlive dispatch. */
    StagingArea& staging;
    /** @brief Stash and undo service; must outlive dispatch. */
    StashManager& stash;
    /** @brief Sorting service; must outlive dispatch. */
    SortingService& sorting;
};

/** @brief Parse command arguments and invoke public module interfaces. */
class CommandDispatcher {
public:
    /** @brief Bind caller-owned services; ownership is not transferred. */
    explicit CommandDispatcher(CommandServices services);
    /**
     * @brief Dispatch one CLI invocation.
     * @param argc Argument count including executable name.
     * @param argv Process argument vector.
     * @param output Standard output stream.
     * @param error Standard error stream.
     * @return Zero on success; nonzero for syntax or operation errors.
     * Module exceptions are translated to concise user-facing messages.
     */
    int run(int argc, const char* const argv[],
            std::ostream& output, std::ostream& error) const;

private:
    CommandServices services_;
};

} // namespace minigit
