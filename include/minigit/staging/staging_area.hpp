#pragma once

#include "minigit/model/commit.hpp"

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>

namespace minigit {

/** @brief Diagnostic for a staging operation that cannot be completed. */
struct StagingError {
    /** @brief Human-readable failure description. */
    std::string message;
};

/** @brief FIFO staging area backed by a custom queue. */
class StagingArea final : public FileRecordRange {
public:
    /** @brief Construct an empty staging queue rooted at a working directory. */
    explicit StagingArea(std::filesystem::path working_directory);
    /** @brief Destroy the queue and its entries. */
    ~StagingArea();
    /** @brief Staging queue ownership cannot be copied. */
    StagingArea(const StagingArea&) = delete;
    /** @brief Staging queue ownership cannot be copy-assigned. */
    StagingArea& operator=(const StagingArea&) = delete;
    /** @brief Transfer queue ownership. */
    StagingArea(StagingArea&& other) noexcept;
    /** @brief Move-assign queue ownership. */
    StagingArea& operator=(StagingArea&& other) noexcept;

    /**
     * @brief Verify and enqueue a file below the working-directory root.
     * @param relative_path Non-empty repository-relative path.
     * @return The staged record. If the path is already staged as an upsert,
     * returns its existing metadata without refreshing it or changing its position.
     * If a removal for the path is staged, verifies the file and replaces that
     * removal with fresh metadata at its existing queue position.
     * @throws std::invalid_argument If path is absolute or escapes the root.
     * @throws std::filesystem::filesystem_error If the file is missing or unreadable.
     */
    FileRecord add(const std::filesystem::path& relative_path);
    /**
     * @brief Stage removal of a repository-relative path without reading the file.
     * A staged record for the same path is replaced in place; otherwise a removal
     * marker is appended. Removing a path absent from the current snapshot is a no-op
     * when the change is applied at commit time.
     * @return The removal marker for the path.
     * @throws std::invalid_argument If path is empty, absolute, or escapes the root.
     */
    FileRecord remove(const std::filesystem::path& relative_path);
    /** @brief Remove and return the oldest record; throws if the queue is empty. */
    FileRecord remove_oldest();
    /** @brief Remove every queued entry. */
    void clear() noexcept;
    /** @brief Return the number of staged records. */
    std::size_t size() const noexcept;
    /** @brief Return whether the queue is empty. */
    bool empty() const noexcept;
    /**
     * @brief Visit staged changes front to rear without changing the queue.
     * @throws std::invalid_argument If visitor is empty.
     * Visitor exceptions propagate; queue state is unchanged.
     */
    void for_each(const Visitor& visitor) const override;
    /**
     * @brief Write the versioned UTF-8 staging format to a stream.
     * Format is `MINIGIT-STAGING 1\n`, a decimal record count and newline, then
     * for each record a line `<U|R> <size> <path-bytes> <checksum-bytes>\n`,
     * exactly the declared path bytes followed by checksum bytes and one newline.
     * `U` is an upsert; `R` is a removal and requires zero size and checksum length.
     * Path and checksum lengths count UTF-8 bytes; size is decimal file size.
     * Throws std::runtime_error if writing fails.
     */
    void write_to(std::ostream& output) const;
    /**
     * @brief Replace records from the versioned staging format.
     * Rejects unsupported versions, malformed records, duplicate paths, invalid
     * paths, truncated fields, and non-whitespace trailing data. A failed read
     * leaves the existing queue intact.
     * Throws std::runtime_error for malformed or incomplete input.
     */
    void read_from(std::istream& input);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
