#include "minigit/stash/stash_manager.hpp"

#include "staging/detail/queue.hpp"
#include "stash/detail/stack.hpp"

#include <filesystem>
#include <fstream>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace minigit {
namespace {

const char* const kSnapshotFormatHeader = "MINIGIT-SNAPSHOT 1";
const char* const kStashFormatHeader = "MINIGIT-STASH 1";
const char* const kUndoFormatHeader = "MINIGIT-UNDO 1";

// Singly linked list node for captured file contents (no STL containers).
struct FileEntryNode {
    std::string path;
    std::string content;
    FileEntryNode* next = nullptr;

    FileEntryNode(std::string file_path, std::string file_content)
        : path(std::move(file_path)), content(std::move(file_content)) {}
};

// Simple singly linked list node used when collecting paths during restore.
struct PathNode {
    std::filesystem::path path;
    PathNode* next = nullptr;

    explicit PathNode(std::filesystem::path value) : path(std::move(value)) {}
};

void destroy_file_list(FileEntryNode* head) noexcept {
    while (head != nullptr) {
        FileEntryNode* old = head;
        head = head->next;
        delete old;
    }
}

void destroy_path_list(PathNode* head) noexcept {
    while (head != nullptr) {
        PathNode* old = head;
        head = head->next;
        delete old;
    }
}

bool is_minigit_path(const std::filesystem::path& relative_path) {
    auto it = relative_path.begin();
    return it != relative_path.end() && *it == ".minigit";
}

bool is_valid_snapshot_path(const std::string& path_str) {
    if (path_str.empty()) {
        return false;
    }
    if (path_str.back() == '/') {
        return false;
    }

    const std::filesystem::path p(path_str);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return false;
    }
    for (const auto& component : p) {
        if (component == ".." || component == ".") {
            return false;
        }
    }
    if (is_minigit_path(p)) {
        return false;
    }
    return p.lexically_normal().generic_string() == path_str;
}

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

std::string read_line_strict(std::istream& input, const char* error_message) {
    std::string line;
    if (!std::getline(input, line) || input.eof()) {
        throw std::runtime_error(error_message);
    }
    return line;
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

void expect_newline(std::istream& input, const char* error_message) {
    char ch = '\0';
    if (!input.get(ch) || ch != '\n') {
        throw std::runtime_error(error_message);
    }
}

void reject_trailing_non_whitespace(std::istream& input, const char* error_message) {
    char trailing = '\0';
    while (input.get(trailing)) {
        if (trailing != ' ' && trailing != '\n' && trailing != '\r' && trailing != '\t') {
            throw std::runtime_error(error_message);
        }
    }
}

bool split_two_fields(const std::string& line, std::string& f1, std::string& f2) {
    const std::size_t s1 = line.find(' ');
    if (s1 == std::string::npos || line.find(' ', s1 + 1) != std::string::npos) {
        return false;
    }
    f1 = line.substr(0, s1);
    f2 = line.substr(s1 + 1);
    return !f1.empty() && !f2.empty();
}

bool split_three_fields(const std::string& line, std::string& f1, std::string& f2, std::string& f3) {
    const std::size_t s1 = line.find(' ');
    if (s1 == std::string::npos) return false;
    const std::size_t s2 = line.find(' ', s1 + 1);
    if (s2 == std::string::npos || line.find(' ', s2 + 1) != std::string::npos) return false;
    f1 = line.substr(0, s1);
    f2 = line.substr(s1 + 1, s2 - s1 - 1);
    f3 = line.substr(s2 + 1);
    return !f1.empty() && !f2.empty() && !f3.empty();
}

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
    if (s3 == std::string::npos || line.find(' ', s3 + 1) != std::string::npos) return false;

    f1 = line.substr(0, s1);
    f2 = line.substr(s1 + 1, s2 - s1 - 1);
    f3 = line.substr(s2 + 1, s3 - s2 - 1);
    f4 = line.substr(s3 + 1);
    return !f1.empty() && !f2.empty() && !f3.empty() && !f4.empty();
}

std::string read_binary_file(const std::filesystem::path& full_path) {
    std::ifstream input(full_path, std::ios::binary);
    if (!input.is_open()) {
        throw std::filesystem::filesystem_error(
            "unable to open file for snapshot capture",
            full_path,
            std::make_error_code(std::errc::permission_denied));
    }

    std::string content;
    char buffer[4096];
    while (input.read(buffer, sizeof(buffer)) || input.gcount() > 0) {
        content.append(buffer, static_cast<std::size_t>(input.gcount()));
    }
    if (input.bad()) {
        throw std::filesystem::filesystem_error(
            "error reading file during snapshot capture",
            full_path,
            std::make_error_code(std::errc::io_error));
    }
    return content;
}

bool contains_snapshot_path(const FileEntryNode* head, const std::string& target) {
    for (const FileEntryNode* node = head; node != nullptr; node = node->next) {
        if (node->path == target) {
            return true;
        }
    }
    return false;
}

// Recursively remove empty subdirectories below root while skipping .minigit.
void remove_empty_directories(const std::filesystem::path& dir, bool is_root) {
    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(dir, ec);
         !ec && it != std::filesystem::directory_iterator();
         it.increment(ec)) {
        const std::filesystem::path child = it->path();
        if (is_root && child.filename() == ".minigit") {
            continue;
        }
        std::error_code status_ec;
        const auto st = std::filesystem::symlink_status(child, status_ec);
        if (!status_ec && std::filesystem::is_directory(st)) {
            remove_empty_directories(child, false);
        }
    }

    if (!is_root) {
        std::error_code empty_ec;
        if (std::filesystem::is_empty(dir, empty_ec) && !empty_ec) {
            std::error_code rm_ec;
            std::filesystem::remove(dir, rm_ec);
        }
    }
}

void write_staging_records(std::ostream& output, const Queue<FileRecord>& records) {
    output << records.size() << '\n';
    for (auto it = records.cbegin(); it != records.cend(); ++it) {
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
}

Queue<FileRecord> read_staging_records(std::istream& input) {
    const std::string count_line = read_line_strict(input, "snapshot missing staging record count");
    std::size_t count = 0;
    if (!parse_size(count_line, count)) {
        throw std::runtime_error("invalid staging record count in snapshot");
    }

    Queue<FileRecord> loaded;
    for (std::size_t i = 0; i < count; ++i) {
        const std::string meta = read_line_strict(input, "unexpected end of snapshot staging metadata");
        std::string kind_str, size_str, path_len_str, checksum_len_str;
        if (!split_four_fields(meta, kind_str, size_str, path_len_str, checksum_len_str)) {
            throw std::runtime_error("malformed staging metadata in snapshot");
        }
        if (kind_str != "U" && kind_str != "R") {
            throw std::runtime_error("invalid staging change type in snapshot");
        }

        std::size_t rec_size = 0;
        std::size_t path_len = 0;
        std::size_t checksum_len = 0;
        if (!parse_size(size_str, rec_size) ||
            !parse_size(path_len_str, path_len) ||
            !parse_size(checksum_len_str, checksum_len)) {
            throw std::runtime_error("invalid numeric field in snapshot staging record");
        }

        const bool is_remove = (kind_str == "R");
        if (is_remove && (rec_size != 0 || checksum_len != 0)) {
            throw std::runtime_error("removal staging record in snapshot must have zero size and checksum");
        }

        const std::string path_str = read_exact_bytes(input, path_len, "truncated staging path in snapshot");
        const std::string checksum_str = read_exact_bytes(input, checksum_len, "truncated staging checksum in snapshot");
        expect_newline(input, "missing newline after snapshot staging record");

        if (!is_valid_snapshot_path(path_str)) {
            throw std::runtime_error("invalid staging path in snapshot");
        }
        for (auto it = loaded.cbegin(); it != loaded.cend(); ++it) {
            if (it->path == path_str) {
                throw std::runtime_error("duplicate staging path in snapshot");
            }
        }

        loaded.enqueue(FileRecord{
            path_str,
            rec_size,
            checksum_str,
            is_remove ? FileRecord::Change::remove : FileRecord::Change::upsert
        });
    }
    return loaded;
}

// Atomically write a file by writing to <target>.tmp first and then renaming.
void write_file_atomically(
    const std::filesystem::path& target,
    const std::function<void(std::ostream&)>& writer) {

    const std::filesystem::path temp_path = target.string() + ".tmp";
    {
        std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            throw std::runtime_error("unable to open temporary file for writing: " + temp_path.string());
        }
        writer(out);
        out.flush();
        if (!out.good()) {
            throw std::runtime_error("failed while writing temporary file: " + temp_path.string());
        }
    }

    std::error_code ec;
    std::filesystem::rename(temp_path, target, ec);
    if (ec) {
        std::error_code rm_ec;
        std::filesystem::remove(temp_path, rm_ec);
        throw std::runtime_error("failed to atomically replace file: " + target.string());
    }
}

} // namespace

struct WorkingSnapshot::Impl {
    FileEntryNode* files_head = nullptr;
    FileEntryNode* files_tail = nullptr;
    std::size_t file_count = 0;
    Queue<FileRecord> staged_records;

    Impl() = default;

    Impl(const Impl& other) : staged_records(other.staged_records) {
        try {
            for (const FileEntryNode* node = other.files_head; node != nullptr; node = node->next) {
                append_file(node->path, node->content);
            }
        } catch (...) {
            destroy_file_list(files_head);
            files_head = nullptr;
            files_tail = nullptr;
            file_count = 0;
            throw;
        }
    }

    ~Impl() {
        destroy_file_list(files_head);
    }

    void append_file(std::string path, std::string content) {
        FileEntryNode* node = new FileEntryNode(std::move(path), std::move(content));
        if (files_tail == nullptr) {
            files_head = files_tail = node;
        } else {
            files_tail->next = node;
            files_tail = node;
        }
        ++file_count;
    }
};

WorkingSnapshot::WorkingSnapshot() : impl_(std::make_unique<Impl>()) {}

WorkingSnapshot::~WorkingSnapshot() = default;

WorkingSnapshot::WorkingSnapshot(const WorkingSnapshot& other)
    : impl_(other.impl_ ? std::make_unique<Impl>(*other.impl_) : std::make_unique<Impl>()) {}

WorkingSnapshot& WorkingSnapshot::operator=(const WorkingSnapshot& other) {
    if (this != &other) {
        WorkingSnapshot copy(other);
        *this = std::move(copy);
    }
    return *this;
}

WorkingSnapshot::WorkingSnapshot(WorkingSnapshot&& other) noexcept = default;

WorkingSnapshot& WorkingSnapshot::operator=(WorkingSnapshot&& other) noexcept = default;

WorkingSnapshot WorkingSnapshot::capture(
    const std::filesystem::path& root,
    const StagingArea& staging) {

    std::error_code ec;
    const auto root_status = std::filesystem::status(root, ec);
    if (ec || !std::filesystem::exists(root_status) || !std::filesystem::is_directory(root_status)) {
        throw std::filesystem::filesystem_error(
            "snapshot root directory does not exist",
            root,
            ec ? ec : std::make_error_code(std::errc::not_a_directory));
    }

    WorkingSnapshot snapshot;

    // Walk working directory recursively while excluding .minigit and symlinks.
    std::filesystem::recursive_directory_iterator it(
        root, std::filesystem::directory_options::none);
    const std::filesystem::recursive_directory_iterator end;

    while (it != end) {
        const std::filesystem::path entry_path = it->path();
        const std::filesystem::path relative = entry_path.lexically_relative(root);

        if (is_minigit_path(relative)) {
            it.disable_recursion_pending();
            ++it;
            continue;
        }

        const auto st = std::filesystem::symlink_status(entry_path);
        if (std::filesystem::is_symlink(st)) {
            ++it;
            continue;
        }

        if (std::filesystem::is_regular_file(st)) {
            std::string rel_str = relative.generic_string();
            std::string bytes = read_binary_file(entry_path);
            snapshot.impl_->append_file(std::move(rel_str), std::move(bytes));
        }

        ++it;
    }

    // Capture staging queue in FIFO order without modifying the caller's staging area.
    staging.for_each([&](const FileRecord& record) {
        snapshot.impl_->staged_records.enqueue(record);
    });

    return snapshot;
}

void WorkingSnapshot::restore(const std::filesystem::path& root, StagingArea& staging) const {
    if (!impl_) {
        throw std::runtime_error("cannot restore from a moved-from snapshot");
    }

    std::error_code ec;
    const auto root_status = std::filesystem::status(root, ec);
    if (ec || !std::filesystem::exists(root_status) || !std::filesystem::is_directory(root_status)) {
        throw std::runtime_error("restore root directory does not exist: " + root.string());
    }

    // Validate every path in the snapshot before touching the filesystem.
    for (const FileEntryNode* node = impl_->files_head; node != nullptr; node = node->next) {
        if (!is_valid_snapshot_path(node->path)) {
            throw std::runtime_error("snapshot contains an unsafe path: " + node->path);
        }
    }

    // Step 1: Collect existing working files (excluding .minigit) and remove
    // those that are absent from the snapshot.
    PathNode* to_delete_head = nullptr;
    try {
        std::filesystem::recursive_directory_iterator it(
            root, std::filesystem::directory_options::none, ec);
        if (ec) {
            throw std::runtime_error("failed to scan working directory during restore");
        }
        const std::filesystem::recursive_directory_iterator end;

        while (it != end) {
            const std::filesystem::path entry_path = it->path();
            const std::filesystem::path relative = entry_path.lexically_relative(root);

            if (is_minigit_path(relative)) {
                it.disable_recursion_pending();
                it.increment(ec);
                if (ec) {
                    throw std::runtime_error("failed while walking working directory during restore");
                }
                continue;
            }

            std::error_code st_ec;
            const auto st = std::filesystem::symlink_status(entry_path, st_ec);
            if (st_ec) {
                throw std::runtime_error("failed to inspect path during restore: " + entry_path.string());
            }

            if (std::filesystem::is_regular_file(st) || std::filesystem::is_symlink(st)) {
                const std::string rel_str = relative.generic_string();
                if (!contains_snapshot_path(impl_->files_head, rel_str)) {
                    PathNode* node = new PathNode(entry_path);
                    node->next = to_delete_head;
                    to_delete_head = node;
                }
            }

            it.increment(ec);
            if (ec) {
                throw std::runtime_error("failed while walking working directory during restore");
            }
        }

        for (const PathNode* node = to_delete_head; node != nullptr; node = node->next) {
            std::error_code rm_ec;
            std::filesystem::remove(node->path, rm_ec);
            if (rm_ec) {
                throw std::runtime_error("failed to remove file during restore: " + node->path.string());
            }
        }
    } catch (...) {
        destroy_path_list(to_delete_head);
        throw;
    }
    destroy_path_list(to_delete_head);

    // Step 2: Recreate every captured file and its parent directories.
    for (const FileEntryNode* node = impl_->files_head; node != nullptr; node = node->next) {
        const std::filesystem::path target = root / std::filesystem::path(node->path);

        if (target.has_parent_path()) {
            std::error_code dir_ec;
            std::filesystem::create_directories(target.parent_path(), dir_ec);
            if (dir_ec) {
                throw std::runtime_error("failed to create parent directory: " + target.parent_path().string());
            }
        }

        // If a directory currently occupies the file path, remove it first.
        std::error_code st_ec;
        const auto existing = std::filesystem::symlink_status(target, st_ec);
        if (!st_ec && std::filesystem::is_directory(existing)) {
            std::error_code rm_ec;
            std::filesystem::remove_all(target, rm_ec);
            if (rm_ec) {
                throw std::runtime_error("failed to replace directory with file: " + target.string());
            }
        }

        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            throw std::runtime_error("unable to open file for restore: " + target.string());
        }
        if (!node->content.empty()) {
            out.write(node->content.data(), static_cast<std::streamsize>(node->content.size()));
        }
        out.flush();
        if (!out.good()) {
            throw std::runtime_error("failed to write restored file: " + target.string());
        }
    }

    // Step 3: Clean up directories that became empty (never touching .minigit).
    remove_empty_directories(root, true);

    // Step 4: Replace staging only after file restoration succeeds, using StagingArea's public API.
    std::stringstream staging_stream(std::ios::in | std::ios::out | std::ios::binary);
    staging_stream << "MINIGIT-STAGING 1\n";
    write_staging_records(staging_stream, impl_->staged_records);
    staging.read_from(staging_stream);
}

struct StashManager::Impl {
    Stack<WorkingSnapshot> stash_stack;
    Stack<UndoRecord> undo_stack;

    static void write_snapshot(const WorkingSnapshot& snapshot, std::ostream& output) {
        if (!snapshot.impl_) {
            throw std::runtime_error("cannot serialize a moved-from snapshot");
        }

        output << kSnapshotFormatHeader << '\n' << snapshot.impl_->file_count << '\n';
        for (const FileEntryNode* node = snapshot.impl_->files_head; node != nullptr; node = node->next) {
            output << node->path.size() << ' ' << node->content.size() << '\n';
            output.write(node->path.data(), static_cast<std::streamsize>(node->path.size()));
            output.write(node->content.data(), static_cast<std::streamsize>(node->content.size()));
            output.put('\n');
        }

        write_staging_records(output, snapshot.impl_->staged_records);

        if (!output.good()) {
            throw std::runtime_error("failed to write working snapshot to stream");
        }
    }

    static WorkingSnapshot read_snapshot(std::istream& input) {
        const std::string header = read_line_strict(input, "snapshot stream is missing header");
        if (header != kSnapshotFormatHeader) {
            throw std::runtime_error("unsupported or invalid snapshot format header");
        }

        const std::string file_count_line = read_line_strict(input, "snapshot stream is missing file count");
        std::size_t file_count = 0;
        if (!parse_size(file_count_line, file_count)) {
            throw std::runtime_error("invalid file count in snapshot stream");
        }

        WorkingSnapshot loaded;
        for (std::size_t i = 0; i < file_count; ++i) {
            const std::string meta = read_line_strict(input, "unexpected end of snapshot file metadata");
            std::string path_len_str, content_len_str;
            if (!split_two_fields(meta, path_len_str, content_len_str)) {
                throw std::runtime_error("malformed file metadata in snapshot stream");
            }

            std::size_t path_len = 0;
            std::size_t content_len = 0;
            if (!parse_size(path_len_str, path_len) || !parse_size(content_len_str, content_len)) {
                throw std::runtime_error("invalid file length in snapshot stream");
            }

            std::string path_str = read_exact_bytes(input, path_len, "truncated file path in snapshot");
            std::string content_str = read_exact_bytes(input, content_len, "truncated file content in snapshot");
            expect_newline(input, "missing newline after snapshot file entry");

            if (!is_valid_snapshot_path(path_str)) {
                throw std::runtime_error("invalid file path in snapshot stream");
            }
            if (contains_snapshot_path(loaded.impl_->files_head, path_str)) {
                throw std::runtime_error("duplicate file path in snapshot stream");
            }

            loaded.impl_->append_file(std::move(path_str), std::move(content_str));
        }

        loaded.impl_->staged_records = read_staging_records(input);
        return loaded;
    }

    void write_stash(std::ostream& output) const {
        // Reverse top-to-bottom order using a temporary Stack so we serialize bottom-to-top.
        Stack<const WorkingSnapshot*> bottom_to_top;
        for (auto it = stash_stack.cbegin(); it != stash_stack.cend(); ++it) {
            bottom_to_top.push(&(*it));
        }

        output << kStashFormatHeader << '\n' << stash_stack.size() << '\n';
        while (!bottom_to_top.is_empty()) {
            const WorkingSnapshot* entry = bottom_to_top.pop();
            write_snapshot(*entry, output);
        }

        if (!output.good()) {
            throw std::runtime_error("failed to write stash stack to stream");
        }
    }

    static Stack<WorkingSnapshot> read_stash(std::istream& input) {
        const std::string header = read_line_strict(input, "stash stream is missing header");
        if (header != kStashFormatHeader) {
            throw std::runtime_error("unsupported or invalid stash format header");
        }

        const std::string count_line = read_line_strict(input, "stash stream is missing entry count");
        std::size_t count = 0;
        if (!parse_size(count_line, count)) {
            throw std::runtime_error("invalid stash entry count");
        }

        Stack<WorkingSnapshot> loaded;
        for (std::size_t i = 0; i < count; ++i) {
            WorkingSnapshot snap = read_snapshot(input);
            loaded.push(snap);
        }

        reject_trailing_non_whitespace(input, "unexpected trailing data in stash stream");
        return loaded;
    }

    void write_undo(std::ostream& output) const {
        // Reverse top-to-bottom order using a temporary Stack so we serialize bottom-to-top.
        Stack<const UndoRecord*> bottom_to_top;
        for (auto it = undo_stack.cbegin(); it != undo_stack.cend(); ++it) {
            bottom_to_top.push(&(*it));
        }

        output << kUndoFormatHeader << '\n' << undo_stack.size() << '\n';
        while (!bottom_to_top.is_empty()) {
            const UndoRecord* entry = bottom_to_top.pop();
            const char scope_char = (entry->scope == UndoRecord::Scope::branch_and_working_state) ? 'B' : 'W';
            output << scope_char << ' '
                   << entry->branch_name.size() << ' '
                   << entry->previous_tip.size() << '\n';
            output.write(entry->branch_name.data(), static_cast<std::streamsize>(entry->branch_name.size()));
            output.write(entry->previous_tip.data(), static_cast<std::streamsize>(entry->previous_tip.size()));
            output.put('\n');
            write_snapshot(entry->previous_state, output);
        }

        if (!output.good()) {
            throw std::runtime_error("failed to write undo stack to stream");
        }
    }

    static Stack<UndoRecord> read_undo(std::istream& input) {
        const std::string header = read_line_strict(input, "undo stream is missing header");
        if (header != kUndoFormatHeader) {
            throw std::runtime_error("unsupported or invalid undo format header");
        }

        const std::string count_line = read_line_strict(input, "undo stream is missing entry count");
        std::size_t count = 0;
        if (!parse_size(count_line, count)) {
            throw std::runtime_error("invalid undo entry count");
        }

        Stack<UndoRecord> loaded;
        for (std::size_t i = 0; i < count; ++i) {
            const std::string meta = read_line_strict(input, "unexpected end of undo record metadata");
            std::string scope_str, branch_len_str, tip_len_str;
            if (!split_three_fields(meta, scope_str, branch_len_str, tip_len_str)) {
                throw std::runtime_error("malformed undo record metadata");
            }
            if (scope_str != "W" && scope_str != "B") {
                throw std::runtime_error("invalid undo record scope (expected W or B)");
            }

            std::size_t branch_len = 0;
            std::size_t tip_len = 0;
            if (!parse_size(branch_len_str, branch_len) || !parse_size(tip_len_str, tip_len)) {
                throw std::runtime_error("invalid numeric field in undo record");
            }

            std::string branch_name = read_exact_bytes(input, branch_len, "truncated branch name in undo record");
            std::string previous_tip = read_exact_bytes(input, tip_len, "truncated commit ID in undo record");
            expect_newline(input, "missing newline after undo metadata");

            if (scope_str == "B" && branch_name.empty()) {
                throw std::runtime_error("branch_and_working_state undo record requires a branch name");
            }

            WorkingSnapshot previous_state = read_snapshot(input);
            UndoRecord record;
            record.previous_state = std::move(previous_state);
            record.branch_name = std::move(branch_name);
            record.previous_tip = std::move(previous_tip);
            record.scope = (scope_str == "B")
                               ? UndoRecord::Scope::branch_and_working_state
                               : UndoRecord::Scope::working_state;
            loaded.push(record);
        }

        reject_trailing_non_whitespace(input, "unexpected trailing data in undo stream");
        return loaded;
    }
};

StashManager::StashManager() : impl_(std::make_unique<Impl>()) {}

StashManager::~StashManager() = default;

StashManager::StashManager(StashManager&& other) noexcept = default;

StashManager& StashManager::operator=(StashManager&& other) noexcept = default;

void StashManager::stash(const std::filesystem::path& root, const StagingArea& staging) {
    if (!impl_) {
        throw std::logic_error("stash manager is in a moved-from state");
    }
    WorkingSnapshot snapshot = WorkingSnapshot::capture(root, staging);
    impl_->stash_stack.push(snapshot);
}

void StashManager::pop_stash(const std::filesystem::path& root, StagingArea& staging) {
    if (!impl_ || impl_->stash_stack.is_empty()) {
        throw std::out_of_range("stash stack is empty");
    }

    // Remove the top entry only after restoration succeeds.
    impl_->stash_stack.top().restore(root, staging);
    (void)impl_->stash_stack.pop();
}

void StashManager::record_undo(UndoRecord record) {
    if (!impl_) {
        throw std::logic_error("stash manager is in a moved-from state");
    }
    impl_->undo_stack.push(record);
}

void StashManager::undo(const std::function<void(const UndoRecord&)>& apply_inverse) {
    if (!apply_inverse) {
        throw std::invalid_argument("undo callback must not be empty");
    }
    if (!impl_ || impl_->undo_stack.is_empty()) {
        throw std::out_of_range("undo stack is empty");
    }

    // Pop the undo record only after the inverse callback succeeds.
    apply_inverse(impl_->undo_stack.top());
    (void)impl_->undo_stack.pop();
}

std::size_t StashManager::stash_count() const noexcept {
    return impl_ ? impl_->stash_stack.size() : 0;
}

std::size_t StashManager::undo_count() const noexcept {
    return impl_ ? impl_->undo_stack.size() : 0;
}

void StashManager::save_to(const std::filesystem::path& minigit_dir) const {
    if (!impl_) {
        throw std::logic_error("stash manager is in a moved-from state");
    }

    std::error_code ec;
    if (!std::filesystem::exists(minigit_dir, ec) || !std::filesystem::is_directory(minigit_dir, ec)) {
        throw std::runtime_error("minigit metadata directory does not exist: " + minigit_dir.string());
    }

    write_file_atomically(minigit_dir / "stash", [&](std::ostream& out) {
        impl_->write_stash(out);
    });
    write_file_atomically(minigit_dir / "undo", [&](std::ostream& out) {
        impl_->write_undo(out);
    });
}

void StashManager::load_from(const std::filesystem::path& minigit_dir) {
    if (!impl_) {
        throw std::logic_error("stash manager is in a moved-from state");
    }

    // Load into temporary stacks so any failure leaves both existing stacks intact.
    Stack<WorkingSnapshot> loaded_stash;
    Stack<UndoRecord> loaded_undo;

    const std::filesystem::path stash_file = minigit_dir / "stash";
    std::error_code ec;
    if (std::filesystem::exists(stash_file, ec)) {
        std::ifstream in(stash_file, std::ios::binary);
        if (!in.is_open()) {
            throw std::runtime_error("unable to open stash file: " + stash_file.string());
        }
        loaded_stash = Impl::read_stash(in);
    }

    const std::filesystem::path undo_file = minigit_dir / "undo";
    ec.clear();
    if (std::filesystem::exists(undo_file, ec)) {
        std::ifstream in(undo_file, std::ios::binary);
        if (!in.is_open()) {
            throw std::runtime_error("unable to open undo file: " + undo_file.string());
        }
        loaded_undo = Impl::read_undo(in);
    }

    impl_->stash_stack = std::move(loaded_stash);
    impl_->undo_stack = std::move(loaded_undo);
}

} // namespace minigit
