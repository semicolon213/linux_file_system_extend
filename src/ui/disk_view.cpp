#include "ui/disk_view.hpp"

#include "disk/disk.hpp"
#include "ui/change_panel.hpp"
#include "ui/worker_task.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <sys/stat.h>
#include <unordered_set>
#include <utility>

#include <gdk/gdkkeysyms.h>
#include <giomm/file.h>
#include <glibmm/miscutils.h>
#include <gtkmm.h>

namespace filescope::ui {
namespace {

using presentation::display_path;
using presentation::format_bytes;
using presentation::format_time;

constexpr std::array kCleanupTitles{"빈 파일", "빈 폴더", "끊어진 링크"};
constexpr std::array kCleanupIcons{"text-x-generic-symbolic", "folder-symbolic",
                                   "emblem-symbolic-link"};

void style(Gtk::Widget &widget, const char *name) { widget.get_style_context()->add_class(name); }

Gtk::Label &label(Gtk::Box &box, const Glib::ustring &text = {}, bool expand = false) {
    auto *widget = Gtk::make_managed<Gtk::Label>(text);
    widget->set_xalign(0.0F);
    widget->set_ellipsize(Pango::ELLIPSIZE_END);
    box.pack_start(*widget, expand, expand);
    return *widget;
}

Gtk::Button &button(Gtk::Box &box, const Glib::ustring &text, const sigc::slot<void> &action) {
    auto *widget = Gtk::make_managed<Gtk::Button>(text);
    widget->signal_clicked().connect(action);
    box.pack_start(*widget, false, false);
    return *widget;
}

Gtk::ScrolledWindow &scroll(Gtk::Widget &child) {
    auto *widget = Gtk::make_managed<Gtk::ScrolledWindow>();
    widget->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
    widget->add(child);
    return *widget;
}

std::uint64_t bytes(const disk::Size &size, disk::Metric metric) {
    return metric == disk::Metric::ALLOCATED ? size.allocated : size.logical;
}

int percent(std::uint64_t part, std::uint64_t whole) {
    return whole == 0 ? 0
                      : static_cast<int>(std::lround(100.0 * static_cast<double>(part) /
                                                     static_cast<double>(whole)));
}

std::string totals(std::uint64_t files, std::uint64_t dirs) {
    return "파일 " + std::to_string(files) + " · 폴더 " + std::to_string(dirs);
}

void fill(const Cairo::RefPtr<Cairo::Context> &cr, const Gdk::RGBA &color) {
    Gdk::Cairo::set_source_rgba(cr, color);
    cr->fill();
}

Gdk::RGBA color(Gtk::Widget &widget, const char *name) {
    Gdk::RGBA value;
    widget.get_style_context()->lookup_color(name, value);
    return value;
}

class UsageBar final : public Gtk::DrawingArea {
  public:
    UsageBar() { set_size_request(-1, 8); }

    void update(const disk::Usage &usage) {
        const auto used = percent(usage.total_bytes - usage.free_bytes, usage.total_bytes);
        const auto total = static_cast<double>(usage.total_bytes);
        used_fraction_ =
            total == 0 ? 0 : static_cast<double>(usage.total_bytes - usage.free_bytes) / total;
        reserved_fraction_ =
            total == 0 ? 0 : static_cast<double>(usage.free_bytes - usage.available_bytes) / total;
        auto description = "사용 " + std::to_string(used) + "% · root 예약분 " +
                           format_bytes(usage.free_bytes - usage.available_bytes) +
                           " · 사용 가능 " + format_bytes(usage.available_bytes);
        if (usage.total_inodes != 0) {
            description += " · inode 사용 가능 " + std::to_string(usage.free_inodes);
        }
        set_tooltip_text(description);
        queue_draw();
    }

  private:
    bool on_draw(const Cairo::RefPtr<Cairo::Context> &cr) override {
        const double width = get_allocated_width();
        const double height = get_allocated_height();
        cr->rectangle(0, 0, width, height);
        fill(cr, color(*this, "fs_line"));
        cr->rectangle(1, 1, width - 2, height - 2);
        fill(cr, color(*this, "fs_raise"));
        cr->rectangle(1, 1, (width - 2) * used_fraction_, height - 2);
        fill(cr, color(*this, "fs_ink_2"));
        cr->rectangle(1 + (width - 2) * used_fraction_, 1, (width - 2) * reserved_fraction_,
                      height - 2);
        fill(cr, color(*this, "fs_line_float"));
        return true;
    }

    double used_fraction_ = 0;
    double reserved_fraction_ = 0;
};

class Treemap final : public Gtk::DrawingArea {
  public:
    Treemap(Gtk::Label &path, Gtk::Button &up, Gtk::Label &omitted)
        : path_(path), omitted_(omitted), up_(up) {
        set_can_focus(true);
        get_accessible()->set_name("디스크 용량 지도");
        set_has_tooltip(true);
        add_events(Gdk::POINTER_MOTION_MASK);
        add_events(Gdk::LEAVE_NOTIFY_MASK);
        add_events(Gdk::BUTTON_PRESS_MASK);
        up_.signal_clicked().connect(sigc::mem_fun(*this, &Treemap::up));
        signal_query_tooltip().connect(sigc::mem_fun(*this, &Treemap::tooltip));
    }

    void set_report(const disk::Report *report) {
        report_ = report && !report->nodes.empty() ? report : nullptr;
        trail_.clear();
        if (report_) {
            trail_.push_back(0);
        }
        relayout();
    }

    void up() {
        if (trail_.size() > 1) {
            trail_.pop_back();
            relayout();
        }
    }

    bool key(GdkEventKey *event) {
        switch (event->keyval) {
        case GDK_KEY_BackSpace:
            up();
            return true;
        case GDK_KEY_Home:
            if (trail_.size() > 1) {
                trail_.resize(1);
                relayout();
            }
            return true;
        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter:
            if (focused_) {
                descend(*focused_);
            }
            return true;
        case GDK_KEY_Up:
            if ((event->state & GDK_MOD1_MASK) != 0U) {
                up();
                return true;
            }
            [[fallthrough]];
        case GDK_KEY_Down:
        case GDK_KEY_Left:
        case GDK_KEY_Right:
            move_focus(event->keyval);
            return true;
        default:
            return false;
        }
    }

  private:
    void on_size_allocate(Gtk::Allocation &allocation) override {
        Gtk::DrawingArea::on_size_allocate(allocation);
        relayout(focused_);
    }

    bool on_key_press_event(GdkEventKey *event) override {
        return key(event) || Gtk::DrawingArea::on_key_press_event(event);
    }

    bool on_motion_notify_event(GdkEventMotion *event) override {
        const auto over = hit(event->x, event->y);
        if (over != hovered_) {
            hovered_ = over;
            queue_draw();
        }
        return false;
    }

    bool on_leave_notify_event(GdkEventCrossing *) override {
        hovered_.reset();
        queue_draw();
        return false;
    }

    bool on_button_press_event(GdkEventButton *event) override {
        if (event->button != GDK_BUTTON_PRIMARY) {
            return false;
        }
        if (const auto index = hit(event->x, event->y)) {
            grab_focus();
            set_focus(index);
            if (event->type == GDK_2BUTTON_PRESS) {
                descend(*index);
            }
            return true;
        }
        return false;
    }

    bool tooltip(int x, int y, bool keyboard, const Glib::RefPtr<Gtk::Tooltip> &tooltip) {
        const auto index = keyboard ? focused_ : hit(x, y);
        if (!index) {
            return false;
        }
        const auto &node = report_->nodes[*index];
        tooltip->set_text(display_path(Glib::path_get_basename(node.path)) + " · 할당 " +
                          format_bytes(node.size.allocated) + " · 논리 " +
                          format_bytes(node.size.logical) + " · 파일 " +
                          std::to_string(node.files) + " · 부모의 " + share(*index) + "%");
        return true;
    }

    std::optional<std::uint32_t> hit(double x, double y) const {
        for (auto iter = rects_.rbegin(); iter != rects_.rend(); ++iter) {
            const auto &rect = *iter;
            if (x >= rect.x && y >= rect.y && x < rect.x + rect.width - 1 &&
                y < rect.y + rect.height - 1) {
                return rect.node;
            }
        }
        return {};
    }

    std::string share(std::uint32_t index) const {
        auto parent = trail_.back();
        for (auto child : report_->nodes[parent].children) {
            const auto &children = report_->nodes[child].children;
            if (std::find(children.begin(), children.end(), index) != children.end()) {
                parent = child;
                break;
            }
        }
        return std::to_string(percent(bytes(report_->nodes[index].size, report_->metric),
                                      bytes(report_->nodes[parent].size, report_->metric)));
    }

    void descend(std::uint32_t index) {
        const auto &children = report_->nodes[trail_.back()].children;
        if (std::find(children.begin(), children.end(), index) == children.end()) {
            for (auto child : children) {
                const auto &nested = report_->nodes[child].children;
                if (std::find(nested.begin(), nested.end(), index) != nested.end()) {
                    trail_.push_back(child);
                    break;
                }
            }
        }
        trail_.push_back(index);
        relayout();
    }

    void move_focus(guint keyval) {
        if (!focused_) {
            return;
        }
        const auto origin = std::find_if(rects_.begin(), rects_.end(), [this](const auto &rect) {
            return rect.node == *focused_;
        });
        auto distance = std::numeric_limits<double>::infinity();
        auto next = *focused_;
        for (const auto &rect : rects_) {
            if (rect.depth != 1 || rect.node == *focused_) {
                continue;
            }
            const auto dx = rect.x + rect.width / 2 - origin->x - origin->width / 2;
            const auto dy = rect.y + rect.height / 2 - origin->y - origin->height / 2;
            const auto direction = keyval == GDK_KEY_Left    ? -dx
                                   : keyval == GDK_KEY_Right ? dx
                                   : keyval == GDK_KEY_Up    ? -dy
                                                             : dy;
            const auto squared = dx * dx + dy * dy;
            if (direction > 0 && squared < distance) {
                distance = squared;
                next = rect.node;
            }
        }
        set_focus(next);
    }

    void relayout(std::optional<std::uint32_t> previous = {}) {
        rects_.clear();
        hovered_.reset();
        up_.set_sensitive(trail_.size() > 1);
        if (!report_) {
            set_focus({});
            return;
        }
        const auto node = trail_.back();
        path_.set_text(display_path(report_->nodes[node].path));
        path_.set_tooltip_text(path_.get_text());
        rects_ = disk::layout_treemap(*report_, node, 0, 0, get_allocated_width(),
                                      get_allocated_height(), 2);
        const auto positive_children = [this](std::uint32_t parent) {
            const auto &children = report_->nodes[parent].children;
            return std::count_if(children.begin(), children.end(), [this](auto child) {
                return bytes(report_->nodes[child].size, report_->metric) > 0;
            });
        };
        auto expected = positive_children(node);
        const disk::TreemapRect *parent = nullptr;
        for (auto &rect : rects_) {
            if (rect.depth == 1) {
                parent = &rect;
                expected += positive_children(rect.node);
            } else if (parent) {
                const auto header = std::min(18.0, parent->height);
                const auto scale = (parent->height - header) / parent->height;
                rect.y = parent->y + header + (rect.y - parent->y) * scale;
                rect.height *= scale;
            }
        }
        const auto omitted = expected - static_cast<std::ptrdiff_t>(rects_.size());
        omitted_.set_text(omitted > 0 ? "작은 칸 " + std::to_string(omitted) + "개 생략" : "");
        if (previous && std::any_of(rects_.begin(), rects_.end(), [previous](const auto &rect) {
                return rect.node == *previous;
            })) {
            set_focus(previous);
        } else {
            const auto &children = report_->nodes[node].children;
            const auto largest = std::find_if(children.begin(), children.end(), [this](auto child) {
                return std::any_of(rects_.begin(), rects_.end(),
                                   [child](const auto &rect) { return rect.node == child; });
            });
            set_focus(largest == children.end() ? std::nullopt : std::make_optional(*largest));
        }
    }

    void set_focus(std::optional<std::uint32_t> index) {
        focused_ = index;
        auto description = rects_.empty() ? std::string("나눌 하위 폴더가 없습니다")
                                          : std::to_string(rects_.size()) + "개 칸";
        if (index) {
            const auto &node = report_->nodes[*index];
            description += " · " + display_path(Glib::path_get_basename(node.path)) + ", 할당 " +
                           format_bytes(node.size.allocated) + ", 부모의 " + share(*index) + "%";
        }
        get_accessible()->set_description(description);
        queue_draw();
    }

    void draw_text(const Cairo::RefPtr<Cairo::Context> &cr, const disk::TreemapRect &rect,
                   bool primary, bool beside) {
        const auto &node = report_->nodes[rect.node];
        const auto text = primary ? display_path(Glib::path_get_basename(node.path))
                                  : format_bytes(bytes(node.size, report_->metric));
        const auto layout = create_pango_layout(text);
        layout->set_font_description(Pango::FontDescription(primary ? "12px" : "monospace 11px"));
        layout->set_ellipsize(Pango::ELLIPSIZE_END);
        const auto space = beside ? rect.width * (primary ? 0.6 : 0.4) : rect.width;
        layout->set_width(static_cast<int>((space - 12) * Pango::SCALE));
        const auto x = beside && !primary ? rect.x + rect.width * 0.6 : rect.x;
        cr->move_to(x + 6, rect.y + (primary || beside ? 3 : 17));
        Gdk::Cairo::set_source_rgba(cr, color(*this, primary ? "fs_ink" : "fs_dim"));
        layout->show_in_cairo_context(cr);
    }

    bool on_draw(const Cairo::RefPtr<Cairo::Context> &cr) override {
        Gdk::Cairo::set_source_rgba(cr, color(*this, "fs_bg_2"));
        cr->paint();
        if (rects_.empty()) {
            const auto layout = create_pango_layout("나눌 하위 폴더가 없습니다");
            int width = 0;
            int height = 0;
            layout->get_pixel_size(width, height);
            cr->move_to((get_allocated_width() - width) / 2.0,
                        (get_allocated_height() - height) / 2.0);
            Gdk::Cairo::set_source_rgba(cr, color(*this, "fs_ink_2"));
            layout->show_in_cairo_context(cr);
            return true;
        }
        const auto raised = color(*this, "fs_raise");
        const auto hover = color(*this, "fs_hover");
        const auto background = color(*this, "fs_bg_2");
        const auto outline = color(*this, "fs_ink_2");
        const auto focus = color(*this, "fs_sel");
        const disk::TreemapRect *focused = nullptr;
        const disk::TreemapRect *hovered = nullptr;
        for (const auto &rect : rects_) {
            if (rect.width <= 1 || rect.height <= 1) {
                continue;
            }
            cr->rectangle(rect.x, rect.y, rect.width - 1, rect.height - 1);
            fill(cr, rect.depth == 1 ? raised : hover);
            if (rect.depth == 1 && rect.height > 19) {
                cr->rectangle(rect.x, rect.y + 18, rect.width - 1, rect.height - 19);
                fill(cr, background);
            }
            if (rect.width >= 64 && rect.height >= 32) {
                const bool beside = rect.depth == 1 && !report_->nodes[rect.node].children.empty();
                draw_text(cr, rect, true, beside);
                draw_text(cr, rect, false, beside);
            }
            if (rect.node == hovered_) {
                hovered = &rect;
            }
            if (rect.node == focused_) {
                focused = &rect;
            }
        }
        if (hovered) {
            ring(cr, *hovered, outline, 1);
        }
        if (focused && has_focus()) {
            ring(cr, *focused, focus, 2);
        }
        return true;
    }

    static void ring(const Cairo::RefPtr<Cairo::Context> &cr, const disk::TreemapRect &rect,
                     const Gdk::RGBA &ink, double width) {
        cr->set_line_width(width);
        cr->rectangle(rect.x + width / 2, rect.y + width / 2, std::max(0.0, rect.width - width - 1),
                      std::max(0.0, rect.height - width - 1));
        Gdk::Cairo::set_source_rgba(cr, ink);
        cr->stroke();
    }

    Gtk::Label &path_;
    Gtk::Label &omitted_;
    Gtk::Button &up_;
    const disk::Report *report_ = nullptr;
    std::vector<std::uint32_t> trail_;
    std::vector<disk::TreemapRect> rects_;
    std::optional<std::uint32_t> hovered_;
    std::optional<std::uint32_t> focused_;
};

} // namespace

class DiskView::Impl : public sigc::trackable {
  public:
    Impl(DiskView &view, disk::Analyzer &analyzer, disk::DuplicateFinder &duplicates,
         const sigc::slot<void> &close,
         const sigc::slot<void(const std::string &, bool)> &open_item,
         const sigc::slot<void(const std::string &)> &open_partition,
         const sigc::slot<std::optional<job::JobId>(const std::vector<std::string> &)> &trash)
        : analyzer_(analyzer), duplicates_(duplicates), close_(close), open_item_(open_item),
          open_partition_(open_partition), trash_(trash) {
        auto &tab = *Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        style(tab, "fs-disk-tab");
        tab_title_ = &label(tab, {}, true);
        auto &dismiss = button(tab, "×", close_);
        dismiss.get_accessible()->set_name("디스크 탭 닫기");
        style(dismiss, "fs-disk-compact");
        view.pack_start(tab, false, false);
        build_usage(view);
        build_tools(view);
        build_states(view);
        analyzer_.signal_progress().connect(sigc::mem_fun(*this, &Impl::progress));
        analyzer_.signal_done().connect(sigc::mem_fun(*this, &Impl::done));
        duplicates_.signal_progress().connect(sigc::mem_fun(*this, &Impl::duplicate_progress));
        duplicates_.signal_done().connect(sigc::mem_fun(*this, &Impl::duplicates_done));
    }

    ~Impl() {
        if (partition_cancel_) {
            partition_cancel_->cancel();
        }
        if (usage_cancel_) {
            usage_cancel_->cancel();
        }
        if (duplicate_dates_) {
            duplicate_dates_->cancel();
        }
    }

    void open(const std::string &path) {
        if (id_ != 0) {
            analyzer_.cancel(std::exchange(id_, 0));
        }
        clear_report();
        reset_duplicates();
        root_ = path;
        tab_title_->set_text("디스크: " + display_path(Glib::path_get_basename(root_)));
        usage_path_->set_text(display_path(root_));
        usage_path_->set_tooltip_text(usage_path_->get_text());
        update_usage();
        results_->set_visible_child("tree");
        allocated_->set_active(true);
        hidden_->set_active(true);
        show_state("idle");
        start_->grab_focus();
    }

    void close() {
        details_button_->set_active(false);
        reset_duplicates();
        partition_toggle_->set_active(false);
        if (usage_cancel_) {
            usage_cancel_->cancel();
        }
        cancel_tooltip();
        if (id_ != 0) {
            analyzer_.cancel(std::exchange(id_, 0));
        }
        root_.clear();
        clear_report();
        show_state("idle");
    }

    bool handle_key(GdkEventKey *event) {
        if (event->keyval == GDK_KEY_Escape) {
            if (details_button_->get_active()) {
                details_button_->set_active(false);
            } else if (duplicate_confirm_->get_reveal_child() && showing_duplicates()) {
                hide_duplicate_confirmation();
                duplicate_trash_->grab_focus();
            } else if ((duplicate_id_ != 0 || duplicate_dates_) && showing_duplicates()) {
                cancel_duplicates();
            } else if (id_ != 0) {
                cancel();
            } else {
                close_();
            }
            return true;
        }
        const bool control = (event->state & GDK_CONTROL_MASK) != 0U;
        if (event->keyval == GDK_KEY_F5 ||
            (control && gdk_keyval_to_lower(event->keyval) == GDK_KEY_r)) {
            start();
            return true;
        }
        if (map_->has_focus()) {
            return map_->key(event);
        }
        if (!control && (event->state & GDK_MOD1_MASK) == 0U &&
            (event->keyval == GDK_KEY_Left || event->keyval == GDK_KEY_Right)) {
            return switch_results(event->keyval == GDK_KEY_Left ? -1 : 1);
        }
        return false;
    }

    bool finish_trash(job::JobId id, const std::vector<job::ItemResult> &results) {
        if (duplicate_job_ != id) {
            return false;
        }
        duplicate_job_.reset();
        std::unordered_set<std::string> removed;
        for (const auto &item : results) {
            if (!item.error && !item.skipped) {
                removed.insert(item.path);
            }
        }
        const auto groups = duplicate_store_->children();
        for (auto group = groups.begin(); group != groups.end();) {
            auto children = group->children();
            const auto previous_size = children.size();
            if (previous_size < 2) {
                ++group;
                continue;
            }
            for (auto file = children.begin(); file != children.end();) {
                if (removed.count(file->get_value(columns_.path)) != 0U) {
                    file = duplicate_store_->erase(file);
                } else {
                    ++file;
                }
            }
            const auto bytes = group->get_value(columns_.size);
            duplicate_wasted_ -= bytes * (previous_size - std::max(1U, children.size()));
            if (children.size() < 2) {
                --duplicate_group_count_;
                group = duplicate_store_->erase(group);
            } else {
                label_group(*group, bytes, children.size());
                ++group;
            }
        }
        if (duplicate_has_report_) {
            summarize_duplicates();
        }
        update_duplicate_selection();
        return true;
    }

  private:
    struct Columns : Gtk::TreeModel::ColumnRecord {
        Columns() {
            add(name);
            add(icon);
            add(path);
            add(location);
            add(allocated);
            add(logical);
            add(count);
            add(share);
            add(date);
            add(size);
            add(checked);
            add(file);
            add(warning);
        }

        Gtk::TreeModelColumn<Glib::ustring> name, icon, location, allocated, logical, count, date;
        Gtk::TreeModelColumn<std::string> path;
        Gtk::TreeModelColumn<int> share;
        Gtk::TreeModelColumn<std::uint64_t> size;
        Gtk::TreeModelColumn<bool> checked, file;
        Gtk::TreeModelColumn<Glib::ustring> warning;
    };

    static void hideable(Gtk::Widget &widget) {
        widget.show_all();
        widget.set_no_show_all(true);
        widget.hide();
    }

    void build_usage(Gtk::Box &view) {
        auto *usage = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 2);
        style(*usage, "fs-disk-usage");
        auto *row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        auto *heading = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        style(label(*heading, "디스크 사용량"), "fs-empty-title");
        usage_path_ = &label(*heading);
        usage_path_->set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
        style(*usage_path_, "fs-change-path");
        row->pack_start(*heading, true, true);
        usage_values_ = &label(*row);
        style(*usage_values_, "fs-data");
        read_only_ = &label(*row, "읽기 전용");
        read_only_->set_valign(Gtk::ALIGN_CENTER);
        style(*read_only_, "fs-disk-tag");
        hideable(*read_only_);
        partition_toggle_ = Gtk::make_managed<Gtk::ToggleButton>("모든 파티션 ▾");
        partition_toggle_->get_accessible()->set_name("모든 파티션 보기");
        style(*partition_toggle_, "fs-disk-compact");
        row->pack_start(*partition_toggle_, false, false);
        usage->pack_start(*row, false, false);
        usage_bar_ = Gtk::make_managed<UsageBar>();
        usage->pack_start(*usage_bar_, false, false);
        hideable(*usage_bar_);
        build_partitions(*usage);
        view.pack_start(*usage, false, false);
    }

    void update_usage() {
        if (usage_cancel_) {
            usage_cancel_->cancel();
        }
        usage_cancel_ = Gio::Cancellable::create();
        run_worker_task(
            usage_cancel_, [path = root_](GCancellable *) { return disk::usage(path); },
            [this](const auto &usage) { show_usage(usage); });
    }

    void show_usage(const core::Result<disk::Usage> &usage) {
        usage_bar_->set_visible(usage.ok());
        read_only_->set_visible(usage.ok() && usage.value().read_only);
        if (!usage.ok()) {
            usage_values_->set_text("⚠ 사용량을 읽지 못했습니다: " +
                                    display_path(usage.error().message));
            style(*usage_values_, "fs-disk-warning");
            usage_values_->get_accessible()->set_name(usage_values_->get_text());
            return;
        }
        const auto &value = usage.value();
        const auto used = format_bytes(value.total_bytes - value.free_bytes);
        const auto total = format_bytes(value.total_bytes);
        const auto available = format_bytes(value.available_bytes);
        const bool low =
            static_cast<long double>(value.available_bytes) < value.total_bytes * 0.05L;
        usage_values_->set_text((low ? "⚠ 여유 부족 · " : "") + std::string("사용 ") + used +
                                " / 전체 " + total + " · 사용 가능 " + available);
        if (low) {
            style(*usage_values_, "fs-disk-warning");
        } else {
            usage_values_->get_style_context()->remove_class("fs-disk-warning");
        }
        usage_values_->get_accessible()->set_name("디스크 사용량: 전체 " + total + " 중 " + used +
                                                  " 사용, " + available + " 사용 가능" +
                                                  (low ? " · 여유 부족" : ""));
        usage_bar_->update(value);
        usage_values_->set_tooltip_text(usage_bar_->get_tooltip_text());
    }

    void build_partitions(Gtk::Box &usage) {
        partitions_ = Gtk::make_managed<Gtk::Revealer>();
        auto *content = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        virtual_partitions_ = Gtk::make_managed<Gtk::CheckButton>("시스템 파일 시스템 포함");
        virtual_partitions_->set_halign(Gtk::ALIGN_END);
        content->pack_start(*virtual_partitions_, false, false);
        partition_status_ = &label(*content);
        style(*partition_status_, "fs-dim");
        auto *header = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        const std::array titles{"마운트 지점", "장치",        "형식",
                                "사용량",      "사용 / 전체", "사용 가능"};
        for (std::size_t index = 0; index < titles.size(); ++index) {
            partition_columns_[index] = Gtk::SizeGroup::create(Gtk::SIZE_GROUP_HORIZONTAL);
            auto &heading = label(*header, titles[index], index == 0);
            partition_columns_[index]->add_widget(heading);
        }
        content->pack_start(*header, false, false);
        partition_list_ = Gtk::make_managed<Gtk::ListBox>();
        partition_list_->get_accessible()->set_name("파티션 목록");
        partition_list_->set_activate_on_single_click(false);
        auto &table = scroll(*partition_list_);
        table.set_max_content_height(8 * 30);
        table.set_propagate_natural_height(true);
        content->pack_start(table, false, false);
        partitions_->add(*content);
        usage.pack_start(*partitions_, false, false);
        partition_toggle_->signal_toggled().connect([this] {
            const bool visible = partition_toggle_->get_active();
            partitions_->set_reveal_child(visible);
            if (visible) {
                load_partitions();
            } else if (partition_cancel_) {
                partition_cancel_->cancel();
            }
        });
        virtual_partitions_->signal_toggled().connect([this] { load_partitions(); });
        partition_list_->signal_row_activated().connect([this](Gtk::ListBoxRow *row) {
            const auto path = partition_paths_.at(static_cast<std::size_t>(row->get_index()));
            open_partition_(path);
        });
    }

    void load_partitions() {
        if (partition_cancel_) {
            partition_cancel_->cancel();
        }
        partition_cancel_ = Gio::Cancellable::create();
        for (auto *row : partition_list_->get_children()) {
            gtk_widget_destroy(row->gobj());
        }
        partition_paths_.clear();
        partition_status_->set_text("파티션을 읽는 중…");
        const disk::PartitionOptions options{virtual_partitions_->get_active(), false};
        run_worker_task(
            partition_cancel_,
            [options](GCancellable *) {
                auto result = disk::list_partitions(options);
                const auto test_mount = Glib::getenv("FILESCOPE_TEST_REMOTE_PARTITION");
                if (result && !test_mount.empty()) {
                    disk::Partition remote;
                    remote.kind = disk::PartitionKind::REMOTE;
                    remote.mount.mount_point = test_mount;
                    remote.mount.source = "test:/share";
                    remote.mount.fs_type = "nfs4";
                    auto &partitions = result.value();
                    const auto root = std::find_if(
                        partitions.begin(), partitions.end(),
                        [](const auto &partition) { return partition.mount.mount_point == "/"; });
                    partitions.insert(root == partitions.end() ? root : std::next(root),
                                      std::move(remote));
                }
                return result;
            },
            [this](const auto &result) {
                if (!result) {
                    partition_status_->set_text(display_path(result.error().message));
                    return;
                }
                partition_status_->set_text({});
                for (const auto &partition : result.value()) {
                    append_partition(partition);
                }
            });
    }

    struct PartitionCells {
        UsageBar *bar;
        Gtk::Label *status;
        Gtk::Label *used;
        Gtk::Label *available;

        void update(const disk::Usage &usage) const {
            bar->update(usage);
            bar->show();
            used->set_text(format_bytes(usage.total_bytes - usage.free_bytes) + " / " +
                           format_bytes(usage.total_bytes));
            available->set_text(format_bytes(usage.available_bytes));
            status->set_text(static_cast<long double>(usage.available_bytes) <
                                     usage.total_bytes * 0.05L
                                 ? "⚠ 여유 부족"
                                 : "");
        }
    };

    void append_partition(const disk::Partition &partition) {
        const auto &mount = partition.mount;
        partition_paths_.push_back(mount.mount_point);
        auto *row = Gtk::make_managed<Gtk::ListBoxRow>();
        row->get_accessible()->set_name(display_path(mount.mount_point));
        auto *columns = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        row->set_size_request(-1, 30);
        row->add(*columns);
        auto &path = label(*columns, display_path(mount.mount_point), true);
        style(path, "fs-data");
        path.set_tooltip_text(path.get_text());
        partition_columns_[0]->add_widget(path);
        auto &device = label(*columns, display_path(mount.source));
        style(device, "fs-data");
        style(device, "fs-dim");
        device.set_max_width_chars(24);
        partition_columns_[1]->add_widget(device);
        auto &type = label(*columns, display_path(mount.fs_type));
        style(type, "fs-dim");
        partition_columns_[2]->add_widget(type);
        auto *usage = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        usage->set_valign(Gtk::ALIGN_CENTER);
        columns->pack_start(*usage, false, false);
        partition_columns_[3]->add_widget(*usage);
        auto *bar = Gtk::make_managed<UsageBar>();
        bar->set_size_request(80, 8);
        usage->pack_start(*bar, false, false);
        hideable(*bar);
        auto &status = label(*usage);
        style(status, "fs-dim");
        auto &used = label(*columns);
        used.set_xalign(1.0F);
        style(used, "fs-data");
        partition_columns_[4]->add_widget(used);
        auto &available = label(*columns);
        available.set_xalign(1.0F);
        style(available, "fs-data");
        partition_columns_[5]->add_widget(available);
        if (mount.read_only) {
            style(label(*columns, "읽기 전용"), "fs-disk-tag");
        }
        const PartitionCells cells{bar, &status, &used, &available};
        if (partition.usage) {
            cells.update(*partition.usage);
        } else if (partition.usage_error) {
            status.set_text("⚠ 사용량을 읽지 못했습니다");
            status.set_tooltip_text(display_path(partition.usage_error->message));
        } else if (partition.kind == disk::PartitionKind::REMOTE) {
            status.set_text("원격 · 읽지 않음");
            auto *read = Gtk::make_managed<Gtk::Button>("크기 읽기");
            style(*read, "fs-disk-compact");
            usage->pack_start(*read, false, false);
            read->signal_clicked().connect([this, read, cells, path = mount.mount_point] {
                read->set_sensitive(false);
                cells.status->set_text("읽는 중…");
                run_worker_task(
                    partition_cancel_, [path](GCancellable *) { return disk::usage(path); },
                    [read, cells](const auto &result) {
                        if (result) {
                            cells.update(result.value());
                            read->hide();
                        } else {
                            cells.status->set_text("⚠ 사용량을 읽지 못했습니다");
                            cells.status->set_tooltip_text(display_path(result.error().message));
                            read->set_sensitive(true);
                        }
                    });
            });
        }
        partition_list_->append(*row);
        row->show_all();
    }

    static Gtk::RadioButton &segment(Gtk::Box &box, Gtk::RadioButton::Group &group,
                                     const Glib::ustring &text) {
        auto *widget = Gtk::make_managed<Gtk::RadioButton>(group, text);
        widget->set_mode(false);
        style(*widget, "fs-disk-compact");
        box.pack_start(*widget, false, false);
        return *widget;
    }

    void build_tools(Gtk::Box &view) {
        auto *tools = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        style(*tools, "fs-disk-tools");
        switcher_ = Gtk::make_managed<Gtk::StackSwitcher>();
        style(*switcher_, "fs-disk-result-tabs");
        switcher_->get_accessible()->set_name("디스크 분석 결과");
        results_ = Gtk::make_managed<Gtk::Stack>();
        results_->set_homogeneous(false);
        build_results();
        switcher_->set_stack(*results_);
        tools->pack_start(*switcher_, false, false);
        auto *controls = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        auto *metric = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        metric->get_accessible()->set_name("정렬 기준");
        style(*metric, "linked");
        Gtk::RadioButton::Group group;
        allocated_ = &segment(*metric, group, "할당 크기");
        auto &logical = segment(*metric, group, "논리 크기");
        allocated_->get_accessible()->set_description("정렬 기준");
        logical.get_accessible()->set_description("정렬 기준");
        allocated_->signal_toggled().connect(sigc::mem_fun(*this, &Impl::rerun_if_started));
        controls->pack_start(*metric, false, false);
        hidden_ = Gtk::make_managed<Gtk::CheckButton>("숨김 항목 포함");
        hidden_->set_active(true);
        hidden_->signal_toggled().connect(sigc::mem_fun(*this, &Impl::rerun_if_started));
        controls->pack_start(*hidden_, false, false);
        start_ = &button(*controls, "분석", [this] {
            if (id_ != 0) {
                cancel();
            } else {
                start();
            }
        });
        style(*start_, "fs-disk-primary");
        tools->pack_end(*controls, false, false);
        view.pack_start(*tools, false, false);
    }

    bool switch_results(int step) {
        const auto children = switcher_->get_children();
        const auto focused = std::find_if(children.begin(), children.end(),
                                          [](const auto *child) { return child->has_focus(); });
        if (focused == children.end()) {
            return false;
        }
        const auto index = focused - children.begin();
        const auto count = static_cast<std::ptrdiff_t>(children.size());
        auto *next = static_cast<Gtk::Button *>(
            children[static_cast<std::size_t>((index + step + count) % count)]);
        next->clicked();
        next->grab_focus();
        return true;
    }

    Gtk::Box &centered(const char *name, const Glib::ustring &title) {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        page->set_halign(Gtk::ALIGN_CENTER);
        page->set_valign(Gtk::ALIGN_CENTER);
        style(label(*page, title), "fs-empty-title");
        state_->add(*page, name);
        return *page;
    }

    void build_states(Gtk::Box &view) {
        auto *progress = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        progress_bar_ = progress;
        style(*progress, "fs-band");
        style(*progress, "quiet");
        spinner_ = Gtk::make_managed<Gtk::Spinner>();
        progress->pack_start(*spinner_, false, false);
        label(*progress, "분석 중…");
        counters_ = &label(*progress);
        style(*counters_, "fs-data");
        current_dir_ = &label(*progress, {}, true);
        current_dir_->set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
        style(*current_dir_, "fs-change-path");
        style(button(*progress, "취소 Esc", sigc::mem_fun(*this, &Impl::cancel)),
              "fs-disk-compact");
        hideable(*progress);
        view.pack_start(*progress, false, false);

        state_ = Gtk::make_managed<Gtk::Stack>();
        state_->set_homogeneous(false);
        view.pack_start(*state_, true, true);
        auto &idle = centered("idle", "이 폴더를 분석하면 무엇이 공간을 차지하는지 보입니다");
        label(idle, "하위 폴더를 모두 읽습니다. 다른 마운트에는 들어가지 않습니다.");
        auto &start = button(idle, "분석 시작", sigc::mem_fun(*this, &Impl::start));
        start.set_halign(Gtk::ALIGN_CENTER);
        style(start, "fs-disk-primary");
        auto &cancelled = centered("cancelled", "분석을 취소했습니다");
        button(cancelled, "다시 분석", sigc::mem_fun(*this, &Impl::start))
            .set_halign(Gtk::ALIGN_CENTER);

        auto *skeleton = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 14);
        skeleton->set_margin_top(12);
        skeleton->set_margin_start(12);
        skeleton->set_margin_end(12);
        const bool motion = Gtk::Settings::get_default()->property_gtk_enable_animations();
        for (int row = 0; row < 9; ++row) {
            auto *line = Gtk::make_managed<Gtk::Box>();
            style(*line, "fs-skeleton");
            if (motion) {
                style(*line, "animated");
            }
            skeleton->pack_start(*line, false, false);
        }
        state_->add(*skeleton, "running");

        auto *error = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        error->set_valign(Gtk::ALIGN_START);
        style(*error, "fs-band");
        error_ = &label(*error, {}, true);
        error_->set_line_wrap(true);
        parent_ = &button(*error, "상위 폴더",
                          [this] { open_item_(Glib::path_get_dirname(root_), false); });
        state_->add(*error, "error");

        auto *report = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto *header = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        report_header_ = header;
        style(*header, "fs-disk-summary");
        summary_ = &label(*header);
        style(*summary_, "fs-data");
        auto *notes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        notes_ = &label(*notes, {}, true);
        style(*notes_, "fs-dim");
        notes_->set_line_wrap(true);
        auto *details = Gtk::make_managed<Gtk::MenuButton>();
        details->set_label("자세히");
        style(*details, "fs-disk-compact");
        auto *popover = Gtk::make_managed<Gtk::Popover>(*details);
        auto *paths = Gtk::make_managed<Gtk::Label>();
        paths->set_xalign(0.0F);
        paths->set_selectable(true);
        style(*paths, "fs-data");
        auto &details_scroll = scroll(*paths);
        details_scroll.set_min_content_width(360);
        details_scroll.set_min_content_height(140);
        popover->add(details_scroll);
        details_scroll.show_all();
        details->set_popover(*popover);
        notes->pack_end(*details, false, false);
        details_button_ = details;
        details_paths_ = paths;
        header->pack_start(*notes, false, false);
        report->pack_start(*header, false, false);
        hideable(*report_header_);
        report->pack_start(*results_, true, true);
        state_->add(*report, "report");
        results_->property_visible_child_name().signal_changed().connect(
            sigc::mem_fun(*this, &Impl::update_analysis_page));
    }

    Gtk::TreeView &table(const Glib::RefPtr<Gtk::TreeModel> &model, const char *name) {
        auto *widget = Gtk::make_managed<Gtk::TreeView>(model);
        widget->get_accessible()->set_name(name);
        widget->set_enable_search(false);
        widget->set_grid_lines(Gtk::TREE_VIEW_GRID_LINES_HORIZONTAL);
        style(*widget, "fs-disk-table");
        return *widget;
    }

    void text_column(Gtk::TreeView &view, const char *title,
                     const Gtk::TreeModelColumn<Glib::ustring> &value, bool numeric = false,
                     int width = -1, bool with_icon = false) {
        auto *text = Gtk::make_managed<Gtk::CellRendererText>();
        text->property_ellipsize() = Pango::ELLIPSIZE_END;
        text->property_xalign() = numeric ? 1.0F : 0.0F;
        text->property_font() =
            numeric || value.index() == columns_.location.index() ? "Ubuntu Mono 12px" : "12px";
        text->set_fixed_size(-1, 34);
        auto *column = Gtk::make_managed<Gtk::TreeViewColumn>(title);
        if (with_icon) {
            auto *icon = Gtk::make_managed<Gtk::CellRendererPixbuf>();
            column->pack_start(*icon, false);
            column->add_attribute(icon->property_icon_name(), columns_.icon);
        }
        column->pack_start(*text, true);
        column->add_attribute(text->property_text(), value);
        column->set_alignment(numeric ? 1.0F : 0.0F);
        column->set_min_width(width);
        column->set_expand(width < 0);
        column->set_resizable(true);
        view.append_column(*column);
    }

    void name_column(Gtk::TreeView &view) {
        text_column(view, "이름", columns_.name, false, -1, true);
    }

    void share_column(Gtk::TreeView &view) {
        auto *bar = Gtk::make_managed<Gtk::CellRendererProgress>();
        bar->property_text_xalign() = 1.0F;
        bar->set_fixed_size(80, 16);
        auto *column = Gtk::make_managed<Gtk::TreeViewColumn>("비율", *bar);
        column->add_attribute(bar->property_value(), columns_.share);
        view.append_column(*column);
    }

    void size_columns(Gtk::TreeView &view) {
        text_column(view, "할당 크기", columns_.allocated, true, 92);
        text_column(view, "논리 크기", columns_.logical, true, 92);
        auto columns = view.get_columns();
        metric_headers_.emplace_back(columns[columns.size() - 2], columns.back());
    }

    void bind_open(Gtk::TreeView &view, bool select) {
        view.signal_row_activated().connect(
            [this, &view, select](const Gtk::TreeModel::Path &path, Gtk::TreeViewColumn *) {
                const auto iter = view.get_model()->get_iter(path);
                if (iter) {
                    const std::string item = (*iter)[columns_.path];
                    open_item_(item, select);
                }
            });
    }

    void build_results() {
        tree_store_ = Gtk::TreeStore::create(columns_);
        auto &tree = table(tree_store_, "디렉터리 용량");
        tree_ = &tree;
        name_column(tree);
        share_column(tree);
        size_columns(tree);
        text_column(tree, "파일 수", columns_.count, true, 80);
        bind_open(tree, false);
        results_->add(scroll(tree), "tree", "용량");

        auto *map_page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto *map_bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        style(*map_bar, "fs-disk-map-path");
        auto &path = label(*map_bar, {}, true);
        style(path, "fs-change-path");
        auto &omitted = label(*map_bar);
        style(omitted, "fs-dim");
        auto *up = Gtk::make_managed<Gtk::Button>("위로 Backspace");
        up->get_accessible()->set_name("상위 폴더 지도");
        style(*up, "fs-disk-compact");
        map_bar->pack_end(*up, false, false);
        map_page->pack_start(*map_bar, false, false);
        map_ = Gtk::make_managed<Treemap>(path, *up, omitted);
        map_page->pack_start(*map_, true, true);
        results_->add(*map_page, "map", "지도");

        extensions_ = Gtk::ListStore::create(columns_);
        auto &ext = table(extensions_, "확장자별 용량");
        text_column(ext, "확장자", columns_.name);
        text_column(ext, "파일 수", columns_.count, true, 80);
        share_column(ext);
        size_columns(ext);
        results_->add(scroll(ext), "extensions", "확장자");

        build_largest();
        build_cleanup();
        build_duplicates();
    }

    Gtk::Box &category(Gtk::Box &page, const char *name) {
        auto *controls = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        controls->get_accessible()->set_name(name);
        controls->set_halign(Gtk::ALIGN_START);
        style(*controls, "fs-disk-map-path");
        style(*controls, "linked");
        page.pack_start(*controls, false, false);
        return *controls;
    }

    void select_category(Gtk::RadioButton *choice, Gtk::Stack *stack, const std::string &name) {
        if (choice->get_active()) {
            stack->set_visible_child(name);
        }
    }

    void build_largest() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto &controls = category(*page, "큰 항목 종류");
        Gtk::RadioButton::Group group;
        largest_ = Gtk::make_managed<Gtk::Stack>();
        for (std::size_t index = 0; index < large_stores_.size(); ++index) {
            const char *name = index == 0 ? "파일" : "폴더";
            auto &choice = segment(controls, group, name);
            choice.signal_toggled().connect(sigc::bind(sigc::mem_fun(*this, &Impl::select_category),
                                                       &choice, largest_, std::string(name)));
            large_stores_[index] = Gtk::ListStore::create(columns_);
            auto &list = table(large_stores_[index], index == 0 ? "큰 파일 목록" : "큰 폴더 목록");
            name_column(list);
            text_column(list, "위치", columns_.location);
            size_columns(list);
            if (index == 0) {
                text_column(list, "수정 시각", columns_.date, true, 112);
            } else {
                text_column(list, "파일 수", columns_.count, true, 80);
            }
            bind_open(list, true);
            largest_->add(scroll(list), name);
        }
        page->pack_start(*largest_, true, true);
        style(label(*page, "상위 50개"), "fs-disk-summary");
        results_->add(*page, "largest", "큰 항목");
    }

    void build_cleanup() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto &controls = category(*page, "정리 대상 종류");
        Gtk::RadioButton::Group group;
        cleanup_ = Gtk::make_managed<Gtk::Stack>();
        const std::array blanks{"빈 파일이 없습니다", "빈 폴더가 없습니다",
                                "끊어진 링크가 없습니다"};
        for (std::size_t index = 0; index < cleanup_stores_.size(); ++index) {
            auto &choice = segment(controls, group, kCleanupTitles[index]);
            cleanup_buttons_[index] = &choice;
            choice.signal_toggled().connect(sigc::bind(sigc::mem_fun(*this, &Impl::select_category),
                                                       &choice, cleanup_, std::to_string(index)));
            cleanup_stores_[index] = Gtk::ListStore::create(columns_);
            auto &list = table(cleanup_stores_[index], kCleanupTitles[index]);
            name_column(list);
            text_column(list, "위치", columns_.location);
            bind_open(list, true);
            if (index == 2) {
                links_ = &list;
                list.set_has_tooltip(true);
                list.signal_query_tooltip().connect(sigc::mem_fun(*this, &Impl::link_tooltip));
            }
            auto *content = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
            auto *stack = Gtk::make_managed<Gtk::Stack>();
            cleanup_states_[index] = stack;
            stack->add(scroll(list), "list");
            auto *blank = Gtk::make_managed<Gtk::Label>(blanks[index]);
            style(*blank, "fs-empty-title");
            stack->add(*blank, "empty");
            content->pack_start(*stack, true, true);
            cleanup_notes_[index] = &label(*content);
            style(*cleanup_notes_[index], "fs-disk-summary");
            hideable(*cleanup_notes_[index]);
            cleanup_->add(*content, std::to_string(index));
        }
        page->pack_start(*cleanup_, true, true);
        results_->add(*page, "cleanup", "정리 대상");
    }

    void build_duplicates() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        auto *tools = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        style(*tools, "fs-disk-tools");
        auto &minimum = label(*tools, "최소 크기");
        duplicate_minimum_ = Gtk::make_managed<Gtk::Entry>();
        duplicate_minimum_->set_width_chars(6);
        duplicate_minimum_->set_size_request(72, -1);
        duplicate_minimum_->set_input_purpose(Gtk::INPUT_PURPOSE_DIGITS);
        duplicate_minimum_->set_text("1");
        duplicate_minimum_->get_accessible()->set_name(minimum.get_text());
        style(*duplicate_minimum_, "fs-data");
        tools->pack_start(*duplicate_minimum_, false, false);
        duplicate_unit_ = Gtk::make_managed<Gtk::ComboBoxText>();
        for (const auto *unit : {"B", "KB", "MB"}) {
            duplicate_unit_->append(unit);
        }
        duplicate_unit_->set_active(0);
        duplicate_unit_->get_accessible()->set_name("최소 크기 단위");
        tools->pack_start(*duplicate_unit_, false, false);
        duplicate_start_ =
            &button(*tools, "중복 찾기", sigc::mem_fun(*this, &Impl::start_duplicates));
        style(*duplicate_start_, "fs-disk-primary");
        duplicate_minimum_->signal_activate().connect(
            sigc::mem_fun(*this, &Impl::start_duplicates));
        page->pack_start(*tools, false, false);

        duplicate_progress_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        style(*duplicate_progress_, "fs-band");
        style(*duplicate_progress_, "quiet");
        duplicate_spinner_ = Gtk::make_managed<Gtk::Spinner>();
        duplicate_progress_->pack_start(*duplicate_spinner_, false, false);
        duplicate_stage_ = &label(*duplicate_progress_);
        duplicate_counters_ = &label(*duplicate_progress_, {}, true);
        style(*duplicate_counters_, "fs-data");
        style(button(*duplicate_progress_, "취소 Esc",
                     sigc::mem_fun(*this, &Impl::cancel_duplicates)),
              "fs-disk-compact");
        page->pack_start(*duplicate_progress_, false, false);
        hideable(*duplicate_progress_);

        duplicate_status_ = &label(*page);
        duplicate_status_->set_line_wrap(true);
        duplicate_status_->set_ellipsize(Pango::ELLIPSIZE_NONE);
        style(*duplicate_status_, "fs-disk-summary");
        duplicate_notes_ = &label(*page);
        duplicate_notes_->set_line_wrap(true);
        style(*duplicate_notes_, "fs-dim");
        hideable(*duplicate_notes_);

        duplicate_result_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        auto *actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        duplicate_selection_ = &label(*actions, {}, true);
        duplicate_selection_->set_xalign(1.0F);
        style(*duplicate_selection_, "fs-data");
        duplicate_trash_ =
            &button(*actions, "휴지통으로…", sigc::mem_fun(*this, &Impl::confirm_duplicate_trash));
        duplicate_result_->pack_start(*actions, false, false);
        build_duplicate_confirmation();

        duplicate_store_ = Gtk::TreeStore::create(columns_);
        duplicate_tree_ = &table(duplicate_store_, "중복 파일 목록");
        auto *check = Gtk::make_managed<Gtk::CellRendererToggle>();
        auto *selection = Gtk::make_managed<Gtk::TreeViewColumn>("고르기", *check);
        selection->add_attribute(check->property_active(), columns_.checked);
        selection->add_attribute(check->property_visible(), columns_.file);
        duplicate_tree_->append_column(*selection);
        check->signal_toggled().connect(
            [this](const Glib::ustring &path) { toggle_duplicate(Gtk::TreeModel::Path(path)); });
        text_column(*duplicate_tree_, "파일", columns_.name);
        text_column(*duplicate_tree_, "위치", columns_.location);
        text_column(*duplicate_tree_, "수정 시각", columns_.date, true, 90);
        text_column(*duplicate_tree_, "낭비", columns_.allocated, true, 70);
        text_column(*duplicate_tree_, "상태", columns_.warning);
        duplicate_tree_->signal_row_activated().connect([this](const auto &path, auto *) {
            const auto iter = duplicate_store_->get_iter(path);
            if (!iter) {
                return;
            }
            if (iter->get_value(columns_.file)) {
                open_item_(iter->get_value(columns_.path), true);
            } else if (duplicate_tree_->row_expanded(path)) {
                duplicate_tree_->collapse_row(path);
            } else {
                duplicate_tree_->expand_row(path, false);
            }
        });
        duplicate_tree_->signal_row_expanded().connect(
            sigc::mem_fun(*this, &Impl::name_duplicate_selectors));
        duplicate_tree_->signal_key_press_event().connect(
            [this](GdkEventKey *event) {
                if (event->keyval != GDK_KEY_space) {
                    return false;
                }
                Gtk::TreeModel::Path path;
                Gtk::TreeViewColumn *column = nullptr;
                duplicate_tree_->get_cursor(path, column);
                toggle_duplicate(path);
                return true;
            },
            false);
        auto &results = scroll(*duplicate_tree_);
        duplicate_result_->pack_start(results, true, true);
        page->pack_start(*duplicate_result_, true, true);
        hideable(*duplicate_result_);
        duplicate_result_->set_focus_chain({&results, actions, duplicate_confirm_});
        results_->add(*page, "duplicates", "중복");
    }

    void name_duplicate_selectors(const Gtk::TreeModel::iterator &group,
                                  const Gtk::TreeModel::Path &path) {
        auto *table = ATK_TABLE(duplicate_tree_->get_accessible()->gobj());
        int index = path[0] + 1;
        for (auto sibling = duplicate_store_->children().begin(); sibling != group; ++sibling) {
            if (duplicate_tree_->row_expanded(duplicate_store_->get_path(sibling))) {
                index += static_cast<int>(sibling->children().size());
            }
        }
        for (const auto &file : group->children()) {
            const std::unique_ptr<AtkObject, decltype(&g_object_unref)> cell(
                atk_table_ref_at(table, index++, 0), g_object_unref);
            if (cell) {
                const auto name = file.get_value(columns_.name) + " 고르기";
                atk_object_set_name(cell.get(), name.c_str());
            }
        }
    }

    void build_duplicate_confirmation() {
        duplicate_confirm_ = Gtk::make_managed<Gtk::Revealer>();
        auto *row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        style(*row, "fs-band");
        duplicate_question_ = &label(*row, {}, true);
        duplicate_question_->set_line_wrap(true);
        duplicate_cancel_ = &button(*row, "취소", [this] {
            hide_duplicate_confirmation();
            duplicate_trash_->grab_focus();
        });
        button(*row, "휴지통으로", sigc::mem_fun(*this, &Impl::trash_duplicates));
        duplicate_confirm_->add(*row);
        duplicate_result_->pack_start(*duplicate_confirm_, false, false);
        hideable(*duplicate_confirm_);
    }

    bool showing_duplicates() const { return results_->get_visible_child_name() == "duplicates"; }

    void show_duplicate_progress(bool running) {
        duplicate_progress_->set_visible(running);
        duplicate_start_->set_sensitive(!running && !duplicate_job_);
        if (running) {
            duplicate_spinner_->start();
        } else {
            duplicate_spinner_->stop();
        }
    }

    void reset_duplicates() {
        if (duplicate_id_ != 0) {
            duplicates_.cancel(std::exchange(duplicate_id_, 0));
        }
        if (duplicate_dates_) {
            std::exchange(duplicate_dates_, {})->cancel();
        }
        duplicate_store_->clear();
        duplicate_has_report_ = false;
        duplicate_result_->hide();
        duplicate_notes_->hide();
        hide_duplicate_confirmation();
        show_duplicate_progress(false);
        duplicate_status_->set_text(
            "같은 내용의 파일을 찾습니다. 크기 → 앞부분 → 전체 내용 순서로 비교하므로 오래 걸릴 "
            "수 있습니다");
    }

    void start_duplicates() {
        if (root_.empty() || duplicate_id_ != 0 || duplicate_dates_ || duplicate_job_) {
            return;
        }
        const auto text = duplicate_minimum_->get_text().raw();
        std::uint64_t size = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), size);
        const auto factor = std::array<std::uint64_t, 3>{1, 1024, std::uint64_t{1024} * 1024}.at(
            static_cast<std::size_t>(duplicate_unit_->get_active_row_number()));
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || size == 0 ||
            size > std::numeric_limits<std::uint64_t>::max() / factor) {
            duplicate_status_->set_text("⚠ 최소 크기는 단위에 맞는 양의 정수로 입력하세요");
            duplicate_minimum_->grab_focus();
            return;
        }
        reset_duplicates();
        const auto result = duplicates_.start({root_, size * factor, hidden_->get_active()});
        if (!result) {
            duplicate_status_->set_text(display_path(result.error().message));
            return;
        }
        duplicate_id_ = result.value();
        duplicate_status_->set_text({});
        duplicate_progress(duplicate_id_, {});
        show_duplicate_progress(true);
    }

    void cancel_duplicates() {
        reset_duplicates();
        duplicate_status_->set_text("중복 찾기를 취소했습니다");
        duplicate_start_->grab_focus();
    }

    void duplicate_progress(disk::AnalysisId id, const disk::DuplicateProgress &progress) {
        if (id == duplicate_id_) {
            constexpr std::array stages{"1/3 크기 모으는 중", "2/3 앞부분 비교", "3/3 전체 비교"};
            duplicate_stage_->set_text(stages.at(static_cast<std::size_t>(progress.stage)));
            duplicate_counters_->set_text("파일 " + std::to_string(progress.files) + " · " +
                                          format_bytes(progress.bytes));
        }
    }

    using DuplicateDates = std::map<std::string, std::int64_t>;

    void duplicates_done(disk::AnalysisId id, const core::Result<disk::DuplicateReport> &result) {
        if (id != duplicate_id_) {
            return;
        }
        duplicate_id_ = 0;
        if (!result) {
            show_duplicate_progress(false);
            duplicate_status_->set_text(display_path(result.error().message));
            return;
        }
        auto report = std::make_shared<const disk::DuplicateReport>(result.value());
        duplicate_dates_ = Gio::Cancellable::create();
        run_worker_task(
            duplicate_dates_,
            [report](GCancellable *cancel) -> core::Result<DuplicateDates> {
                DuplicateDates dates;
                for (const auto &group : report->groups) {
                    for (const auto &path : group.paths) {
                        if (g_cancellable_is_cancelled(cancel)) {
                            return dates;
                        }
                        struct stat info {};
                        if (lstat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode)) {
                            dates.emplace(path, info.st_mtim.tv_sec * G_TIME_SPAN_SECOND +
                                                    info.st_mtim.tv_nsec / 1000);
                        }
                    }
                }
                return dates;
            },
            [this, report](const auto &dates) {
                duplicate_dates_.reset();
                show_duplicate_progress(false);
                fill_duplicates(*report, dates ? dates.value() : DuplicateDates{});
            });
    }

    void label_group(const Gtk::TreeModel::Row &row, std::uint64_t size, std::size_t count) {
        row[columns_.name] = "파일 " + std::to_string(count) + "개 · 각 " + format_bytes(size);
        row[columns_.allocated] = format_bytes(size * (count - 1));
    }

    void fill_duplicates(const disk::DuplicateReport &report, const DuplicateDates &dates) {
        duplicate_has_report_ = true;
        duplicate_group_count_ = report.group_count;
        duplicate_wasted_ = report.wasted_bytes;
        summarize_duplicates();
        std::vector<std::string> notes;
        if (report.hardlinks_skipped != 0) {
            notes.push_back("하드 링크 " + std::to_string(report.hardlinks_skipped) +
                            "개는 같은 파일이라 뺐습니다");
        }
        if (report.changed_during_scan != 0) {
            notes.push_back("도중에 바뀐 파일 " + std::to_string(report.changed_during_scan) +
                            "개 뺌");
        }
        if (!report.denied.empty()) {
            notes.push_back("접근 불가 " + std::to_string(report.denied.size()) +
                            (report.denied_more ? "+" : ""));
        }
        if (report.errors != 0) {
            notes.push_back("기타 오류 " + std::to_string(report.errors));
        }
        if (report.group_count > report.groups.size()) {
            notes.emplace_back("낭비가 큰 1,000묶음만 보입니다");
        }
        std::string description;
        for (const auto &note : notes) {
            description += (description.empty() ? "" : " · ") + note;
        }
        duplicate_notes_->set_text(description);
        duplicate_notes_->set_visible(!description.empty());
        for (const auto &group : report.groups) {
            const auto parent = duplicate_store_->append();
            label_group(*parent, group.size, group.paths.size());
            (*parent)[columns_.size] = group.size;
            for (const auto &path : group.paths) {
                const auto row = *duplicate_store_->append(parent->children());
                fill_path(row, path, "text-x-generic-symbolic");
                row[columns_.location] = Glib::path_get_dirname(row.get_value(columns_.location));
                const auto date = dates.find(path);
                row[columns_.date] = date == dates.end() ? "—" : format_time(date->second, false);
                row[columns_.file] = true;
            }
        }
        duplicate_result_->show();
        update_duplicate_selection();
    }

    void summarize_duplicates() {
        duplicate_status_->set_text("중복 묶음 " + std::to_string(duplicate_group_count_) +
                                    " · 낭비 " + format_bytes(duplicate_wasted_));
    }

    void toggle_duplicate(const Gtk::TreeModel::Path &path) {
        if (path.empty() || duplicate_job_) {
            return;
        }
        const auto iter = duplicate_store_->get_iter(path);
        if (iter && iter->get_value(columns_.file)) {
            hide_duplicate_confirmation();
            (*iter)[columns_.checked] = !iter->get_value(columns_.checked);
            update_duplicate_selection();
        }
    }

    void update_duplicate_selection() {
        duplicate_selected_.clear();
        std::uint64_t bytes = 0;
        bool all_checked = false;
        for (const auto &group : duplicate_store_->children()) {
            std::size_t count = 0;
            for (const auto &file : group.children()) {
                if (file.get_value(columns_.checked)) {
                    duplicate_selected_.push_back(file.get_value(columns_.path));
                    ++count;
                }
            }
            const bool empty_group = count != 0 && count == group.children().size();
            group[columns_.warning] = empty_group ? "⚠ 하나는 남겨야 합니다" : "";
            all_checked = all_checked || empty_group;
            bytes += group.get_value(columns_.size) * count;
        }
        duplicate_trash_->set_sensitive(!duplicate_job_ && !all_checked &&
                                        !duplicate_selected_.empty());
        duplicate_start_->set_sensitive(!duplicate_job_ && duplicate_id_ == 0 && !duplicate_dates_);
        duplicate_selection_->set_text(std::to_string(duplicate_selected_.size()) + "개 고름 · " +
                                       format_bytes(bytes) +
                                       (all_checked ? " · 묶음마다 하나는 남겨야 합니다" : ""));
    }

    void confirm_duplicate_trash() {
        if (!duplicate_trash_->get_sensitive()) {
            return;
        }
        duplicate_question_->set_text(std::to_string(duplicate_selected_.size()) +
                                      "개를 휴지통으로 옮깁니다. 휴지통에서 되살릴 수 있습니다");
        duplicate_confirm_->show();
        duplicate_confirm_->set_reveal_child(true);
        duplicate_cancel_->grab_focus();
    }

    void hide_duplicate_confirmation() {
        duplicate_confirm_->set_reveal_child(false);
        duplicate_confirm_->hide();
    }

    void trash_duplicates() {
        if (!duplicate_confirm_->get_reveal_child() || !duplicate_trash_->get_sensitive()) {
            return;
        }
        hide_duplicate_confirmation();
        const auto result = trash_(duplicate_selected_);
        if (result) {
            duplicate_job_ = result;
            update_duplicate_selection();
        }
        duplicate_tree_->grab_focus();
    }

    bool link_tooltip(int x, int y, bool keyboard, const Glib::RefPtr<Gtk::Tooltip> &tip) {
        Gtk::TreeModel::iterator iter;
        if (!links_->get_tooltip_context_iter(x, y, keyboard, iter)) {
            return false;
        }
        const std::string path = (*iter)[columns_.path];
        if (path != link_path_) {
            cancel_tooltip();
            link_path_ = path;
            tooltip_cancel_ = Gio::Cancellable::create();
            link_file_ = Gio::File::create_for_path(path);
            link_file_->query_info_async(
                sigc::bind(sigc::mem_fun(*this, &Impl::link_info), tooltip_cancel_),
                tooltip_cancel_, G_FILE_ATTRIBUTE_STANDARD_SYMLINK_TARGET,
                Gio::FILE_QUERY_INFO_NOFOLLOW_SYMLINKS);
        }
        if (link_target_.empty()) {
            return false;
        }
        tip->set_text(link_target_);
        links_->set_tooltip_row(tip, cleanup_stores_[2]->get_path(iter));
        return true;
    }

    void link_info(const Glib::RefPtr<Gio::AsyncResult> &result,
                   const Glib::RefPtr<Gio::Cancellable> &request) {
        if (request != tooltip_cancel_) {
            return;
        }
        try {
            const auto info = link_file_->query_info_finish(result);
            link_target_ = display_path(info->get_symlink_target());
        } catch (const Glib::Error &error) {
            link_target_ = "대상 경로를 읽지 못했습니다: " + error.what();
        }
        links_->trigger_tooltip_query();
    }

    void cancel_tooltip() {
        if (tooltip_cancel_) {
            tooltip_cancel_->cancel();
            tooltip_cancel_.reset();
            link_file_.reset();
        }
        link_path_.clear();
        link_target_.clear();
    }

    void show_state(const char *name) {
        const bool running = id_ != 0;
        start_->set_label(running ? "취소 Esc" : "분석");
        progress_bar_->set_visible(running);
        if (running) {
            spinner_->start();
        } else {
            spinner_->stop();
        }
        analysis_page_ = name;
        update_analysis_page();
    }

    void update_analysis_page() {
        const bool duplicates = showing_duplicates();
        if (duplicates) {
            details_button_->set_active(false);
        }
        report_header_->set_visible(!duplicates);
        state_->set_visible_child(duplicates ? "report" : analysis_page_);
    }

    void rerun_if_started() {
        if (report_ || id_ != 0 || Glib::ustring(analysis_page_) == "cancelled") {
            start();
        }
    }

    void start() {
        if (root_.empty()) {
            return;
        }
        if (id_ != 0) {
            analyzer_.cancel(std::exchange(id_, 0));
        }
        cancel_tooltip();
        clear_report();
        update_usage();
        disk::Options options;
        options.root = root_;
        options.metric = allocated_->get_active() ? disk::Metric::ALLOCATED : disk::Metric::LOGICAL;
        options.show_hidden = hidden_->get_active();
        const auto result = analyzer_.start(std::move(options));
        if (!result.ok()) {
            show_error(result.error());
            return;
        }
        id_ = result.value();
        progress(id_, {0, 0, {}, root_});
        show_state("running");
    }

    void cancel() {
        if (id_ != 0) {
            analyzer_.cancel(std::exchange(id_, 0));
            show_state("cancelled");
        }
    }

    void progress(disk::AnalysisId id, const disk::Progress &progress) {
        if (id != id_) {
            return;
        }
        const auto metric =
            allocated_->get_active() ? disk::Metric::ALLOCATED : disk::Metric::LOGICAL;
        counters_->set_text(totals(progress.files, progress.dirs) + " · " +
                            format_bytes(bytes(progress.size, metric)));
        current_dir_->set_text(display_path(progress.current_dir));
    }

    void show_error(const core::Error &error) {
        error_->set_text("분석할 수 없습니다: " + display_path(error.message));
        parent_->set_sensitive(root_ != Glib::path_get_dirname(root_));
        show_state("error");
    }

    void done(disk::AnalysisId id, const core::Result<disk::Report> &result) {
        if (id != id_) {
            return;
        }
        id_ = 0;
        if (!result.ok()) {
            if (result.error().code == core::ErrorCode::CANCELLED) {
                show_state("cancelled");
            } else {
                show_error(result.error());
            }
            return;
        }
        fill_results(report_.emplace(result.value()));
        show_state("report");
    }

    void clear_report() {
        if (!report_) {
            return;
        }
        map_->set_report(nullptr);
        tree_store_->clear();
        extensions_->clear();
        for (const auto &store : large_stores_) {
            store->clear();
        }
        for (const auto &store : cleanup_stores_) {
            store->clear();
        }
        report_.reset();
    }

    void fill_path(const Gtk::TreeModel::Row &row, const std::string &path, const char *icon) {
        row[columns_.name] = display_path(Glib::path_get_basename(path));
        row[columns_.icon] = icon;
        row[columns_.path] = path;
        const auto relative =
            path == root_ ? "." : path.substr(root_ == "/" ? 1 : root_.size() + 1);
        row[columns_.location] = display_path(relative);
    }

    void fill_size(const Gtk::TreeModel::Row &row, const disk::Size &size) {
        row[columns_.allocated] = format_bytes(size.allocated);
        row[columns_.logical] = format_bytes(size.logical);
    }

    void fill_tree(const disk::Report &report, std::uint32_t index,
                   const Gtk::TreeModel::Children &children, std::uint64_t parent_size) {
        const auto &node = report.nodes[index];
        const auto iter = tree_store_->append(children);
        const auto &row = *iter;
        fill_path(row, node.path, "folder-symbolic");
        fill_size(row, node.size);
        row[columns_.count] = std::to_string(node.files);
        const auto weight = bytes(node.size, report.metric);
        row[columns_.share] = percent(weight, parent_size);
        for (auto child : node.children) {
            fill_tree(report, child, iter->children(), weight);
        }
    }

    void fill_results(const disk::Report &report) {
        const auto size = report.nodes.empty() ? disk::Size{} : report.nodes.front().size;
        const auto weight = bytes(size, report.metric);
        summary_->set_text(totals(report.files, report.dirs) + " · 할당 " +
                           format_bytes(size.allocated) + " · 논리 " + format_bytes(size.logical) +
                           " · " + format_time(g_get_real_time(), false) + " 분석");
        fill_notes(report);
        const bool allocated = report.metric == disk::Metric::ALLOCATED;
        for (const auto &[alloc, logic] : metric_headers_) {
            alloc->get_button()->get_style_context()->remove_class("fs-disk-metric");
            logic->get_button()->get_style_context()->remove_class("fs-disk-metric");
            style(*(allocated ? alloc : logic)->get_button(), "fs-disk-metric");
        }
        if (!report.nodes.empty()) {
            fill_tree(report, 0, tree_store_->children(), weight);
            tree_->expand_row(Gtk::TreeModel::Path("0"), false);
        }
        map_->set_report(&report);
        for (const auto &ext : report.extensions) {
            const auto row = *extensions_->append();
            row[columns_.name] = ext.ext.empty() ? "확장자 없음" : "." + display_path(ext.ext);
            row[columns_.count] = std::to_string(ext.files);
            row[columns_.share] = percent(bytes(ext.size, report.metric), weight);
            fill_size(row, ext.size);
        }
        for (const auto &item : report.largest_files) {
            const auto row = *large_stores_[0]->append();
            fill_path(row, item.path, "text-x-generic-symbolic");
            fill_size(row, item.size);
            const auto date =
                Glib::DateTime::create_now_local(item.mtime_ns / G_TIME_SPAN_SECOND / 1000);
            row[columns_.date] = date ? date.format("%Y-%m-%d %H:%M") : "—";
        }
        for (const auto &item : report.largest_dirs) {
            const auto row = *large_stores_[1]->append();
            fill_path(row, item.path, "folder-symbolic");
            fill_size(row, item.size);
            row[columns_.count] = std::to_string(item.files);
        }
        fill_cleanup(0, report.empty_files, report.empty_files_count);
        fill_cleanup(1, report.empty_dirs, report.empty_dirs_count);
        fill_cleanup(2, report.broken_links, report.broken_links_count);
    }

    void fill_notes(const disk::Report &report) {
        std::string notes;
        if (!report.denied.empty()) {
            notes += "접근 불가 " + std::to_string(report.denied.size()) +
                     (report.denied_more ? "+ · " : " · ");
        }
        if (!report.mount_points.empty()) {
            notes += "들어가지 않은 마운트 " + std::to_string(report.mount_points.size()) + " · ";
        }
        if (report.hardlinks_deduplicated != 0) {
            notes +=
                "하드 링크 " + std::to_string(report.hardlinks_deduplicated) + "개는 한 번만 셈 · ";
        }
        if (report.errors != 0) {
            notes += "기타 오류 " + std::to_string(report.errors) + " · ";
        }
        notes_->set_text(notes + "분석 이후 변경은 반영되지 않습니다");
        const bool has_details = !report.denied.empty() || !report.mount_points.empty();
        details_button_->set_visible(has_details);
        std::string paths;
        std::size_t count = 0;
        for (const auto *entries : {&report.denied, &report.mount_points}) {
            for (const auto &path : *entries) {
                if (count++ < 100) {
                    paths += display_path(path) + "\n";
                }
            }
        }
        if (count > 100 || report.denied_more) {
            paths += "외 더 있음";
        }
        details_paths_->set_text(paths);
    }

    void fill_cleanup(std::size_t index, const std::vector<std::string> &paths,
                      std::uint64_t count) {
        for (const auto &path : paths) {
            fill_path(*cleanup_stores_[index]->append(), path, kCleanupIcons[index]);
        }
        cleanup_buttons_[index]->set_label(std::string(kCleanupTitles[index]) + " " +
                                           std::to_string(count));
        cleanup_states_[index]->set_visible_child(paths.empty() ? "empty" : "list");
        cleanup_notes_[index]->set_visible(count > paths.size());
        cleanup_notes_[index]->set_text("처음 " + std::to_string(paths.size()) +
                                        "개만 보입니다(전체 " + std::to_string(count) + "개)");
    }

    disk::Analyzer &analyzer_;
    disk::DuplicateFinder &duplicates_;
    sigc::slot<void> close_;
    sigc::slot<void(const std::string &, bool)> open_item_;
    sigc::slot<void(const std::string &)> open_partition_;
    sigc::slot<std::optional<job::JobId>(const std::vector<std::string> &)> trash_;
    Gtk::Box *report_header_ = nullptr;
    const char *analysis_page_ = "idle";
    disk::AnalysisId duplicate_id_ = 0;
    std::optional<job::JobId> duplicate_job_;
    Glib::RefPtr<Gio::Cancellable> duplicate_dates_;
    Glib::RefPtr<Gtk::TreeStore> duplicate_store_;
    Gtk::Entry *duplicate_minimum_ = nullptr;
    Gtk::ComboBoxText *duplicate_unit_ = nullptr;
    Gtk::Button *duplicate_start_ = nullptr;
    Gtk::Button *duplicate_trash_ = nullptr;
    Gtk::Button *duplicate_cancel_ = nullptr;
    Gtk::Box *duplicate_progress_ = nullptr;
    Gtk::Box *duplicate_result_ = nullptr;
    Gtk::Spinner *duplicate_spinner_ = nullptr;
    Gtk::Label *duplicate_stage_ = nullptr;
    Gtk::Label *duplicate_counters_ = nullptr;
    Gtk::Label *duplicate_status_ = nullptr;
    Gtk::Label *duplicate_notes_ = nullptr;
    Gtk::Label *duplicate_selection_ = nullptr;
    Gtk::Label *duplicate_question_ = nullptr;
    Gtk::TreeView *duplicate_tree_ = nullptr;
    Gtk::Revealer *duplicate_confirm_ = nullptr;
    bool duplicate_has_report_ = false;
    std::uint64_t duplicate_group_count_ = 0;
    std::uint64_t duplicate_wasted_ = 0;
    std::vector<std::string> duplicate_selected_;
    Gtk::ToggleButton *partition_toggle_ = nullptr;
    Gtk::CheckButton *virtual_partitions_ = nullptr;
    Gtk::Revealer *partitions_ = nullptr;
    Gtk::Label *partition_status_ = nullptr;
    Gtk::ListBox *partition_list_ = nullptr;
    std::array<Glib::RefPtr<Gtk::SizeGroup>, 6> partition_columns_;
    std::vector<std::string> partition_paths_;
    Glib::RefPtr<Gio::Cancellable> partition_cancel_;
    Glib::RefPtr<Gio::Cancellable> usage_cancel_;
    std::string root_;
    disk::AnalysisId id_ = 0;
    std::optional<disk::Report> report_;
    Columns columns_;
    Gtk::Label *tab_title_ = nullptr;
    Gtk::Label *usage_path_ = nullptr;
    Gtk::Label *usage_values_ = nullptr;
    Gtk::Label *read_only_ = nullptr;
    UsageBar *usage_bar_ = nullptr;
    Gtk::RadioButton *allocated_ = nullptr;
    Gtk::CheckButton *hidden_ = nullptr;
    Gtk::Button *start_ = nullptr;
    Gtk::Box *progress_bar_ = nullptr;
    Gtk::Spinner *spinner_ = nullptr;
    Gtk::Label *counters_ = nullptr;
    Gtk::Label *current_dir_ = nullptr;
    Gtk::Label *error_ = nullptr;
    Gtk::Button *parent_ = nullptr;
    Gtk::Label *summary_ = nullptr;
    Gtk::Label *notes_ = nullptr;
    Gtk::MenuButton *details_button_ = nullptr;
    Gtk::Label *details_paths_ = nullptr;
    Gtk::Stack *state_ = nullptr;
    Gtk::Stack *results_ = nullptr;
    Gtk::StackSwitcher *switcher_ = nullptr;
    Gtk::TreeView *tree_ = nullptr;
    Treemap *map_ = nullptr;
    Gtk::Stack *largest_ = nullptr;
    Gtk::Stack *cleanup_ = nullptr;
    Gtk::TreeView *links_ = nullptr;
    std::array<Gtk::RadioButton *, 3> cleanup_buttons_{};
    std::array<Gtk::Stack *, 3> cleanup_states_{};
    std::array<Gtk::Label *, 3> cleanup_notes_{};
    Glib::RefPtr<Gtk::TreeStore> tree_store_;
    Glib::RefPtr<Gtk::ListStore> extensions_;
    std::array<Glib::RefPtr<Gtk::ListStore>, 2> large_stores_;
    std::array<Glib::RefPtr<Gtk::ListStore>, 3> cleanup_stores_;
    std::vector<std::pair<Gtk::TreeViewColumn *, Gtk::TreeViewColumn *>> metric_headers_;
    std::string link_path_;
    std::string link_target_;
    Glib::RefPtr<Gio::File> link_file_;
    Glib::RefPtr<Gio::Cancellable> tooltip_cancel_;
};

DiskView::DiskView(
    disk::Analyzer &analyzer, disk::DuplicateFinder &duplicates, const sigc::slot<void> &close,
    const sigc::slot<void(const std::string &, bool)> &open_item,
    const sigc::slot<void(const std::string &)> &open_partition,
    const sigc::slot<std::optional<job::JobId>(const std::vector<std::string> &)> &trash)
    : Gtk::Box(Gtk::ORIENTATION_VERTICAL),
      impl_(std::make_unique<Impl>(*this, analyzer, duplicates, close, open_item, open_partition,
                                   trash)) {}

DiskView::~DiskView() = default;

void DiskView::open(const std::string &path) { impl_->open(path); }
void DiskView::close() { impl_->close(); }
bool DiskView::handle_key(GdkEventKey *event) { return impl_->handle_key(event); }
bool DiskView::finish_trash(job::JobId id, const std::vector<job::ItemResult> &results) {
    return impl_->finish_trash(id, results);
}

} // namespace filescope::ui
