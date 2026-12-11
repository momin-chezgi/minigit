#include "src/repository/detail/repository_storage.hpp"
#include "src/repository/detail/fnv1a.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace minigit;
using namespace minigit::repository_detail;

int main() {
    const auto temp = std::filesystem::temp_directory_path() /
                      ("minigit-storage-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(temp);

    initialize(temp);
    {
        std::ifstream config(temp / "config", std::ios::binary);
        std::string config_text((std::istreambuf_iterator<char>(config)),
                                std::istreambuf_iterator<char>());
        assert(config_text.find("payload-digest fnv1a-64") != std::string::npos);
        assert(config_text.find("sha256") == std::string::npos);
    }
    RepositoryState state = load(temp);
    assert(state.active_branch == "main");
    assert(state.next_commit_number == 1);
    assert(state.commits.empty());
    assert(state.branches.size() == 1);
    assert(state.branches[0].name == "main");
    assert(state.branches[0].tip_id.empty());

    StoredCommit commit;
    commit.info.id = "c1";
    commit.info.parent_id.clear();
    commit.info.message = "spaces and\nnewline";
    commit.info.timestamp = std::chrono::system_clock::time_point(
        std::chrono::nanoseconds(123456789));
    StoredFile file;
    file.record.path = "backup..txt";
    file.bytes = std::string("a\0b", 3);
    file.record.size_bytes = file.bytes.size();
    file.record.checksum = fnv1a_hex(file.bytes);
    assert(file.record.checksum.size() == 16);
    commit.files.push_back(std::move(file));
    state.commits.push_back(std::move(commit));
    state.branches[0].tip_id = "c1";
    state.next_commit_number = 2;
    save(temp, state);

    const RepositoryState reloaded = load(temp);
    assert(reloaded.commits.size() == 1);
    assert(reloaded.commits[0].info.id == "c1");
    assert(reloaded.commits[0].info.message == "spaces and\nnewline");
    assert(reloaded.commits[0].files.size() == 1);
    assert(reloaded.commits[0].files[0].record.path == "backup..txt");
    assert(reloaded.commits[0].files[0].bytes == std::string("a\0b", 3));
    assert(reloaded.branches[0].tip_id == "c1");
    assert(reloaded.next_commit_number == 2);

    state.commits[0].info.id = "c9";
    state.branches[0].tip_id = "c9";
    save(temp, state);
    bool invalid_counter_rejected = false;
    try {
        load(temp);
    } catch (const std::runtime_error&) {
        invalid_counter_rejected = true;
    }
    assert(invalid_counter_rejected);

    bool malformed = false;
    {
        std::ofstream out(temp / "state", std::ios::binary | std::ios::trunc);
        out << "MINIGIT-STATE 2\n";
    }
    try {
        load(temp);
    } catch (const std::runtime_error&) {
        malformed = true;
    }
    assert(malformed);

    std::filesystem::remove_all(temp);
}
