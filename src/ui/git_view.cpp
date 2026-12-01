#include "git_view.hpp"

#include "change_panel.hpp"
#include "core/path.hpp"
#include "dev/dev.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include <sys/stat.h>
#include <unistd.h>

namespace filescope::ui {
namespace {

using dev::Change;
using presentation::display_path;

constexpr std::array kProjects{"CMake", "Make", "Meson", "Node",  "Python",
                               "Rust",  "Go",   "Maven", "Gradle"};

std::pair<char, const char *> describe(Change change) {
    switch (change) {
    case Change::MODIFIED:
        return {'M', "수정"};
    case Change::TYPE_CHANGED:
        return {'M', "형식 변경"};
    case Change::ADDED:
        return {'A', "추가"};
    case Change::COPIED:
        return {'A', "복사"};
    case Change::DELETED:
        return {'D', "삭제"};
    case Change::RENAMED:
        return {'R', "이름 변경"};
    case Change::UPDATED_UNMERGED:
        return {'U', "충돌"};
    case Change::UNMODIFIED:
        return {' ', "변경 없음"};
    }
    return {' ', "변경 없음"};
}

GitView::Cell status_cell(const dev::StatusEntry &entry) {
    if (entry.ignored) {
        return {};
    }
    if (entry.untracked) {
        return {"?", "추적 안 함"};
    }
    const auto symbol = entry.unmerged                         ? 'U'
                        : entry.worktree != Change::UNMODIFIED ? describe(entry.worktree).first
                                                               : describe(entry.index).first;
    if (symbol == ' ') {
        return {};
    }
    std::string description;
    if (entry.unmerged) {
        description = "충돌";
    }
    if (entry.index != Change::UNMODIFIED) {
        description +=
            std::string(description.empty() ? "" : ", ") + "인덱스 " + describe(entry.index).second;
    }
    if (entry.worktree != Change::UNMODIFIED) {
        description += std::string(description.empty() ? "" : ", ") + "작업 트리 " +
                       describe(entry.worktree).second;
    }
    if (!entry.orig_path.empty()) {
        description += " · 원래 경로 " + display_path(entry.orig_path);
    }
    return {std::string(1, symbol), std::move(description)};
}

void accessible(Gtk::Widget &widget, const std::string &name) {
    widget.get_accessible()->set_name(name);
}

Gtk::MenuItem &menu_item(Gtk::Menu &menu, const std::string &label,
                         const sigc::slot<void> &action = {}) {
    auto *item = Gtk::make_managed<Gtk::MenuItem>(label);
    item->set_sensitive(!action.empty());
    if (action) {
        item->signal_activate().connect(action);
    }
    menu.append(*item);
    return *item;
}

void erase_children(Gtk::Container &container) {
    for (auto *widget : container.get_children()) {
        container.remove(*widget);
    }
}

std::string error_line(const std::string &message) {
    return display_path(message.substr(0, message.find('\n')));
}

struct Probe {
    std::string root;
    std::vector<dev::ProjectKind> projects;
    std::vector<dev::Editor> editors;
    bool automatic = false;
    bool git = false;
};

Probe probe(const std::string &folder) {
    Probe result;
    const auto root = dev::find_git_root(folder);
    if (root) {
        result.root = root.value().value_or("");
    }
    if (!result.root.empty()) {
        struct stat info {};
        result.automatic = lstat(result.root.c_str(), &info) == 0 && S_ISDIR(info.st_mode) &&
                           info.st_uid == getuid() &&
                           g_strcmp0(g_getenv("FILESCOPE_TEST_GIT_FOREIGN_OWNER"), "1") != 0;
        result.git = dev::find_git().has_value();
    }
    auto projects = dev::detect_project(folder);
    if (projects) {
        result.projects = std::move(projects).value();
    }
    result.editors = dev::find_editors();
    return result;
}

} // namespace

class GitView::Impl final {
  public:
    Impl(Gtk::Window &window, Notify notify, Changed changed)
        : window_(window), notify_(std::move(notify)), changed_(std::move(changed)) {
        resize_ = window_.signal_size_allocate().connect([this](Gtk::Allocation &allocation) {
            const bool compact = allocation.get_width() <= 1279;
            if (compact_ != compact) {
                compact_ = compact;
                render_header();
            }
        });
    }

    ~Impl() { stop(); }

    void build_header(Gtk::Box &box) {
        button_ = Gtk::make_managed<Gtk::MenuButton>();
        button_->set_no_show_all(true);
        button_->set_valign(Gtk::ALIGN_CENTER);
        button_->get_style_context()->add_class("fs-git-branch");
        auto *labels = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        head_ = Gtk::make_managed<Gtk::Label>();
        head_->set_max_width_chars(28);
        head_->set_ellipsize(Pango::ELLIPSIZE_END);
        distance_ = Gtk::make_managed<Gtk::Label>();
        distance_->get_style_context()->add_class("fs-dim");
        labels->pack_start(*head_, false, false);
        labels->pack_start(*distance_, false, false);
        button_->add(*labels);
        labels->show_all();
        menu_ = Gtk::make_managed<Gtk::Menu>();
        menu_->get_style_context()->add_class("fs-file-menu");
        button_->set_popup(*menu_);
        box.pack_start(*button_, false, false);
        projects_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        projects_->set_no_show_all(true);
        box.pack_start(*projects_, false, false);
    }

    void build_status(Gtk::Box &bar) {
        status_ = Gtk::make_managed<Gtk::Label>();
        status_->get_style_context()->add_class("fs-change-path");
        status_->set_ellipsize(Pango::ELLIPSIZE_END);
        status_->set_max_width_chars(85);
        status_->set_no_show_all(true);
        bar.pack_end(*status_, false, false);
    }

    void build_log(Gtk::Stack &stack, Gtk::StackSwitcher &switcher) {
        stack_ = &stack;
        switcher_ = &switcher;
        log_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        log_->set_no_show_all(true);
        accessible(*log_, "Git 로그");
        stack.add(*log_, "git", "Git 로그");
        log_visibility_ = stack.property_visible_child_name().signal_changed().connect([this] {
            if (stack_->get_visible_child_name() == "git" && !log_built_) {
                open_log();
            }
        });
    }

    void enter(const std::string &folder) {
        if (stopped_ || folder_ == folder) {
            return;
        }
        folder_ = folder;
        refresh_.disconnect();
        cancel(probe_cancel_);
        cancel(status_cancel_);
        cancel(log_cancel_);
        probe_ = {};
        status_data_.reset();
        cells_.clear();
        directories_.clear();
        set_status("");
        log_built_ = false;
        if (log_) {
            if (stack_->get_visible_child_name() == "git") {
                stack_->set_visible_child("log");
            }
            log_->hide();
            erase_children(*log_);
        }
        render_header();
        changed_();
        if (folder.empty()) {
            return;
        }
        probe_cancel_ = Gio::Cancellable::create();
        auto task = std::make_unique<ProbeWork>();
        task->owner = this;
        task->life = life_;
        task->folder = folder;
        auto *request = g_task_new(nullptr, probe_cancel_->gobj(), probe_done, nullptr);
        task->submitted.store(true, std::memory_order_release);
        g_task_set_task_data(request, task.release(), [](gpointer data) {
            const std::unique_ptr<ProbeWork> owned(static_cast<ProbeWork *>(data));
        });
        g_task_run_in_thread(request, run_probe);
        g_object_unref(request);
    }

    void stop() {
        if (std::exchange(stopped_, true)) {
            return;
        }
        life_.reset();
        resize_.disconnect();
        log_visibility_.disconnect();
        refresh_.disconnect();
        cancel(probe_cancel_);
        cancel(status_cancel_);
        cancel(log_cancel_);
        // Wait for the cancelled Git workers to reap their processes before GTK exits.
        while (pending_ != 0) {
            g_main_context_iteration(nullptr, TRUE);
        }
    }

    bool detected() const { return !probe_.root.empty(); }
    bool has_git() const { return probe_.git; }
    bool manual() const { return detected() && has_git() && !probe_.automatic; }
    bool contains(const std::string &path) const {
        return detected() && core::is_ancestor(probe_.root, path);
    }

    Cell cell(const std::string &path, bool directory) const {
        const auto found = cells_.find(path);
        if (directory && (found != cells_.end() || directories_.count(path) != 0)) {
            return {"·", "하위에 Git 변경 있음"};
        }
        return found == cells_.end() ? Cell{} : found->second;
    }

    void events(const std::vector<core::EventPtr> &events) {
        if (detected() && std::any_of(events.begin(), events.end(), [this](const auto &event) {
                return contains(event->path) ||
                       (!event->old_path.empty() && contains(event->old_path));
            })) {
            refresh_later();
        }
    }

    void refresh_later() {
        if (stopped_ || !detected() || !has_git() || !probe_.automatic || refresh_.connected()) {
            return;
        }
        refresh_ = Glib::signal_timeout().connect(
            [this] {
                refresh_status();
                return false;
            },
            500);
    }

    void fill_editors(Gtk::Menu &menu, const std::string &path) const {
        erase_children(menu);
        if (probe_.editors.empty()) {
            menu_item(menu, "찾은 편집기 없음");
        }
        for (const auto &editor : probe_.editors) {
            menu_item(menu, editor.display_name, [this, path, id = editor.id] {
                const auto result = dev::open_in_editor(id, path);
                if (!result) {
                    notify_("편집기를 열지 못했습니다: " + error_line(result.error().message));
                }
            });
        }
        menu.show_all();
    }

    void open_log(std::optional<std::string> path = {}) {
        if (!detected() || stopped_ || (path && !contains(*path))) {
            return;
        }
        cancel(log_cancel_);
        log_built_ = true;
        log_path_ = std::move(path);
        stack_->set_visible_child("git");
        erase_children(*log_);
        if (log_path_) {
            auto *filter = Gtk::make_managed<Gtk::Button>(
                "파일: " + display_path(Glib::path_get_basename(*log_path_)) + " ×");
            filter->set_halign(Gtk::ALIGN_START);
            filter->get_style_context()->add_class("fs-chip");
            filter->signal_clicked().connect([this] { open_log(); });
            log_->pack_start(*filter, false, false);
            filter->show();
        }
        if (!has_git()) {
            log_label("git이 설치되어 있지 않습니다", "fs-dim");
            return;
        }
        auto *skeleton = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        accessible(*skeleton, "불러오는 중…");
        for (int i = 0; i < 6; ++i) {
            auto *line = Gtk::make_managed<Gtk::Box>();
            line->get_style_context()->add_class("fs-skeleton");
            skeleton->pack_start(*line, false, false);
        }
        log_->pack_start(*skeleton, false, false);
        skeleton->show_all();
        log_cancel_ = Gio::Cancellable::create();
        ++pending_;
        dev::log_async({probe_.root, log_path_, 200}, log_cancel_,
                       [this, request = log_cancel_, skeleton](auto commits) {
                           --pending_;
                           if (request == log_cancel_ && !stopped_) {
                               log_->remove(*skeleton);
                               render_log(std::move(commits));
                           }
                       });
    }

  private:
    struct ProbeWork {
        Impl *owner = nullptr;
        std::weak_ptr<int> life;
        std::string folder;
        Probe result;
        std::atomic<bool> submitted{false};
        std::atomic<bool> completed{false};
    };

    struct LogColumns : Gtk::TreeModel::ColumnRecord {
        LogColumns() {
            add(hash);
            add(short_hash);
            add(subject);
            add(author);
            add(time);
        }
        Gtk::TreeModelColumn<Glib::ustring> hash, short_hash, subject, author, time;
    } columns_;

    static void cancel(Glib::RefPtr<Gio::Cancellable> &request) {
        if (request) {
            request->cancel();
            request.reset();
        }
    }

    static void run_probe(GTask *task, gpointer, gpointer data, GCancellable *cancellable) {
        auto &work = *static_cast<ProbeWork *>(data);
        g_assert_true(work.submitted.load(std::memory_order_acquire));
        try {
            if (!g_cancellable_is_cancelled(cancellable)) {
                work.result = probe(work.folder);
            }
        } catch (const std::exception &error) {
            g_debug("FileScope Git discovery: %s", error.what());
        }
        work.completed.store(true, std::memory_order_release);
        g_task_return_boolean(task, true);
    }

    static void probe_done(GObject *, GAsyncResult *result, gpointer) {
        auto *task = G_TASK(result);
        auto &work = *static_cast<ProbeWork *>(g_task_get_task_data(task));
        g_assert_true(work.completed.load(std::memory_order_acquire));
        if (!g_task_propagate_boolean(task, nullptr) || work.life.expired()) {
            return;
        }
        auto &owner = *work.owner;
        owner.probe_ = std::move(work.result);
        owner.render_header();
        if (owner.detected()) {
            owner.log_->show();
            owner.log_->set_sensitive(owner.has_git());
            for (auto *child : owner.switcher_->get_children()) {
                if (child->get_accessible()->get_name() == "Git 로그") {
                    child->set_sensitive(owner.has_git());
                    break;
                }
            }
            if (!owner.has_git()) {
                owner.set_status("git이 설치되어 있지 않습니다");
                owner.log_label("git이 설치되어 있지 않습니다", "fs-dim");
            } else {
                if (owner.manual()) {
                    owner.set_status("Git 상태: 수동");
                } else {
                    owner.refresh_status();
                }
            }
        }
        owner.changed_();
    }

    void set_status(const std::string &text) const {
        if (status_) {
            status_->set_text(text);
            status_->set_tooltip_text(text);
            status_->set_visible(!text.empty());
        }
    }

    void refresh_status() {
        if (!has_git() || stopped_) {
            return;
        }
        if (status_cancel_) {
            cancel(status_cancel_);
        }
        status_cancel_ = Gio::Cancellable::create();
        ++pending_;
        dev::status_async(
            probe_.root, status_cancel_, [this, request = status_cancel_](auto status) {
                --pending_;
                if (request != status_cancel_ || stopped_) {
                    return;
                }
                status_cancel_.reset();
                cells_.clear();
                directories_.clear();
                if (status) {
                    status_data_ = std::move(status.value().branch);
                    std::map<char, unsigned> counts;
                    for (const auto &entry : status.value().entries) {
                        auto cell = status_cell(entry);
                        if (cell.symbol.empty()) {
                            continue;
                        }
                        ++counts[cell.symbol.front()];
                        auto path = entry.path;
                        if (!path.empty() && path.back() == '/') {
                            path.pop_back();
                        }
                        path = core::path_join(probe_.root, path);
                        cells_.emplace(path, std::move(cell));
                        for (auto parent = Glib::path_get_dirname(path);
                             parent != probe_.root && contains(parent);
                             parent = Glib::path_get_dirname(parent)) {
                            if (!directories_.insert(parent).second) {
                                break;
                            }
                        }
                    }
                    std::string summary;
                    for (const char key : std::string("MADRU?")) {
                        const auto count = counts.find(key);
                        if (count != counts.end()) {
                            summary += (summary.empty() ? "Git " : " · ") + std::string(1, key) +
                                       " " + std::to_string(count->second);
                        }
                    }
                    set_status(manual() ? "Git 상태: 수동" +
                                              (summary.empty() ? summary : " · " + summary)
                                        : summary);
                } else {
                    status_data_.reset();
                    set_status("⚠ Git 상태를 읽지 못했습니다: " +
                               error_line(status.error().message));
                }
                render_header();
                changed_();
            });
    }

    std::string project_names() const {
        std::string names;
        for (const auto project : probe_.projects) {
            if (!names.empty()) {
                names += ", ";
            }
            names += kProjects.at(static_cast<std::size_t>(project));
        }
        return names;
    }

    void render_header() {
        if (!button_) {
            return;
        }
        button_->set_visible(detected());
        button_->set_sensitive(has_git());
        std::string text = has_git() ? "…" : "Git 없음";
        std::string distances;
        std::string description;
        if (status_data_) {
            const auto &branch = *status_data_;
            text =
                branch.detached ? "분리됨 " + branch.oid.substr(0, 8) : display_path(branch.head);
            if (const auto ahead = branch.ahead.value_or(0); ahead > 0) {
                distances = "↑" + std::to_string(ahead);
                description += ", 앞섬 " + std::to_string(ahead);
            }
            if (const auto behind = branch.behind.value_or(0); behind > 0) {
                distances +=
                    (distances.empty() ? "" : " ") + std::string("↓") + std::to_string(behind);
                description += ", 뒤처짐 " + std::to_string(behind);
            }
        }
        head_->set_text("⎇ " + text);
        distance_->set_text(distances);
        distance_->set_visible(!compact_ && !distances.empty());
        const std::string name = has_git() ? "Git 브랜치 " + text + description : "Git 없음";
        accessible(*button_, name);
        button_->set_tooltip_text(has_git() ? name : "git 실행 파일을 찾지 못했습니다");
        const auto names = project_names();
        button_->get_accessible()->set_description(names.empty() ? "" : "프로젝트: " + names);
        erase_children(*projects_);
        projects_->set_visible(!compact_ && !names.empty());
        for (const auto project : probe_.projects) {
            auto *chip =
                Gtk::make_managed<Gtk::Label>(kProjects.at(static_cast<std::size_t>(project)));
            chip->get_style_context()->add_class("fs-git-project");
            projects_->pack_start(*chip, false, false);
            chip->show();
        }
        if (detected() && !menu_->get_mapped()) {
            render_menu();
        }
    }

    void render_menu() {
        erase_children(*menu_);
        menu_item(*menu_, "Git 상태 새로 고침", [this] { refresh_status(); });
        menu_item(*menu_, "Git 로그 보기", [this] { open_log(); });
        menu_->append(*Gtk::make_managed<Gtk::SeparatorMenuItem>());
        auto *item = Gtk::make_managed<Gtk::MenuItem>("편집기로 열기");
        auto *editors = Gtk::make_managed<Gtk::Menu>();
        fill_editors(*editors, folder_);
        item->set_submenu(*editors);
        menu_->append(*item);
        menu_->append(*Gtk::make_managed<Gtk::SeparatorMenuItem>());
        auto &root = menu_item(*menu_, "저장소 루트 · " + display_path(probe_.root));
        root.get_style_context()->add_class("fs-data");
        const auto names = project_names();
        if (compact_ && !names.empty()) {
            menu_item(*menu_, "프로젝트: " + names);
        }
        menu_->show_all();
    }

    void log_label(const std::string &text, const char *style) {
        auto *label = Gtk::make_managed<Gtk::Label>(text);
        label->set_xalign(0);
        label->set_line_wrap(true);
        label->get_style_context()->add_class(style);
        log_->pack_start(*label, false, false);
        label->show();
    }

    void render_log(core::Result<std::vector<dev::Commit>> commits) {
        if (!commits) {
            const auto &err = commits.error();
            if (err.message.find("does not have any commits yet") != std::string::npos) {
                log_label("아직 커밋이 없습니다", "fs-dim");
                return;
            }
            log_label("Git 로그를 읽지 못했습니다: " + error_line(err.message), "fs-band");
            auto *retry = Gtk::make_managed<Gtk::Button>("다시 시도");
            retry->signal_clicked().connect([this] { open_log(log_path_); });
            log_->pack_start(*retry, false, false);
            retry->show();
            return;
        }
        if (commits.value().empty()) {
            log_label(log_path_ ? "이 파일을 바꾼 커밋이 없습니다" : "아직 커밋이 없습니다",
                      "fs-dim");
            return;
        }
        auto model = Gtk::ListStore::create(columns_);
        auto *table = Gtk::make_managed<Gtk::TreeView>(model);
        accessible(*table, "Git 로그");
        table->set_headers_visible(false);
        table->get_style_context()->add_class("fs-history-table");
        table->append_column("해시", columns_.short_hash);
        table->append_column("제목", columns_.subject);
        table->append_column("작성자", columns_.author);
        table->append_column("시각", columns_.time);
        const auto columns = table->get_columns();
        constexpr std::array widths{80, 0, 140, 96};
        for (std::size_t index = 0; index < columns.size(); ++index) {
            auto *renderer =
                dynamic_cast<Gtk::CellRendererText *>(columns[index]->get_first_cell());
            renderer->set_fixed_size(-1, 24);
            renderer->property_ellipsize() = Pango::ELLIPSIZE_END;
            columns[index]->set_sizing(Gtk::TREE_VIEW_COLUMN_FIXED);
            if (widths[index] > 0) {
                columns[index]->set_fixed_width(widths[index]);
            } else {
                columns[index]->set_expand(true);
            }
            if (index == 0 || index == 3) {
                renderer->property_family() = "monospace";
                Gdk::RGBA dim;
                if (table->get_style_context()->lookup_color("fs_dim", dim)) {
                    renderer->property_foreground_rgba() = dim;
                }
            }
        }
        for (const auto &commit : commits.value()) {
            auto row = *model->append();
            row[columns_.hash] = commit.hash;
            row[columns_.short_hash] = commit.hash.substr(0, 8);
            row[columns_.subject] = display_path(commit.subject);
            row[columns_.author] = display_path(commit.author);
            const auto time = Glib::DateTime::create_now_local(commit.time_s);
            row[columns_.time] = time ? time.format("%m-%d %H:%M") : Glib::ustring("—");
        }
        table->signal_key_press_event().connect(
            [this, table](GdkEventKey *event) {
                if (event->keyval == GDK_KEY_c && (event->state & GDK_CONTROL_MASK) != 0) {
                    const auto row = table->get_selection()->get_selected();
                    if (row) {
                        Gtk::Clipboard::get()->set_text((*row)[columns_.hash]);
                        notify_("해시를 복사했습니다");
                    }
                    return true;
                }
                return false;
            },
            false);
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->add(*table);
        log_->pack_start(*scroll);
        scroll->show_all();
        log_label("최근 200개", "fs-dim");
    }

    Gtk::Window &window_;
    Notify notify_;
    Changed changed_;
    Gtk::MenuButton *button_ = nullptr;
    Gtk::Label *head_ = nullptr;
    Gtk::Label *distance_ = nullptr;
    Gtk::Menu *menu_ = nullptr;
    Gtk::Box *projects_ = nullptr;
    Gtk::Label *status_ = nullptr;
    Gtk::Box *log_ = nullptr;
    Gtk::Stack *stack_ = nullptr;
    Gtk::StackSwitcher *switcher_ = nullptr;
    sigc::connection resize_;
    sigc::connection log_visibility_;
    sigc::connection refresh_;
    std::shared_ptr<int> life_ = std::make_shared<int>();
    Glib::RefPtr<Gio::Cancellable> probe_cancel_, status_cancel_, log_cancel_;
    std::string folder_;
    Probe probe_;
    std::optional<dev::Branch> status_data_;
    std::unordered_map<std::string, Cell> cells_;
    std::unordered_set<std::string> directories_;
    std::optional<std::string> log_path_;
    unsigned pending_ = 0;
    bool compact_ = false;
    bool log_built_ = false;
    bool stopped_ = false;
};

GitView::GitView(Gtk::Window &window, Notify notify, Changed changed)
    : impl_(std::make_unique<Impl>(window, std::move(notify), std::move(changed))) {}
GitView::~GitView() = default;
void GitView::build_header(Gtk::Box &header) { impl_->build_header(header); }
void GitView::build_log(Gtk::Stack &stack, Gtk::StackSwitcher &switcher) {
    impl_->build_log(stack, switcher);
}
void GitView::build_status(Gtk::Box &bar) { impl_->build_status(bar); }
void GitView::enter(const std::string &folder) { impl_->enter(folder); }
void GitView::stop() { impl_->stop(); }
void GitView::events(const std::vector<core::EventPtr> &events) { impl_->events(events); }
void GitView::refresh_later() { impl_->refresh_later(); }
void GitView::open_log(std::optional<std::string> path) { impl_->open_log(std::move(path)); }
void GitView::fill_editors(Gtk::Menu &menu, const std::string &path) const {
    impl_->fill_editors(menu, path);
}
bool GitView::detected() const { return impl_->detected(); }
bool GitView::has_git() const { return impl_->has_git(); }
bool GitView::contains(const std::string &path) const { return impl_->contains(path); }
bool GitView::manual() const { return impl_->manual(); }
GitView::Cell GitView::cell(const std::string &path, bool directory) const {
    return impl_->cell(path, directory);
}

} // namespace filescope::ui
