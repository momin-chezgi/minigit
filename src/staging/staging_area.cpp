#include "minigit/staging/staging_area.hpp"

#include "staging/detail/queue.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace minigit {
namespace {

// 64-bit FNV-1a constants: simple, deterministic checksum with no external libraries.
constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

std::string to_hex_string(std::uint64_t value) {
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string result(16, '0');
    for (int i = 15; i >= 0; --i) {
        result[static_cast<std::size_t>(i)] = kHexDigits[value & 0x0FULL];
        value >>= 4;
    }
    return result;
}

// Validate that a path stays inside the working root and convert it to a
// clean repository-relative path with forward slashes (e.g. "dir/file.txt").
std::filesystem::path validate_and_normalize_path(const std::filesystem::path& relative_path) {
    if (relative_path.empty()) {
        throw std::invalid_argument("staged path must not be empty");
    }
    if (relative_path.is_absolute() || relative_path.has_root_name() || relative_path.has_root_directory()) {
        throw std::invalid_argument("staged path must be relative to the working directory");
    }

    // Reject any ".." component so the path cannot escape the repository root.
    for (const auto& component : relative_path) {
        if (component == "..") {
            throw std::invalid_argument("staged path must not escape the working directory");
        }
    }

    std::filesystem::path normalized = relative_path.lexically_normal();

    // Remove a trailing empty component if the input ended with a slash (e.g. "dir/").
    if (!normalized.empty() && normalized.filename().empty()) {
        normalized = normalized.parent_path();
    }

    if (normalized.empty() || normalized == ".") {
        throw std::invalid_argument("staged path must point to a file inside the working directory");
    }

    // Never allow staging internal repository metadata under .minigit.
    auto first_component = normalized.begin();
    if (first_component != normalized.end() && *first_component == ".minigit") {
        throw std::invalid_argument("internal .minigit files cannot be staged");
    }

    return normalized;
}

// Read the file in binary mode to compute its exact byte size and FNV-1a checksum.
void measure_file(
    const std::filesystem::path& full_path,
    std::size_t& out_size_bytes,
    std::string& out_checksum) {

    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(full_path, ec);
    if (ec || !std::filesystem::exists(st)) {
        throw std::filesystem::filesystem_error(
            "staged file does not exist",
            full_path,
            ec ? ec : std::make_error_code(std::errc::no_such_file_or_directory));
    }
    if (!std::filesystem::is_regular_file(st)) {
        throw std::filesystem::filesystem_error(
            "staged path is not a regular file",
            full_path,
            std::make_error_code(std::errc::invalid_argument));
    }

    std::ifstream input(full_path, std::ios::binary);
    if (!input.is_open()) {
        throw std::filesystem::filesystem_error(
            "unable to open staged file for reading",
            full_path,
            std::make_error_code(std::errc::permission_denied));
    }

    std::uint64_t hash = kFnvOffsetBasis;
    std::size_t total_bytes = 0;
    char buffer[4096];

    while (input.read(buffer, sizeof(buffer)) || input.gcount() > 0) {
        const std::streamsize bytes_read = input.gcount();
        for (std::streamsize i = 0; i < bytes_read; ++i) {
            hash ^= static_cast<unsigned char>(buffer[i]);
            hash *= kFnvPrime;
        }
        total_bytes += static_cast<std::size_t>(bytes_read);
    }

    if (input.bad()) {
        throw std::filesystem::filesystem_error(
            "error occurred while reading staged file",
            full_path,
            std::make_error_code(std::errc::io_error));
    }

    out_size_bytes = total_bytes;
    out_checksum = to_hex_string(hash);
}

} // namespace

struct StagingArea::Impl {
    std::filesystem::path working_directory;
    Queue<FileRecord> queue;

    explicit Impl(std::filesystem::path root)
        : working_directory(std::move(root)) {}
};

StagingArea::StagingArea(std::filesystem::path working_directory)
    : impl_(std::make_unique<Impl>(std::move(working_directory))) {}

StagingArea::~StagingArea() = default;

StagingArea::StagingArea(StagingArea&& other) noexcept = default;

StagingArea& StagingArea::operator=(StagingArea&& other) noexcept = default;

FileRecord StagingArea::add(const std::filesystem::path& relative_path) {
    if (!impl_) {
        throw std::logic_error("staging area is in a moved-from state");
    }

    const std::filesystem::path normalized = validate_and_normalize_path(relative_path);
    const std::string canonical_path = normalized.generic_string();
    const std::filesystem::path full_path = impl_->working_directory / normalized;

    std::size_t file_size = 0;
    std::string checksum;
    measure_file(full_path, file_size, checksum);

    // Duplicate paths are ignored and keep their current position in the FIFO queue.
    for (auto it = impl_->queue.cbegin(); it != impl_->queue.cend(); ++it) {
        if (it->path == canonical_path) {
            return *it;
        }
    }

    FileRecord record{canonical_path, file_size, std::move(checksum)};
    impl_->queue.enqueue(record);
    return record;
}

FileRecord StagingArea::remove_oldest() {
    if (!impl_ || impl_->queue.is_empty()) {
        throw std::runtime_error("staging area is empty");
    }
    return impl_->queue.dequeue();
}

void StagingArea::clear() noexcept {
    if (impl_) {
        impl_->queue.dequeue_all();
    }
}

std::size_t StagingArea::size() const noexcept {
    return impl_ ? impl_->queue.size() : 0;
}

bool StagingArea::empty() const noexcept {
    return !impl_ || impl_->queue.is_empty();
}

void StagingArea::for_each(const Visitor& visitor) const {
    if (!visitor) {
        throw std::invalid_argument("staging visitor must not be empty");
    }
    if (!impl_) {
        return;
    }

    // Non-destructive traversal using our custom Queue ConstIterator.
    for (auto it = impl_->queue.cbegin(); it != impl_->queue.cend(); ++it) {
        visitor(*it);
    }
}

void StagingArea::write_to(std::ostream&) const {
    throw std::runtime_error("staging serialization is not implemented in Phase 1");
}

void StagingArea::read_from(std::istream&) {
    throw std::runtime_error("staging serialization is not implemented in Phase 1");
}

} // namespace minigit
