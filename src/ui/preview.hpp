#pragma once

#include <giomm/cancellable.h>
#include <gtkmm/box.h>
#include <gtkmm/textview.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace filescope::ui {

Gtk::TextView &make_preview_text_view();
void set_preview_text(Gtk::TextView &editor, const Glib::ustring &text);
#if FILESCOPE_HAVE_GTKSOURCEVIEW
std::string set_preview_language(Gtk::TextView &editor, const std::string &path);
#endif

class Preview final : public Gtk::Box {
  public:
    using Action = std::function<void()>;
    explicit Preview(Action open_default, Action show_text = {});
    ~Preview() override;
    void show_file(std::string path, bool directory, bool deleted);
    void clear();
#if FILESCOPE_HAVE_LIBARCHIVE
    bool archive_list_has_focus() const;
#endif

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace filescope::ui
