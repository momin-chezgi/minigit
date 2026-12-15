#include "minigit/stash/stash_manager.hpp"

#include "common.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace minigit;

namespace {

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("minigit_stash_" + label + "_" + std::to_string(stamp));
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
        std::ofstream out(full, std::ios::binary | std::ios::trunc);
        expect(out.is_open(), "failed to create test file: " + full.string());
        if (!content.empty()) {
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
        expect(out.good(), "failed to write test file: " + full.string());
    }

    std::string read_file(const std::filesystem::path& relative) const {
        const std::filesystem::path full = path_ / relative;
        std::ifstream in(full, std::ios::binary);
        expect(in.is_open(), "failed to open expected file: " + full.string());
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

private:
    std::filesystem::path path_;
};

void test_working_snapshot_capture_restore_and_minigit_exclusion() {
    TempDir dir("snapshot");
    dir.write_file("a.txt", "original A");
    const std::string binary_data("line1\n\0binary\xff", 14);
    dir.write_file("nested/dir/bin.dat", binary_data);
    dir.write_file(".minigit/HEAD", "main");

    StagingArea staging(dir.path());
    (void)staging.add("a.txt");
    (void)staging.remove("gone.txt");

    const WorkingSnapshot snapshot = WorkingSnapshot::capture(dir.path(), staging);

    // Mutate working tree, staging area, and .minigit after capture.
    dir.write_file("a.txt", "modified A");
    std::filesystem::remove(dir.path() / "nested/dir/bin.dat");
    dir.write_file("extra/temp.txt", "should be removed");
    dir.write_file(".minigit/HEAD", "feature");
    dir.write_file(".minigit/config", "keep me");
    staging.clear();
    (void)staging.add("extra/temp.txt");

    snapshot.restore(dir.path(), staging);

    // Working files should match the captured snapshot.
    expect(dir.read_file("a.txt") == "original A", "a.txt should be restored");
    expect(dir.read_file("nested/dir/bin.dat") == binary_data,
           "nested binary file should be restored byte-for-byte");
    expect(!std::filesystem::exists(dir.path() / "extra/temp.txt"),
           "files created after snapshot should be removed on restore");
    expect(!std::filesystem::exists(dir.path() / "extra"),
           "empty directories created after snapshot should be cleaned up");

    // .minigit must be untouched by both capture and restore.
    expect(dir.read_file(".minigit/HEAD") == "feature",
           ".minigit/HEAD must never be overwritten by restore");
    expect(dir.read_file(".minigit/config") == "keep me",
           ".minigit/config must never be deleted by restore");

    // Staging queue should be restored in exact FIFO order (including removal marker).
    expect(staging.size() == 2, "staging queue size should be restored");
    const FileRecord s1 = staging.remove_oldest();
    const FileRecord s2 = staging.remove_oldest();
    expect(s1.path == "a.txt" && s1.change == FileRecord::Change::upsert,
           "first restored staging record should be a.txt upsert");
    expect(s2.path == "gone.txt" && s2.change == FileRecord::Change::remove,
           "second restored staging record should be gone.txt removal");
}

void test_empty_snapshot_round_trip() {
    TempDir dir("empty_snap");
    dir.write_file(".minigit/HEAD", "main");
    StagingArea staging(dir.path());

    const WorkingSnapshot empty_snap = WorkingSnapshot::capture(dir.path(), staging);

    dir.write_file("new_file.txt", "temporary");
    (void)staging.add("new_file.txt");

    empty_snap.restore(dir.path(), staging);
    expect(!std::filesystem::exists(dir.path() / "new_file.txt"),
           "restoring empty snapshot should remove new working files");
    expect(staging.empty(), "restoring empty snapshot should leave staging empty");
    expect(dir.read_file(".minigit/HEAD") == "main",
           ".minigit must remain intact when restoring empty snapshot");
}

void test_stash_lifo_and_failure_safety() {
    TempDir dir("stash_lifo");
    StagingArea staging(dir.path());
    StashManager manager;

    expect(manager.stash_count() == 0, "new manager should have 0 stashes");

    bool threw_empty = false;
    try {
        manager.pop_stash(dir.path(), staging);
    } catch (const std::out_of_range&) {
        threw_empty = true;
    }
    expect(threw_empty, "pop_stash on empty stack should throw out_of_range");

    // Stash #1: state 1
    dir.write_file("note.txt", "state 1");
    (void)staging.add("note.txt");
    manager.stash(dir.path(), staging);
    expect(manager.stash_count() == 1, "stash_count should be 1");

    // Stash #2: state 2
    dir.write_file("note.txt", "state 2");
    staging.clear();
    (void)staging.add("note.txt");
    manager.stash(dir.path(), staging);
    expect(manager.stash_count() == 2, "stash_count should be 2");

    // Modify to state 3
    dir.write_file("note.txt", "state 3");
    staging.clear();

    // Failed restore (invalid root) must keep top stash intact.
    bool threw_bad_root = false;
    try {
        manager.pop_stash(dir.path() / "nonexistent_root", staging);
    } catch (const std::runtime_error&) {
        threw_bad_root = true;
    }
    expect(threw_bad_root, "pop_stash with invalid root should throw runtime_error");
    expect(manager.stash_count() == 2, "failed pop_stash must not remove stack entry");

    // Pop newest first (LIFO: state 2 -> state 1).
    manager.pop_stash(dir.path(), staging);
    expect(manager.stash_count() == 1, "stash_count should drop to 1 after pop");
    expect(dir.read_file("note.txt") == "state 2", "first pop should restore state 2");
    expect(staging.size() == 1, "staging should match state 2");

    manager.pop_stash(dir.path(), staging);
    expect(manager.stash_count() == 0, "stash_count should drop to 0 after second pop");
    expect(dir.read_file("note.txt") == "state 1", "second pop should restore state 1");
}

void test_undo_lifo_and_callback_failure_safety() {
    TempDir dir("undo_lifo");
    StagingArea staging(dir.path());
    StashManager manager;

    // Empty callback rejected.
    bool threw_empty_cb = false;
    try {
        manager.undo(std::function<void(const UndoRecord&)>{});
    } catch (const std::invalid_argument&) {
        threw_empty_cb = true;
    }
    expect(threw_empty_cb, "undo with empty callback should throw invalid_argument");

    // Empty stack rejected.
    bool threw_empty_stack = false;
    try {
        manager.undo([](const UndoRecord&) {});
    } catch (const std::out_of_range&) {
        threw_empty_stack = true;
    }
    expect(threw_empty_stack, "undo on empty stack should throw out_of_range");

    dir.write_file("doc.txt", "before 1");
    UndoRecord rec1;
    rec1.previous_state = WorkingSnapshot::capture(dir.path(), staging);
    rec1.scope = UndoRecord::Scope::working_state;
    manager.record_undo(rec1);

    dir.write_file("doc.txt", "before 2");
    UndoRecord rec2;
    rec2.previous_state = WorkingSnapshot::capture(dir.path(), staging);
    rec2.branch_name = "main";
    rec2.previous_tip = "c1";
    rec2.scope = UndoRecord::Scope::branch_and_working_state;
    manager.record_undo(rec2);

    expect(manager.undo_count() == 2, "undo_count should be 2");

    // If callback throws, the undo record must remain on the stack.
    bool threw_cb = false;
    try {
        manager.undo([](const UndoRecord&) {
            throw std::runtime_error("simulated rollback error");
        });
    } catch (const std::runtime_error&) {
        threw_cb = true;
    }
    expect(threw_cb, "callback exception should propagate from undo");
    expect(manager.undo_count() == 2, "failed undo callback must not pop record");

    // Successful LIFO undo #1 (rec2).
    manager.undo([&](const UndoRecord& record) {
        expect(record.scope == UndoRecord::Scope::branch_and_working_state,
               "newest undo should be branch_and_working_state");
        expect(record.branch_name == "main" && record.previous_tip == "c1",
               "undo record should preserve branch name and tip");
        record.previous_state.restore(dir.path(), staging);
    });
    expect(manager.undo_count() == 1, "undo_count should be 1 after first undo");
    expect(dir.read_file("doc.txt") == "before 2", "first undo should restore before 2");

    // Successful LIFO undo #2 (rec1).
    manager.undo([&](const UndoRecord& record) {
        expect(record.scope == UndoRecord::Scope::working_state,
               "second undo should be working_state");
        record.previous_state.restore(dir.path(), staging);
    });
    expect(manager.undo_count() == 0, "undo_count should be 0 after second undo");
    expect(dir.read_file("doc.txt") == "before 1", "second undo should restore before 1");
}

void test_persistence_round_trip_across_restart_and_corruption() {
    TempDir dir("persistence");
    const std::filesystem::path minigit_dir = dir.path() / ".minigit";
    std::filesystem::create_directories(minigit_dir);

    StagingArea staging(dir.path());
    StashManager writer;

    // Push 2 stashes and 2 undo records.
    dir.write_file("file.txt", "stash bottom");
    (void)staging.add("file.txt");
    writer.stash(dir.path(), staging);

    UndoRecord u1;
    u1.previous_state = WorkingSnapshot::capture(dir.path(), staging);
    u1.scope = UndoRecord::Scope::working_state;
    writer.record_undo(u1);

    dir.write_file("file.txt", "stash top");
    dir.write_file("sub/extra.txt", "nested value");
    staging.clear();
    (void)staging.add("sub/extra.txt");
    (void)staging.remove("file.txt");
    writer.stash(dir.path(), staging);

    UndoRecord u2;
    u2.previous_state = WorkingSnapshot::capture(dir.path(), staging);
    u2.branch_name = "feature";
    u2.previous_tip = "c4";
    u2.scope = UndoRecord::Scope::branch_and_working_state;
    writer.record_undo(u2);

    // Persist both stacks atomically to .minigit/stash and .minigit/undo.
    writer.save_to(minigit_dir);
    expect(std::filesystem::exists(minigit_dir / "stash"), "stash file should be created");
    expect(std::filesystem::exists(minigit_dir / "undo"), "undo file should be created");

    // Simulate process restart with a brand-new StashManager.
    StashManager reader;
    reader.load_from(minigit_dir);
    expect(reader.stash_count() == 2, "reloaded stash_count should be 2");
    expect(reader.undo_count() == 2, "reloaded undo_count should be 2");

    // Mutate workspace and verify LIFO stash restore after restart.
    dir.write_file("file.txt", "dirty");
    staging.clear();

    reader.pop_stash(dir.path(), staging);
    expect(dir.read_file("file.txt") == "stash top", "first reloaded pop should restore top stash");
    expect(dir.read_file("sub/extra.txt") == "nested value", "nested file should be restored");
    expect(staging.size() == 2, "reloaded top stash should restore 2 staged items");

    reader.pop_stash(dir.path(), staging);
    expect(dir.read_file("file.txt") == "stash bottom", "second reloaded pop should restore bottom stash");
    expect(!std::filesystem::exists(dir.path() / "sub/extra.txt"),
           "bottom stash restore should remove files added later");

    // Verify LIFO undo restore after restart.
    reader.undo([&](const UndoRecord& rec) {
        expect(rec.scope == UndoRecord::Scope::branch_and_working_state &&
                   rec.branch_name == "feature" && rec.previous_tip == "c4",
               "reloaded top undo should match u2");
    });
    reader.undo([&](const UndoRecord& rec) {
        expect(rec.scope == UndoRecord::Scope::working_state,
               "reloaded bottom undo should match u1");
    });
    expect(reader.undo_count() == 0, "all reloaded undo records should be popped");
}

void test_malformed_persisted_files_preserve_state() {
    TempDir dir("malformed_files");
    const std::filesystem::path minigit_dir = dir.path() / ".minigit";
    std::filesystem::create_directories(minigit_dir);

    StagingArea staging(dir.path());
    StashManager manager;

    dir.write_file("keep.txt", "safe");
    manager.stash(dir.path(), staging);

    UndoRecord u;
    u.previous_state = WorkingSnapshot::capture(dir.path(), staging);
    manager.record_undo(u);

    // Malformed stash file must throw and leave both stacks untouched.
    dir.write_file(".minigit/stash", "MINIGIT-STASH 99\n0\n");
    dir.write_file(".minigit/undo", "MINIGIT-UNDO 1\n0\n");
    bool threw_stash = false;
    try {
        manager.load_from(minigit_dir);
    } catch (const std::runtime_error&) {
        threw_stash = true;
    }
    expect(threw_stash, "invalid stash version should throw");
    expect(manager.stash_count() == 1 && manager.undo_count() == 1,
           "failed load_from on bad stash must preserve both existing stacks");

    // Malformed undo file must throw and leave both stacks untouched.
    dir.write_file(".minigit/stash", "MINIGIT-STASH 1\n0\n");
    dir.write_file(".minigit/undo",
                   "MINIGIT-UNDO 1\n1\nB 0 2\nc1\nMINIGIT-SNAPSHOT 1\n0\n0\n");
    bool threw_undo = false;
    try {
        manager.load_from(minigit_dir);
    } catch (const std::runtime_error&) {
        threw_undo = true;
    }
    expect(threw_undo, "branch undo record with empty branch name should throw");
    expect(manager.stash_count() == 1 && manager.undo_count() == 1,
           "failed load_from on bad undo must preserve both existing stacks");
}

} // namespace

int main() {
    try {
        test_working_snapshot_capture_restore_and_minigit_exclusion();
        test_empty_snapshot_round_trip();
        test_stash_lifo_and_failure_safety();
        test_undo_lifo_and_callback_failure_safety();
        test_persistence_round_trip_across_restart_and_corruption();
        test_malformed_persisted_files_preserve_state();
        std::cout << "All StashManager tests passed." << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "StashManager test failed: " << ex.what() << std::endl;
        return 1;
    }
}
