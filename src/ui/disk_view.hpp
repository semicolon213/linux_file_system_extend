#pragma once

#include <memory>
#include <string>

#include <gtkmm/box.h>

namespace filescope::disk {
class Analyzer;
}

namespace filescope::ui {

class DiskView final : public Gtk::Box {
  public:
    DiskView(disk::Analyzer &analyzer, const sigc::slot<void> &close,
             const sigc::slot<void(const std::string &, bool)> &open_item);
    ~DiskView() override;

    void open(const std::string &path);
    void close();
    bool handle_key(GdkEventKey *event);

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
