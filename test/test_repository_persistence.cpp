#include "src/repository/detail/fnv1a.hpp"
#include "minigit/repository/repository.hpp"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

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

int verify_reloaded_repository(const std::filesystem::path& root) {
    Repository repository(root);
    assert(repository.current_tip() == "c1");
    std::size_t file_count = 0;
    repository.for_each_tracked_file([&](const FileRecord& file) {
        ++file_count;
        assert(file.path == "tracked.txt");
    });
    assert(file_count == 1);
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--verify-reload")
        return verify_reloaded_repository(argv[2]);

    const auto temp = std::filesystem::temp_directory_path() /
                      ("minigit-persistence-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(temp);
    assert(Repository::init(temp));
    {
        std::ifstream config(temp / ".minigit" / "config", std::ios::binary);
        std::string config_text((std::istreambuf_iterator<char>(config)),
                                std::istreambuf_iterator<char>());
        assert(config_text.find("payload-digest fnv1a-64") != std::string::npos);
        assert(config_text.find("sha256") == std::string::npos);
    }

    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary);
        file << "hello";
    }
    Repository repository(temp);
    OneFile staged({
        "tracked.txt",
        5,
        fnv1a_hex("hello"),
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
            assert(file.checksum == fnv1a_hex("hello"));
            assert(file.checksum.size() == 16);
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
        fnv1a_hex("hello"),
        FileRecord::Change::upsert
    });
    try {
        repository.commit_staged("wrong", wrong);
    } catch (const std::invalid_argument&) {
        mismatch = true;
    }
    assert(mismatch);
    assert(repository.current_tip() == root);

    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary | std::ios::trunc);
        file << "hello";
    }
    OneFile second_staged({
        "tracked.txt",
        5,
        fnv1a_hex("world"),
        FileRecord::Change::upsert
    });
    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary | std::ios::trunc);
        file << "world";
    }
    const CommitId second = repository.commit_staged("second", second_staged);
    repository.save();

    repository.checkout(root);
    assert(repository.current_tip() == root);
    {
        std::ifstream file(temp / "tracked.txt", std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
        assert(bytes == "hello");
    }

    {
        std::ofstream file(temp / "tracked.txt", std::ios::binary | std::ios::trunc);
        file << "dirty";
    }
    bool conflict = false;
    try {
        repository.checkout(second);
    } catch (const std::runtime_error&) {
        conflict = true;
    }
    assert(conflict);
    assert(repository.current_tip() == root);
    {
        std::ifstream file(temp / "tracked.txt", std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
        assert(bytes == "dirty");
    }

    const auto executable = std::filesystem::absolute(argv[0]).string();
    const auto command = "\"" + executable + "\" --verify-reload \"" +
                         temp.string() + "\"";
#ifdef _WIN32
    // cmd.exe strips the first and last quotes of a `cmd /c` command. Wrap the
    // whole command so both the executable and the temporary path stay quoted.
    assert(std::system(("\"" + command + "\"").c_str()) == 0);
#else
    assert(std::system(command.c_str()) == 0);
#endif

    std::filesystem::remove_all(temp);
}
