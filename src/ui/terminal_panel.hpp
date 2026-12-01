#pragma once

#if FILESCOPE_HAVE_VTE

#include <gtkmm.h>

#include <memory>
#include <string>
#include <vector>

namespace filescope::ui {

class TerminalPanel : public Gtk::Box {
  public:
    using PathAction = sigc::slot<void, const std::string &>;

    TerminalPanel(PathAction navigate, PathAction notify, sigc::slot<void> focus_files);
    ~TerminalPanel() override;

    bool open(const std::string &folder);
    void focus_terminal();
    bool has_terminal_focus(const Gtk::Widget *focus);
    void set_folder(const std::string &folder);
    bool empty() const;
    void shutdown();

  private:
    class Tab;

    Tab *active_tab();
    void close(Tab &tab);
    void refresh_header();
    void reveal_active_tab();
    void go_to(const Tab &tab);
    bool terminal_key(Tab &tab, GdkEventKey *event);

    PathAction navigate_, notify_;
    sigc::slot<void> focus_files_;
    Gtk::Notebook notebook_;
    Gtk::Box header_{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::ScrolledWindow tab_scroll_;
    Gtk::Box tab_list_{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::Button add_{"+"}, go_{"여기로 이동"};
    Gtk::Label path_;
    Gtk::CheckButton follow_{"탐색기 따라가기"};
    std::vector<std::unique_ptr<Tab>> tabs_;
    std::string folder_;
};

} // namespace filescope::ui

#endif
