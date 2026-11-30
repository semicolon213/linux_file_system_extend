#pragma once

#include "core/error.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <giomm/cancellable.h>
#include <sigc++/slot.h>

namespace filescope::dev {

core::Result<std::optional<std::string>> find_git_root(const std::string &dir);
std::optional<std::string> find_git();

enum class Change : std::uint8_t {
    UNMODIFIED,
    MODIFIED,
    TYPE_CHANGED,
    ADDED,
    DELETED,
    RENAMED,
    COPIED,
    UPDATED_UNMERGED
};

struct StatusEntry {
    std::string path;
    std::string orig_path;
    Change index = Change::UNMODIFIED;
    Change worktree = Change::UNMODIFIED;
    bool untracked = false;
    bool ignored = false;
    bool unmerged = false;
};

struct Branch {
    std::string head;
    std::string oid;
    std::string upstream;
    std::optional<std::int32_t> ahead;
    std::optional<std::int32_t> behind;
    bool detached = false;
};

struct Status {
    Branch branch;
    std::vector<StatusEntry> entries;
};

struct Commit {
    std::string hash;
    std::string author;
    std::int64_t time_s = 0;
    std::string subject;
};

core::Result<Status> parse_status_v2(std::string_view z_output);
core::Result<std::vector<Commit>> parse_log(std::string_view output);

using StatusSlot = sigc::slot<void(core::Result<Status>)>;
using LogSlot = sigc::slot<void(core::Result<std::vector<Commit>>)>;

void status_async(const std::string &repo_root, const Glib::RefPtr<Gio::Cancellable> &cancellable,
                  StatusSlot done);

struct LogQuery {
    std::string repo_root;
    std::optional<std::string> path;
    std::uint32_t max_count = 200;
};

void log_async(LogQuery query, const Glib::RefPtr<Gio::Cancellable> &cancellable, LogSlot done);

enum class ProjectKind : std::uint8_t {
    CMAKE,
    MAKE,
    MESON,
    NODE,
    PYTHON,
    RUST,
    GO,
    JAVA_MAVEN,
    JAVA_GRADLE
};
core::Result<std::vector<ProjectKind>> detect_project(const std::string &dir);

struct Editor {
    std::string id;
    std::string display_name;
    std::string program;
};

std::vector<Editor> find_editors();
core::Result<void> open_in_editor(const std::string &editor_id, const std::string &path);

} // namespace filescope::dev
