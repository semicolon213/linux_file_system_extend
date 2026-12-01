#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <glibmm/ustring.h>

#include "core/error.hpp"
#include "core/types.hpp"
#include "fs/fs.hpp"
#include "job/job.hpp"

namespace filescope::automation {

struct Rule {
    Glib::ustring name;
    std::vector<std::string> extensions;
    std::string target_dir;
};

struct Candidate {
    std::string path;
    core::Entry entry;
};

struct PlannedMove {
    std::string source;
    std::string target_dir;
    std::size_t rule_index = 0;
};

struct Plan {
    std::vector<PlannedMove> moves;
    std::vector<std::string> create_dirs;
    std::size_t skipped_not_regular = 0;
    std::size_t skipped_hidden = 0;
    std::size_t skipped_in_target = 0;
    std::size_t unmatched = 0;
    bool truncated = false;
};

struct PlanOptions {
    bool include_hidden = false;
    std::size_t max_moves = 5000;
};

std::vector<Rule> default_rules(const std::string &dir);

// [any] Builds a dry-run plan, checking only whether matched destination paths exist.
core::Result<Plan> plan(const std::vector<Candidate> &candidates, const std::vector<Rule> &rules,
                        const PlanOptions &options = {});

// [main] Submits one move job per destination and never allows overwriting.
core::Result<std::vector<job::JobId>> apply(job::JobQueue &queue, const Plan &plan,
                                            fs::ConflictPolicy policy);

} // namespace filescope::automation
