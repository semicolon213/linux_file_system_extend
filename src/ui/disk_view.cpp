#include "ui/disk_view.hpp"

#include "disk/disk.hpp"
#include "ui/change_panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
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
    Treemap(Gtk::Label &path, Gtk::Label &omitted, Gtk::Button &up)
        : path_(path), omitted_(omitted), up_(up) {
        set_can_focus(true);
        get_accessible()->set_name("디스크 용량 지도");
        set_has_tooltip(true);
        add_events(Gdk::POINTER_MOTION_MASK | Gdk::LEAVE_NOTIFY_MASK | Gdk::BUTTON_PRESS_MASK);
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
            set_focus(*index);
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
            } else {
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
    Impl(DiskView &view, disk::Analyzer &analyzer, const sigc::slot<void> &close,
         const sigc::slot<void(const std::string &, bool)> &open_item)
        : analyzer_(analyzer), close_(close), open_item_(open_item) {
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
    }

    void open(const std::string &path) {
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
        }

        Gtk::TreeModelColumn<Glib::ustring> name, icon, location, allocated, logical, count, date;
        Gtk::TreeModelColumn<std::string> path;
        Gtk::TreeModelColumn<int> share;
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
        usage->pack_start(*row, false, false);
        usage_bar_ = Gtk::make_managed<UsageBar>();
        usage->pack_start(*usage_bar_, false, false);
        hideable(*usage_bar_);
        view.pack_start(*usage, false, false);
    }

    void update_usage() {
        const auto usage = disk::usage(root_);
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
        report->pack_start(*results_, true, true);
        state_->add(*report, "report");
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
        map_ = Gtk::make_managed<Treemap>(path, omitted, *up);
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
        const std::array titles{"빈 파일", "빈 폴더", "끊어진 링크"};
        const std::array blanks{"빈 파일이 없습니다", "빈 폴더가 없습니다",
                                "끊어진 링크가 없습니다"};
        for (std::size_t index = 0; index < cleanup_stores_.size(); ++index) {
            auto &choice = segment(controls, group, titles[index]);
            cleanup_buttons_[index] = &choice;
            choice.signal_toggled().connect(sigc::bind(sigc::mem_fun(*this, &Impl::select_category),
                                                       &choice, cleanup_, std::to_string(index)));
            cleanup_stores_[index] = Gtk::ListStore::create(columns_);
            auto &list = table(cleanup_stores_[index], titles[index]);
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
        state_->set_visible_child(name);
    }

    void rerun_if_started() {
        if (report_ || id_ != 0 || state_->get_visible_child_name() == "cancelled") {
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
        report_ = result.value();
        fill_results();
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

    void fill_tree(std::uint32_t index, const Gtk::TreeModel::Children &children,
                   std::uint64_t parent_size) {
        const auto &node = report_->nodes[index];
        const auto iter = tree_store_->append(children);
        const auto row = *iter;
        fill_path(row, node.path, "folder-symbolic");
        fill_size(row, node.size);
        row[columns_.count] = std::to_string(node.files);
        const auto weight = bytes(node.size, report_->metric);
        row[columns_.share] = percent(weight, parent_size);
        for (auto child : node.children) {
            fill_tree(child, iter->children(), weight);
        }
    }

    void fill_results() {
        const auto size = report_->nodes.empty() ? disk::Size{} : report_->nodes.front().size;
        const auto weight = bytes(size, report_->metric);
        summary_->set_text(totals(report_->files, report_->dirs) + " · 할당 " +
                           format_bytes(size.allocated) + " · 논리 " + format_bytes(size.logical) +
                           " · " + format_time(g_get_real_time(), false) + " 분석");
        fill_notes();
        const bool allocated = report_->metric == disk::Metric::ALLOCATED;
        for (const auto &[alloc, logic] : metric_headers_) {
            alloc->get_button()->get_style_context()->remove_class("fs-disk-metric");
            logic->get_button()->get_style_context()->remove_class("fs-disk-metric");
            style(*(allocated ? alloc : logic)->get_button(), "fs-disk-metric");
        }
        if (!report_->nodes.empty()) {
            fill_tree(0, tree_store_->children(), weight);
            tree_->expand_row(Gtk::TreeModel::Path("0"), false);
        }
        map_->set_report(&*report_);
        for (const auto &ext : report_->extensions) {
            const auto row = *extensions_->append();
            row[columns_.name] = ext.ext.empty() ? "확장자 없음" : "." + display_path(ext.ext);
            row[columns_.count] = std::to_string(ext.files);
            row[columns_.share] = percent(bytes(ext.size, report_->metric), weight);
            fill_size(row, ext.size);
        }
        for (const auto &item : report_->largest_files) {
            const auto row = *large_stores_[0]->append();
            fill_path(row, item.path, "text-x-generic-symbolic");
            fill_size(row, item.size);
            const auto date =
                Glib::DateTime::create_now_local(item.mtime_ns / G_TIME_SPAN_SECOND / 1000);
            row[columns_.date] = date ? date.format("%Y-%m-%d %H:%M") : "—";
        }
        for (const auto &item : report_->largest_dirs) {
            const auto row = *large_stores_[1]->append();
            fill_path(row, item.path, "folder-symbolic");
            fill_size(row, item.size);
            row[columns_.count] = std::to_string(item.files);
        }
        fill_cleanup(0, report_->empty_files, report_->empty_files_count, "빈 파일",
                     "text-x-generic-symbolic");
        fill_cleanup(1, report_->empty_dirs, report_->empty_dirs_count, "빈 폴더",
                     "folder-symbolic");
        fill_cleanup(2, report_->broken_links, report_->broken_links_count, "끊어진 링크",
                     "emblem-symbolic-link");
    }

    void fill_notes() {
        std::string notes;
        if (!report_->denied.empty()) {
            notes += "접근 불가 " + std::to_string(report_->denied.size()) +
                     (report_->denied_more ? "+ · " : " · ");
        }
        if (!report_->mount_points.empty()) {
            notes += "들어가지 않은 마운트 " + std::to_string(report_->mount_points.size()) + " · ";
        }
        if (report_->hardlinks_deduplicated != 0) {
            notes += "하드 링크 " + std::to_string(report_->hardlinks_deduplicated) +
                     "개는 한 번만 셈 · ";
        }
        if (report_->errors != 0) {
            notes += "기타 오류 " + std::to_string(report_->errors) + " · ";
        }
        notes_->set_text(notes + "분석 이후 변경은 반영되지 않습니다");
        const bool has_details = !report_->denied.empty() || !report_->mount_points.empty();
        details_button_->set_visible(has_details);
        std::string paths;
        std::size_t count = 0;
        for (const auto *entries : {&report_->denied, &report_->mount_points}) {
            for (const auto &path : *entries) {
                if (count++ < 100) {
                    paths += display_path(path) + "\n";
                }
            }
        }
        if (count > 100 || report_->denied_more) {
            paths += "외 더 있음";
        }
        details_paths_->set_text(paths);
    }

    // The category label is the visible UI text and the icon is a themed icon identifier.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void fill_cleanup(std::size_t index, const std::vector<std::string> &paths, std::uint64_t count,
                      const char *name, const char *icon) {
        for (const auto &path : paths) {
            fill_path(*cleanup_stores_[index]->append(), path, icon);
        }
        cleanup_buttons_[index]->set_label(std::string(name) + " " + std::to_string(count));
        cleanup_states_[index]->set_visible_child(paths.empty() ? "empty" : "list");
        cleanup_notes_[index]->set_visible(count > paths.size());
        cleanup_notes_[index]->set_text("처음 " + std::to_string(paths.size()) +
                                        "개만 보입니다(전체 " + std::to_string(count) + "개)");
    }

    disk::Analyzer &analyzer_;
    sigc::slot<void> close_;
    sigc::slot<void(const std::string &, bool)> open_item_;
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

DiskView::DiskView(disk::Analyzer &analyzer, const sigc::slot<void> &close,
                   const sigc::slot<void(const std::string &, bool)> &open_item)
    : Gtk::Box(Gtk::ORIENTATION_VERTICAL),
      impl_(std::make_unique<Impl>(*this, analyzer, close, open_item)) {}

DiskView::~DiskView() = default;

void DiskView::open(const std::string &path) { impl_->open(path); }
void DiskView::close() { impl_->close(); }
bool DiskView::handle_key(GdkEventKey *event) { return impl_->handle_key(event); }

} // namespace filescope::ui
