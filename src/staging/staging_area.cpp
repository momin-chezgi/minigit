#include "minigit/staging/staging_area.hpp"

#include "staging/detail/queue.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace minigit {
namespace {

// 64-bit FNV-1a constants: matches the shared repository checksum contract (D-009).
constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

const char* const kStagingFormatHeader = "MINIGIT-STAGING 1";

std::string to_hex_string(std::uint64_t value) {
    static constexpr char kHexDigits[] = "0123456789abcdef";
    std::string result(16, '0');
    for (int i = 15; i >= 0; --i) {
        result[static_cast<std::size_t>(i)] = kHexDigits[value & 0x0FULL];
        value >>= 4;
    }
    return result;
}

// Validate that a path stays inside the working root and normalize it
// to a clean repository-relative path with forward slashes (e.g. "dir/file.txt").
std::filesystem::path validate_and_normalize_path(const std::filesystem::path& relative_path) {
    if (relative_path.empty()) {
        throw std::invalid_argument("staged path must not be empty");
    }
    if (relative_path.is_absolute() || relative_path.has_root_name() || relative_path.has_root_directory()) {
        throw std::invalid_argument("staged path must be relative to the working directory");
    }

    // Reject trailing slashes such as "file.txt/" or "dir/".
    const std::string raw = relative_path.generic_string();
    if (!raw.empty() && raw.back() == '/') {
        throw std::invalid_argument("staged path must not end with a directory separator");
    }

    // Reject any ".." component so the path cannot escape the repository root.
    for (const auto& component : relative_path) {
        if (component == "..") {
            throw std::invalid_argument("staged path must not escape the working directory");
        }
    }

    const std::filesystem::path normalized = relative_path.lexically_normal();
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
    const std::filesystem::file_status st = std::filesystem::symlink_status(full_path, ec);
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

// Parse an unsigned decimal integer strictly (digits only, checks overflow).
bool parse_size(const std::string& token, std::size_t& out_value) {
    if (token.empty()) {
        return false;
    }
    std::size_t value = 0;
    for (char ch : token) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        const std::size_t digit = static_cast<std::size_t>(ch - '0');
        if (value > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }
    out_value = value;
    return true;
}

// Read one LF-terminated line strictly; throws on EOF before newline or stream failure.
std::string read_line_strict(std::istream& input, const char* error_message) {
    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error(error_message);
    }
    if (input.eof()) {
        throw std::runtime_error(error_message);
    }
    return line;
}

// Split a record header line into exactly 4 single-space-separated fields:
// "<U|R> <size> <path-bytes> <checksum-bytes>"
bool split_four_fields(
    const std::string& line,
    std::string& f1,
    std::string& f2,
    std::string& f3,
    std::string& f4) {

    const std::size_t s1 = line.find(' ');
    if (s1 == std::string::npos) return false;
    const std::size_t s2 = line.find(' ', s1 + 1);
    if (s2 == std::string::npos) return false;
    const std::size_t s3 = line.find(' ', s2 + 1);
    if (s3 == std::string::npos) return false;
    if (line.find(' ', s3 + 1) != std::string::npos) return false;

    f1 = line.substr(0, s1);
    f2 = line.substr(s1 + 1, s2 - s1 - 1);
    f3 = line.substr(s2 + 1, s3 - s2 - 1);
    f4 = line.substr(s3 + 1);
    return !f1.empty() && !f2.empty() && !f3.empty() && !f4.empty();
}

std::string read_exact_bytes(std::istream& input, std::size_t count, const char* error_message) {
    std::string data(count, '\0');
    if (count > 0) {
        input.read(&data[0], static_cast<std::streamsize>(count));
        if (input.gcount() != static_cast<std::streamsize>(count)) {
            throw std::runtime_error(error_message);
        }
    }
    return data;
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

    // If the path is already staged:
    // - as an upsert: keep its existing metadata and queue position.
    // - as a removal: replace that removal in place with fresh upsert metadata.
    for (auto it = impl_->queue.begin(); it != impl_->queue.end(); ++it) {
        if (it->path == canonical_path) {
            if (it->change == FileRecord::Change::upsert) {
                return *it;
            }
            *it = FileRecord{canonical_path, file_size, std::move(checksum), FileRecord::Change::upsert};
            return *it;
        }
    }

    FileRecord record{canonical_path, file_size, std::move(checksum), FileRecord::Change::upsert};
    impl_->queue.enqueue(record);
    return record;
}

FileRecord StagingArea::remove(const std::filesystem::path& relative_path) {
    if (!impl_) {
        throw std::logic_error("staging area is in a moved-from state");
    }

    const std::filesystem::path normalized = validate_and_normalize_path(relative_path);
    const std::string canonical_path = normalized.generic_string();
    const FileRecord removal{canonical_path, 0, "", FileRecord::Change::remove};

    // Replace an existing staged record in place so the path keeps one queue slot.
    for (auto it = impl_->queue.begin(); it != impl_->queue.end(); ++it) {
        if (it->path == canonical_path) {
            *it = removal;
            return *it;
        }
    }

    impl_->queue.enqueue(removal);
    return removal;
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

void StagingArea::write_to(std::ostream& output) const {
    if (!impl_) {
        throw std::logic_error("staging area is in a moved-from state");
    }

    output << kStagingFormatHeader << '\n' << impl_->queue.size() << '\n';
    for (auto it = impl_->queue.cbegin(); it != impl_->queue.cend(); ++it) {
        const bool is_remove = (it->change == FileRecord::Change::remove);
        const char kind = is_remove ? 'R' : 'U';
        const std::size_t rec_size = is_remove ? 0 : it->size_bytes;
        const std::string empty_checksum;
        const std::string& rec_checksum = is_remove ? empty_checksum : it->checksum;

        output << kind << ' '
               << rec_size << ' '
               << it->path.size() << ' '
               << rec_checksum.size() << '\n';
        output.write(it->path.data(), static_cast<std::streamsize>(it->path.size()));
        output.write(rec_checksum.data(), static_cast<std::streamsize>(rec_checksum.size()));
        output.put('\n');
    }

    if (!output.good()) {
        throw std::runtime_error("failed to write staging data to stream");
    }
}

void StagingArea::read_from(std::istream& input) {
    if (!impl_) {
        throw std::logic_error("staging area is in a moved-from state");
    }

    const std::string header = read_line_strict(input, "staging stream is missing header");
    if (header != kStagingFormatHeader) {
        throw std::runtime_error("unsupported or invalid staging format header");
    }

    const std::string count_line = read_line_strict(input, "staging stream is missing record count");
    std::size_t record_count = 0;
    if (!parse_size(count_line, record_count)) {
        throw std::runtime_error("invalid record count in staging stream");
    }

    // Load into a temporary queue so any failure leaves the existing queue untouched.
    Queue<FileRecord> loaded;

    for (std::size_t i = 0; i < record_count; ++i) {
        const std::string meta_line = read_line_strict(input, "unexpected end of staging record metadata");

        std::string kind_str;
        std::string size_str;
        std::string path_len_str;
        std::string checksum_len_str;
        if (!split_four_fields(meta_line, kind_str, size_str, path_len_str, checksum_len_str)) {
            throw std::runtime_error("malformed staging record metadata line");
        }
        if (kind_str != "U" && kind_str != "R") {
            throw std::runtime_error("invalid staging record type (expected U or R)");
        }

        std::size_t rec_size = 0;
        std::size_t path_len = 0;
        std::size_t checksum_len = 0;
        if (!parse_size(size_str, rec_size) ||
            !parse_size(path_len_str, path_len) ||
            !parse_size(checksum_len_str, checksum_len)) {
            throw std::runtime_error("invalid numeric field in staging record");
        }

        const bool is_remove = (kind_str == "R");
        if (is_remove && (rec_size != 0 || checksum_len != 0)) {
            throw std::runtime_error("removal record must have zero size and empty checksum");
        }

        const std::string path_str = read_exact_bytes(input, path_len, "truncated staging record path");
        const std::string checksum_str = read_exact_bytes(input, checksum_len, "truncated staging record checksum");

        char newline = '\0';
        if (!input.get(newline) || newline != '\n') {
            throw std::runtime_error("missing newline terminator after staging record");
        }

        // Validate path and reject unnormalized or escaping paths.
        std::filesystem::path normalized;
        try {
            normalized = validate_and_normalize_path(std::filesystem::path(path_str));
        } catch (const std::invalid_argument& ex) {
            throw std::runtime_error(std::string("invalid path in staging stream: ") + ex.what());
        }
        if (normalized.generic_string() != path_str) {
            throw std::runtime_error("non-canonical path in staging stream");
        }

        // Reject duplicate paths in the serialized queue.
        for (auto it = loaded.cbegin(); it != loaded.cend(); ++it) {
            if (it->path == path_str) {
                throw std::runtime_error("duplicate path in staging stream");
            }
        }

        loaded.enqueue(FileRecord{
            path_str,
            rec_size,
            checksum_str,
            is_remove ? FileRecord::Change::remove : FileRecord::Change::upsert
        });
    }

    // Reject any non-whitespace trailing data after the last declared record.
    char trailing = '\0';
    while (input.get(trailing)) {
        if (trailing != ' ' && trailing != '\n' && trailing != '\r' && trailing != '\t') {
            throw std::runtime_error("unexpected trailing data in staging stream");
        }
    }

    impl_->queue = std::move(loaded);
}

} // namespace minigit
