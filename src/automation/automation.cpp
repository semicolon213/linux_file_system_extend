#include "automation/automation.hpp"

#include <algorithm>
#include <cerrno>
#include <string_view>
#include <sys/stat.h>
#include <unordered_map>
#include <unordered_set>

#include <glib.h>
#include <glibmm/miscutils.h>

#include "core/path.hpp"

namespace filescope::automation {
namespace {

constexpr std::size_t kMaxMoves = PlanOptions{}.max_moves;
constexpr std::size_t kMaxExtensionBytes = 16;

std::string ascii_lower(std::string_view text) {
    std::string lowered(text);
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), g_ascii_tolower);
    return lowered;
}

// Keep byte-based extension matching in sync with disk's extension rule.
std::string extension(std::string_view name) {
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == name.size() ||
        name.size() - dot - 1 > kMaxExtensionBytes) {
        return {};
    }
    return ascii_lower(name.substr(dot + 1));
}

bool valid_extension(const std::string &ext) {
    return !ext.empty() && ext.size() <= kMaxExtensionBytes &&
           ext.find_first_of("./") == std::string::npos && ext.find('\0') == std::string::npos;
}

} // namespace

std::vector<Rule> default_rules(const std::string &dir) {
    return {
        {"이미지",
         {"png", "jpg", "jpeg", "gif", "webp", "bmp", "svg"},
         core::path_join(dir, "Images")},
        {"문서",
         {"pdf", "doc", "docx", "odt", "txt", "md", "hwp", "hwpx", "xlsx", "pptx"},
         core::path_join(dir, "Documents")},
        {"압축", {"zip", "tar", "gz", "xz", "bz2", "7z", "rar"}, core::path_join(dir, "Archives")},
        {"오디오·동영상",
         {"mp3", "wav", "flac", "ogg", "mp4", "mkv", "webm", "mov"},
         core::path_join(dir, "Media")}};
}

core::Result<Plan> plan(const std::vector<Candidate> &candidates, const std::vector<Rule> &rules,
                        const PlanOptions &options) {
    if (rules.empty() || options.max_moves == 0 || options.max_moves > kMaxMoves) {
        return core::make_error(core::ErrorCode::FAILED, "Invalid rules or move limit");
    }

    std::unordered_map<std::string, std::size_t> first_rule;
    for (std::size_t index = 0; index < rules.size(); ++index) {
        const auto &rule = rules[index];
        if (!core::validate_absolute(rule.target_dir) || rule.extensions.empty()) {
            return core::make_error(core::ErrorCode::FAILED,
                                    "Invalid rule destination or extensions");
        }
        for (const auto &ext : rule.extensions) {
            if (!valid_extension(ext)) {
                return core::make_error(core::ErrorCode::FAILED, "Invalid rule extension");
            }
            first_rule.try_emplace(ascii_lower(ext), index);
        }
    }

    Plan result;
    std::unordered_set<std::string> checked_dirs;
    for (const auto &candidate : candidates) {
        if (candidate.entry.type != core::FileType::REGULAR) {
            ++result.skipped_not_regular;
            continue;
        }
        const auto name = Glib::path_get_basename(candidate.path);
        if (!options.include_hidden && !name.empty() && name.front() == '.') {
            ++result.skipped_hidden;
            continue;
        }
        const auto match = first_rule.find(extension(name));
        if (match == first_rule.end()) {
            ++result.unmatched;
            continue;
        }
        const auto &target = rules[match->second].target_dir;
        if (core::canonicalize(Glib::path_get_dirname(candidate.path)) ==
            core::canonicalize(target)) {
            ++result.skipped_in_target;
            continue;
        }
        if (result.moves.size() == options.max_moves) {
            result.truncated = true;
            break;
        }
        result.moves.push_back({candidate.path, target, match->second});
        if (checked_dirs.insert(target).second) {
            struct stat status {};
            if (lstat(target.c_str(), &status) != 0 && errno == ENOENT) {
                result.create_dirs.push_back(target);
            }
        }
    }
    return result;
}

core::Result<std::vector<job::JobId>> apply(job::JobQueue &queue, const Plan &plan,
                                            fs::ConflictPolicy policy) {
    if (policy == fs::ConflictPolicy::OVERWRITE || plan.moves.size() > kMaxMoves) {
        return core::make_error(core::ErrorCode::FAILED, "Invalid move policy or move limit");
    }

    std::vector<std::string> targets;
    std::unordered_map<std::string, std::vector<std::string>> sources;
    for (const auto &move : plan.moves) {
        auto [group, inserted] = sources.try_emplace(move.target_dir);
        if (inserted) {
            targets.push_back(move.target_dir);
        }
        group->second.push_back(move.source);
    }
    const std::unordered_set<std::string> create_dirs(plan.create_dirs.begin(),
                                                      plan.create_dirs.end());
    std::vector<job::JobId> jobs;
    for (const auto &target : targets) {
        if (const auto valid = core::validate_absolute(target); !valid) {
            return valid.error();
        }
        if (create_dirs.count(target) != 0) {
            const auto path = target.substr(0, target.find_last_not_of('/') + 1);
            const auto parent = Glib::path_get_dirname(path);
            const auto name = Glib::path_get_basename(path);
            struct stat status {};
            if (stat(parent.c_str(), &status) != 0) {
                const auto error =
                    core::error_from_errno(errno, "check destination parent", parent);
                if (error.code == core::ErrorCode::NOT_FOUND) {
                    continue;
                }
                return error;
            }
            const auto created = fs::create_dir(parent, name);
            if (!created) {
                if (created.error().code == core::ErrorCode::NOT_FOUND) {
                    continue;
                }
                if (created.error().code != core::ErrorCode::EXISTS) {
                    return created.error();
                }
            }
        }
        const auto submitted =
            fs::move(queue, sources.at(target), target, policy, fs::Confirmation::NONE);
        if (!submitted) {
            return submitted.error();
        }
        jobs.push_back(submitted.value());
    }
    return jobs;
}

} // namespace filescope::automation
