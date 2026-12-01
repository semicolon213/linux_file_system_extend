#pragma once

#include "core/event.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

namespace filescope::ui {

class GitView final {
  public:
    using Notify = std::function<void(const std::string &)>;
    using Changed = std::function<void()>;

    struct Cell {
        std::string symbol;
        std::string description;
    };

    GitView(Gtk::Window &window, Notify notify, Changed changed);
    ~GitView();
    void build_header(Gtk::Box &header);
    void build_log(Gtk::Stack &stack, Gtk::StackSwitcher &switcher);
    void build_status(Gtk::Box &bar);
    void enter(const std::string &folder);
    void stop();
    void events(const std::vector<core::EventPtr> &events);
    void refresh_later();
    void open_log(std::optional<std::string> path = {});
    void fill_editors(Gtk::Menu &menu, const std::string &path) const;
    bool detected() const;
    bool has_git() const;
    bool contains(const std::string &path) const;
    bool manual() const;
    Cell cell(const std::string &path, bool directory) const;

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
