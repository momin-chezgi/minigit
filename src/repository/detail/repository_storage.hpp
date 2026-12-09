#pragma once

#include "minigit/model/commit_branch.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace minigit::repository_detail {

struct StoredFile {
    minigit::FileRecord record;
    std::string bytes;
};

struct StoredCommit {
    minigit::CommitInfo info;
    std::vector<StoredFile> files;
};

struct RepositoryState {
    std::vector<StoredCommit> commits;
    std::vector<minigit::BranchInfo> branches;
    minigit::BranchName active_branch;
    std::uint64_t next_commit_number = 1;
};

void initialize(const std::filesystem::path& metadata_directory);
auto load(const std::filesystem::path& metadata_directory) -> RepositoryState;
void save(
    const std::filesystem::path& metadata_directory,
    const RepositoryState& state);

} // namespace minigit::repository_detail
