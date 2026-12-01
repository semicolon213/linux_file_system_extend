#pragma once

#include <giomm/cancellable.h>
#include <gtkmm/box.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace filescope::ui {

class Preview final : public Gtk::Box {
  public:
    using Action = std::function<void()>;
    explicit Preview(Action open_default, Action show_text = {});
    ~Preview() override;
    void show_file(std::string path, bool directory, bool deleted);
    void clear();

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
