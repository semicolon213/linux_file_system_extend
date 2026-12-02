#include "ui/terminal_panel.hpp"

#if FILESCOPE_HAVE_VTE

#include <gdk/gdkkeysyms.h>
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vte/vte.h>

#include <algorithm>
#include <utility>

namespace filescope::ui {
namespace {

constexpr int kMaxTabs = 8;

std::string local_directory(VteTerminal *terminal) {
#if VTE_CHECK_VERSION(0, 78, 0)
    // The variant preserves the OSC 7 URI text, including dot segments.
    std::unique_ptr<GVariant, decltype(&g_variant_unref)> termprop(
        vte_terminal_ref_termprop_variant_by_id(terminal, VTE_PROPERTY_ID_CURRENT_DIRECTORY_URI),
        g_variant_unref);
    const char *uri = termprop ? g_variant_get_string(termprop.get(), nullptr) : nullptr;
#else
    const char *uri = vte_terminal_get_current_directory_uri(terminal);
#endif
    if (!uri) {
        return {};
    }
    char *hostname = nullptr;
    std::unique_ptr<char, decltype(&g_free)> path(g_filename_from_uri(uri, &hostname, nullptr),
                                                  g_free);
    std::unique_ptr<char, decltype(&g_free)> host(hostname, g_free);
    if (!path || !g_path_is_absolute(path.get()) ||
        (host && *host && g_ascii_strcasecmp(host.get(), "localhost") != 0 &&
         g_ascii_strcasecmp(host.get(), g_get_host_name()) != 0)) {
        return {};
    }
    return path.get();
}

void style_terminal(VteTerminal *terminal, const Gtk::Widget &widget) {
    Pango::FontDescription font;
    font.set_family("Ubuntu Mono, Noto Sans Mono, monospace");
    font.set_absolute_size(13 * PANGO_SCALE);
    vte_terminal_set_font(terminal, font.gobj());

    const auto style = widget.get_style_context();
    Gdk::RGBA foreground, background, cursor, highlight;
    if (style->lookup_color("fs_ink", foreground) && style->lookup_color("fs_bg_2", background)) {
        vte_terminal_set_colors(terminal, foreground.gobj(), background.gobj(), nullptr, 0);
    }
    if (style->lookup_color("fs_sel", cursor)) {
        vte_terminal_set_color_cursor(terminal, cursor.gobj());
    }
    if (style->lookup_color("fs_sel_wash", highlight)) {
        vte_terminal_set_color_highlight(terminal, highlight.gobj());
    }
}

} // namespace

class TerminalPanel::Tab : public Gtk::Box {
  public:
    Tab(TerminalPanel &panel, std::string folder, std::string shell)
        : Gtk::Box(Gtk::ORIENTATION_VERTICAL), panel_(panel), folder_(std::move(folder)),
          shell_(std::move(shell)) {
        const auto name = Glib::filename_display_basename(folder_);
        auto *title = Gtk::make_managed<Gtk::Label>(name);
        title->set_max_width_chars(23);
        title->set_single_line_mode(true);
        title->set_ellipsize(Pango::ELLIPSIZE_END);
        if (auto *active = panel_.active_tab()) {
            auto group = active->selector.get_group();
            selector.set_group(group);
        }
        selector.set_mode(false);
        selector.set_tooltip_text(name);
        selector.get_accessible()->set_name(name);
        selector.get_style_context()->add_class("fs-terminal-tab");
        selector.add(*title);
        selector.signal_toggled().connect([this] {
            const int page = panel_.notebook_.page_num(*this);
            if (page >= 0 && selector.get_active() && panel_.active_tab() != this) {
                panel_.notebook_.set_current_page(page);
                panel_.focus_terminal();
            }
        });
        auto *close_button = Gtk::make_managed<Gtk::Button>("×");
        close_button->get_style_context()->add_class("fs-terminal-close");
        close_button->get_accessible()->set_name("터미널 닫기: " + name);
        close_button->signal_clicked().connect([this] { panel_.close(*this); });
        header.pack_start(selector, false, false);
        header.pack_start(*close_button, false, false);

        auto *row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        row->get_style_context()->add_class("fs-terminal-status");
        row->pack_start(status_, true, true);
        auto *restart = Gtk::make_managed<Gtk::Button>("다시 시작");
        restart->signal_clicked().connect([this] {
            spawn();
            panel_.focus_terminal();
        });
        row->pack_start(*restart, false, false);
        auto *close = Gtk::make_managed<Gtk::Button>("탭 닫기");
        close->signal_clicked().connect([this] { panel_.close(*this); });
        row->pack_start(*close, false, false);
        status_.set_xalign(0);
        row->show_all();
        result_.add(*row);
        result_.set_no_show_all(true);
        pack_start(result_, false, false);
    }

    ~Tab() override { destroy_terminal(); }

    void spawn() {
        destroy_terminal();
        reported_folder.clear();
        result_.hide();
        auto *widget = Gtk::manage(Glib::wrap(vte_terminal_new()));
        terminal = VTE_TERMINAL(widget->gobj());
        pack_start(*widget, true, true);
        style_terminal(terminal, *widget);
        vte_terminal_set_scrollback_lines(terminal, 10'000);
        widget->get_accessible()->set_name("터미널: " + Glib::filename_display_name(folder_));
        widget->signal_key_press_event().connect(
            [this](GdkEventKey *event) { return panel_.terminal_key(*this, event); }, false);
#if VTE_CHECK_VERSION(0, 78, 0)
        const auto *directory_signal = "termprop-changed::" VTE_TERMPROP_CURRENT_DIRECTORY_URI;
        auto directory_changed = +[](VteTerminal *vte, const char *, gpointer data) {
#else
        const auto *directory_signal = "current-directory-uri-changed";
        auto directory_changed = +[](VteTerminal *vte, gpointer data) {
#endif
            auto &tab = *static_cast<Tab *>(data);
            tab.reported_folder = local_directory(vte);
            tab.panel_.refresh_header();
            if (tab.follow) {
                tab.panel_.go_to(tab);
            }
        };
        g_signal_connect(terminal, directory_signal, G_CALLBACK(directory_changed), this);
        g_signal_connect(terminal, "child-exited",
                         G_CALLBACK(+[](VteTerminal *, int status, gpointer data) {
                             const auto code = std::to_string(
                                 WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
                             auto &tab = *static_cast<Tab *>(data);
                             tab.show_result("셸이 종료됐습니다 (코드 " + code + ")");
                             tab.status_.get_accessible()->set_name("종료됨 (코드 " + code + ")");
                         }),
                         this);
        widget->show();
        panel_.refresh_header();

        // The widget owns the callback association, so a pending spawn cannot outlive this tab.
        g_object_set_data(G_OBJECT(terminal), "filescope-terminal-tab", this);
        spawn_cancel_ = Gio::Cancellable::create();
        char *argv[] = {shell_.data(), nullptr};
        char term[] = "TERM=xterm-256color";
        char *env[] = {term, nullptr};
        vte_terminal_spawn_async(
            terminal, VTE_PTY_DEFAULT, folder_.c_str(), argv, env, G_SPAWN_DEFAULT, nullptr,
            nullptr, nullptr, -1, spawn_cancel_->gobj(),
            +[](VteTerminal *vte, GPid, GError *error, gpointer) {
                if (vte && error) {
                    auto *tab = static_cast<Tab *>(
                        g_object_get_data(G_OBJECT(vte), "filescope-terminal-tab"));
                    if (tab) {
                        const auto message = "셸을 시작할 수 없습니다: " +
                                             Glib::filename_display_name(error->message);
                        tab->show_result(message);
                    }
                }
            },
            nullptr);
    }

    VteTerminal *terminal = nullptr;
    std::string reported_folder;
    bool follow = false;
    Gtk::Box header{Gtk::ORIENTATION_HORIZONTAL};
    Gtk::RadioButton selector;

  private:
    void destroy_terminal() {
        if (terminal) {
            g_object_set_data(G_OBJECT(terminal), "filescope-terminal-tab", nullptr);
            g_signal_handlers_disconnect_by_data(terminal, this);
            spawn_cancel_->cancel();
            auto *widget = GTK_WIDGET(terminal);
            g_object_ref(widget);
            // Unparent first so VTE can unregister its input window before disposal.
            gtk_container_remove(GTK_CONTAINER(gobj()), widget);
            gtk_widget_destroy(widget);
            g_object_unref(widget);
            terminal = nullptr;
        }
    }

    void show_result(const Glib::ustring &message) {
        vte_terminal_set_input_enabled(terminal, false);
        status_.set_text(message);
        status_.get_accessible()->set_name(message);
        result_.show();
    }

    TerminalPanel &panel_;
    std::string folder_, shell_;
    Gtk::Box result_{Gtk::ORIENTATION_VERTICAL};
    Gtk::Label status_;
    Glib::RefPtr<Gio::Cancellable> spawn_cancel_;
};

TerminalPanel::TerminalPanel(PathAction navigate, PathAction notify, sigc::slot<void> focus_files)
    : Gtk::Box(Gtk::ORIENTATION_VERTICAL), navigate_(std::move(navigate)),
      notify_(std::move(notify)), focus_files_(std::move(focus_files)) {
    get_style_context()->add_class("fs-terminal-panel");
    get_accessible()->set_name("터미널 패널");
    // GTK's notebook accessible omits action widgets and controls inside tab labels.
    notebook_.set_show_tabs(false);
    notebook_.set_no_show_all(true);
    notebook_.signal_switch_page().connect([this](Gtk::Widget *, guint) { refresh_header(); });
    tab_scroll_.set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_NEVER);
    tab_scroll_.set_min_content_height(28);
    tab_scroll_.set_no_show_all(true);
    tab_list_.get_style_context()->add_class("fs-terminal-tabs");
    tab_scroll_.add(tab_list_);
    tab_list_.signal_size_allocate().connect([this](Gtk::Allocation &) { reveal_active_tab(); });
    path_.set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
    path_.set_single_line_mode(true);
    path_.set_width_chars(1);
    path_.set_max_width_chars(28);
    path_.get_style_context()->add_class("fs-terminal-path");
    go_.get_style_context()->add_class("fs-terminal-compact");
    go_.signal_clicked().connect([this] {
        if (const auto *tab = active_tab()) {
            go_to(*tab);
        }
    });
    follow_.signal_toggled().connect([this] {
        if (auto *tab = active_tab(); tab && tab->follow != follow_.get_active()) {
            tab->follow = follow_.get_active();
            refresh_header();
            if (tab->follow) {
                go_to(*tab);
            }
        }
    });
    add_.get_accessible()->set_name("새 터미널");
    add_.get_style_context()->add_class("fs-terminal-compact");
    add_.signal_clicked().connect([this] {
        if (open(folder_)) {
            focus_terminal();
        }
    });
    header_.pack_start(tab_scroll_, true, true);
    header_.pack_start(add_, false, false);
    header_.pack_start(path_, false, false);
    header_.pack_start(go_, false, false);
    header_.pack_start(follow_, false, false);
    pack_start(header_, false, false);
    pack_start(notebook_, true, true);
    tab_list_.show();
    path_.set_no_show_all(true);
    follow_.set_no_show_all(true);
    go_.set_no_show_all(true);
}

TerminalPanel::~TerminalPanel() { shutdown(); }

bool TerminalPanel::empty() const { return tabs_.empty(); }

bool TerminalPanel::open(const std::string &folder) {
    if (folder.empty() || notebook_.get_n_pages() >= kMaxTabs) {
        return false;
    }
    const auto *account = g_getenv("FILESCOPE_TEST_EMPTY_PW_SHELL") ? nullptr : getpwuid(getuid());
    const std::string shell = account && account->pw_shell ? account->pw_shell : "";
    if (shell.empty() || !g_path_is_absolute(shell.c_str()) ||
        !g_file_test(shell.c_str(), G_FILE_TEST_IS_EXECUTABLE) ||
        !g_file_test(shell.c_str(), G_FILE_TEST_IS_REGULAR)) {
        notify_("셸을 찾지 못했습니다: 실행 가능한 로그인 셸이 없습니다");
        return false;
    }

    auto &tab = *tabs_.emplace_back(std::make_unique<Tab>(*this, folder, shell));
    tab_list_.pack_start(tab.header, false, false);
    tab.header.show_all();
    tab.show_all();
    const int page = notebook_.append_page(tab);
    notebook_.set_current_page(page);
    tab.spawn();
    refresh_header();
    return true;
}

void TerminalPanel::focus_terminal() {
    if (auto *tab = active_tab(); tab && tab->terminal) {
        gtk_widget_grab_focus(GTK_WIDGET(tab->terminal));
    } else {
        add_.grab_focus();
    }
}

bool TerminalPanel::has_terminal_focus(const Gtk::Widget *focus) {
    const auto *tab = active_tab();
    return focus && tab && tab->terminal && focus->gobj() == GTK_WIDGET(tab->terminal);
}

void TerminalPanel::set_folder(const std::string &folder) {
    folder_ = folder;
    refresh_header();
}

void TerminalPanel::shutdown() {
    while (!tabs_.empty()) {
        notebook_.remove_page(*tabs_.back());
        tabs_.pop_back();
    }
}

TerminalPanel::Tab *TerminalPanel::active_tab() {
    const int page = notebook_.get_current_page();
    return page >= 0 ? static_cast<Tab *>(notebook_.get_nth_page(page)) : nullptr;
}

void TerminalPanel::close(Tab &tab) {
    const bool active = &tab == active_tab();
    notebook_.remove_page(tab);
    tabs_.erase(std::find_if(tabs_.begin(), tabs_.end(),
                             [&tab](const auto &candidate) { return candidate.get() == &tab; }));
    refresh_header();
    if (active) {
        focus_terminal();
    }
}

void TerminalPanel::refresh_header() {
    auto *tab = active_tab();
    const bool full = notebook_.get_n_pages() >= kMaxTabs;
    add_.set_sensitive(!full);
    add_.set_tooltip_text(full ? "터미널은 8개까지" : "");
    tab_scroll_.set_visible(!empty());
    notebook_.set_visible(!empty());
    if (tab) {
        tab->selector.set_active(true);
    }
    const bool has_path = tab && !tab->reported_folder.empty();
    const auto path = has_path ? Glib::filename_display_name(tab->reported_folder) : "";
    path_.set_text(path);
    path_.set_tooltip_text(path);
    path_.set_visible(has_path);
    follow_.set_visible(tab != nullptr);
    follow_.set_active(tab && tab->follow);
    go_.set_visible(has_path && !tab->follow && tab->reported_folder != folder_);
    reveal_active_tab();
}

void TerminalPanel::reveal_active_tab() {
    if (const auto *tab = active_tab()) {
        const auto allocation = tab->header.get_allocation();
        tab_scroll_.get_hadjustment()->clamp_page(allocation.get_x(),
                                                  allocation.get_x() + allocation.get_width());
    }
}

void TerminalPanel::go_to(const Tab &tab) {
    if (!tab.reported_folder.empty() && tab.reported_folder != folder_) {
        navigate_(tab.reported_folder);
    }
}

bool TerminalPanel::terminal_key(Tab &tab, GdkEventKey *event) {
    const auto mods = event->state & gtk_accelerator_get_default_mod_mask();
    const auto key = gdk_keyval_to_lower(event->keyval);
    if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        switch (key) {
        case GDK_KEY_w:
            close(tab);
            return true;
        case GDK_KEY_c:
            vte_terminal_copy_clipboard_format(tab.terminal, VTE_FORMAT_TEXT);
            return true;
        case GDK_KEY_v:
            vte_terminal_paste_clipboard(tab.terminal);
            return true;
        default:
            break;
        }
    }
    if (mods == GDK_CONTROL_MASK && (key == GDK_KEY_Page_Up || key == GDK_KEY_Page_Down)) {
        const int count = notebook_.get_n_pages();
        const int step = key == GDK_KEY_Page_Up ? count - 1 : 1;
        notebook_.set_current_page((notebook_.get_current_page() + step) % count);
        focus_terminal();
        return true;
    }
    if (mods == 0U && key == GDK_KEY_F6) {
        focus_files_();
        return true;
    }
    return false;
}

} // namespace filescope::ui

#endif
