#include "minigit/repository/repository.hpp"
#include "minigit/staging/staging_area.hpp"

#include "common.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace minigit;

namespace {

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("minigit_" + label + "_" + std::to_string(stamp));
        std::filesystem::create_directories(path_);
    }

    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    const std::filesystem::path& path() const noexcept {
        return path_;
    }

    void write_file(const std::filesystem::path& relative, const std::string& content) const {
        const std::filesystem::path full = path_ / relative;
        if (full.has_parent_path()) {
            std::filesystem::create_directories(full.parent_path());
        }
        std::ofstream out(full, std::ios::binary);
        expect(out.is_open(), "failed to create test file: " + full.string());
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        expect(out.good(), "failed to write test file: " + full.string());
    }

private:
    std::filesystem::path path_;
};

void test_empty_staging_area() {
    TempDir dir("empty");
    StagingArea staging(dir.path());

    expect(staging.empty(), "new staging area should be empty");
    expect(staging.size() == 0, "new staging area should have size 0");

    std::size_t visited = 0;
    staging.for_each([&](const FileRecord&) { ++visited; });
    expect(visited == 0, "for_each on empty staging area should visit nothing");

    bool threw_remove = false;
    try {
        (void)staging.remove_oldest();
    } catch (const std::runtime_error&) {
        threw_remove = true;
    }
    expect(threw_remove, "remove_oldest on empty staging area should throw");

    bool threw_empty_visitor = false;
    try {
        staging.for_each(FileRecordRange::Visitor{});
    } catch (const std::invalid_argument&) {
        threw_empty_visitor = true;
    }
    expect(threw_empty_visitor, "for_each with empty visitor should throw");
}

void test_add_metadata_and_fifo_order() {
    TempDir dir("fifo");
    dir.write_file("alpha.txt", "hello");
    dir.write_file("sub/beta.txt", "hello");
    dir.write_file("empty.txt", "");

    StagingArea staging(dir.path());
    const FileRecord r1 = staging.add("alpha.txt");
    const FileRecord r2 = staging.add(std::filesystem::path("sub") / "beta.txt");
    const FileRecord r3 = staging.add("empty.txt");

    expect(!staging.empty(), "staging area should not be empty after add");
    expect(staging.size() == 3, "staging area should have 3 items");

    expect(r1.path == "alpha.txt", "r1 path should be normalized");
    expect(r1.size_bytes == 5, "r1 size should be 5 bytes");
    expect(r1.checksum.size() == 16, "FNV-1a hex checksum should have 16 characters");

    expect(r2.path == "sub/beta.txt", "nested path should use forward slashes");
    expect(r2.size_bytes == 5, "r2 size should be 5 bytes");
    expect(r1.checksum == r2.checksum, "identical file contents should produce identical checksums");

    expect(r3.path == "empty.txt", "r3 path should match");
    expect(r3.size_bytes == 0, "empty file should have size 0");
    expect(r3.checksum != r1.checksum, "different file contents should produce different checksums");

    // Non-destructive traversal check (call twice to prove queue is unchanged).
    for (int pass = 0; pass < 2; ++pass) {
        std::string visited_order;
        staging.for_each([&](const FileRecord& rec) {
            if (!visited_order.empty()) {
                visited_order += ",";
            }
            visited_order += rec.path;
        });
        expect(visited_order == "alpha.txt,sub/beta.txt,empty.txt",
               "for_each should visit items in FIFO order without removing them");
        expect(staging.size() == 3, "for_each must not modify queue size");
    }

    // FIFO removal check.
    expect(staging.remove_oldest().path == "alpha.txt", "first remove_oldest should return alpha.txt");
    expect(staging.remove_oldest().path == "sub/beta.txt", "second remove_oldest should return sub/beta.txt");
    expect(staging.size() == 1, "size should be 1 after two removals");

    staging.clear();
    expect(staging.empty() && staging.size() == 0, "clear should empty staging area");
}

void test_duplicate_path_keeps_position_and_metadata() {
    TempDir dir("duplicate");
    dir.write_file("first.txt", "v1");
    dir.write_file("second.txt", "two");

    StagingArea staging(dir.path());
    const FileRecord original = staging.add("first.txt");
    (void)staging.add("second.txt");

    // Modify file on disk and re-add using both plain and "./" forms.
    dir.write_file("first.txt", "version two is longer");
    const FileRecord dup1 = staging.add("first.txt");
    const FileRecord dup2 = staging.add("./first.txt");

    expect(staging.size() == 2, "duplicate add must not increase queue size");
    expect(dup1.path == "first.txt" && dup1.size_bytes == original.size_bytes &&
               dup1.checksum == original.checksum,
           "duplicate add should return existing metadata");
    expect(dup2.path == "first.txt" && dup2.checksum == original.checksum,
           "normalized duplicate path should match existing entry");

    expect(staging.remove_oldest().path == "first.txt",
           "duplicate path must keep its original front position");
    expect(staging.remove_oldest().path == "second.txt",
           "second file must remain after first");
}

void test_path_validation_and_missing_files() {
    TempDir dir("validation");
    dir.write_file("ok.txt", "data");
    dir.write_file(".minigit/HEAD", "main");
    std::filesystem::create_directories(dir.path() / "folder");

    StagingArea staging(dir.path());

    const char* invalid_paths[] = {
        "",
        ".",
        "./",
        "../outside.txt",
        "folder/../../outside.txt",
        ".minigit",
        ".minigit/HEAD"
    };

    for (const char* bad : invalid_paths) {
        bool threw = false;
        try {
            (void)staging.add(bad);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        expect(threw, std::string("invalid path should be rejected: ") + bad);
    }

    // Absolute path must also be rejected.
    bool threw_abs = false;
    try {
        (void)staging.add(dir.path() / "ok.txt");
    } catch (const std::invalid_argument&) {
        threw_abs = true;
    }
    expect(threw_abs, "absolute path should be rejected");

    // Missing file must throw filesystem_error.
    bool threw_missing = false;
    try {
        (void)staging.add("does_not_exist.txt");
    } catch (const std::filesystem::filesystem_error&) {
        threw_missing = true;
    }
    expect(threw_missing, "missing file should throw filesystem_error");

    // Directory instead of regular file must throw filesystem_error.
    bool threw_dir = false;
    try {
        (void)staging.add("folder");
    } catch (const std::filesystem::filesystem_error&) {
        threw_dir = true;
    }
    expect(threw_dir, "directory path should throw filesystem_error");

    expect(staging.empty(), "failed add calls must leave staging area empty");
}

void test_move_and_repository_in_memory_commit_flow() {
    TempDir dir("commit_flow");
    dir.write_file("readme.md", "MiniGit");
    dir.write_file("src/app.cpp", "int main() {}");

    StagingArea staging(dir.path());
    (void)staging.add("readme.md");
    (void)staging.add("src/app.cpp");

    StagingArea moved(std::move(staging));
    expect(staging.empty(), "moved-from staging area should be empty");
    expect(moved.size() == 2, "moved-to staging area should hold staged items");

    Repository repo(dir.path());
    const CommitId cid = repo.commit_staged("initial commit", moved);
    expect(!cid.empty(), "commit_staged should return a commit ID");
    expect(moved.size() == 2, "Repository must not clear caller-owned staging area");

    std::string tracked;
    repo.for_each_tracked_file([&](const FileRecord& file) {
        if (!tracked.empty()) {
            tracked += ",";
        }
        tracked += file.path;
    });
    expect(tracked == "readme.md,src/app.cpp", "committed snapshot should match staged files");

    moved.clear();
    expect(moved.empty(), "caller clears staging area after successful commit");
}

} // namespace

int main() {
    try {
        test_empty_staging_area();
        test_add_metadata_and_fifo_order();
        test_duplicate_path_keeps_position_and_metadata();
        test_path_validation_and_missing_files();
        test_move_and_repository_in_memory_commit_flow();
        std::cout << "All StagingArea tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "StagingArea test failed: " << ex.what() << std::endl;
        return 1;
    }
}
