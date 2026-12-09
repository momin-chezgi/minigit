#include "src/repository/detail/sha256.hpp"
#include "minigit/repository/repository.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

using namespace minigit;
using namespace minigit::repository_detail;

namespace {
class OneFile final : public FileRecordRange {
public:
    explicit OneFile(FileRecord value) : value_(std::move(value)) {}
    void for_each(const Visitor& visitor) const override { visitor(value_); }
private:
    FileRecord value_;
};
}

int main() {
    const auto temp = std::filesystem::temp_directory_path() /
                      ("minigit-persistence-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(temp);
    assert(Repository::init(temp));

    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary);
        file << "hello";
    }
    Repository repository(temp);
    OneFile staged({
        "tracked.txt",
        5,
        sha256_hex("hello"),
        FileRecord::Change::upsert
    });
    const CommitId root = repository.commit_staged("root", staged);
    assert(repository.current_tip() == root);
    repository.save();

    {
        Repository reloaded(temp);
        assert(reloaded.current_tip() == root);
        std::size_t file_count = 0;
        reloaded.for_each_tracked_file([&](const FileRecord& file) {
            ++file_count;
            assert(file.path == "tracked.txt");
            assert(file.size_bytes == 5);
            assert(file.checksum == sha256_hex("hello"));
        });
        assert(file_count == 1);
    }

    bool mismatch = false;
    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary | std::ios::trunc);
        file << "bad";
    }
    OneFile wrong({
        "tracked.txt",
        5,
        sha256_hex("hello"),
        FileRecord::Change::upsert
    });
    try {
        repository.commit_staged("wrong", wrong);
    } catch (const std::invalid_argument&) {
        mismatch = true;
    }
    assert(mismatch);
    assert(repository.current_tip() == root);

    std::filesystem::remove_all(temp);
}
