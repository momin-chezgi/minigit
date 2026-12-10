#include "src/repository/detail/repository_storage.hpp"
#include "src/repository/detail/fnv1a.hpp"

#include <charconv>
#include <chrono>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <cctype>
#include <cstddef>

namespace minigit::repository_detail {
namespace {
constexpr std::size_t kMaxMetadataStringBytes = static_cast<std::size_t>(16* 1024 * 1024);
constexpr std::size_t kMaxCollectionCount = 1000000;

void ensure(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

auto valid_utf8(const std::string& value) -> bool {
    for (std::size_t i = 0; i < value.size();) {
        auto c = static_cast<unsigned char>(value[i]);
        std::uint32_t code = 0;
        std::size_t width = 0;
        if (c < 0x80) { ++i; continue; }
        if (c >= 0xc2 && c <= 0xdf) { code = c & 0x1f; width = 2; }
        else if (c >= 0xe0 && c <= 0xef) { code = c & 0x0f; width = 3; }
        else if (c >= 0xf0 && c <= 0xf4) { code = c & 0x07; width = 4; }
        else return false;
        if (i + width > value.size()) return false;
        for (std::size_t j = 1; j < width; ++j) {
            auto continuation = static_cast<unsigned char>(value[i + j]);
            if ((continuation & 0xc0) != 0x80) return false;
            code = (code << 6) | (continuation & 0x3f);
        }
        if ((width == 3 && code < 0x800) ||
            (width == 4 && code < 0x10000) ||
            code > 0x10ffff ||
            (code >= 0xd800 && code <= 0xdfff))
            return false;
        i += width;
    }
    return true;
}

void write_string(std::ostream& out, std::string_view value) {
    ensure(valid_utf8(std::string(value)), "cannot encode invalid UTF-8");
    ensure(value.size() <= kMaxMetadataStringBytes, "metadata string too large");
    out << value.size() << '\n';
    if (!value.empty())
        out.write(value.data(), static_cast<std::streamsize>(value.size()));
    out.put('\n');
    ensure(out.good(), "failed to write repository metadata");
}

auto read_line(std::istream& in) -> std::string {
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error("truncated repository metadata");
    return line;
}

auto parse_decimal(std::string_view text, std::uint64_t limit =
    std::numeric_limits<std::uint64_t>::max()) -> std::uint64_t {
    ensure(!text.empty(), "empty decimal value");
    std::uint64_t value = 0;
    auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    ensure(result.ec == std::errc{} && result.ptr == text.data() + text.size(),
           "invalid decimal value");
    ensure(value <= limit, "decimal value out of range");
    return value;
}

auto read_string(std::istream& in) -> std::string {
    const std::string length_text = read_line(in);
    const auto length = parse_decimal(length_text, kMaxMetadataStringBytes);
    std::string value(static_cast<std::size_t>(length), '\0');
    if (!value.empty()) {
        in.read(value.data(), static_cast<std::streamsize>(value.size()));
        ensure(in.gcount() == static_cast<std::streamsize>(value.size()),
               "truncated metadata string");
    }
    char terminator = '\0';
    in.get(terminator);
    ensure(terminator == '\n', "metadata string has no terminating newline");
    ensure(valid_utf8(value), "invalid UTF-8 metadata");
    return value;
}

void write_count(std::ostream& out, std::size_t count) {
    ensure(count <= kMaxCollectionCount, "collection count too large");
    out << count << '\n';
    ensure(out.good(), "failed to write repository count");
}

auto read_count(std::istream& in) -> std::size_t {
    const auto value = parse_decimal(read_line(in), kMaxCollectionCount);
    return static_cast<std::size_t>(value);
}

void reject_trailing(std::istream& in) {
    char c;
    while (in.get(c)) {
        if (!std::isspace(static_cast<unsigned char>(c)))
            throw std::runtime_error("trailing non-whitespace repository data");
    }
}

bool contains_string(const ValueList<std::string>& values,
                     const std::string& value) {
    for (const auto& item : values)
        if (item == value) return true;
    return false;
}

bool valid_relative_path(const std::string& path) {
    if (path.empty()) return false;
    std::filesystem::path p(path);
    if (p.is_absolute()) return false;
    for (const auto& component : p)
        if (component == "." || component == "..") return false;
    if (path.find('\0') != std::string::npos) return false;
    return true;
}

bool valid_commit_id(const std::string& id) {
    if (id.size() < 2 || id[0] != 'c') return false;
    for (std::size_t i = 1; i < id.size(); ++i)
        if (id[i] < '0' || id[i] > '9') return false;
    return id != "c0";
}

bool valid_digest(const std::string& digest) {
    if (digest.size() != 16) return false;
    for (char c : digest)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

void write_config(const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    ensure(static_cast<bool>(out), "unable to write repository config");
    out << "MINIGIT-CONFIG 1\n";
    out << "counter-id-format 1\n";
    out << "payload-digest fnv1a-64\n";
    ensure(out.good(), "failed to write repository config");
}

void read_config(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    ensure(static_cast<bool>(in), "unable to open repository config");
    ensure(read_line(in) == "MINIGIT-CONFIG 1", "unsupported repository config");
    ensure(read_line(in) == "counter-id-format 1", "unsupported commit ID format");
    ensure(read_line(in) == "payload-digest fnv1a-64", "unsupported payload digest");
    reject_trailing(in);
}

void write_state(std::ostream& out, const RepositoryState& state) {
    ensure(state.branches.size() <= kMaxCollectionCount, "too many branches");
    ensure(state.commits.size() <= kMaxCollectionCount, "too many commits");
    out << "MINIGIT-STATE 1\n";
    write_string(out, state.active_branch);
    out << state.next_commit_number << '\n';
    write_count(out, state.branches.size());
    ValueList<std::string> branch_names;
    for (const auto& branch : state.branches) {
        ensure(!contains_string(branch_names, branch.name), "duplicate branch");
        branch_names.push_back(branch.name);
        write_string(out, branch.name);
        write_string(out, branch.tip_id);
    }
    write_count(out, state.commits.size());
    ValueList<std::string> commit_ids;
    for (const auto& commit : state.commits) {
        ensure(valid_commit_id(commit.info.id), "invalid commit ID");
        ensure(!contains_string(commit_ids, commit.info.id), "duplicate commit ID");
        commit_ids.push_back(commit.info.id);
        write_string(out, commit.info.id);
    }
}

auto read_state(std::istream& in) -> RepositoryState {
    ensure(read_line(in) == "MINIGIT-STATE 1", "unsupported repository state");
    RepositoryState state;
    state.active_branch = read_string(in);
    state.next_commit_number = parse_decimal(read_line(in),
        std::numeric_limits<std::uint64_t>::max());
    const auto branch_count = read_count(in);
    ValueList<std::string> branch_names;
    for (std::size_t i = 0; i < branch_count; ++i) {
        BranchInfo branch;
        branch.name = read_string(in);
        branch.tip_id = read_string(in);
        ensure(!branch.name.empty() &&
               !contains_string(branch_names, branch.name),
               "duplicate or empty branch");
        branch_names.push_back(branch.name);
        state.branches.push_back(std::move(branch));
    }
    const auto commit_count = read_count(in);
    ValueList<std::string> commit_ids;
    for (std::size_t i = 0; i < commit_count; ++i) {
        const std::string id = read_string(in);
        ensure(valid_commit_id(id) && !contains_string(commit_ids, id),
               "invalid or duplicate commit ID");
        commit_ids.push_back(id);
        StoredCommit commit;
        commit.info.id = id;
        state.commits.push_back(std::move(commit));
    }
    reject_trailing(in);
    bool active_found = false;
    for (const auto& branch : state.branches) {
        if (branch.name == state.active_branch) active_found = true;
        if (!branch.tip_id.empty())
            ensure(contains_string(commit_ids, branch.tip_id),
                   "invalid branch reference");
    }
    ensure(active_found, "HEAD names an unknown branch");
    return state;
}

void write_commit(const std::filesystem::path& path, const StoredCommit& commit) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    ensure(static_cast<bool>(out), "unable to write commit metadata");
    out << "MINIGIT-COMMIT 1\n";
    write_string(out, commit.info.id);
    write_string(out, commit.info.parent_id);
    ensure(!commit.info.timestamp.time_since_epoch().count() ||
           commit.info.timestamp.time_since_epoch().count() <=
               std::numeric_limits<std::int64_t>::max(),
           "invalid commit timestamp");
    const auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(
        commit.info.timestamp.time_since_epoch()).count();
    out << nanos << '\n';
    write_string(out, commit.info.message);
    ensure(commit.files.size() <= kMaxCollectionCount, "too many snapshot files");
    write_count(out, commit.files.size());
    ValueList<std::string> paths;
    for (const auto& file : commit.files) {
        ensure(file.record.change == FileRecord::Change::upsert, "snapshot has remove change");
        ensure(valid_relative_path(file.record.path),
               "invalid snapshot path");
        ensure(!contains_string(paths, file.record.path), "duplicate snapshot path");
        paths.push_back(file.record.path);
        ensure(file.record.size_bytes <= std::numeric_limits<std::uint64_t>::max(),
               "snapshot size out of range");
        ensure(valid_digest(file.record.checksum), "invalid snapshot digest");
        ensure(file.record.checksum == fnv1a_hex(file.bytes),
               "snapshot checksum mismatch");
        ensure(file.record.size_bytes == file.bytes.size(),
               "snapshot size mismatch");
        write_string(out, file.record.path);
        out << file.record.size_bytes << '\n';
        out << file.record.checksum << '\n';
        ensure(out.good(), "failed to write commit metadata");
    }
}

auto read_commit(const std::filesystem::path& path) -> StoredCommit {
    std::ifstream in(path, std::ios::binary);
    ensure(static_cast<bool>(in), "unable to open commit metadata");
    ensure(read_line(in) == "MINIGIT-COMMIT 1", "unsupported commit metadata");
    StoredCommit commit;
    commit.info.id = read_string(in);
    commit.info.parent_id = read_string(in);
    ensure(valid_commit_id(commit.info.id), "invalid commit ID");
    const std::string timestamp_text = read_line(in);
    ensure(!timestamp_text.empty() && timestamp_text.front() != '+',
           "invalid commit timestamp");
    std::int64_t nanos = 0;
    auto result = std::from_chars(timestamp_text.data(),
                                  timestamp_text.data() + timestamp_text.size(), nanos);
    ensure(result.ec == std::errc{} &&
           result.ptr == timestamp_text.data() + timestamp_text.size(),
           "invalid commit timestamp");
    commit.info.timestamp = std::chrono::system_clock::time_point(
        std::chrono::nanoseconds(nanos));
    commit.info.message = read_string(in);
    ensure(!commit.info.message.empty(), "empty commit message");
    const auto file_count = read_count(in);
    ValueList<std::string> paths;
    for (std::size_t i = 0; i < file_count; ++i) {
        StoredFile file;
        file.record.change = FileRecord::Change::upsert;
        file.record.path = read_string(in);
        ensure(valid_relative_path(file.record.path) &&
               !contains_string(paths, file.record.path),
               "invalid or duplicate snapshot path");
        paths.push_back(file.record.path);
        file.record.size_bytes = static_cast<std::size_t>(
            parse_decimal(read_line(in), std::numeric_limits<std::size_t>::max()));
        file.record.checksum = read_line(in);
        ensure(valid_digest(file.record.checksum), "invalid snapshot digest");
        commit.files.push_back(std::move(file));
    }
    reject_trailing(in);
    return commit;
}

void write_payload(const std::filesystem::path& path, const std::string& bytes) {
    if (std::filesystem::exists(path)) {
        std::ifstream input(path, std::ios::binary);
        ensure(static_cast<bool>(input), "unable to open existing repository payload");
        std::string existing((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
        ensure(!input.bad(), "failed to read existing repository payload");
        ensure(existing == bytes, "repository payload digest collision");
        return;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    ensure(static_cast<bool>(out), "unable to write repository payload");
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    ensure(out.good(), "failed to write repository payload");
}

void atomic_replace_file(const std::filesystem::path& source,
                         const std::filesystem::path& destination) {
    std::error_code error;
    std::filesystem::rename(source, destination, error);
    if (error) throw std::filesystem::filesystem_error(
        "unable to atomically replace repository state", source, destination, error);
}

} // namespace

void initialize(const std::filesystem::path& metadata_directory) {
    std::filesystem::create_directories(metadata_directory);
    std::filesystem::create_directory(metadata_directory / "commits");
    std::filesystem::create_directory(metadata_directory / "tmp");
    write_config(metadata_directory / "config");
    RepositoryState state;
    state.active_branch = "main";
    state.next_commit_number = 1;
    state.branches.push_back({"main", ""});
    std::ofstream out(metadata_directory / "state", std::ios::binary | std::ios::trunc);
    ensure(static_cast<bool>(out), "unable to write repository state");
    write_state(out, state);
}

auto load(const std::filesystem::path& metadata_directory) -> RepositoryState {
    read_config(metadata_directory / "config");
    std::ifstream state_in(metadata_directory / "state", std::ios::binary);
    ensure(static_cast<bool>(state_in), "unable to open repository state");
    RepositoryState state = read_state(state_in);

    ValueList<std::string> loaded_ids;
    ValueList<StoredCommit> commits;
    std::uint64_t max_commit_number = 0;
    for (const auto& placeholder : state.commits) {
        const auto commit_directory = metadata_directory / "commits" / placeholder.info.id;
        StoredCommit commit = read_commit(commit_directory / "metadata");
        ensure(commit.info.id == placeholder.info.id, "commit ID metadata mismatch");
        const auto commit_number =
            parse_decimal(std::string_view(commit.info.id).substr(1));
        if (commit_number > max_commit_number)
            max_commit_number = commit_number;
        if (!commit.info.parent_id.empty()) {
            ensure(contains_string(loaded_ids, commit.info.parent_id),
                   "commit parent is not loaded");
        } else {
            ensure(commits.empty(), "root commit must be first");
        }
        ensure(commit.info.message.size() <= kMaxMetadataStringBytes,
               "commit message too large");
        for (auto& file : commit.files) {
            ensure(valid_relative_path(file.record.path),
                   "invalid payload path");
            const auto payload = commit_directory / "files" /
                                 (file.record.checksum + ".bin");
            std::ifstream input(payload, std::ios::binary);
            ensure(static_cast<bool>(input), "unable to open repository payload");
            std::string bytes((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
            ensure(!input.bad(), "failed to read repository payload");
            ensure(bytes.size() == file.record.size_bytes &&
                   fnv1a_hex(bytes) == file.record.checksum,
                   "repository payload validation failed");
            file.bytes = std::move(bytes);
        }
        loaded_ids.push_back(commit.info.id);
        commits.push_back(std::move(commit));
    }
    state.commits = std::move(commits);
    ensure(state.next_commit_number > max_commit_number,
           "commit counter collides with persisted IDs");
    return state;
}

void save(const std::filesystem::path& metadata_directory,
          const RepositoryState& state) {
    const auto commits_directory = metadata_directory / "commits";
    const auto tmp_directory = metadata_directory / "tmp";
    ensure(std::filesystem::is_directory(tmp_directory),
           "repository tmp directory is missing");
    for (const auto& commit : state.commits) {
        ensure(valid_commit_id(commit.info.id), "invalid commit ID");
        const auto final_directory = commits_directory / commit.info.id;
        if (std::filesystem::exists(final_directory)) {
            StoredCommit existing = read_commit(final_directory / "metadata");
            ensure(existing.info.id == commit.info.id &&
                   existing.info.parent_id == commit.info.parent_id &&
                   existing.info.message == commit.info.message &&
                   existing.info.timestamp == commit.info.timestamp &&
                   existing.files.size() == commit.files.size(),
                   "unreferenced commit directory conflicts");
            continue;
        }

        std::error_code tmp_error;
        auto unique = "commit-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count());
        auto temporary = tmp_directory / unique;
        ensure(!std::filesystem::exists(temporary), "temporary commit name collision");
        std::filesystem::create_directory(temporary, tmp_error);
        ensure(!tmp_error, "unable to create temporary commit directory");
        std::filesystem::create_directory(temporary / "files", tmp_error);
        ensure(!tmp_error, "unable to create temporary payload directory");
        write_commit(temporary / "metadata", commit);
        for (const auto& file : commit.files) {
            const auto payload = temporary / "files" /
                                 (file.record.checksum + ".bin");
            write_payload(payload, file.bytes);
        }
        std::error_code rename_error;
        std::filesystem::rename(temporary, final_directory, rename_error);
        if (rename_error) {
            std::filesystem::remove_all(temporary);
            throw std::filesystem::filesystem_error(
                "unable to publish commit directory", temporary, final_directory,
                rename_error);
        }
    }

    const auto state_temp = metadata_directory /
        ("state.tmp-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::ofstream out(state_temp, std::ios::binary | std::ios::trunc);
    ensure(static_cast<bool>(out), "unable to create temporary repository state");
    write_state(out, state);
    out.close();
    atomic_replace_file(state_temp, metadata_directory / "state");
}

} // namespace minigit::repository_detail
