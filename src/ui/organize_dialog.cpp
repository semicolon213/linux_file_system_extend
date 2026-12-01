#include "ui/organize_dialog.hpp"

#include "core/path.hpp"
#include "nav/nav.hpp"
#include "search/search.hpp"
#include "ui/change_panel.hpp"
#include "ui/worker_task.hpp"

#include <algorithm>
#include <cerrno>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unordered_set>

#include <gtkmm.h>

namespace filescope::ui {
namespace {

using presentation::display_path;

constexpr auto kPreviewHint = "미리보기로 어떤 파일이 어디로 옮겨질지 먼저 확인합니다";

void style(Gtk::Widget &widget, const char *name) { widget.get_style_context()->add_class(name); }

Gtk::Label &label(Gtk::Box &box, const Glib::ustring &text) {
    auto *widget = Gtk::make_managed<Gtk::Label>(text);
    widget->set_xalign(0.0F);
    widget->set_line_wrap(true);
    box.pack_start(*widget, false, false);
    return *widget;
}

Gtk::Button &button(Gtk::Box &box, const Glib::ustring &text, const sigc::slot<void> &click) {
    auto *widget = Gtk::make_managed<Gtk::Button>(text);
    style(*widget, "fs-disk-compact");
    widget->signal_clicked().connect(click);
    box.pack_start(*widget, false, false);
    return *widget;
}

void input_error(Gtk::Entry &entry, const Glib::ustring &error = {}) {
    entry.get_accessible()->set_description(error);
    if (error.empty()) {
        entry.get_style_context()->remove_class("fs-invalid");
        entry.unset_icon(Gtk::ENTRY_ICON_SECONDARY);
        return;
    }
    style(entry, "fs-invalid");
    entry.set_icon_from_icon_name("dialog-warning-symbolic", Gtk::ENTRY_ICON_SECONDARY);
    entry.set_icon_activatable(false, Gtk::ENTRY_ICON_SECONDARY);
    entry.set_icon_tooltip_text(error, Gtk::ENTRY_ICON_SECONDARY);
}

std::vector<std::string> parse_extensions(const Glib::ustring &text) {
    std::vector<std::string> extensions;
    std::istringstream stream(text.raw());
    std::string ext;
    while (std::getline(stream, ext, ',')) {
        const auto start = ext.find_first_not_of(" \t\r\n");
        const auto end = ext.find_last_not_of(" \t\r\n");
        extensions.push_back(start == std::string::npos ? "" : ext.substr(start, end - start + 1));
    }
    if (!text.empty() && text.raw().back() == ',') {
        extensions.emplace_back();
    }
    return extensions;
}

std::string format_extensions(const std::vector<std::string> &extensions) {
    std::string text;
    for (const auto &ext : extensions) {
        text += (text.empty() ? "" : ", ") + ext;
    }
    return text;
}

using TargetErrors = std::vector<std::optional<core::Error>>;

TargetErrors check_targets(const std::vector<automation::Rule> &rules, GCancellable *cancel) {
    TargetErrors errors;
    for (const auto &rule : rules) {
        if (g_cancellable_is_cancelled(cancel)) {
            break;
        }
        const auto existing = fs::find_conflicts({}, rule.target_dir);
        if (existing) {
            errors.emplace_back();
        } else if (existing.error().code == core::ErrorCode::NOT_FOUND) {
            const auto parent = fs::find_conflicts({}, Glib::path_get_dirname(rule.target_dir));
            errors.emplace_back(parent ? std::nullopt : std::make_optional(parent.error()));
        } else {
            errors.emplace_back(existing.error());
        }
    }
    return errors;
}

struct Preview {
    automation::Plan plan;
    std::unordered_set<std::string> conflicts;
};

core::Result<Preview> make_preview(const std::vector<automation::Candidate> &candidates,
                                   const std::vector<automation::Rule> &rules, bool hidden,
                                   GCancellable *cancel) {
    auto planned = automation::plan(candidates, rules, {hidden});
    if (!planned) {
        return planned.error();
    }
    Preview preview{std::move(planned).value(), {}};
    std::map<std::string, std::vector<std::string>> by_target;
    std::set<std::string> destinations;
    for (const auto &move : preview.plan.moves) {
        by_target[move.target_dir].push_back(move.source);
        if (!destinations
                 .insert(core::path_join(move.target_dir, Glib::path_get_basename(move.source)))
                 .second) {
            preview.conflicts.insert(move.source);
        }
    }
    for (const auto &[target, paths] : by_target) {
        if (g_cancellable_is_cancelled(cancel)) {
            return core::make_error(core::ErrorCode::CANCELLED, "");
        }
        const auto conflicts = fs::find_conflicts(paths, target);
        if (conflicts) {
            preview.conflicts.insert(conflicts.value().begin(), conflicts.value().end());
        } else if (conflicts.error().code != core::ErrorCode::NOT_FOUND ||
                   std::find(preview.plan.create_dirs.begin(), preview.plan.create_dirs.end(),
                             target) == preview.plan.create_dirs.end()) {
            return conflicts.error();
        }
    }
    return preview;
}

class OrganizeDialog final : public Gtk::Dialog {
  public:
    OrganizeDialog(Gtk::Window &parent, const std::string &folder)
        : Gtk::Dialog("정리 규칙 · " + display_path(Glib::path_get_basename(folder)), parent,
                      Gtk::DIALOG_USE_HEADER_BAR),
          folder_(folder) {
        set_modal(true);
        set_default_size(640, 520);
        build();
        reset_rules();
        search_.signal_hits().connect([this](auto id, const auto &hits) {
            if (id == search_id_) {
                for (const auto &hit : hits) {
                    candidates_.push_back({hit.path, hit.entry});
                }
            }
        });
        search_.signal_done().connect([this](auto id, const auto &result) {
            if (id != search_id_) {
                return;
            }
            search_id_ = 0;
            if (result) {
                denied_ = result.value().denied.size();
                denied_more_ = result.value().denied_more;
                plan_preview(std::exchange(candidates_, {}));
            } else {
                preview_failed(result.error());
            }
        });
        show_all_children();
        cancel_->grab_default();
        cancel_->grab_focus();
    }

    ~OrganizeDialog() override { cancel_pending(); }

    std::optional<OrganizeRequest> request() {
        if (run() == Gtk::RESPONSE_OK && move_->get_sensitive() && plan_) {
            return OrganizeRequest{std::move(*plan_), conflict_policy()};
        }
        return std::nullopt;
    }

  private:
    struct RuleRow {
        Gtk::Box *box;
        Gtk::Entry *name;
        Gtk::Entry *extensions;
        Gtk::Entry *target;
        std::string picked_target;
    };

    struct PreviewColumns : Gtk::TreeModel::ColumnRecord {
        PreviewColumns() {
            add(name);
            add(source);
            add(target);
            add(conflict);
        }

        Gtk::TreeModelColumn<Glib::ustring> name, source, target, conflict;
    };

    void build() {
        auto &content = *get_content_area();
        content.set_spacing(8);
        content.set_border_width(12);
        auto *rule_scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        rule_scroll->set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
        rule_scroll->set_propagate_natural_height(true);
        rule_scroll->set_max_content_height(160);
        rules_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 2);
        rules_->get_accessible()->set_name("정리 규칙");
        rule_scroll->add(*rules_);
        content.pack_start(*rule_scroll, false, false);
        auto *rule_actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        button(*rule_actions, "규칙 더하기", [this] {
            add_rule({}, true);
            rules_changed();
            rows_.back().name->grab_focus();
        });
        button(*rule_actions, "기본값으로", sigc::mem_fun(*this, &OrganizeDialog::reset_rules));
        content.pack_start(*rule_actions, false, false);
        style(label(content, "이 규칙은 이번 실행에만 씁니다"), "fs-dim");

        auto *options = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        recursive_ = Gtk::make_managed<Gtk::CheckButton>("하위 폴더 포함");
        hidden_ = Gtk::make_managed<Gtk::CheckButton>("숨김 파일 포함");
        options->pack_start(*recursive_, false, false);
        options->pack_start(*hidden_, false, false);
        label(*options, "같은 이름이 있으면");
        policy_ = Gtk::make_managed<Gtk::ComboBoxText>();
        policy_->get_accessible()->set_name("같은 이름이 있으면");
        policy_->append("건너뛰기");
        policy_->append("둘 다 유지");
        policy_->set_active(0);
        options->pack_start(*policy_, false, false);
        content.pack_start(*options, false, false);

        auto *preview_actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        preview_ =
            &button(*preview_actions, "미리보기", sigc::mem_fun(*this, &OrganizeDialog::preview));
        style(*preview_, "fs-disk-primary");
        content.pack_start(*preview_actions, false, false);
        summary_ = &label(content, kPreviewHint);
        style(*summary_, "fs-data");
        create_dirs_ = &label(content, {});
        style(*create_dirs_, "fs-dim");
        build_preview_table(content);

        auto *actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        actions->set_halign(Gtk::ALIGN_END);
        content.pack_start(*actions, false, false);
        cancel_ = &button(*actions, "취소", [this] { response(Gtk::RESPONSE_CANCEL); });
        cancel_->set_can_default(true);
        move_ = &button(*actions, "옮기기", [this] { response(Gtk::RESPONSE_OK); });
        style(*move_, "fs-disk-primary");
        move_->set_sensitive(false);
        recursive_->signal_toggled().connect(
            sigc::mem_fun(*this, &OrganizeDialog::options_changed));
        hidden_->signal_toggled().connect(sigc::mem_fun(*this, &OrganizeDialog::options_changed));
        policy_->signal_changed().connect(sigc::mem_fun(*this, &OrganizeDialog::options_changed));
    }

    void build_preview_table(Gtk::Box &content) {
        store_ = Gtk::ListStore::create(columns_);
        auto *table = Gtk::make_managed<Gtk::TreeView>(store_);
        table->get_accessible()->set_name("정리 규칙 이동 미리보기");
        table->set_tooltip_column(columns_.conflict.index());
        style(*table, "fs-disk-table");
        table->append_column("파일 이름", columns_.name);
        table->append_column("원래 위치", columns_.source);
        table->append_column("→ 대상", columns_.target);
        table->append_column("같은 이름", columns_.conflict);
        source_column_ = table->get_column(1);
        for (auto *column : table->get_columns()) {
            auto *cell = static_cast<Gtk::CellRendererText *>(column->get_first_cell());
            cell->set_fixed_size(-1, 24);
            cell->property_ellipsize() = Pango::ELLIPSIZE_MIDDLE;
            column->set_resizable(true);
        }
        for (int index : {1, 2}) {
            auto *cell =
                static_cast<Gtk::CellRendererText *>(table->get_column(index)->get_first_cell());
            cell->property_font() = "Ubuntu Mono 12px";
        }
        table->get_column(2)->set_expand(true);
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
        scroll->add(*table);
        content.pack_start(*scroll, true, true);
        table->set_headers_visible(true);
    }

    Gtk::Entry &add_entry(Gtk::Box &box, const Glib::ustring &text, const char *name, bool expand) {
        auto *entry = Gtk::make_managed<Gtk::Entry>();
        entry->set_text(text);
        entry->set_width_chars(8);
        entry->get_accessible()->set_name(name);
        entry->signal_changed().connect(sigc::mem_fun(*this, &OrganizeDialog::rules_changed));
        box.pack_start(*entry, expand, expand);
        return *entry;
    }

    void add_rule(const automation::Rule &rule, bool show) {
        auto *row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        row->set_size_request(-1, 30);
        auto &name = add_entry(*row, rule.name, "규칙 이름", false);
        name.set_size_request(120, -1);
        auto &ext = add_entry(*row, format_extensions(rule.extensions), "확장자 목록", true);
        ext.set_placeholder_text("png, jpg");
        style(ext, "fs-data");
        const auto target_text = rule.target_dir.empty()
                                     ? std::string{}
                                     : display_path(Glib::path_get_basename(rule.target_dir)) + "/";
        auto &target = add_entry(*row, target_text, "대상 폴더", true);
        style(target, "fs-data");
        auto &choose = button(*row, {}, [this, row] { choose_target(row); });
        choose.set_image_from_icon_name("folder-open-symbolic");
        choose.get_accessible()->set_name("대상 폴더 고르기");
        auto &remove = button(*row, "×", [this, row] { remove_rule(row); });
        remove.get_accessible()->set_name("규칙 지우기");
        rules_->pack_start(*row, false, false);
        rows_.push_back({row, &name, &ext, &target, {}});
        if (show) {
            row->show_all();
        }
    }

    auto find_row(const Gtk::Box *box) {
        return std::find_if(rows_.begin(), rows_.end(),
                            [box](const auto &row) { return row.box == box; });
    }

    void choose_target(Gtk::Box *box) {
        Gtk::FileChooserDialog dialog(*this, "대상 폴더 고르기",
                                      Gtk::FILE_CHOOSER_ACTION_SELECT_FOLDER);
        dialog.set_current_folder(folder_);
        dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        dialog.add_button("선택", Gtk::RESPONSE_OK);
        if (dialog.run() == Gtk::RESPONSE_OK) {
            auto row = find_row(box);
            row->picked_target = dialog.get_filename();
            row->target->set_text(display_path(row->picked_target));
        }
    }

    void remove_rule(Gtk::Box *box) {
        const auto row = find_row(box);
        if (row == rows_.end()) {
            return;
        }
        gtk_widget_destroy(GTK_WIDGET(box->gobj()));
        rows_.erase(row);
        rules_changed();
    }

    void reset_rules() {
        for (const auto &row : rows_) {
            gtk_widget_destroy(GTK_WIDGET(row.box->gobj()));
        }
        rows_.clear();
        for (const auto &rule : automation::default_rules(folder_)) {
            add_rule(rule, true);
        }
        rules_changed();
    }

    void cancel_pending() {
        validation_timer_.disconnect();
        if (validation_) {
            std::exchange(validation_, {})->cancel();
        }
        if (preview_cancel_) {
            std::exchange(preview_cancel_, {})->cancel();
        }
        if (search_id_ != 0) {
            search_.cancel(std::exchange(search_id_, 0));
        }
        candidates_.clear();
    }

    void clear_preview() {
        plan_.reset();
        move_->set_label("옮기기");
        move_->set_sensitive(false);
        store_->clear();
        summary_->set_text(kPreviewHint);
        create_dirs_->set_text({});
    }

    void options_changed() {
        cancel_pending();
        clear_preview();
        validate_rules();
    }

    void rules_changed() { options_changed(); }

    void validate_rules() {
        preview_->set_sensitive(false);
        bool valid = !rows_.empty();
        validated_rules_.clear();
        for (const auto &row : rows_) {
            const auto extensions = parse_extensions(row.extensions->get_text());
            const bool extensions_valid =
                !extensions.empty() &&
                std::all_of(extensions.begin(), extensions.end(), [](const auto &ext) {
                    return !ext.empty() && ext.size() <= 16 &&
                           ext.find_first_of("./") == std::string::npos;
                });
            const std::string text = row.target->get_text();
            const auto path =
                !row.picked_target.empty() && text == display_path(row.picked_target)
                    ? row.picked_target
                    : (Glib::path_is_absolute(text) ? text : core::path_join(folder_, text));
            const bool target_valid = !text.empty() && core::validate_absolute(path).ok();
            input_error(*row.extensions,
                        extensions_valid ? "" : "쉼표로 구분한 확장자를 입력하세요");
            input_error(*row.target, target_valid ? "" : "대상 폴더 경로를 입력하세요");
            valid = valid && extensions_valid && target_valid;
            validated_rules_.push_back(
                {row.name->get_text(), extensions, core::canonicalize(path)});
        }
        if (valid) {
            validation_timer_ = Glib::signal_timeout().connect(
                [this] {
                    validate_targets();
                    return false;
                },
                200);
        }
    }

    void validate_targets() {
        validation_ = Gio::Cancellable::create();
        run_worker_task(
            validation_,
            [rules = validated_rules_](GCancellable *cancel) -> core::Result<TargetErrors> {
                return check_targets(rules, cancel);
            },
            [this](const auto &result) {
                validation_.reset();
                if (!result) {
                    preview_failed(result.error());
                    preview_->set_sensitive(false);
                    return;
                }
                bool valid = true;
                for (std::size_t index = 0; index < rows_.size(); ++index) {
                    const auto &error = result.value().at(index);
                    if (error) {
                        input_error(*rows_[index].target, "대상 폴더를 사용할 수 없습니다 · " +
                                                              display_path(error->message));
                        valid = false;
                    }
                }
                preview_->set_sensitive(valid);
            });
    }

    fs::ConflictPolicy conflict_policy() const {
        return policy_->get_active_row_number() == 0 ? fs::ConflictPolicy::SKIP
                                                     : fs::ConflictPolicy::KEEP_BOTH;
    }

    void preview() {
        if (!preview_->get_sensitive()) {
            return;
        }
        clear_preview();
        denied_ = 0;
        denied_more_ = false;
        summary_->set_text("미리보기 준비 중…");
        preview_->set_sensitive(false);
        preview_cancel_ = Gio::Cancellable::create();
        if (recursive_->get_active()) {
            search::Query query;
            query.root = folder_;
            query.show_hidden = hidden_->get_active();
            query.max_results = std::numeric_limits<std::size_t>::max();
            std::set<Glib::ustring> unique;
            for (const auto &rule : validated_rules_) {
                unique.insert(rule.extensions.begin(), rule.extensions.end());
            }
            query.extensions.assign(unique.begin(), unique.end());
            const auto started = search_.start(std::move(query));
            if (started) {
                search_id_ = started.value();
            } else {
                preview_failed(started.error());
            }
        } else {
            nav::list_dir_async(
                folder_, hidden_->get_active(), false, preview_cancel_,
                sigc::bind(sigc::mem_fun(*this, &OrganizeDialog::listed), preview_cancel_));
        }
    }

    void listed(core::Result<std::vector<core::Entry>> result,
                const Glib::RefPtr<Gio::Cancellable> &request) {
        if (request != preview_cancel_) {
            return;
        }
        if (!result) {
            preview_failed(result.error());
            return;
        }
        auto entries = std::move(result).value();
        std::vector<automation::Candidate> candidates;
        candidates.reserve(entries.size());
        for (auto &entry : entries) {
            candidates.push_back({core::path_join(folder_, entry.name), std::move(entry)});
        }
        plan_preview(std::move(candidates));
    }

    void plan_preview(std::vector<automation::Candidate> candidates) {
        run_worker_task(
            preview_cancel_,
            [candidates = std::move(candidates), rules = validated_rules_,
             hidden = hidden_->get_active()](GCancellable *cancel) {
                return make_preview(candidates, rules, hidden, cancel);
            },
            [this](auto result) {
                preview_cancel_.reset();
                preview_->set_sensitive(true);
                if (result) {
                    show_preview(std::move(result).value());
                } else {
                    preview_failed(result.error());
                }
            });
    }

    void preview_failed(const core::Error &error) {
        preview_cancel_.reset();
        preview_->set_sensitive(true);
        summary_->set_text("⚠ 미리보기를 만들 수 없습니다 · " + display_path(error.message));
    }

    void show_preview(Preview preview) {
        plan_ = std::move(preview.plan);
        const auto conflict =
            conflict_policy() == fs::ConflictPolicy::SKIP ? "⚠ 건너뜀" : "⚠ 번호 붙여 유지";
        source_column_->set_visible(recursive_->get_active());
        for (const auto &move : plan_->moves) {
            const auto row = *store_->append();
            const auto name = Glib::path_get_basename(move.source);
            row[columns_.name] = display_path(name);
            row[columns_.source] = display_path(Glib::path_get_dirname(move.source));
            row[columns_.target] = display_path(core::path_join(move.target_dir, name));
            row[columns_.conflict] = preview.conflicts.count(move.source) != 0U ? conflict : "";
        }
        const auto count =
            plan_->moves.size() -
            (conflict_policy() == fs::ConflictPolicy::SKIP ? preview.conflicts.size() : 0);
        auto text = "옮길 파일 " + std::to_string(count) + " · 새 폴더 " +
                    std::to_string(plan_->create_dirs.size()) + " · 같은 이름 " +
                    std::to_string(preview.conflicts.size()) + " · 맞는 규칙 없음 " +
                    std::to_string(plan_->unmatched);
        if (plan_->truncated) {
            text += "\n처음 5,000개만 옮깁니다";
        }
        if (denied_ != 0) {
            text += "\n접근 불가 " + std::to_string(denied_) + (denied_more_ ? "+" : "");
        }
        summary_->set_text(text);
        std::string folders;
        for (const auto &target : plan_->create_dirs) {
            folders += (folders.empty() ? "새로 만들 폴더 " : ", ") +
                       display_path(Glib::path_get_basename(target));
        }
        create_dirs_->set_text(folders);
        move_->set_label(std::to_string(count) + "개 옮기기");
        move_->set_sensitive(count != 0);
    }

    bool on_key_press_event(GdkEventKey *event) override {
        if ((event->keyval == GDK_KEY_Return || event->keyval == GDK_KEY_KP_Enter) &&
            (event->state & GDK_CONTROL_MASK) != 0U) {
            if (move_->get_sensitive()) {
                move_->clicked();
            } else if (preview_->get_sensitive()) {
                preview_->clicked();
            }
            return true;
        }
        if (event->keyval == GDK_KEY_Delete) {
            const auto *focus = get_focus();
            const auto row = std::find_if(rows_.begin(), rows_.end(), [focus](const auto &row) {
                return focus && focus->is_ancestor(*row.box);
            });
            if (row != rows_.end()) {
                remove_rule(row->box);
                return true;
            }
        }
        return Gtk::Dialog::on_key_press_event(event);
    }

    const std::string folder_;
    Gtk::Box *rules_ = nullptr;
    Gtk::CheckButton *recursive_ = nullptr;
    Gtk::CheckButton *hidden_ = nullptr;
    Gtk::ComboBoxText *policy_ = nullptr;
    Gtk::Button *preview_ = nullptr;
    Gtk::Button *cancel_ = nullptr;
    Gtk::Button *move_ = nullptr;
    Gtk::Label *summary_ = nullptr;
    Gtk::Label *create_dirs_ = nullptr;
    Gtk::TreeViewColumn *source_column_ = nullptr;
    const PreviewColumns columns_;
    Glib::RefPtr<Gtk::ListStore> store_;
    std::vector<RuleRow> rows_;
    std::vector<automation::Rule> validated_rules_;
    std::vector<automation::Candidate> candidates_;
    std::optional<automation::Plan> plan_;
    Glib::RefPtr<Gio::Cancellable> validation_;
    Glib::RefPtr<Gio::Cancellable> preview_cancel_;
    sigc::connection validation_timer_;
    search::SearchId search_id_ = 0;
    search::Searcher search_;
    std::size_t denied_ = 0;
    bool denied_more_ = false;
};

} // namespace

std::optional<OrganizeRequest> preview_organize(Gtk::Window &parent, const std::string &folder) {
    OrganizeDialog dialog(parent, folder);
    return dialog.request();
}

} // namespace filescope::ui
