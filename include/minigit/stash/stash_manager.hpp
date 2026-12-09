#pragma once

#include "minigit/staging/staging_area.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>

namespace minigit {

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
     * @brief Capture every regular file under root and the current staging queue.
     * The `.minigit` directory and symbolic links are excluded. File bytes and
     * staged records are captured; permissions and timestamps are not.
     * @throws std::filesystem::filesystem_error If capture cannot read a file.
     */
    static WorkingSnapshot capture(
        const std::filesystem::path& root,
        const StagingArea& staging);
    /**
     * @brief Replace the working-file set and staging queue with this snapshot.
     * Existing files are overwritten, files absent from the snapshot are removed
     * (except anything under `.minigit`), and required directories are created.
     * Filesystem failure may leave partial file changes; staging is replaced only
     * after file restoration succeeds.
     * @throws std::runtime_error If a file or staging entry cannot be restored.
     */
    void restore(const std::filesystem::path& root, StagingArea& staging) const;

    /** @brief Write this snapshot in versioned format to a binary stream. */
    void write_to(std::ostream& output) const;
    /** @brief Read a snapshot from a binary stream; throws on malformed input. */
    static WorkingSnapshot read_from(std::istream& input);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/** @brief Typed prior state sufficient to undo a supported command. */
struct UndoRecord {
    enum class Scope { working_state, branch_and_working_state };

    /** @brief State captured before the command. */
    WorkingSnapshot previous_state;
    /** @brief Branch name required for branch_and_working_state. */
    BranchName branch_name;
    /** @brief Previous branch tip; empty denotes an unborn branch. */
    CommitId previous_tip;
    /** @brief Whether undo also restores a branch reference. */
    Scope scope = Scope::working_state;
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
    /** @brief Push a prior-state snapshot for a supported command onto the undo stack. */
    void record_undo(UndoRecord record);
    /**
     * @brief Apply the newest inverse and remove its record only on success.
     * The callback applies the captured working state and, when requested, restores
     * the named branch to previous_tip. If it throws, the undo record remains.
     * The callback must apply prior state transactionally. Empty callbacks are
     * invalid; callback exceptions propagate.
     */
    void undo(const std::function<void(const UndoRecord&)>& apply_inverse);
    /** @brief Return the number of stash entries. */
    std::size_t stash_count() const noexcept;
    /** @brief Return the number of undo records. */
    std::size_t undo_count() const noexcept;

    /** @brief Write the stash stack in versioned format (preserves LIFO order). */
    void write_stash_to(std::ostream& output) const;
    /** @brief Replace the stash stack from a stream; failed reads keep existing state. */
    void read_stash_from(std::istream& input);
    /** @brief Write the undo stack in versioned format (preserves LIFO order). */
    void write_undo_to(std::ostream& output) const;
    /** @brief Replace the undo stack from a stream; failed reads keep existing state. */
    void read_undo_from(std::istream& input);

    /** @brief Persist both stacks atomically to `<minigit_dir>/stash` and `<minigit_dir>/undo`. */
    void save_to(const std::filesystem::path& minigit_dir) const;
    /** @brief Load both stacks from `<minigit_dir>/stash` and `<minigit_dir>/undo` if present. */
    void load_from(const std::filesystem::path& minigit_dir);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
