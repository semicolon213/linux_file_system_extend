#pragma once

#include "core/event.hpp"
#include "his/his.hpp"
#include "job/job.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm/box.h>

namespace filescope::ui {

namespace presentation {
std::string display_path(const std::string &path);
std::string format_bytes(std::uint64_t bytes);
std::string format_signed_delta(std::int64_t delta);
std::string event_label(core::EventKind kind);
std::string format_time(std::int64_t observed_at_us, bool milliseconds);
} // namespace presentation

class ChangePanel final : public Gtk::Box {
  public:
    struct Target {
        std::string path;
        bool directory = false;
        bool deleted = false;
        std::string event;
        std::int64_t observed_at_us = 0;
    };

    using Notify = std::function<void(const std::string &, bool)>;
    using FolderEvents = std::function<std::vector<core::EventPtr>(const std::string &)>;
    using WatchRoot = std::function<std::optional<std::string>(const std::string &)>;
    using OpenGitLog = std::function<void(const std::string &)>;
    ChangePanel(job::JobQueue &queue, Notify notify, FolderEvents folder_events,
                WatchRoot watch_root, OpenGitLog open_git_log, sigc::slot<void> refresh_trash);
    ~ChangePanel() override;

    void set_history(his::History *history, const std::string &reason = {});
    void set_target(Target target);
    void set_enabled(bool enabled);
    void set_git_available(bool available);
    void update_events(const std::vector<core::EventPtr> &events);
    void version_added(const his::Version &version);
    bool cancel_confirmation();
    void create_checkpoint(const std::string &folder);
    void create_snapshot(const std::string &folder);
    void open_text(const std::string &path, bool edit);
    bool text_key(GdkEventKey *event);
    bool finish_text_job(job::JobId id, const std::optional<core::Error> &error);
    void set_trash_target(const std::string &path, bool info_missing,
                          const sigc::slot<void> &restore, const sigc::slot<void> &elsewhere,
                          bool is_protected = false, const sigc::slot<void> &protection = {});
    void shutdown();

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
