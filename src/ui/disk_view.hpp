#pragma once

#include "job/job.hpp"

#include <memory>
#include <optional>
#include <string>

#include <gtkmm/box.h>

namespace filescope::disk {
class Analyzer;
class DuplicateFinder;
} // namespace filescope::disk

namespace filescope::ui {

class DiskView final : public Gtk::Box {
  public:
    DiskView(disk::Analyzer &analyzer, disk::DuplicateFinder &duplicates,
             const sigc::slot<void> &close,
             const sigc::slot<void(const std::string &, bool)> &open_item,
             const sigc::slot<void(const std::string &)> &open_partition,
             const sigc::slot<std::optional<job::JobId>(const std::vector<std::string> &)> &trash);
    ~DiskView() override;

    void open(const std::string &path);
    void close();
    bool handle_key(GdkEventKey *event);
    bool finish_trash(job::JobId id, const std::vector<job::ItemResult> &results);

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
