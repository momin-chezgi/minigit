#pragma once

#include "minigit/model/commit.hpp"

#include <cstddef>
#include <filesystem>
#include <iosfwd>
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
     * @return Metadata for the staged file.
     * @throws std::invalid_argument If path is absolute or escapes the root.
     * @throws std::filesystem::filesystem_error If the file is missing or unreadable.
     * Duplicate paths are ignored and retain their current queue position.
     */
    FileRecord add(const std::filesystem::path& relative_path);
    /** @brief Remove and return the oldest record; throws if the queue is empty. */
    FileRecord remove_oldest();
    /** @brief Remove every queued entry. */
    void clear() noexcept;
    /** @brief Return the number of staged records. */
    std::size_t size() const noexcept;
    /** @brief Return whether the queue is empty. */
    bool empty() const noexcept;
    /** @brief Visit records front to rear without changing the queue. */
    void for_each(const Visitor& visitor) const override;
    /** @brief Write ordered records to a stream; throws if writing fails. */
    void write_to(std::ostream& output) const;
    /** @brief Replace records from a stream; throws on malformed input. */
    void read_from(std::istream& input);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minigit
