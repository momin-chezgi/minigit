#pragma once

#include <string>

#include "include/minigit/model/commit.hpp"

namespace minigit {

/** @brief Stable identifier for a branch, represented by its name. */
using BranchName = std::string;

/** @brief Branch value holding a name and stable tip identifier. */
struct BranchInfo {
    /** @brief Branch name. */
    BranchName name;
    /** @brief Tip commit ID, empty for a branch without commits. */
    CommitId tip_id;
};

/**
 * @brief Branch value holding a name and a tip identifier.
 * The value type does not verify that a non-empty tip exists; Repository enforces
 * that reference invariant when it changes a branch tip.
 */
class Branch {
public:
    /**
     * @brief Construct a branch; names use ASCII letters, digits, '.', '_' and '-'.
     * Names cannot start with '-' or '.', end with '.', or contain '..'.
     * An empty tip denotes no commits.
     */
    Branch(BranchName name, CommitId tip_id = {});
    /** @brief Return the branch name. */
    [[nodiscard]] auto name() const noexcept -> const BranchName&;
    /** @brief Return the tip ID, empty if the branch is unborn. */
    [[nodiscard]] auto tip_id() const noexcept -> const CommitId&;
    /**
     * @brief Set the tip ID; empty is allowed for an unborn branch.
     * This value-level setter does not resolve IDs; Repository validates references.
     */
    void set_tip(CommitId tip_id);

private:
    BranchName name_;
    CommitId tip_id_;
};


}//namespace minigit