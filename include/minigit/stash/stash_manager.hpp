#pragma once

#include "minigit/staging/staging_area.hpp"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>

namespace minigit {

/** @brief Reversible effect data recorded for a command. */
struct UndoRecord {
    /** @brief Command identifier. */
    std::string command_name;
    /** @brief Affected resource, such as a path or branch name. */
    std::string target;
    /** @brief Sufficient prior value for the command's inverse operation. */
    std::string previous_value;
};

/** @brief Value snapshot of working files and staging state. */
class WorkingSnapshot {
public:
    /** @brief Construct an empty snapshot. */
    WorkingSnapshot();
    /** @brief Destroy snapshot data. */
    ~WorkingSnapshot();
    /** @brief Copy snapshot data. */
    WorkingSnapshot(const WorkingSnapshot& other);
    /** @brief Copy-assign snapshot data. */
    WorkingSnapshot& operator=(const WorkingSnapshot& other);
    /** @brief Transfer snapshot data. */
    WorkingSnapshot(WorkingSnapshot&& other) noexcept;
    /** @brief Move-assign snapshot data. */
    WorkingSnapshot& operator=(WorkingSnapshot&& other) noexcept;

    /**
     * @brief Capture files under root and the current staging queue.
     * @throws std::filesystem::filesystem_error If capture cannot read a file.
     */
    static WorkingSnapshot capture(
        const std::filesystem::path& root,
        const StagingArea& staging);
    /**
     * @brief Restore file contents and replace staging with the saved queue.
     * @throws std::runtime_error If a file or staging entry cannot be restored.
     */
    void restore(const std::filesystem::path& root, StagingArea& staging) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/** @brief Independent LIFO stacks for stash snapshots and undo records. */
class StashManager {
public:
    /** @brief Construct empty stacks. */
    StashManager();
    /** @brief Destroy stack entries. */
    ~StashManager();
    /** @brief Stack ownership cannot be copied. */
    StashManager(const StashManager&) = delete;
    /** @brief Stack ownership cannot be copy-assigned. */
    StashManager& operator=(const StashManager&) = delete;
    /** @brief Transfer stack ownership. */
    StashManager(StashManager&& other) noexcept;
    /** @brief Move-assign stack ownership. */
    StashManager& operator=(StashManager&& other) noexcept;

    /** @brief Capture and push current working and staging state. */
    void stash(const std::filesystem::path& root, const StagingArea& staging);
    /**
     * @brief Restore and remove the newest stash entry after successful restore.
     * @throws std::out_of_range If the stash stack is empty.
     * @throws std::runtime_error If restoration fails; the entry remains available.
     */
    void pop_stash(const std::filesystem::path& root, StagingArea& staging);
    /** @brief Push a reversible command record onto the undo stack. */
    void record_undo(UndoRecord record);
    /** @brief Return and remove the newest undo record; throws if empty. */
    UndoRecord take_undo();
    /** @brief Return the number of stash entries. */
    std::size_t stash_count() const noexcept;
    /** @brief Return the number of undo records. */
    std::size_t undo_count() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
