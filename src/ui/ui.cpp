#include "ui/ui.hpp"

#include "search/search.hpp"
#include "trash/trash.hpp"

#include "core/event.hpp"
#include "core/path.hpp"
#include "dash/dash.hpp"
#include "disk/disk.hpp"
#include "fs/fs.hpp"
#include "job/job.hpp"
#include "mon/mon.hpp"
#include "nav/nav.hpp"
#include "ui/change_panel.hpp"
#include "ui/disk_view.hpp"
#include "ui/git_view.hpp"
#include "ui/organize_dialog.hpp"
#include "ui/preview.hpp"
#include "ui/terminal_panel.hpp"
#include "ui/tray.hpp"
#include "ui/worker_task.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <deque>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gdk/gdkkeysyms.h>
#include <giomm/appinfo.h>
#include <giomm/file.h>
#include <giomm/filemonitor.h>
#include <glib.h>
#include <glibmm/fileutils.h>
#include <glibmm/i18n.h>
#include <glibmm/keyfile.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtkmm.h>
#include <pangomm/layout.h>

namespace filescope::ui {
namespace {

constexpr std::size_t kMaxLogRows = 500;
constexpr std::size_t kMaxSessionEvents = 200'000;
constexpr int kWindowWidth = 1366;
constexpr int kWindowHeight = 860;
constexpr int kToastBottomMargin = 40;

constexpr std::array<const char *, 4> kSizeUnits{"B", "KB", "MB", "GB"};

// A blank date has no bound. An invalid date is distinct from a blank date.
bool parse_date(const Glib::ustring &text, bool inclusive_end, std::int64_t scale,
                std::optional<std::int64_t> &value) {
    value.reset();
    if (text.empty()) {
        return true;
    }
    const auto &raw = text.raw();
    if (raw.size() != 10 || raw[4] != '-' || raw[7] != '-') {
        return false;
    }
    const auto number = [&raw](std::size_t offset, std::size_t length) {
        const auto *start = raw.data() + offset;
        const auto *end = start + length;
        int result = 0;
        const auto parsed = std::from_chars(start, end, result);
        return parsed.ec == std::errc{} && parsed.ptr == end && *start != '-' ? result : -1;
    };
    const int year = number(0, 4);
    const int month = number(5, 2);
    const int day = number(8, 2);
    if (year < 1 || month < 1 || month > 12 || day < 1 || day > 31 ||
        !g_date_valid_dmy(static_cast<GDateDay>(day), static_cast<GDateMonth>(month),
                          static_cast<GDateYear>(year))) {
        return false;
    }
    auto date = Glib::DateTime::create_local(year, month, day, 0, 0, 0);
    if (date && inclusive_end) {
        date = date.add_days(1);
    }
    if (!date) {
        return false;
    }
    const auto seconds = date.to_unix();
    if (seconds < std::numeric_limits<std::int64_t>::min() / scale ||
        seconds > std::numeric_limits<std::int64_t>::max() / scale) {
        return false;
    }
    value = seconds * scale;
    return true;
}

bool parse_size(const Gtk::Entry &entry, const Gtk::ComboBoxText &unit,
                std::optional<std::uint64_t> &value) {
    const auto text = entry.get_text();
    if (text.empty()) {
        return true;
    }
    const auto &raw = text.raw();
    const auto *end = raw.data() + raw.size();
    std::uint64_t amount = 0;
    const auto parsed = std::from_chars(raw.data(), end, amount);
    const int unit_index = unit.get_active_row_number();
    if (unit_index < 0) {
        return false;
    }
    const auto scale = std::uint64_t{1} << (10 * unit_index);
    if (parsed.ec != std::errc{} || parsed.ptr != end ||
        amount > std::numeric_limits<std::uint64_t>::max() / scale) {
        return false;
    }
    value = amount * scale;
    return true;
}

std::string window_config_path() {
    return Glib::build_filename(Glib::get_user_config_dir(), "filescope", "window.ini");
}

const char kCss[] = R"CSS(
@define-color fs_bg #10151c; @define-color fs_bg_2 #141b24;
@define-color fs_raise #18202a; @define-color fs_hover #1c2632;
@define-color fs_line #263241; @define-color fs_line_soft #1b2430;
@define-color fs_line_float #33435a; @define-color fs_vol_mid #5f6a7a;
@define-color fs_ink #e6e9ee; @define-color fs_ink_2 #b9c1cc; @define-color fs_dim #8a94a3;
@define-color fs_up #f0525a; @define-color fs_up_wash alpha(@fs_up, 0.11);
@define-color fs_down #4d9bff; @define-color fs_down_wash alpha(@fs_down, 0.11);
@define-color fs_sel #f5c84b; @define-color fs_sel_wash alpha(@fs_sel, 0.10);
@define-color fs_scroll_thumb #2f3d4f;

window, .fs-root, notebook, notebook stack { background: @fs_bg; color: @fs_ink; }
.fs-root, headerbar, menu.fs-file-menu { font-family: Ubuntu, "Noto Sans CJK KR", sans-serif; }
headerbar { min-height: 48px; background: @fs_raise; color: @fs_ink; border-bottom: 1px solid @fs_line; }
button { min-height: 30px; border-radius: 4px; border: 1px solid @fs_line; background: transparent; color: @fs_ink_2; padding: 0 8px; }
button.fs-create { min-width: 24px; min-height: 24px; margin: 0; padding: 0; }
button:hover, button:checked { background: @fs_hover; color: @fs_ink; }
button:disabled { opacity: .4; }
menu.fs-file-menu { min-width: 220px; background: @fs_raise; color: @fs_ink; border: 1px solid @fs_line_float; border-radius: 6px; box-shadow: 0 8px 24px rgba(0,0,0,.45); }
menu.fs-file-menu menuitem:hover { background: @fs_hover; color: @fs_ink; }
menu.fs-file-menu menuitem:disabled, menu.fs-file-menu accelerator { color: @fs_dim; }
menu.fs-file-menu accelerator { font-family: monospace; font-size: 11px; }
*:focus { outline: 2px solid @fs_sel; outline-offset: -2px; }
entry { min-height: 30px; border-radius: 4px; border: 1px solid @fs_line; background: @fs_bg; color: @fs_ink; }
notebook > header { background: @fs_bg; border-bottom: 1px solid @fs_line; }
notebook > header tab { min-height: 34px; color: @fs_dim; border-right: 1px solid @fs_line_soft; }
notebook > header tab:checked { color: @fs_ink; box-shadow: inset 0 -2px @fs_sel; }
treeview.view { background: @fs_bg; color: @fs_ink; border-bottom: 1px solid @fs_line_soft; }
treeview.view:selected { background: @fs_sel_wash; color: @fs_ink; }
treeview header button { min-height: 32px; border-radius: 0; border-width: 0 0 1px 0; color: @fs_dim; font-size: 12px; }
.fs-sidebar { background: @fs_bg_2; border-right: 1px solid @fs_line; padding: 12px 0; }
.fs-sidebar-title { color: @fs_dim; font-size: 11px; font-weight: 600; padding: 4px 12px; }
.fs-band { background: @fs_ink; color: @fs_bg; padding: 6px 12px; font-weight: 500; }
.fs-band.quiet { background: @fs_raise; color: @fs_ink; border-bottom: 1px solid @fs_line; }
.fs-search-conditions { background: @fs_bg; border-bottom: 1px solid @fs_line; padding: 0 12px; }
.fs-search-conditions label { color: @fs_dim; font-size: 12px; }
.fs-search-conditions entry { min-height: 24px; border: 1px solid @fs_line; border-radius: 4px; }
.fs-search-conditions entry:focus { border-color: @fs_sel; }
.fs-search-conditions button, .fs-trash-tools button, .fs-trash-tools entry { min-height: 24px; }
.fs-trash-tools { border-bottom: 1px solid @fs_line; padding: 4px 12px; }
headerbar button.fs-search-filter { min-width: 28px; padding: 0; }
entry.fs-invalid, .fs-search-conditions entry.fs-invalid { border-color: @fs_ink; }
.fs-empty-title { font-size: 16px; font-weight: 600; color: @fs_ink; }
.fs-empty-copy { color: @fs_ink_2; }
.fs-skeleton { background: @fs_raise; min-height: 10px; border-radius: 2px; }
@keyframes fs-loading { 50% { background: #212c39; } }
.fs-skeleton.animated { animation: fs-loading 1.4s infinite; }
.fs-bottom { background: @fs_bg_2; border-top: 1px solid @fs_line; }
.fs-bottom-toolbar { min-height: 38px; border-bottom: 1px solid @fs_line; }
.fs-terminal-tabs button.fs-terminal-tab { min-height: 28px; padding: 0; }
.fs-terminal-tab:checked { color: @fs_ink; box-shadow: inset 0 -2px @fs_sel; }
.fs-terminal-tab label, .fs-terminal-path { font-family: "Ubuntu Mono", "Noto Sans Mono", monospace; font-size: 12px; }
.fs-terminal-path { color: @fs_dim; }
.fs-terminal-panel checkbutton { font-size: 12px; }
button.fs-terminal-compact { min-width: 22px; min-height: 22px; padding: 0; }
button.fs-terminal-close { min-width: 16px; min-height: 16px; padding: 0; }
.fs-terminal-status { background: @fs_raise; color: @fs_ink_2; }
.fs-chip { min-height: 24px; border-radius: 12px; color: @fs_dim; padding: 0 9px; }
.fs-chip:checked { color: @fs_ink; border-color: @fs_ink_2; }
.fs-session { min-width: 260px; border-left: 1px solid @fs_line; padding: 12px 16px; }
.fs-session-title { color: @fs_ink_2; font-size: 13px; font-weight: 600; }
.fs-figure { font-family: "Ubuntu Mono", "Noto Sans Mono", monospace; font-size: 19px; font-weight: 600; }
.fs-up { color: @fs_up; } .fs-down { color: @fs_down; } .fs-dim { color: @fs_dim; }
.fs-data { font-family: "Ubuntu Mono", "Noto Sans Mono", monospace; }
.fs-status { min-height: 28px; background: @fs_raise; border-top: 1px solid @fs_line; color: @fs_dim; padding: 0 12px; font-size: 12px; }
.fs-status button { min-height: 24px; border: 0; color: @fs_dim; }
.fs-disk-usage, .fs-disk-tools, .fs-disk-tab { border-bottom: 1px solid @fs_line; padding: 0 12px; }
.fs-disk-usage { min-height: 56px; background: @fs_bg; }
.fs-disk-tools { min-height: 38px; }
.fs-disk-tab { min-height: 34px; }
.fs-disk-tools button, .fs-disk-compact { min-height: 24px; }
.fs-disk-result-tabs button { min-height: 36px; border-width: 0 1px 0 0; border-radius: 0; color: @fs_dim; }
.fs-disk-result-tabs button:checked { color: @fs_ink; box-shadow: inset 0 -2px @fs_sel; }
.fs-disk-primary, .fs-disk-compact.fs-disk-primary { background: @fs_ink; color: @fs_bg; }
.fs-disk-primary:hover { background: @fs_ink_2; }
.fs-disk-summary { padding: 4px 12px; color: @fs_ink_2; font-size: 12px; }
.fs-disk-map-path { min-height: 30px; padding: 0 12px; }
.fs-disk-table { -GtkTreeView-vertical-separator: 0; }
.fs-disk-table header button.fs-disk-metric { color: @fs_ink; }
.fs-disk-tag { color: @fs_dim; border: 1px solid @fs_line; border-radius: 4px; padding: 0 4px; font-size: 12px; }
.fs-disk-warning { color: @fs_ink; font-weight: 600; }
.fs-job { background: @fs_raise; border-top: 1px solid @fs_line; padding: 6px 12px; }
.fs-toast { background: @fs_raise; color: @fs_ink; border: 1px solid @fs_line_float; border-radius: 4px; padding: 8px 12px; }
.fs-change-panel { background: @fs_bg_2; border-left: 1px solid @fs_line; }
.fs-change-head { padding: 14px 16px 12px; border-bottom: 1px solid @fs_line; }
.fs-change-body { padding: 12px 16px 20px; }
.fs-change-path { font-family: "Ubuntu Mono", monospace; font-size: 12px; color: @fs_dim; }
.fs-change-meta { font-size: 12px; color: @fs_ink_2; }
.fs-change-confirm { border: 1px solid @fs_ink_2; border-radius: 4px; padding: 8px 12px; }
.fs-change-diff { border: 1px solid @fs_line; border-radius: 4px; }
.fs-change-diff text { background: @fs_bg; color: @fs_ink; }
.fs-preview-mode { color: @fs_ink_2; }
.fs-preview-image { background: #0c1016; border-radius: 4px; }
.fs-preview-notice { font-size: 12px; color: @fs_dim; }
.fs-hex-error { border-color: @fs_ink; }
.fs-preview-csv header button { min-height: 24px; color: @fs_dim; }
.fs-preview-csv.view { font-size: 13px; }
.fs-preview-code { font-size: 12px; }
.fs-quick-look button.fs-quick-close { min-width: 28px; }
button.fs-git-branch { min-height: 26px; font-family: monospace; font-size: 12px; }
.fs-git-project { min-height: 22px; color: @fs_dim; border: 1px solid @fs_line; border-radius: 4px; padding: 0 4px; font-size: 12px; }
.fs-history-table.view { -GtkTreeView-vertical-separator: 2; }
.fs-history-table header button { min-height: 24px; }
.fs-change-panel button.suggested-action { background: @fs_sel; color: @fs_bg; }
.fs-trash-confirm, .fs-trash-confirm .dialog-vbox { background: @fs_bg_2; color: @fs_ink; }
button.fs-danger-confirm { background: @fs_ink; color: @fs_bg; }
entry.fs-path-entry { border-color: @fs_sel; }
.fs-text-editing { border-color: @fs_sel; }
scrollbar slider { background: @fs_scroll_thumb; min-width: 8px; min-height: 8px; }
.fs-summary decoration { border: 1px solid @fs_line_float; border-radius: 6px; }
.fs-summary headerbar { min-height: 40px; }
.fs-summary headerbar button { min-height: 26px; min-width: 26px; padding: 0; color: @fs_dim; }
.fs-summary-status { padding: 12px; }
.fs-summary-path { min-height: 27px; padding: 0 12px; border-top: 1px solid @fs_line_soft; }
.fs-summary-tally { padding: 10px 12px; border-top: 1px solid @fs_line_soft; border-bottom: 1px solid @fs_line; }
.fs-summary .fs-figure { font-size: 17px; }
.fs-summary .fs-ink-2 { color: @fs_ink_2; }
.fs-summary-band { margin: 8px 12px 0; border: 1px solid @fs_line; border-radius: 4px; font-size: 12px; }
.fs-summary-heading { padding: 8px 12px; font-size: 12px; }
.fs-summary list { background: @fs_bg; }
.fs-summary-row { min-height: 43px; padding: 0 12px; border: 0; border-top: 1px solid @fs_line_soft; border-radius: 0; }
.fs-summary-row:hover { background: @fs_hover; }
.fs-summary-row:focus { box-shadow: inset 0 1px @fs_sel, inset 0 -1px @fs_sel; }
.fs-summary-row .fs-data { font-size: 12px; }
.fs-summary-empty { padding: 12px 16px; }
.fs-summary-foot { padding: 8px 12px; border-top: 1px solid @fs_line; }
.fs-summary-primary { border-color: @fs_ink_2; color: @fs_ink; }
)CSS"
#if FILESCOPE_HAVE_GTKSOURCEVIEW
                    R"CSS(
.fs-change-diff.fs-source-preview { font-family: "Ubuntu Mono", monospace; font-size: 13px; }
.fs-change-diff.fs-source-preview text { background: @fs_bg_2; }
)CSS"
#endif
    ;

struct Palette {
    static constexpr double kBgR = 16.0 / 255.0;
    static constexpr double kBgG = 21.0 / 255.0;
    static constexpr double kBgB = 28.0 / 255.0;
    static constexpr double kLineR = 38.0 / 255.0;
    static constexpr double kLineG = 50.0 / 255.0;
    static constexpr double kLineB = 65.0 / 255.0;
    static constexpr double kDimR = 138.0 / 255.0;
    static constexpr double kDimG = 148.0 / 255.0;
    static constexpr double kDimB = 163.0 / 255.0;
    static constexpr double kInkR = 230.0 / 255.0;
    static constexpr double kInkG = 233.0 / 255.0;
    static constexpr double kInkB = 238.0 / 255.0;
    static constexpr double kUpR = 240.0 / 255.0;
    static constexpr double kUpG = 82.0 / 255.0;
    static constexpr double kUpB = 90.0 / 255.0;
    static constexpr double kDownR = 77.0 / 255.0;
    static constexpr double kDownG = 155.0 / 255.0;
    static constexpr double kDownB = 1.0;
    static constexpr double kMidR = 95.0 / 255.0;
    static constexpr double kMidG = 106.0 / 255.0;
    static constexpr double kMidB = 122.0 / 255.0;
};

std::string basename(const std::string &path) {
    if (path == "/") {
        return "/";
    }
    const std::size_t end = path.find_last_not_of('/');
    const std::size_t slash = path.find_last_of('/', end);
    return path.substr(slash == std::string::npos ? 0 : slash + 1, end - slash);
}

} // namespace

namespace presentation {

std::string display_path(const std::string &path) { return Glib::filename_display_name(path); }

std::string format_bytes(std::uint64_t bytes) {
    static constexpr std::array<const char *, 4> kUnits{"B", "KB", "MB", "GB"};
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1000.0 && unit + 1 < kUnits.size()) {
        value /= 1000.0;
        ++unit;
    }
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(unit == 0 ? 0 : 1) << value << ' ' << kUnits[unit];
    return stream.str();
}

std::string format_signed_delta(std::int64_t delta) {
    if (delta == 0) {
        return "—";
    }
    const std::uint64_t magnitude = delta < 0 ? static_cast<std::uint64_t>(-(delta + 1)) + 1U
                                              : static_cast<std::uint64_t>(delta);
    return std::string(delta > 0 ? "▲ +" : "▼ −") + format_bytes(magnitude);
}

std::string format_delta(const core::Event &event) {
    if (event.kind == core::EventKind::CREATE || event.kind == core::EventKind::MOVED_IN) {
        return "● 신규";
    }
    if (event.kind == core::EventKind::DELETE || event.kind == core::EventKind::MOVED_OUT) {
        return "✕ 삭제";
    }
    if (event.kind == core::EventKind::RENAME || event.kind == core::EventKind::MOVE) {
        return "—";
    }
    if (event.kind == core::EventKind::ATTRIB) {
        return "—";
    }
    return format_signed_delta(event.size_delta.value_or(0));
}

std::string event_label(core::EventKind kind) {
    switch (kind) {
    case core::EventKind::CREATE:
    case core::EventKind::MOVED_IN:
        return "● CREATE";
    case core::EventKind::DELETE:
    case core::EventKind::MOVED_OUT:
    case core::EventKind::DELETE_SELF:
        return "✕ DELETE";
    case core::EventKind::MODIFY:
    case core::EventKind::CLOSE_WRITE:
        return "▲ MODIFY";
    case core::EventKind::RENAME:
    case core::EventKind::MOVE:
    case core::EventKind::MOVE_SELF:
        return "→ MOVE";
    case core::EventKind::ATTRIB:
        return "◦ ATTRIB";
    case core::EventKind::OVERFLOW:
    case core::EventKind::RESYNC_DONE:
    case core::EventKind::UNMOUNT:
        return "◦ STATUS";
    }
    return "◦ STATUS";
}

std::string format_time(std::int64_t observed_at_us, bool milliseconds) {
    const std::time_t seconds = static_cast<std::time_t>(observed_at_us / G_USEC_PER_SEC);
    std::tm local{};
    localtime_r(&seconds, &local);
    std::ostringstream stream;
    stream << std::put_time(&local, "%H:%M:%S");
    if (milliseconds) {
        stream << '.' << std::setw(3) << std::setfill('0')
               << (observed_at_us % G_USEC_PER_SEC) / 1000;
    }
    return stream.str();
}

} // namespace presentation

namespace {

using namespace presentation;

class CandleChart final : public Gtk::DrawingArea {
  public:
    explicit CandleChart(dash::Dash &dash) : dash_(dash) {
        set_can_focus(true);
        set_hexpand(true);
        set_vexpand(true);
        set_size_request(-1, 170);
        set_tooltip_text("감시 폴더 총용량 1분봉 차트");
        get_accessible()->set_name("감시 폴더 총용량 1분봉 차트");
        add_events(Gdk::KEY_PRESS_MASK);
    }

  protected:
    bool on_key_press_event(GdkEventKey *event) override {
        const auto candles = dash_.candles(30);
        if (event->keyval == GDK_KEY_Escape) {
            clear_selection();
        } else if (event->keyval == GDK_KEY_Left || event->keyval == GDK_KEY_Right) {
            if (candles.empty()) {
                return true;
            }
            if (!selected_.has_value()) {
                selected_ = candles.size() - 1;
            } else if (event->keyval == GDK_KEY_Left && selected_.value() > 0) {
                --selected_.value();
            } else if (event->keyval == GDK_KEY_Right && selected_.value() + 1 < candles.size()) {
                ++selected_.value();
            }
            *selected_ = std::min(*selected_, candles.size() - 1);
            const auto &candle = candles[selected_.value()];
            std::ostringstream description;
            description << format_time(candle.minute_start_us, false) << ", 시 " << candle.open
                        << ", 고 " << candle.high << ", 저 " << candle.low << ", 종 "
                        << candle.close << ", 생성 " << candle.creates << ", 수정 "
                        << candle.modifies << ", 삭제 " << candle.deletes;
            get_accessible()->set_description(description.str());
            set_tooltip_text(description.str());
        } else {
            return Gtk::DrawingArea::on_key_press_event(event);
        }
        queue_draw();
        return true;
    }

    bool on_focus_out_event(GdkEventFocus *event) override {
        clear_selection();
        queue_draw();
        return Gtk::DrawingArea::on_focus_out_event(event);
    }

    void clear_selection() {
        selected_.reset();
        set_tooltip_text("감시 폴더 총용량 1분봉 차트");
        get_accessible()->set_description("");
    }

    bool on_draw(const Cairo::RefPtr<Cairo::Context> &context) override {
        const Gtk::Allocation allocation = get_allocation();
        const double width = static_cast<double>(allocation.get_width());
        const double height = static_cast<double>(allocation.get_height());
        constexpr double kLeft = 12.0;
        constexpr double kRight = 92.0;
        constexpr double kTop = 12.0;
        constexpr double kBottom = 22.0;
        const double plot_width = std::max(1.0, width - kLeft - kRight);
        const double usable_height = std::max(1.0, height - kTop - kBottom);
        const double price_height = usable_height * 0.7;
        const double volume_top = kTop + price_height + 8.0;
        const double volume_height = std::max(1.0, height - kBottom - volume_top);

        context->set_source_rgb(Palette::kBgR, Palette::kBgG, Palette::kBgB);
        context->paint();
        context->set_line_width(1.0);
        context->set_source_rgb(Palette::kLineR, Palette::kLineG, Palette::kLineB);
        for (int line = 0; line < 4; ++line) {
            const double y = kTop + price_height * static_cast<double>(line) / 3.0;
            context->move_to(kLeft, y);
            context->line_to(kLeft + plot_width, y);
        }
        context->move_to(kLeft, volume_top + volume_height);
        context->line_to(kLeft + plot_width, volume_top + volume_height);
        context->stroke();

        const auto candles = dash_.candles(30);
        if (candles.empty()) {
            context->set_source_rgb(Palette::kDimR, Palette::kDimG, Palette::kDimB);
            context->move_to(kLeft + 8.0, kTop + 12.0);
            create_pango_layout("이벤트가 오면 1분봉이 표시됩니다")->show_in_cairo_context(context);
            return true;
        }

        std::uint64_t minimum = UINT64_MAX;
        std::uint64_t maximum = 0;
        std::uint32_t max_volume = 1;
        for (const auto &candle : candles) {
            if (candle.level_known && candle.has_events) {
                minimum = std::min(minimum, candle.low);
                maximum = std::max(maximum, candle.high);
            }
            max_volume = std::max(max_volume, candle.creates + candle.modifies + candle.deletes);
        }
        if (minimum == UINT64_MAX) {
            minimum = 0;
        }
        const double slot = plot_width / 30.0;
        const double body_width = std::clamp(slot * 0.56, 3.0, 12.0);
        const std::size_t first = 30U - candles.size();
        const auto price_y = [&](std::uint64_t value) {
            const double offset =
                static_cast<double>(std::clamp(value, minimum, maximum) - minimum);
            const double range = static_cast<double>(maximum - minimum);
            return kTop + price_height * (range > 0.0 ? 1.0 - offset / range : 0.5);
        };

        for (std::size_t index = 0; index < candles.size(); ++index) {
            const auto &candle = candles[index];
            const double x = kLeft + (static_cast<double>(first + index) + 0.5) * slot;
            if (candle.level_known && candle.has_events) {
                if (candle.close > candle.open) {
                    context->set_source_rgb(Palette::kUpR, Palette::kUpG, Palette::kUpB);
                } else if (candle.close < candle.open) {
                    context->set_source_rgb(Palette::kDownR, Palette::kDownG, Palette::kDownB);
                } else {
                    context->set_source_rgb(Palette::kMidR, Palette::kMidG, Palette::kMidB);
                }
                context->set_line_width(1.5);
                context->move_to(x, price_y(candle.high));
                context->line_to(x, price_y(candle.low));
                context->stroke();
                const double open_y = price_y(candle.open);
                const double close_y = price_y(candle.close);
                context->rectangle(x - body_width / 2.0, std::min(open_y, close_y), body_width,
                                   std::max(1.5, std::abs(open_y - close_y)));
                context->fill();
            }

            const std::array<std::pair<std::uint32_t, std::array<double, 3>>, 3> volumes{{
                {candle.creates, {Palette::kUpR, Palette::kUpG, Palette::kUpB}},
                {candle.modifies, {Palette::kMidR, Palette::kMidG, Palette::kMidB}},
                {candle.deletes, {Palette::kDownR, Palette::kDownG, Palette::kDownB}},
            }};
            double bottom = volume_top + volume_height;
            for (const auto &volume : volumes) {
                if (volume.first == 0) {
                    continue;
                }
                const double segment =
                    std::max(1.0, volume_height * static_cast<double>(volume.first) /
                                          static_cast<double>(max_volume) -
                                      2.0);
                bottom -= segment;
                context->set_source_rgba(volume.second[0], volume.second[1], volume.second[2],
                                         0.85);
                context->rectangle(x - body_width / 2.0, bottom, body_width, segment);
                context->fill();
                bottom -= 2.0;
            }

            if (selected_.has_value() && selected_.value() == index) {
                context->set_source_rgb(Palette::kInkR, Palette::kInkG, Palette::kInkB);
                const std::vector<double> dash{3.0, 3.0};
                context->set_dash(dash, 0.0);
                context->set_line_width(1.0);
                context->move_to(x, kTop);
                context->line_to(x, volume_top + volume_height);
                context->stroke();
                context->unset_dash();
            }
        }

        context->set_source_rgb(Palette::kDimR, Palette::kDimG, Palette::kDimB);
        context->select_font_face("monospace", Cairo::FONT_SLANT_NORMAL, Cairo::FONT_WEIGHT_NORMAL);
        context->set_font_size(11.0);
        const auto axis_label = [](std::uint64_t bytes) {
            constexpr std::uint64_t kKB = 1024;
            constexpr std::uint64_t kMB = kKB * kKB;
            std::ostringstream label;
            label << std::fixed;
            if (bytes >= kMB) {
                label << std::setprecision(3) << static_cast<double>(bytes) / kMB << " MB";
            } else if (bytes >= kKB) {
                label << std::setprecision(1) << static_cast<double>(bytes) / kKB << " KB";
            } else {
                label << bytes << " B";
            }
            return label.str();
        };
        const auto &last = candles.back();
        const double current_y = price_y(last.close);
        constexpr double kLabelHeight = 18.0;
        for (int line = 0; line < 4; ++line) {
            const double y = kTop + price_height * static_cast<double>(line) / 3.0;
            if ((last.level_known && std::abs(y - current_y) < kLabelHeight) ||
                (maximum == minimum && line != 0)) {
                continue;
            }
            const auto step = static_cast<unsigned>(line);
            const auto range = maximum - minimum;
            const auto value = maximum - (range / 3U * step + range % 3U * step / 3U);
            context->move_to(kLeft + plot_width + 8.0, y + 4.0);
            context->show_text(axis_label(value));
        }
        if (last.level_known) {
            context->set_source_rgb(Palette::kInkR, Palette::kInkG, Palette::kInkB);
            context->move_to(kLeft, current_y);
            context->line_to(kLeft + plot_width, current_y);
            context->stroke();
            context->rectangle(kLeft + plot_width + 2.0, current_y - kLabelHeight / 2.0,
                               kRight - 4.0, kLabelHeight);
            context->fill();
            context->set_source_rgb(Palette::kBgR, Palette::kBgG, Palette::kBgB);
            context->move_to(kLeft + plot_width + 8.0, current_y + 4.0);
            context->show_text(axis_label(last.close));
        }
        return true;
    }

  private:
    dash::Dash &dash_;
    std::optional<std::size_t> selected_;
};

class FileColumns final : public Gtk::TreeModel::ColumnRecord {
  public:
    FileColumns() {
        add(name);
        add(path);
        add(size);
        add(delta);
        add(event);
        add(modified);
        add(mode);
        add(is_dir);
        add(deleted);
        add(tick_direction);
        add(tick_start);
        add(git);
        add(git_description);
    }
    Gtk::TreeModelColumn<Glib::ustring> name;
    Gtk::TreeModelColumn<std::string> path;
    Gtk::TreeModelColumn<Glib::ustring> size;
    Gtk::TreeModelColumn<Glib::ustring> delta;
    Gtk::TreeModelColumn<Glib::ustring> event;
    Gtk::TreeModelColumn<Glib::ustring> modified;
    Gtk::TreeModelColumn<Glib::ustring> mode;
    Gtk::TreeModelColumn<Glib::ustring> git, git_description;
    Gtk::TreeModelColumn<bool> is_dir;
    Gtk::TreeModelColumn<bool> deleted;
    Gtk::TreeModelColumn<int> tick_direction;
    Gtk::TreeModelColumn<std::int64_t> tick_start;
};

class LogColumns final : public Gtk::TreeModel::ColumnRecord {
  public:
    LogColumns() {
        add(time);
        add(event);
        add(path);
        add(value);
        add(tick_start);
        add(raw_path);
        add(sequence);
    }
    Gtk::TreeModelColumn<Glib::ustring> time;
    Gtk::TreeModelColumn<Glib::ustring> event;
    Gtk::TreeModelColumn<Glib::ustring> path;
    Gtk::TreeModelColumn<Glib::ustring> value;
    Gtk::TreeModelColumn<std::int64_t> tick_start;
    Gtk::TreeModelColumn<std::string> raw_path;
    Gtk::TreeModelColumn<std::uint64_t> sequence;
};

enum class LogFilter : std::uint8_t { ALL, CREATE_DELETE, MODIFY, MOVE, ATTRIB };

bool event_in_folder(const core::Event &event, const std::string &folder) {
    return (!event.path.empty() && core::is_ancestor(folder, event.path)) ||
           (!event.old_path.empty() && core::is_ancestor(folder, event.old_path));
}

void count_event(std::array<int, 5> &counts, core::EventKind kind, int change) {
    switch (kind) {
    case core::EventKind::CREATE:
        counts[0] += change;
        break;
    case core::EventKind::MODIFY:
        counts[1] += change;
        break;
    case core::EventKind::DELETE:
        counts[2] += change;
        break;
    case core::EventKind::RENAME:
    case core::EventKind::MOVE:
    case core::EventKind::MOVED_IN:
    case core::EventKind::MOVED_OUT:
        counts[3] += change;
        break;
    case core::EventKind::ATTRIB:
        counts[4] += change;
        break;
    default:
        break;
    }
}

bool matches_filter(core::EventKind kind, LogFilter filter) {
    if (filter == LogFilter::ALL) {
        return true;
    }
    if (filter == LogFilter::CREATE_DELETE) {
        return kind == core::EventKind::CREATE || kind == core::EventKind::DELETE ||
               kind == core::EventKind::MOVED_IN || kind == core::EventKind::MOVED_OUT;
    }
    if (filter == LogFilter::MODIFY) {
        return kind == core::EventKind::MODIFY || kind == core::EventKind::CLOSE_WRITE;
    }
    if (filter == LogFilter::MOVE) {
        return kind == core::EventKind::MOVE || kind == core::EventKind::RENAME ||
               kind == core::EventKind::MOVE_SELF;
    }
    return kind == core::EventKind::ATTRIB;
}

} // namespace

class MainWindow::Impl : public sigc::trackable {
  public:
    struct Tab {
        explicit Tab(const std::string &initial) : history(initial) {}
        nav::History history;
        std::optional<nav::History> pending_history;
        Glib::RefPtr<Gio::Cancellable> cancellable;
        Glib::RefPtr<Gtk::ListStore> model;
        std::unordered_map<std::string, Gtk::TreeModel::iterator> rows;
        std::optional<std::string> pending_selection;
        core::EventPtr pending_change;
        Gtk::TreeView *tree = nullptr;
        Gtk::TreeViewColumn *git_column = nullptr;
        Gtk::Label *git_heading = nullptr;
        Gtk::EventBox *empty_area = nullptr;
        std::unique_ptr<Gtk::Menu> menu;
        std::unique_ptr<Gtk::Menu> blank_menu;
        Gtk::MenuItem *row_paste = nullptr;
        Gtk::MenuItem *blank_paste = nullptr;
        Gtk::MenuItem *watch_action = nullptr;
        Gtk::MenuItem *checkpoint_action = nullptr;
        Gtk::MenuItem *snapshot_action = nullptr;
        Gtk::MenuItem *blank_checkpoint_action = nullptr;
#if FILESCOPE_HAVE_VTE
        Gtk::MenuItem *terminal_action = nullptr;
#endif
        Gtk::MenuItem *git_log_action = nullptr;
        Gtk::Menu *row_editors = nullptr;
        Gtk::Menu *blank_editors = nullptr;
        sigc::connection selection_changed;
        sigc::connection scroll_restore;
        Gtk::Stack *state = nullptr;
        Gtk::Label *error_label = nullptr;
        std::uint64_t generation = 0;
        bool show_hidden = false;
    };

    Impl(MainWindow &window, const Glib::RefPtr<Gtk::Application> &application)
        : window_(window), application_(application), dash_(60) {
        install_style();
        git_ = std::make_unique<GitView>(
            window_, [this](const auto &message) { show_toast(message); },
            [this] { refresh_git(); });
        build_window();
        connect_models();
        open_history();
        open_index();
        load_trash_policy();
        start_trash_cleanup_timer();
        refresh_trash();
        load_bookmarks();
        create_tab(nav::home());
        auto watcher_result = mon::Watcher::create();
        if (watcher_result.ok()) {
            watcher_ = std::move(watcher_result).value();
            watcher_events_ =
                watcher_->signal_events().connect(sigc::mem_fun(*this, &Impl::on_events));
            watcher_state_ =
                watcher_->signal_state().connect(sigc::mem_fun(*this, &Impl::on_watch_state));
            const auto root = watcher_->add_root(nav::home(), mon::WatchMode::RECURSIVE);
            if (!root.ok()) {
                show_band("⚠ 감시를 시작할 수 없습니다", false);
                watch_start_failed_ = true;
            }
        } else {
            show_band("⚠ 감시 기능을 사용할 수 없습니다", false);
            watch_start_failed_ = true;
        }
        tray_ = std::make_unique<Tray>(sigc::mem_fun(*this, &Impl::on_tray_action), [this] {
            if (held_for_tray_) {
                window_.present();
            }
        });
        update_tray();
        update_metrics();
        metrics_timer_ = Glib::signal_timeout().connect_seconds(
            [this] {
                update_metrics();
                if (job_pulse_) {
                    job_progress_->pulse();
                }
                chart_->queue_draw();
                for (auto *chart : detached_charts_) {
                    chart->queue_draw();
                }
                return true;
            },
            1);
    }

    ~Impl() { shutdown(); }

    void shutdown() {
        if (shutdown_) {
            return;
        }
        shutdown_ = true;
#if FILESCOPE_HAVE_VTE
        terminal_->shutdown();
#endif
        close_quick_look(false);
        root_->set_sensitive(false);
        tick_timer_.disconnect();
        metrics_timer_.disconnect();
        toast_timer_.disconnect();
        trash_cleanup_timer_.disconnect();
        search_timer_.disconnect();
        cancel_index_search();
        if (completion_cancel_) {
            completion_cancel_->cancel();
        }
        stop_list_monitor();
        for (auto &tab : tabs_) {
            tab->scroll_restore.disconnect();
            if (tab->cancellable) {
                tab->cancellable->cancel();
            }
        }
        tree_cancel_->cancel();
        if (trash_cancel_) {
            trash_cancel_->cancel();
        }
        if (trash_restore_check_) {
            trash_restore_check_->cancel();
        }
        watcher_events_.disconnect();
        watcher_state_.disconnect();
        watcher_.reset();
        git_->stop();
        queue_.shutdown();
        searcher_.reset();
        disk_view_->close();
        if (disk_free_cancel_) {
            disk_free_cancel_->cancel();
        }
        disk_analyzer_.reset();
        duplicate_finder_.reset();
        index_.reset();
        panel_->shutdown();
        if (history_) {
            history_->shutdown();
        }
        summary_.reset();
        tray_.reset();
        release_tray_hold();
        save_window_state();
        for (auto &chart_window : chart_windows_) {
            chart_window->hide();
        }
        chart_windows_.clear();
    }

  private:
    void install_style() {
        const auto provider = Gtk::CssProvider::create();
        provider->load_from_data(kCss);
        Gtk::StyleContext::add_provider_for_screen(Gdk::Screen::get_default(), provider,
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }

    static void add_class(Gtk::Widget &widget, const std::string &name) {
        widget.get_style_context()->add_class(name);
    }

    static void set_accessible(Gtk::Widget &widget, const Glib::ustring &name) {
        widget.get_accessible()->set_name(name);
    }

    void build_window() {
        window_.set_title("FileScope");
        int width = kWindowWidth;
        int height = kWindowHeight;
        bool panel_visible = true;
        try {
            Glib::KeyFile config;
            config.load_from_file(window_config_path());
            width = config.get_integer("Window", "width");
            height = config.get_integer("Window", "height");
            if (config.get_boolean("Window", "maximized")) {
                window_.maximize();
            }
            if (config.has_key("Window", "change-panel")) {
                panel_visible = config.get_boolean("Window", "change-panel");
            }
        } catch (const Glib::Error &error) {
            g_debug("FileScope window configuration unavailable: %s", error.what().c_str());
        }
        window_.set_default_size(std::clamp(width, 1024, 8192), std::clamp(height, 640, 8192));
        window_.set_size_request(1024, 640);
        window_.add_events(Gdk::KEY_PRESS_MASK);
        window_.signal_key_press_event().connect(sigc::mem_fun(*this, &Impl::on_key), false);
        window_.signal_show().connect([this] {
            if (!window_.get_application()) {
                application_->add_window(window_);
            }
            release_tray_hold();
        });
        window_.signal_delete_event().connect([this](GdkEventAny *) {
            if (tray_ && tray_->connected()) {
                if (!held_for_tray_) {
                    application_->hold();
                    held_for_tray_ = true;
                }
                save_window_state();
                window_.hide();
                return true;
            }
            shutdown();
            return false;
        });

        root_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        add_class(*root_, "fs-root");
        auto *overlay = Gtk::make_managed<Gtk::Overlay>();
        overlay->add(*root_);
        window_.add(*overlay);
        toast_ = Gtk::make_managed<Gtk::Revealer>();
        toast_->set_halign(Gtk::ALIGN_END);
        toast_->set_valign(Gtk::ALIGN_END);
        toast_->set_margin_end(12);
        toast_->set_margin_bottom(kToastBottomMargin);
        toast_label_ = Gtk::make_managed<Gtk::Label>();
        add_class(*toast_label_, "fs-toast");
        auto *toast_row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        toast_row->pack_start(*toast_label_);
        toast_action_ = Gtk::make_managed<Gtk::Button>("폴더 열기");
        toast_action_->set_no_show_all(true);
        toast_action_->signal_clicked().connect([this] {
            if (toast_trash_) {
                open_trash();
                toast_->set_reveal_child(false);
            } else if (!toast_folder_.empty()) {
                navigate(toast_folder_, true);
                toast_->set_reveal_child(false);
            }
        });
        toast_row->pack_end(*toast_action_, false, false);
        toast_->add(*toast_row);
        overlay->add_overlay(*toast_);
        overlay->set_overlay_pass_through(*toast_, true);

        header_ = Gtk::make_managed<Gtk::HeaderBar>();
        header_->set_show_close_button(true);
        header_->set_title("FileScope");
        window_.set_titlebar(*header_);
        back_ = make_header_button("‹", "뒤로");
        forward_ = make_header_button("›", "앞으로");
        up_ = make_header_button("↑", "상위 폴더");
        header_->pack_start(*back_);
        header_->pack_start(*forward_);
        header_->pack_start(*up_);
        back_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::go_back));
        forward_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::go_forward));
        up_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::go_up));

        breadcrumb_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        auto *breadcrumb_view = Gtk::make_managed<Gtk::ScrolledWindow>();
        breadcrumb_view->set_policy(Gtk::POLICY_EXTERNAL, Gtk::POLICY_NEVER);
        breadcrumb_view->set_propagate_natural_width(true);
        breadcrumb_view->add(*breadcrumb_);
        set_accessible(*breadcrumb_view, "현재 경로");
        auto *location = Gtk::make_managed<Gtk::Stack>();
        location_ = location;
        location_->set_homogeneous(false);
        location_->add(*breadcrumb_view, "crumbs");
        location_->add(*Gtk::make_managed<Gtk::Label>("휴지통"), "trash");
        address_ = Gtk::make_managed<Gtk::Entry>();
        add_class(*address_, "fs-data");
        add_class(*address_, "fs-path-entry");
        location_->add(*address_, "address");
        auto *header_location = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        header_location->pack_start(*location_, true, true);
        git_->build_header(*header_location);
        auto *create = Gtk::make_managed<Gtk::MenuButton>();
        auto *create_menu = Gtk::make_managed<Gtk::Menu>();
        add_class(*create_menu, "fs-file-menu");
        append_create_actions(*create_menu);
        auto &checkpoint = append_menu_action(*create_menu, "체크포인트 만들기…", [this] {
            if (auto *tab = current_tab()) {
                create_checkpoint(selected_folder(*tab).value_or(tab->history.current()));
            }
        });
        auto &snapshot = append_menu_action(*create_menu, "스냅샷 만들기…", [this] {
            if (auto *tab = current_tab()) {
                create_snapshot(selected_folder(*tab).value_or(tab->history.current()));
            }
        });
        create_menu->signal_map().connect([this, &checkpoint, &snapshot] {
            snapshot.set_sensitive(history_ && history_->state() != his::State::DISABLED &&
                                   center_->get_visible_child_name() == "folders" && current_tab());
            if (auto *tab = current_tab()) {
                checkpoint.set_sensitive(
                    watched_root(selected_folder(*tab).value_or(tab->history.current()))
                        .has_value());
            } else {
                checkpoint.set_sensitive(false);
            }
        });
        checkpoint.set_tooltip_text("감시 중인 폴더에서만 만들 수 있습니다");
        create_menu->show_all();
        create->set_popup(*create_menu);
        create->set_image_from_icon_name("list-add-symbolic");
        create->set_valign(Gtk::ALIGN_CENTER);
        add_class(*create, "fs-create");
        create->set_tooltip_text("새로 만들기");
        set_accessible(*create, "새로 만들기");
        header_location->pack_start(*create, false, false);
        header_->set_custom_title(*header_location);
        breadcrumb_scroll_ = breadcrumb_view->get_hadjustment();
        breadcrumb_scroll_->signal_changed().connect(
            sigc::mem_fun(*this, &Impl::show_breadcrumb_end));
        search_ = Gtk::make_managed<Gtk::SearchEntry>();
        completion_ = Gtk::EntryCompletion::create();
        completion_model_ = Gtk::ListStore::create(completion_columns_);
        completion_->set_model(completion_model_);
        completion_->set_text_column(completion_columns_.path);
        completion_->set_match_func(
            [](const Glib::ustring &, const Gtk::TreeModel::const_iterator &) { return true; });
        completion_->signal_match_selected().connect(
            [this](const Gtk::TreeModel::iterator &row) {
                const std::string path = (*row)[completion_columns_.raw];
                navigate(path, true);
                return true;
            },
            false);
        address_->set_completion(completion_);
        address_->signal_changed().connect(sigc::mem_fun(*this, &Impl::complete_address));
        set_accessible(*address_, "주소 입력 및 폴더 자동완성");
        address_->signal_activate().connect([this] {
            const std::string input = address_->get_text();
            close_address();
            if (!input.empty()) {
                navigate(input, true);
            }
        });
        search_->set_placeholder_text("이 폴더에서 검색");
        search_->set_size_request(220, 30);
        set_accessible(*search_, "이 폴더에서 검색");
        search_->signal_changed().connect(sigc::mem_fun(*this, &Impl::schedule_search));
        search_->signal_stop_search().connect([this] { leave_results(true); });
        auto *search_box = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        search_box->pack_start(*search_, false, false);
        search_conditions_button_ = Gtk::make_managed<Gtk::ToggleButton>();
        auto *filter_icon = Gtk::make_managed<Gtk::Image>();
        const auto theme = Gtk::IconTheme::get_default();
        filter_icon->set_from_icon_name(theme && theme->has_icon("view-filter-symbolic")
                                            ? "view-filter-symbolic"
                                            : "preferences-system-symbolic",
                                        Gtk::ICON_SIZE_BUTTON);
        search_conditions_button_->set_image(*filter_icon);
        search_conditions_button_->set_size_request(30, 30);
        add_class(*search_conditions_button_, "fs-search-filter");
        set_accessible(*search_conditions_button_, "검색 조건");
        search_conditions_button_->set_tooltip_text("검색 조건 (Ctrl+Shift+F)");
        search_condition_click_ = search_conditions_button_->signal_clicked().connect(
            sigc::mem_fun(*this, &Impl::toggle_search_conditions));
        search_box->pack_start(*search_conditions_button_, false, false);
        search_condition_count_ = Gtk::make_managed<Gtk::Label>();
        add_class(*search_condition_count_, "fs-data");
        search_condition_count_->set_no_show_all(true);
        search_box->pack_start(*search_condition_count_, false, false);
        header_->pack_end(*search_box);

        metrics_ = Gtk::make_managed<Gtk::Label>();
        add_class(*metrics_, "fs-data");
        header_->pack_end(*metrics_);
        panel_toggle_ = Gtk::make_managed<Gtk::ToggleButton>();
        auto *panel_icon = Gtk::make_managed<Gtk::Image>();
        panel_icon->set_from_icon_name("sidebar-show-symbolic", Gtk::ICON_SIZE_BUTTON);
        panel_toggle_->set_image(*panel_icon);
        panel_toggle_->set_tooltip_text("변경 내용 패널");
        set_accessible(*panel_toggle_, "변경 내용 패널");
        panel_toggle_->set_active(panel_visible);
        header_->pack_end(*panel_toggle_);
        auto *main_menu_button = Gtk::make_managed<Gtk::MenuButton>();
        main_menu_button->set_image_from_icon_name("open-menu-symbolic");
        set_accessible(*main_menu_button, "메인 메뉴");
        auto *main_menu = Gtk::make_managed<Gtk::Menu>();
        add_class(*main_menu, "fs-file-menu");
        append_menu_action(*main_menu, "디스크 사용량", sigc::mem_fun(*this, &Impl::open_disk));
        append_menu_action(*main_menu, "정리 규칙 실행…", sigc::mem_fun(*this, &Impl::organize));
        main_menu->show_all();
        main_menu_button->set_popup(*main_menu);
        header_->pack_end(*main_menu_button);

        content_ = Gtk::make_managed<Gtk::Paned>(Gtk::ORIENTATION_HORIZONTAL);
        root_->pack_start(*content_, true, true);
        build_sidebar();
        build_main_area();
        panel_->set_enabled(panel_visible);
        panel_toggle_->signal_toggled().connect(
            [this] { panel_->set_enabled(panel_toggle_->get_active()); });
        build_bottom();
        build_status();
    }

    void save_window_state() {
        if (!window_.get_realized()) {
            return;
        }
        int width = 0;
        int height = 0;
        window_.get_size(width, height);
        const auto path = window_config_path();
        if (g_mkdir_with_parents(Glib::path_get_dirname(path).c_str(), 0700) != 0) {
            g_warning("FileScope could not create the configuration directory");
            return;
        }
        try {
            Glib::KeyFile config;
            config.set_integer("Window", "width", width);
            config.set_integer("Window", "height", height);
            config.set_boolean("Window", "maximized", window_.is_maximized());
            config.set_boolean("Window", "change-panel", panel_toggle_->get_active());
            Glib::file_set_contents(path, config.to_data());
        } catch (const Glib::Error &error) {
            g_warning("FileScope could not save window state: %s", error.what().c_str());
        }
    }

    // Both arguments are UI text: the visible symbol and its spoken name.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    Gtk::Button *make_header_button(const Glib::ustring &label, const Glib::ustring &name) {
        auto *button = Gtk::make_managed<Gtk::Button>(label);
        button->set_size_request(30, 30);
        set_accessible(*button, name);
        return button;
    }

    void build_sidebar() {
        sidebar_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        sidebar_->set_size_request(240, -1);
        add_class(*sidebar_, "fs-sidebar");
        auto *favorite_title = Gtk::make_managed<Gtk::Label>("즐겨찾기");
        favorite_title->set_xalign(0.0F);
        add_class(*favorite_title, "fs-sidebar-title");
        sidebar_->pack_start(*favorite_title, false, false);
        bookmarks_box_ = Gtk::make_managed<Gtk::ListBox>();
        bookmarks_box_->set_selection_mode(Gtk::SELECTION_NONE);
        bookmarks_box_->signal_row_activated().connect(
            sigc::mem_fun(*this, &Impl::activate_bookmark));
        sidebar_->pack_start(*bookmarks_box_, false, false);
        auto *system_title = Gtk::make_managed<Gtk::Label>("폴더");
        system_title->set_xalign(0.0F);
        add_class(*system_title, "fs-sidebar-title");
        sidebar_->pack_start(*system_title, false, false);
        tree_model_ = Gtk::TreeStore::create(tree_columns_);
        tree_cancel_ = Gio::Cancellable::create();
        auto *tree = Gtk::make_managed<Gtk::TreeView>(tree_model_);
        folder_tree_ = tree;
        tree->set_headers_visible(false);
        tree->set_enable_search(false);
        tree->append_column("폴더", tree_columns_.name);
        const auto status = tree->append_column("색인 상태", tree_columns_.index_status) - 1;
        auto *renderer =
            static_cast<Gtk::CellRendererText *>(tree->get_column(status)->get_first_cell());
        renderer->property_family() = "monospace";
        renderer->property_size_points() = 11;
        Gdk::RGBA dim;
        if (tree->get_style_context()->lookup_color("fs_dim", dim)) {
            renderer->property_foreground_rgba() = dim;
        }
        tree->get_column(status)->set_visible(false);
        tree->set_tooltip_column(tree_columns_.index_details.index());
        tree->signal_cursor_changed().connect(sigc::mem_fun(*this, &Impl::describe_index_row));
        tree->signal_button_press_event().connect(
            [this, tree](GdkEventButton *event) {
                Gtk::TreeModel::Path path;
                if (event->button != 3 ||
                    !tree->get_path_at_pos(static_cast<int>(event->x), static_cast<int>(event->y),
                                           path)) {
                    return false;
                }
                tree->set_cursor(path);
                return popup_index_menu(*tree, reinterpret_cast<GdkEvent *>(event));
            },
            false);
        tree->signal_popup_menu().connect(
            [this, tree] { return popup_index_menu(*tree, nullptr); });
        set_accessible(*tree, "폴더 트리");
        const auto home = tree_model_->append();
        append_folder(home, nav::home());
        (*home)[tree_columns_.name] = "⌂  홈";
        tree->signal_row_expanded().connect(sigc::mem_fun(*this, &Impl::expand_folder));
        tree->signal_row_activated().connect(
            [this](const Gtk::TreeModel::Path &path, Gtk::TreeViewColumn *) {
                const auto row = tree_model_->get_iter(path);
                if (row) {
                    const std::string folder = (*row)[tree_columns_.path];
                    if (!folder.empty()) {
                        navigate(folder, true);
                    }
                }
            });
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->add(*tree);
        sidebar_->pack_start(*scroll, true, true);
        auto *system = Gtk::make_managed<Gtk::Label>("시스템");
        system->set_xalign(0.0F);
        add_class(*system, "fs-sidebar-title");
        sidebar_->pack_start(*system, false, false);
        trash_button_ = Gtk::make_managed<Gtk::Button>("휴지통");
        trash_button_->set_relief(Gtk::RELIEF_NONE);
        trash_button_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::open_trash));
        sidebar_->pack_start(*trash_button_, false, false);
        auto *disk_button = Gtk::make_managed<Gtk::Button>("디스크 사용량");
        disk_button->set_relief(Gtk::RELIEF_NONE);
        disk_button->signal_clicked().connect(sigc::mem_fun(*this, &Impl::open_disk));
        sidebar_->pack_start(*disk_button, false, false);
        content_->add1(*sidebar_);
    }

    void append_folder(const Gtk::TreeModel::iterator &iter, const std::string &path) {
        (*iter)[tree_columns_.path] = path;
        (*iter)[tree_columns_.name] = display_path(basename(path));
        if (index_) {
            update_index_row(iter, index_->roots());
        }
        (*tree_model_->append(iter->children()))[tree_columns_.name] = "불러오는 중…";
    }

    void expand_folder(const Gtk::TreeModel::iterator &iter, const Gtk::TreeModel::Path &path) {
        if ((*iter)[tree_columns_.loaded]) {
            return;
        }
        const std::string folder = (*iter)[tree_columns_.path];
        if (folder.empty()) {
            return;
        }
        (*iter)[tree_columns_.loaded] = true;
        nav::list_dir_async(folder, false, true, tree_cancel_,
                            sigc::bind(sigc::mem_fun(*this, &Impl::finish_folder),
                                       Gtk::TreeRowReference(tree_model_, path)));
    }

    void finish_folder(core::Result<std::vector<core::Entry>> result,
                       const Gtk::TreeRowReference &reference) {
        if (shutdown_ || !reference.is_valid()) {
            return;
        }
        const auto iter = tree_model_->get_iter(reference.get_path());
        if (!result.ok()) {
            (*iter->children().begin())[tree_columns_.name] = "폴더를 열 수 없습니다";
            (*iter)[tree_columns_.loaded] = false;
            return;
        }
        const std::string parent = (*iter)[tree_columns_.path];
        for (const auto &entry : result.value()) {
            append_folder(tree_model_->append(iter->children()),
                          core::path_join(parent, entry.name));
        }
        tree_model_->erase(iter->children().begin());
    }

    static bool watch_active(const mon::WatchInfo &info) {
        return info.state == mon::WatchState::ACTIVE || info.state == mon::WatchState::DEGRADED;
    }

    void open_index() {
        const auto *unavailable = g_getenv("FILESCOPE_TEST_INDEX_NOT_SUPPORTED");
        auto opened = unavailable ? core::Result<std::unique_ptr<search::Index>>(core::Error{
                                        core::ErrorCode::NOT_SUPPORTED, "Index unavailable"})
                                  : search::Index::open({history_dir_, {}});
        if (opened.ok()) {
            index_ = std::move(opened).value();
            folder_tree_->get_column(1)->set_visible(true);
            index_->signal_root_changed().connect([this](const search::IndexedRoot &) {
                refresh_index_rows();
                update_index_banner();
            });
            refresh_index_rows();
        }
    }

    bool popup_index_menu(Gtk::TreeView &tree, GdkEvent *event) {
        const auto row = tree.get_selection()->get_selected();
        if (!index_ || !row) {
            return false;
        }
        const std::string path = (*row)[tree_columns_.path];
        if (path.empty()) {
            return false;
        }
        const auto indexed = index_->roots();
        const bool remove = std::any_of(indexed.begin(), indexed.end(),
                                        [&path](const auto &root) { return root.path == path; });
        const auto watched = watcher_ ? watcher_->list_roots() : std::vector<mon::WatchInfo>{};
        const bool can_add = std::any_of(watched.begin(), watched.end(), [&path](const auto &root) {
            return root.path == path && watch_active(root);
        });
        if (!index_menu_) {
            index_menu_ = std::make_unique<Gtk::Menu>();
            index_menu_->attach_to_widget(tree);
        }
        for (auto *child : index_menu_->get_children()) {
            index_menu_->remove(*child);
        }
        auto &item = append_menu_action(
            *index_menu_, remove ? "색인 끄기" : "이 폴더 색인하기", [this, path, remove] {
                const auto done = [this, remove](const core::Result<void> &result) {
                    if (!result.ok()) {
                        show_toast(result.error().message);
                    } else if (remove) {
                        show_toast("색인을 지웠습니다(파일은 그대로입니다)");
                    }
                    refresh_index_rows();
                    update_index_banner();
                };
                if (remove) {
                    index_->remove_root(path, done);
                } else {
                    index_->add_root(path, done);
                }
            });
        item.set_sensitive(remove || can_add);
        if (!item.get_sensitive()) {
            item.set_tooltip_text("감시 중인 폴더만 색인할 수 있습니다");
        }
        index_menu_->show_all();
        if (event) {
            index_menu_->popup_at_pointer(event);
        } else {
            index_menu_->popup_at_widget(&tree, Gdk::GRAVITY_CENTER, Gdk::GRAVITY_NORTH_WEST,
                                         nullptr);
            index_menu_->select_first(true);
        }
        return true;
    }

    void update_index_row(const Gtk::TreeModel::const_iterator &row,
                          const std::vector<search::IndexedRoot> &roots) {
        const std::string path = (*row)[tree_columns_.path];
        const auto found = std::find_if(roots.begin(), roots.end(),
                                        [&path](const auto &root) { return root.path == path; });
        Glib::ustring status, details;
        if (found != roots.end()) {
            using State = search::RootIndexState;
            switch (found->state) {
            case State::SCANNING:
                status = "색인 " + std::to_string(found->docs);
                break;
            case State::READY:
                break;
            case State::STALE:
                status = "색인 오래됨";
                break;
            case State::LIMITED:
                status = "색인 일부";
                break;
            }
            const auto last_scan = found->last_scan_us;
            details = (status.empty() ? Glib::ustring("색인 준비됨") : status) + " · 항목 " +
                      std::to_string(found->docs) + "개 · 마지막 색인 " +
                      (last_scan ? format_time(*last_scan, true) : "—") + " · 반영 대기 " +
                      std::to_string(found->pending) + "개";
        }
        if (Glib::ustring((*row)[tree_columns_.index_details]) != details) {
            (*row)[tree_columns_.index_status] = status;
            (*row)[tree_columns_.index_details] = details;
        }
    }

    void describe_index_row() {
        const auto row = folder_tree_->get_selection()->get_selected();
        const Glib::ustring details = row ? Glib::ustring((*row)[tree_columns_.index_details]) : "";
        folder_tree_->get_accessible()->set_description(details);
    }

    void refresh_index_rows() {
        const auto indexed = index_->roots();
        tree_model_->foreach_iter([this, &indexed](const Gtk::TreeModel::iterator &row) {
            update_index_row(row, indexed);
            return false;
        });
        describe_index_row();
    }

    void build_main_area() {
        auto *right = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        band_ = Gtk::make_managed<Gtk::Revealer>();
        band_box_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*band_box_, "fs-band");
        band_label_ = Gtk::make_managed<Gtk::Label>();
        band_label_->set_xalign(0.0F);
        band_box_->pack_start(*band_label_, true, true);
        watch_start_ = Gtk::make_managed<Gtk::Button>("감시 시작");
        watch_start_->set_no_show_all(true);
        watch_start_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::toggle_folder_watch));
        band_box_->pack_start(*watch_start_, false, false);
        stale_parent_ = Gtk::make_managed<Gtk::Button>("상위 폴더로 이동");
        stale_parent_->set_no_show_all(true);
        stale_parent_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::go_up));
        band_box_->pack_start(*stale_parent_, false, false);
        band_->add(*band_box_);
        right->pack_start(*band_, false, false);
        history_band_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*history_band_, "fs-band");
        add_class(*history_band_, "quiet");
        auto *history_label = Gtk::make_managed<Gtk::Label>(
            "⚠ 이력 꺼짐 · 파일 작업과 감시는 계속 사용할 수 있습니다");
        history_label->set_line_wrap(true);
        history_label->set_xalign(0.0F);
        auto *history_details = Gtk::make_managed<Gtk::Button>("자세히");
        set_accessible(*history_details, "이력 꺼짐 자세히");
        history_details->signal_clicked().connect([this] { panel_toggle_->set_active(true); });
        history_band_->pack_start(*history_label, true, true);
        history_band_->pack_end(*history_details, false, false);
        history_band_->set_no_show_all(true);
        right->pack_start(*history_band_, false, false);
        job_result_ = Gtk::make_managed<Gtk::Revealer>();
        auto *job_result_row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*job_result_row, "fs-band");
        add_class(*job_result_row, "quiet");
        job_result_label_ = Gtk::make_managed<Gtk::Label>();
        job_result_label_->set_xalign(0.0F);
        auto *dismiss_job_result = Gtk::make_managed<Gtk::Button>("확인");
        set_accessible(*dismiss_job_result, "작업 결과 닫기");
        dismiss_job_result->signal_clicked().connect(
            [this] { job_result_->set_reveal_child(false); });
        job_result_row->pack_start(*job_result_label_, true, true);
        job_result_row->pack_end(*dismiss_job_result, false, false);
        job_result_->add(*job_result_row);
        right->pack_start(*job_result_, false, false);
        trash_failure_ = Gtk::make_managed<Gtk::Revealer>();
        auto *failure_row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*failure_row, "fs-band");
        trash_failure_label_ = Gtk::make_managed<Gtk::Label>();
        trash_failure_label_->set_xalign(0.0F);
        trash_failure_label_->set_line_wrap(true);
        auto *delete_failed = Gtk::make_managed<Gtk::Button>("영구 삭제…");
        delete_failed->signal_clicked().connect([this] {
            const auto paths = failed_trash_paths_;
            if (confirm_permanent_delete(paths)) {
                clear_trash_failure();
            }
        });
        auto *dismiss_failure = Gtk::make_managed<Gtk::Button>("닫기");
        set_accessible(*dismiss_failure, "휴지통 이동 실패 닫기");
        dismiss_failure->signal_clicked().connect(sigc::mem_fun(*this, &Impl::clear_trash_failure));
        failure_row->pack_start(*trash_failure_label_, true, true);
        failure_row->pack_start(*delete_failed, false, false);
        failure_row->pack_start(*dismiss_failure, false, false);
        trash_failure_->add(*failure_row);
        right->pack_start(*trash_failure_, false, false);
        notebook_ = Gtk::make_managed<Gtk::Notebook>();
        notebook_->set_scrollable(true);
        notebook_->signal_switch_page().connect(sigc::mem_fun(*this, &Impl::switch_tab));
        auto *work = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        center_ = Gtk::make_managed<Gtk::Stack>();
        center_->set_homogeneous(false);
        folder_page_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        folder_page_->pack_start(*notebook_, true, true);
        center_->add(*folder_page_, "folders");
        build_results();
        build_trash();
        disk_view_ = Gtk::make_managed<DiskView>(
            *disk_analyzer_, *duplicate_finder_, [this] { leave_results(true); },
            sigc::mem_fun(*this, &Impl::open_disk_item),
            [this](const std::string &path) { navigate(path, true, true); },
            sigc::mem_fun(*this, &Impl::trash_paths));
        center_->add(*disk_view_, "disk");
        center_->property_visible_child_name().signal_changed().connect([this] {
            if (center_->get_visible_child_name() != "folders") {
                close_quick_look(false);
            }
        });
        work->pack_start(*center_, true, true);
        panel_ = Gtk::make_managed<ChangePanel>(
            queue_,
            [this](const std::string &message, bool success) {
                if (success) {
                    show_toast(message);
                } else {
                    show_band(message, false);
                }
            },
            [this](const std::string &path) {
                std::vector<core::EventPtr> events;
                const auto limit = std::min(kMaxLogRows, session_events_.size());
                for (std::size_t i = 0; i < limit; ++i) {
                    const auto &event = session_events_[i];
                    if ((path != event->path && core::is_ancestor(path, event->path)) ||
                        (!event->old_path.empty() && core::is_ancestor(path, event->old_path))) {
                        events.push_back(event);
                    }
                }
                return events;
            },
            sigc::mem_fun(*this, &Impl::watched_root),
            [this](const std::string &path) { git_->open_log(path); },
            sigc::mem_fun(*this, &Impl::refresh_trash));
        work->pack_end(*panel_, false, false);
        work->signal_size_allocate().connect([this](Gtk::Allocation &) {
            const int width = window_.get_allocated_width();
            int condition_width = 40;
            for (const auto *section : search_condition_ranges_->get_children()) {
                int minimum = 0, natural = 0;
                section->get_preferred_width(minimum, natural);
                condition_width += minimum;
            }
            const auto orientation =
                width < 1280 || center_->get_allocated_width() < condition_width
                    ? Gtk::ORIENTATION_VERTICAL
                    : Gtk::ORIENTATION_HORIZONTAL;
            if (search_condition_ranges_->get_orientation() != orientation) {
                search_condition_ranges_->set_orientation(orientation);
            }
            const int panel_width = width >= 1440 ? 440 : width >= 1280 ? 380 : 320;
            if (panel_->property_width_request().get_value() != panel_width) {
                panel_->set_size_request(panel_width, -1);
            }
        });
        right->pack_start(*work, true, true);
        content_->add2(*right);
    }

    Gtk::Entry *condition_entry(Gtk::Box &box, const Glib::ustring &name, int width,
                                const Glib::ustring &placeholder = {}) {
        auto *entry = Gtk::make_managed<Gtk::Entry>();
        entry->set_width_chars(1);
        entry->set_size_request(width, 26);
        entry->set_placeholder_text(placeholder);
        set_accessible(*entry, name);
        box.pack_start(*entry, false, false);
        return entry;
    }

    static void condition_label(Gtk::Label &label, Gtk::Widget &entry) {
        label.set_mnemonic_widget(entry);
    }

    Gtk::Entry *condition_date(Gtk::Box &box, const Glib::ustring &name) {
        auto *entry = condition_entry(box, name, 96, "YYYY-MM-DD");
        add_class(*entry, "fs-data");
        auto *button = Gtk::make_managed<Gtk::MenuButton>();
        button->set_image_from_icon_name("x-office-calendar-symbolic", Gtk::ICON_SIZE_MENU);
        button->set_size_request(22, 26);
        set_accessible(*button, "달력 열기");
        auto *popover = Gtk::make_managed<Gtk::Popover>(*button);
        auto *calendar = Gtk::make_managed<Gtk::Calendar>();
        calendar->signal_day_selected().connect([entry, calendar] {
            guint year = 0, month = 0, day = 0;
            calendar->get_date(year, month, day);
            std::ostringstream value;
            value << std::setfill('0') << std::setw(4) << year << '-' << std::setw(2) << month + 1
                  << '-' << std::setw(2) << day;
            entry->set_text(value.str());
        });
        calendar->signal_day_selected_double_click().connect([popover] { popover->popdown(); });
        popover->add(*calendar);
        calendar->show();
        button->set_popover(*popover);
        box.pack_start(*button, false, false);
        return entry;
    }

    void build_search_conditions(Gtk::Box &page) {
        search_conditions_ = Gtk::make_managed<Gtk::Revealer>();
        search_conditions_->set_no_show_all(true);
        search_conditions_->set_transition_type(Gtk::REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
        auto *rows = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        add_class(*rows, "fs-search-conditions");
        auto *first = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        first->set_size_request(-1, 38);
        auto *name = Gtk::make_managed<Gtk::Label>("이름 방식");
        first->pack_start(*name, false, false);
        auto *modes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        add_class(*modes, "linked");
        Gtk::RadioButton::Group group;
        const std::array<const char *, 3> names{"부분 일치", "glob", "정규식"};
        for (std::size_t i = 0; i < names.size(); ++i) {
            auto *mode = Gtk::make_managed<Gtk::RadioButton>(group, names[i]);
            mode->set_mode(false);
            set_accessible(*mode, Glib::ustring("이름 방식: ") + names[i]);
            modes->pack_start(*mode, false, false);
            search_modes_[i] = mode;
            mode->signal_toggled().connect([this, i, mode] {
                if (mode->get_active()) {
                    search_mode_ = static_cast<search::NameMode>(i);
                    schedule_search();
                }
            });
        }
        condition_label(*name, *search_modes_.front());
        first->pack_start(*modes, false, false);
        auto *content_label = Gtk::make_managed<Gtk::Label>("내용");
        content_label->set_margin_start(10);
        first->pack_start(*content_label, false, false);
        search_content_ = condition_entry(*first, "내용 포함 문자열", 200, "파일 안의 글자");
        condition_label(*content_label, *search_content_);
        rows->pack_start(*first, false, false);

        search_condition_ranges_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 16);
        auto *sizes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        sizes->set_size_request(-1, 38);
        auto *size_label = Gtk::make_managed<Gtk::Label>("크기");
        sizes->pack_start(*size_label, false, false);
        for (std::size_t i = 0; i < search_sizes_.size(); ++i) {
            auto *entry = condition_entry(*sizes, i == 0 ? "최소 크기" : "최대 크기", 72);
            entry->set_alignment(1);
            entry->set_input_purpose(Gtk::INPUT_PURPOSE_DIGITS);
            add_class(*entry, "fs-data");
            auto *unit = Gtk::make_managed<Gtk::ComboBoxText>();
            for (const auto *text : kSizeUnits) {
                unit->append(text);
            }
            unit->set_active(0);
            unit->set_size_request(56, 26);
            set_accessible(*unit, i == 0 ? "최소 크기 단위" : "최대 크기 단위");
            sizes->pack_start(*unit, false, false);
            search_sizes_[i] = entry;
            search_units_[i] = unit;
            unit->signal_changed().connect(sigc::mem_fun(*this, &Impl::schedule_search));
            if (i == 0) {
                sizes->pack_start(*Gtk::make_managed<Gtk::Label>("~"), false, false);
            }
        }
        condition_label(*size_label, *search_sizes_.front());
        search_condition_ranges_->pack_start(*sizes, false, false);

        auto *dates = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        dates->set_size_request(-1, 38);
        auto *date_label = Gtk::make_managed<Gtk::Label>("수정 날짜");
        dates->pack_start(*date_label, false, false);
        search_dates_[0] = condition_date(*dates, "수정 날짜 시작");
        condition_label(*date_label, *search_dates_[0]);
        dates->pack_start(*Gtk::make_managed<Gtk::Label>("~"), false, false);
        search_dates_[1] = condition_date(*dates, "수정 날짜 끝");
        search_conditions_clear_ = Gtk::make_managed<Gtk::Button>("조건 지우기");
        search_conditions_clear_->set_sensitive(false);
        search_conditions_clear_->set_size_request(-1, 26);
        search_conditions_clear_->signal_clicked().connect(
            sigc::mem_fun(*this, &Impl::clear_search_conditions));
        dates->pack_end(*search_conditions_clear_, false, false);
        search_condition_ranges_->pack_start(*dates, true, true);
        rows->pack_start(*search_condition_ranges_, false, false);
        search_name_hint_ =
            Gtk::make_managed<Gtk::Label>("이름을 입력해야 찾습니다. 이름을 모르면 glob *");
        search_name_hint_->set_xalign(0);
        search_name_hint_->set_no_show_all(true);
        rows->pack_start(*search_name_hint_, false, false);
        for (auto *entry : {search_content_, search_sizes_[0], search_sizes_[1], search_dates_[0],
                            search_dates_[1]}) {
            entry->signal_changed().connect(sigc::mem_fun(*this, &Impl::schedule_search));
        }
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_NEVER);
        scroll->add(*rows);
        search_conditions_->add(*scroll);
        scroll->show_all();
        page.pack_start(*search_conditions_, false, false);
    }

    void build_results() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        search_page_ = page;
        search_title_ = Gtk::make_managed<Gtk::Label>();
        search_title_->set_xalign(0);
        search_title_->set_ellipsize(Pango::ELLIPSIZE_END);
        add_class(*search_title_, "fs-empty-title");
        page->pack_start(*search_title_, false, false);
        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        search_bar_ = bar;
        add_class(*bar, "fs-band");
        add_class(*bar, "quiet");
        search_spinner_ = Gtk::make_managed<Gtk::Spinner>();
        search_spinner_->set_no_show_all(true);
        bar->pack_start(*search_spinner_, false, false);
        search_index_tag_ = Gtk::make_managed<Gtk::Label>("색인");
        add_class(*search_index_tag_, "fs-chip");
        add_class(*search_index_tag_, "fs-dim");
        search_index_tag_->set_size_request(-1, 22);
        search_index_tag_->set_no_show_all(true);
        bar->pack_start(*search_index_tag_, false, false);
        search_walk_ = Gtk::make_managed<Gtk::Button>("순회로 다시 검색");
        search_walk_->set_no_show_all(true);
        search_walk_->signal_clicked().connect([this] { run_search(true); });
        bar->pack_end(*search_walk_, false, false);
        search_status_ = Gtk::make_managed<Gtk::Label>();
        search_status_->set_xalign(0);
        search_status_->set_line_wrap(true);
        bar->pack_start(*search_status_, true, true);
        search_back_ = Gtk::make_managed<Gtk::Button>();
        search_back_->signal_clicked().connect([this] { leave_results(true); });
        bar->pack_end(*search_back_, false, false);
        search_retry_ = Gtk::make_managed<Gtk::Button>("다시 시도");
        search_retry_->set_no_show_all(true);
        search_retry_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::start_search));
        bar->pack_end(*search_retry_, false, false);
        search_details_ = Gtk::make_managed<Gtk::MenuButton>();
        search_details_->set_label("자세히");
        search_details_->set_no_show_all(true);
        auto *details = Gtk::make_managed<Gtk::Popover>(*search_details_);
        auto *explanation = Gtk::make_managed<Gtk::Label>(
            "4 MiB 초과, 텍스트가 아님(UTF-8 아님·NUL), 읽기 실패 파일은 내용을 보지 않았습니다");
        explanation->set_line_wrap(true);
        explanation->set_max_width_chars(48);
        details->add(*explanation);
        explanation->show();
        search_details_->set_popover(*details);
        bar->pack_end(*search_details_, false, false);
        page->pack_start(*bar, false, false);
        build_search_conditions(*page);

        auto *chip_scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        chip_scroll->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_NEVER);
        search_chips_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        search_chips_->get_accessible()->set_name("종류로 거르기");
        search_chips_->pack_start(*Gtk::make_managed<Gtk::Label>("종류"), false, false);
        search_clear_ = Gtk::make_managed<Gtk::Button>("거르기 해제");
        search_clear_->set_no_show_all(true);
        search_clear_->signal_clicked().connect([this] {
            for (const auto &[extension, chip] : search_extensions_) {
                chip.first->set_active(false);
            }
        });
        search_chips_->pack_end(*search_clear_, false, false);
        chip_scroll->add(*search_chips_);
        page->pack_start(*chip_scroll, false, false);

        search_model_ = Gtk::ListStore::create(result_columns_);
        search_filter_ = Gtk::TreeModelFilter::create(search_model_);
        search_filter_->set_visible_func([this](const Gtk::TreeModel::const_iterator &row) {
            const Glib::ustring extension = (*row)[result_columns_.extension];
            const auto chip = search_extensions_.find(extension);
            return !search_clear_->get_visible() ||
                   (chip != search_extensions_.end() && chip->second.first->get_active());
        });
        results_tree_ = Gtk::make_managed<Gtk::TreeView>(search_filter_);
        set_accessible(*results_tree_, "검색 결과");
        results_tree_->set_enable_search(false);
        results_tree_->append_column("이름", result_columns_.name);
        auto *name = results_tree_->get_column(0);
        name->set_expand(true);
        name->set_resizable(true);
        if (auto *text = dynamic_cast<Gtk::CellRendererText *>(name->get_first_cell())) {
            name->clear_attributes(*text);
            name->add_attribute(text->property_markup(), result_columns_.markup);
            text->property_ellipsize() = Pango::ELLIPSIZE_END;
        }
        append_location_column(*results_tree_, "위치");
        results_tree_->append_column("크기", result_columns_.size);
        results_tree_->append_column("수정 시각", result_columns_.date);
        results_tree_->signal_row_activated().connect(
            [this](const Gtk::TreeModel::Path &path, Gtk::TreeViewColumn *) {
                const auto iter = search_filter_->get_iter(path);
                if (iter && current_tab()) {
                    const std::string item = (*iter)[result_columns_.key];
                    navigate(Glib::path_get_dirname(item), true);
                    current_tab()->pending_selection = item;
                }
            });
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->add(*results_tree_);
        search_state_ = Gtk::make_managed<Gtk::Stack>();
        search_state_->add(*scroll, "list");
        auto *blank = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        blank->set_halign(Gtk::ALIGN_CENTER);
        blank->set_valign(Gtk::ALIGN_CENTER);
        search_empty_ = Gtk::make_managed<Gtk::Label>();
        add_class(*search_empty_, "fs-empty-title");
        blank->pack_start(*search_empty_, false, false);
        search_empty_summary_ = Gtk::make_managed<Gtk::Label>();
        add_class(*search_empty_summary_, "fs-data");
        search_empty_summary_->set_line_wrap(true);
        blank->pack_start(*search_empty_summary_, false, false);
        search_empty_clear_ = Gtk::make_managed<Gtk::Button>("조건 지우기");
        search_empty_clear_->signal_clicked().connect(
            sigc::mem_fun(*this, &Impl::clear_search_conditions));
        blank->pack_start(*search_empty_clear_, false, false);
        auto *up = Gtk::make_managed<Gtk::Button>("상위 폴더에서 다시 찾기");
        up->signal_clicked().connect([this] {
            const auto query = search_query_;
            if (const auto parent = nav::parent(search_root_)) {
                navigate(*parent, true);
                search_->set_text(query);
            }
        });
        blank->pack_start(*up, false, false);
        search_state_->add(*blank, "empty");
        search_state_->add(*Gtk::make_managed<Gtk::Box>(), "invalid");
        page->pack_start(*search_state_, true, true);
        center_->add(*page, "search");
    }

    void place_search_conditions(Gtk::Box &page, int position) {
        if (search_conditions_->get_parent() == &page) {
            return;
        }
        search_conditions_->reference();
        auto *previous = static_cast<Gtk::Box *>(search_conditions_->get_parent());
        previous->remove(*search_conditions_);
        page.pack_start(*search_conditions_, false, false);
        page.reorder_child(*search_conditions_, position);
        search_conditions_->unreference();
    }

    bool open_search_conditions() const { return search_conditions_->get_reveal_child(); }

    void reveal_search_conditions(bool open) {
        search_conditions_->set_reveal_child(open);
        search_conditions_->set_visible(open);
        update_search_conditions();
    }

    void toggle_search_conditions() {
        const bool open = !open_search_conditions();
        const bool results = center_->get_visible_child_name() == "search";
        if (!results) {
            search_->grab_focus();
            place_search_conditions(*folder_page_, 0);
        }
        reveal_search_conditions(open);
    }

    int search_condition_count() const {
        return static_cast<int>(search_mode_ != search::NameMode::SUBSTRING) +
               !search_content_->get_text().empty() +
               (!search_sizes_[0]->get_text().empty() || !search_sizes_[1]->get_text().empty()) +
               (!search_dates_[0]->get_text().empty() || !search_dates_[1]->get_text().empty());
    }

    void update_search_conditions() {
        const int count = search_condition_count();
        search_condition_click_.block();
        search_conditions_button_->set_active(open_search_conditions() || count != 0);
        search_condition_click_.unblock();
        search_conditions_clear_->set_sensitive(count != 0);
        search_empty_clear_->set_sensitive(count != 0);
        search_condition_count_->set_text(std::to_string(count));
        search_condition_count_->set_visible(count != 0);
        search_name_hint_->set_visible(search_->get_text().empty());
    }

    void clear_search_conditions() {
        search_modes_.front()->set_active(true);
        search_content_->set_text("");
        for (std::size_t i = 0; i < search_sizes_.size(); ++i) {
            search_sizes_[i]->set_text("");
            search_dates_[i]->set_text("");
            search_units_[i]->set_active(0);
        }
    }

    static void search_input_error(Gtk::Entry &entry, const Glib::ustring &message) {
        entry.get_style_context()->add_class("fs-invalid");
        entry.set_icon_from_icon_name("dialog-warning-symbolic", Gtk::ENTRY_ICON_SECONDARY);
        entry.set_icon_activatable(false, Gtk::ENTRY_ICON_SECONDARY);
        entry.set_icon_tooltip_text(message, Gtk::ENTRY_ICON_SECONDARY);
        entry.get_accessible()->set_description(message);
    }

    static void reset_search_input(Gtk::Entry &entry, const Glib::ustring &icon = {}) {
        entry.get_style_context()->remove_class("fs-invalid");
        if (icon.empty()) {
            entry.unset_icon(Gtk::ENTRY_ICON_SECONDARY);
        } else {
            entry.set_icon_from_icon_name(icon, Gtk::ENTRY_ICON_SECONDARY);
        }
        entry.set_icon_activatable(icon == "edit-clear-symbolic", Gtk::ENTRY_ICON_SECONDARY);
        entry.set_icon_tooltip_text("", Gtk::ENTRY_ICON_SECONDARY);
        entry.get_accessible()->set_description("");
    }

    void schedule_search() {
        if (shutdown_ || !search_conditions_) {
            return;
        }
        search_timer_.disconnect();
        cancel_index_search();
        update_search_conditions();
        reset_search_input(*search_, search_->get_text().empty() ? "" : "view-more-symbolic");
        for (auto *entry :
             {search_sizes_[0], search_sizes_[1], search_dates_[0], search_dates_[1]}) {
            reset_search_input(*entry);
        }
        if (search_->get_text().empty()) {
            if (center_->get_visible_child_name() == "search") {
                leave_results();
            }
            if (search_mode_ != search::NameMode::SUBSTRING && open_search_conditions()) {
                search_input_error(*search_, "glob 또는 정규식 이름을 입력하세요");
            }
            return;
        }
        search_timer_ = Glib::signal_timeout().connect(
            [this] {
                start_search();
                return false;
            },
            300);
    }

    bool leave_results(bool focus = false) {
        const auto page = center_->get_visible_child_name();
        if (page == "folders") {
            return false;
        }
        if (page == "disk") {
            disk_view_->close();
        }
        search_timer_.disconnect();
        cancel_index_search();
        if (search_id_ != 0) {
            searcher_->cancel(std::exchange(search_id_, 0));
            if (focus) {
                show_toast("검색을 취소했습니다");
            }
        }
        center_->set_visible_child("folders");
        search_->set_text("");
        search_model_->clear();
        place_search_conditions(*folder_page_, 0);
        if (focus || !search_->has_focus()) {
            reveal_search_conditions(false);
        }
        if (location_->get_visible_child_name() == "trash") {
            location_->set_visible_child("crumbs");
        }
        if (auto *tab = current_tab()) {
            update_navigation(*tab);
            update_panel_target(*tab);
            update_status();
            if (focus) {
                focus_folder(*tab);
            }
        }
        return true;
    }

    void cancel_index_search() {
        ++index_search_generation_;
        index_spinner_timer_.disconnect();
    }

    void start_search() { run_search(false); }

    void run_search(bool force_walk) {
        search_timer_.disconnect();
        cancel_index_search();
        const auto query = search_->get_text();
        auto *tab = current_tab();
        if (shutdown_ || !tab) {
            return;
        }
        if (query.empty()) {
            if (center_->get_visible_child_name() == "search") {
                leave_results();
            }
            return;
        }
        if (tab->pending_history) {
            return;
        }
        if (search_id_ != 0) {
            searcher_->cancel(std::exchange(search_id_, 0));
        }
        if (center_->get_visible_child_name() == "disk") {
            disk_view_->close();
        }
        close_address();
        location_->set_visible_child("crumbs");
        auto *focused = window_.get_focus();
        const bool in_conditions = focused && focused->is_ancestor(*search_conditions_);
        place_search_conditions(*search_page_, 2);
        center_->set_visible_child("search");
        if (in_conditions) {
            focused->grab_focus();
        }
        panel_->set_target({});
        search_root_ = tab->history.current();
        search_query_ = query;
        search_title_->set_text("검색: " + query);
        search_model_->clear();
        search_model_->set_sort_column(GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID,
                                       Gtk::SORT_ASCENDING);
        for (const auto &[extension, chip] : search_extensions_) {
            gtk_widget_destroy(GTK_WIDGET(chip.first->gobj()));
        }
        search_extensions_.clear();
        search_clear_->hide();
        search_count_ = 0;
        search_status_->set_tooltip_text("");
        search_summary_.reset();
        indexed_result_ = false;
        index_result_stale_ = false;
        index_pending_ = 0;
        search_index_tag_->hide();
        search_walk_->hide();
        search_spinner_->stop();
        search_spinner_->hide();
        search_state_->set_visible_child("list");
        search_bar_->get_style_context()->add_class("quiet");
        search_retry_->hide();
        search_details_->hide();
        reset_search_input(*search_, "edit-clear-symbolic");
        search::Query options{search_root_, query, {}, true, tab->show_hidden, 10000};
        options.name_mode = search_mode_;
        options.content = search_content_->get_text();
        const auto invalid = [this](Gtk::Entry &entry, const Glib::ustring &message) {
            search_input_error(entry, message);
            show_search_error("조건을 확인하세요: " + message, false);
        };
        if (!parse_size(*search_sizes_[0], *search_units_[0], options.min_size)) {
            invalid(*search_sizes_[0], "최소 크기는 범위 안의 정수여야 합니다");
            return;
        }
        if (!parse_size(*search_sizes_[1], *search_units_[1], options.max_size)) {
            invalid(*search_sizes_[1], "최대 크기는 범위 안의 정수여야 합니다");
            return;
        }
        if (!parse_date(search_dates_[0]->get_text(), false, 1'000'000'000,
                        options.modified_after_ns)) {
            invalid(*search_dates_[0], "시작 날짜를 YYYY-MM-DD 형식으로 입력하세요");
            return;
        }
        if (!parse_date(search_dates_[1]->get_text(), true, 1'000'000'000,
                        options.modified_before_ns)) {
            invalid(*search_dates_[1], "끝 날짜를 YYYY-MM-DD 형식으로 입력하세요");
            return;
        }
        if (options.modified_after_ns && options.modified_before_ns &&
            search_dates_[0]->get_text() == search_dates_[1]->get_text()) {
            const auto message = "시작 날짜는 끝 날짜보다 빨라야 합니다";
            search_input_error(*search_dates_[0], message);
            invalid(*search_dates_[1], message);
            return;
        }
        if (!force_walk && index_ && options.name_mode == search::NameMode::SUBSTRING &&
            (options.content.empty() || options.content.size() >= 3) &&
            !(options.min_size && options.max_size && options.min_size > options.max_size) &&
            !(options.modified_after_ns && options.modified_before_ns &&
              options.modified_after_ns >= options.modified_before_ns)) {
            const auto root = search_index_root();
            if (root && root->state != search::RootIndexState::SCANNING) {
                start_index_search(options, root->state == search::RootIndexState::STALE);
                return;
            }
        }
        const auto started = searcher_->start(options);
        if (!started.ok()) {
            const auto &message = started.error().message;
            if (options.min_size && options.max_size && options.min_size > options.max_size) {
                search_input_error(*search_sizes_[0], message);
                invalid(*search_sizes_[1], message);
            } else if (options.modified_after_ns && options.modified_before_ns &&
                       options.modified_after_ns >= options.modified_before_ns) {
                search_input_error(*search_dates_[0], message);
                invalid(*search_dates_[1], message);
            } else if (options.name_mode == search::NameMode::REGEX) {
                invalid(*search_, message);
            } else {
                show_search_error("검색할 수 없습니다 · " + message, true);
            }
            return;
        }
        search_active_options_ = std::move(options);
        search_id_ = started.value();
        search_spinner_->show();
        search_spinner_->start();
        search_back_->set_label("취소 (Esc)");
        set_search_status("찾는 중… · 0개 찾음");
    }

    std::optional<search::IndexedRoot> search_index_root() const {
        if (index_) {
            for (const auto &root : index_->roots()) {
                if (core::is_ancestor(root.path, search_root_)) {
                    return root;
                }
            }
        }
        return std::nullopt;
    }

    void start_index_search(const search::Query &options, bool was_stale) {
        search_active_options_ = options;
        set_search_status("");
        search_back_->set_label("취소 (Esc)");
        index_spinner_timer_ = Glib::signal_timeout().connect(
            [this] {
                search_spinner_->show();
                search_spinner_->start();
                return false;
            },
            300);
        index_->query_async({options.root, options.text, options.content, options.extensions,
                             options.show_hidden, options.min_size, options.max_size,
                             options.modified_after_ns, options.modified_before_ns, 5000},
                            [this, generation = index_search_generation_, was_stale](auto result) {
                                if (generation != index_search_generation_) {
                                    return;
                                }
                                index_spinner_timer_.disconnect();
                                if (!result.ok()) {
                                    run_search(true);
                                    return;
                                }
                                indexed_result_ = true;
                                const auto root = search_index_root();
                                index_result_stale_ =
                                    was_stale ||
                                    (result.value().stale &&
                                     (!root || root->state != search::RootIndexState::LIMITED));
                                index_pending_ = result.value().pending;
                                search_index_tag_->show();
                                append_search_hits(result.value().hits);
                                search::Summary summary;
                                summary.hits = result.value().hits.size();
                                summary.truncated = result.value().truncated;
                                complete_search(summary);
                            });
    }

    void update_index_banner() {
        if (indexed_result_ && search_summary_ && center_->get_visible_child_name() == "search") {
            const auto root = search_index_root();
            index_result_stale_ =
                index_result_stale_ || !root || root->state == search::RootIndexState::STALE;
            show_search_summary(*search_summary_);
        }
    }

    void set_search_status(const Glib::ustring &text) {
        search_status_->set_text(text);
        set_accessible(*search_status_, text);
    }

    void show_search_error(const Glib::ustring &message, bool retry) {
        search_model_->clear();
        search_state_->set_visible_child("invalid");
        search_bar_->get_style_context()->remove_class("quiet");
        set_search_status("⚠ " + message);
        search_spinner_->stop();
        search_spinner_->hide();
        search_retry_->set_visible(retry);
        search_back_->set_label("폴더로 돌아가기 (Esc)");
    }

    void filter_search() {
        search_clear_->set_visible(
            std::any_of(search_extensions_.begin(), search_extensions_.end(),
                        [](const auto &entry) { return entry.second.first->get_active(); }));
        search_filter_->refilter();
        if (search_summary_) {
            show_search_summary(*search_summary_);
        }
    }

    void search_hits(search::SearchId id, const std::vector<search::Hit> &hits) {
        if (id != search_id_) {
            return;
        }
        append_search_hits(hits);
        set_search_status("찾는 중… · " + std::to_string(search_count_) + "개 찾음");
    }

    void append_search_hits(const std::vector<search::Hit> &hits) {
        for (const auto &hit : hits) {
            const auto &entry = hit.entry;
            const auto name = Glib::ustring(display_path(entry.name));
            const auto dot = name.rfind('.');
            const auto extension =
                entry.type == core::FileType::DIRECTORY
                    ? Glib::ustring("폴더")
                    : (dot != Glib::ustring::npos && dot != 0 && dot + 1 < name.size()
                           ? "." + name.substr(dot + 1).casefold()
                           : Glib::ustring("확장자 없음"));
            auto chip = search_extensions_.find(extension);
            if (chip == search_extensions_.end()) {
                auto *button = Gtk::make_managed<Gtk::ToggleButton>();
                add_class(*button, "fs-chip");
                search_chips_->pack_start(*button, false, false);
                button->signal_toggled().connect(sigc::mem_fun(*this, &Impl::filter_search));
                button->show();
                chip = search_extensions_.emplace(extension, std::make_pair(button, 0)).first;
            }
            ++chip->second.second;
            const auto markup = matched_name(name);
            const auto directory = Glib::path_get_dirname(hit.path);
            const auto location = display_path(
                directory == search_root_
                    ? "."
                    : directory.substr(search_root_ == "/" ? 1 : search_root_.size() + 1));
            const auto size =
                entry.type == core::FileType::DIRECTORY ? "—" : format_bytes(entry.size);
            const auto date = format_time(entry.mtime_ns / 1000, true);
            // Publish the entire row at once so the filter sees its extension on insertion.
            gtk_list_store_insert_with_values(
                search_model_->gobj(), nullptr, -1, result_columns_.key.index(), hit.path.c_str(),
                result_columns_.name.index(), name.c_str(), result_columns_.markup.index(),
                markup.c_str(), result_columns_.location.index(), location.c_str(),
                result_columns_.extension.index(), extension.c_str(), result_columns_.size.index(),
                size.c_str(), result_columns_.date.index(), date.c_str(), -1);
        }
        for (const auto &[extension, chip] : search_extensions_) {
            chip.first->set_label(extension + " " + std::to_string(chip.second));
        }
        search_count_ += hits.size();
    }

    Glib::ustring matched_name(const Glib::ustring &name) const {
        if (search_active_options_.name_mode != search::NameMode::SUBSTRING) {
            return Glib::Markup::escape_text(name);
        }
        const auto folded = search_query_.casefold();
        const auto match = name.casefold().find(folded);
        if (match == Glib::ustring::npos) {
            return Glib::Markup::escape_text(name);
        }
        Glib::ustring::size_type first = 0, last = 0, offset = 0;
        for (const auto codepoint : name) {
            const auto width = Glib::ustring(1, codepoint).casefold().size();
            if (offset + width <= match) {
                ++first;
            }
            if (offset < match + folded.size()) {
                ++last;
            }
            offset += width;
        }
        return Glib::Markup::escape_text(name.substr(0, first)) + "<b><u>" +
               Glib::Markup::escape_text(name.substr(first, last - first)) + "</u></b>" +
               Glib::Markup::escape_text(name.substr(last));
    }

    void search_done(search::SearchId id, const core::Result<search::Summary> &result) {
        if (id != search_id_) {
            return;
        }
        search_id_ = 0;
        if (!result.ok()) {
            search_spinner_->stop();
            search_spinner_->hide();
            search_back_->set_label("폴더로 돌아가기 (Esc)");
            if (result.error().code == core::ErrorCode::CANCELLED) {
                set_search_status("검색을 취소했습니다");
            } else {
                show_search_error("검색할 수 없습니다 · " + result.error().message, true);
            }
            return;
        }
        complete_search(result.value());
    }

    void complete_search(const search::Summary &summary) {
        search_spinner_->stop();
        search_spinner_->hide();
        search_back_->set_label("폴더로 돌아가기 (Esc)");
        search_model_->set_sort_column(result_columns_.name, Gtk::SORT_ASCENDING);
        search_summary_ = summary;
        show_search_summary(summary);
    }

    void show_search_summary(const search::Summary &summary) {
        const auto count = search_filter_->children().size();
        const auto denied = summary.denied_more ? "100+" : std::to_string(summary.denied.size());
        const bool content = !search_active_options_.content.empty();
        const auto skipped_content =
            content ? " · 내용 건너뜀 " + std::to_string(summary.content_skipped) : "";
        auto status = std::to_string(count) + "개 찾음";
        if (indexed_result_) {
            if (index_result_stale_) {
                status += " · 색인이 오래됐을 수 있습니다 · 감시를 다시 시작하면 맞춥니다";
            }
            if (index_pending_ > 0) {
                status += " · 반영 대기 " + std::to_string(index_pending_) + "개";
            }
        } else {
            status += " · 폴더 " + std::to_string(summary.dirs_scanned) + "개 · 접근 불가 " +
                      denied + "개" + skipped_content;
        }
        search_walk_->set_visible(index_result_stale_);
        set_search_status(status + (summary.truncated ? " · 결과 한도 도달" : ""));
        search_details_->set_visible(content && summary.content_skipped > 0);
        std::string skipped;
        for (const auto &path : summary.denied) {
            skipped += display_path(path) + "\n";
        }
        search_status_->set_tooltip_text(skipped);
        const auto &options = search_active_options_;
        const bool filtered = options.name_mode != search::NameMode::SUBSTRING || content ||
                              options.min_size || options.max_size || options.modified_after_ns ||
                              options.modified_before_ns;
        search_empty_->set_text(
            filtered ? "조건에 맞는 파일이 없습니다"
                     : "검색 결과가 없습니다\n파일 이름만 찾습니다 · 건너뛴 폴더 " + denied + "개");
        Glib::ustring conditions;
        if (filtered) {
            if (options.name_mode == search::NameMode::GLOB) {
                conditions = "glob ";
            } else if (options.name_mode == search::NameMode::REGEX) {
                conditions = "정규식 ";
            }
            conditions += options.text;
            if (options.min_size) {
                conditions += " · ≥ " + format_bytes(*options.min_size);
            }
            if (options.max_size) {
                conditions += " · ≤ " + format_bytes(*options.max_size);
            }
            if (options.modified_after_ns || options.modified_before_ns) {
                conditions +=
                    " · " + search_dates_[0]->get_text() + " ~ " + search_dates_[1]->get_text();
            }
            if (content) {
                conditions += " · 내용 \"" + options.content + "\"";
            }
        }
        search_empty_summary_->set_text(conditions);
        search_empty_clear_->set_visible(filtered);
        search_state_->set_visible_child(count == 0 ? "empty" : "list");
    }

    void append_location_column(Gtk::TreeView &table, const Glib::ustring &title) {
        const auto index = table.append_column(title, result_columns_.location) - 1;
        auto *column = table.get_column(index);
        column->set_expand(true);
        column->set_resizable(true);
        if (auto *text = dynamic_cast<Gtk::CellRendererText *>(column->get_first_cell())) {
            text->property_ellipsize() = Pango::ELLIPSIZE_MIDDLE;
            text->property_family() = "monospace";
            Gdk::RGBA color;
            if (table.get_style_context()->lookup_color("fs_dim", color)) {
                text->property_foreground_rgba() = color;
            }
        }
    }

    bool in_trash() const { return center_->get_visible_child_name() == "trash"; }

    void open_disk() {
        auto *tab = current_tab();
        if (!tab || tab->pending_history || center_->get_visible_child_name() == "disk") {
            return;
        }
        leave_results();
        close_address();
        center_->set_visible_child("disk");
        panel_->set_target({});
        disk_view_->open(tab->history.current());
    }

    void open_disk_item(const std::string &path, bool select) {
        auto *tab = current_tab();
        if (!tab) {
            return;
        }
        if (select && Glib::path_get_basename(path).front() == '.') {
            tab->show_hidden = true;
        }
        navigate(select ? Glib::path_get_dirname(path) : path, true);
        if (select && path != "/") {
            tab->pending_selection = path;
        }
    }

    void organize() {
        const auto *tab = current_tab();
        if (!tab || tab->pending_history || shutdown_) {
            return;
        }
        auto request = preview_organize(window_, tab->history.current());
        if (!request || shutdown_) {
            return;
        }
        // Register each destination's jobs before a later destination can fail submission.
        std::map<std::string, automation::Plan> destinations;
        for (const auto &path : request->plan.create_dirs) {
            destinations[path].create_dirs.push_back(path);
        }
        for (auto &move : request->plan.moves) {
            destinations[move.target_dir].moves.push_back(std::move(move));
        }
        std::optional<core::Error> error;
        bool submitted = false;
        for (const auto &[path, plan] : destinations) {
            const auto jobs = automation::apply(queue_, plan, request->policy);
            if (!jobs) {
                error = jobs.error();
                continue;
            }
            for (const auto id : jobs.value()) {
                handle_job_submit(id, "정리 규칙으로 이동");
                submitted = true;
            }
        }
        if (error) {
            show_band("⚠ 일부 정리 규칙을 실행할 수 없습니다 · " + display_path(error->message),
                      false);
        } else if (!submitted) {
            show_band("⚠ 옮길 수 있는 파일이 없습니다", false);
        }
    }

    void build_trash_filters(Gtk::Box &bar) {
        trash_text_filter_ = Gtk::make_managed<Gtk::SearchEntry>();
        trash_text_filter_->set_placeholder_text("이름·원래 위치 거르기");
        trash_text_filter_->set_size_request(200, 26);
        set_accessible(*trash_text_filter_, "휴지통 거르기");
        trash_text_filter_->signal_changed().connect(sigc::mem_fun(*this, &Impl::filter_trash));
        trash_text_filter_->signal_stop_search().connect(
            [this] { trash_text_filter_->set_text(""); });
        bar.pack_start(*trash_text_filter_, false, false);

        trash_dates_button_ = Gtk::make_managed<Gtk::MenuButton>();
        trash_dates_button_->set_label("삭제 날짜 ▾");
        trash_dates_button_->set_size_request(-1, 26);
        set_accessible(*trash_dates_button_, "삭제 날짜 범위");
        auto *popover = Gtk::make_managed<Gtk::Popover>(*trash_dates_button_);
        auto *options = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        options->set_border_width(6);
        auto *presets = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        add_class(*presets, "linked");
        Gtk::RadioButton::Group group;
        const std::array<const char *, 5> names{"전체", "오늘", "7일", "30일", "직접 지정"};
        auto *range = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        auto *label = Gtk::make_managed<Gtk::Label>("삭제 날짜");
        range->pack_start(*label, false, false);
        trash_dates_[0] = condition_entry(*range, "삭제 날짜 시작", 96, "YYYY-MM-DD");
        condition_label(*label, *trash_dates_.front());
        range->pack_start(*Gtk::make_managed<Gtk::Label>("~"), false, false);
        trash_dates_[1] = condition_entry(*range, "삭제 날짜 끝", 96, "YYYY-MM-DD");
        for (auto *date : trash_dates_) {
            add_class(*date, "fs-data");
            date->signal_changed().connect(sigc::mem_fun(*this, &Impl::filter_trash));
        }
        range->set_no_show_all(true);
        for (std::size_t i = 0; i < names.size(); ++i) {
            auto *button = Gtk::make_managed<Gtk::RadioButton>(group, names[i]);
            button->set_mode(false);
            presets->pack_start(*button, false, false);
            trash_date_presets_[i] = button;
            button->signal_toggled().connect([this, button, range, i] {
                if (button->get_active()) {
                    trash_date_range_ = i;
                    if (i == 4) {
                        range->set_no_show_all(false);
                        range->show_all();
                        trash_dates_.front()->grab_focus();
                    } else {
                        range->hide();
                        range->set_no_show_all(true);
                    }
                    filter_trash();
                }
            });
        }
        options->pack_start(*presets, false, false);
        options->pack_start(*range, false, false);
        popover->add(*options);
        options->show_all();
        trash_dates_button_->set_popover(*popover);
        bar.pack_start(*trash_dates_button_, false, false);
    }

    void build_trash() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        add_class(*bar, "fs-trash-tools");
        auto *filters = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        auto *actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        actions->set_halign(Gtk::ALIGN_END);
        auto *title = Gtk::make_managed<Gtk::Label>("휴지통");
        add_class(*title, "fs-empty-title");
        filters->pack_start(*title, false, false);
        build_trash_filters(*filters);
        trash_status_ = Gtk::make_managed<Gtk::Label>();
        trash_status_->set_xalign(0);
        trash_status_->set_line_wrap(true);
        filters->pack_start(*trash_status_, true, true);
        auto *restore_buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        add_class(*restore_buttons, "linked");
        trash_restore_ = Gtk::make_managed<Gtk::Button>("원래 위치로 복원");
        trash_restore_->signal_clicked().connect(
            [this] { restore_trash(trash_selection(), false); });
        restore_buttons->pack_start(*trash_restore_, false, false);
        trash_restore_menu_ = Gtk::make_managed<Gtk::MenuButton>();
        trash_restore_menu_->set_label("▾");
        set_accessible(*trash_restore_menu_, "복원 방법");
        auto *menu = Gtk::make_managed<Gtk::Menu>();
        auto *elsewhere = Gtk::make_managed<Gtk::MenuItem>("다른 위치로 복원…");
        elsewhere->signal_activate().connect([this] { restore_trash(trash_selection(), true); });
        menu->append(*elsewhere);
        menu->show_all();
        trash_restore_menu_->set_popup(*menu);
        restore_buttons->pack_start(*trash_restore_menu_, false, false);
        actions->pack_start(*restore_buttons, false, false);
        trash_delete_ = Gtk::make_managed<Gtk::Button>("영구 삭제…");
        trash_empty_ = Gtk::make_managed<Gtk::Button>("휴지통 비우기…");
        trash_delete_->signal_clicked().connect([this] { confirm_trash_delete(false); });
        trash_empty_->signal_clicked().connect([this] { confirm_trash_delete(true); });
        for (auto *button : {trash_delete_, trash_empty_}) {
            actions->pack_start(*button, false, false);
            button->set_sensitive(false);
        }
        build_trash_policy(*actions);
        auto *toolbar = Gtk::make_managed<Gtk::ScrolledWindow>();
        toolbar->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_NEVER);
        bar->pack_start(*filters, true, true);
        bar->pack_end(*actions, false, false);
        toolbar->add(*bar);
        toolbar->signal_size_allocate().connect([bar, filters, actions](Gtk::Allocation &size) {
            int filters_min = 0, actions_min = 0, natural = 0;
            filters->get_preferred_width(filters_min, natural);
            actions->get_preferred_width(actions_min, natural);
            const auto orientation = size.get_width() >= filters_min + actions_min + 30
                                         ? Gtk::ORIENTATION_HORIZONTAL
                                         : Gtk::ORIENTATION_VERTICAL;
            if (bar->get_orientation() != orientation) {
                bar->set_orientation(orientation);
            }
        });
        page->pack_start(*toolbar, false, false);
        trash_error_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*trash_error_, "fs-band");
        trash_error_->set_no_show_all(true);
        trash_error_message_ = Gtk::make_managed<Gtk::Label>();
        trash_error_message_->set_line_wrap(true);
        trash_error_->pack_start(*trash_error_message_, true, true);
        auto *details = Gtk::make_managed<Gtk::MenuButton>();
        details->set_label("자세히");
        auto *failure_details = Gtk::make_managed<Gtk::Popover>(*details);
        auto *failure_scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        failure_scroll->set_min_content_height(160);
        failure_scroll->set_min_content_width(320);
        trash_error_details_ = Gtk::make_managed<Gtk::Label>();
        trash_error_details_->set_line_wrap(true);
        trash_error_details_->set_selectable(true);
        failure_scroll->add(*trash_error_details_);
        failure_details->add(*failure_scroll);
        failure_scroll->show_all();
        details->set_popover(*failure_details);
        trash_error_->pack_end(*details, false, false);
        page->pack_start(*trash_error_, false, false);

        trash_model_ = Gtk::ListStore::create(result_columns_);
        trash_tree_ = Gtk::make_managed<Gtk::TreeView>(trash_model_);
        set_accessible(*trash_tree_, "휴지통 항목");
        trash_tree_->set_enable_search(false);
        const auto selection = trash_tree_->get_selection();
        selection->set_mode(Gtk::SELECTION_MULTIPLE);
        auto *toggle = Gtk::make_managed<Gtk::CellRendererToggle>();
        toggle->property_activatable() = true;
        auto *column = Gtk::make_managed<Gtk::TreeViewColumn>("선택", *toggle);
        trash_tree_->append_column(*column);
        {
            column->set_cell_data_func(
                *toggle, [selection](Gtk::CellRenderer *cell, const Gtk::TreeModel::iterator &row) {
                    static_cast<Gtk::CellRendererToggle *>(cell)->property_active() =
                        selection->is_selected(row);
                });
            toggle->signal_toggled().connect([selection](const Glib::ustring &value) {
                const Gtk::TreeModel::Path path(value);
                if (selection->is_selected(path)) {
                    selection->unselect(path);
                } else {
                    selection->select(path);
                }
            });
        }
        trash_tree_->append_column("이름", result_columns_.name);
        auto *name_column = trash_tree_->get_column(1);
        auto *lock = Gtk::make_managed<Gtk::CellRendererPixbuf>();
        lock->property_stock_size() = Gtk::ICON_SIZE_MENU;
        lock->set_fixed_size(12, -1);
        name_column->pack_start(*lock, false);
        gtk_cell_layout_reorder(GTK_CELL_LAYOUT(name_column->gobj()),
                                GTK_CELL_RENDERER(lock->gobj()), 0);
        name_column->add_attribute(lock->property_icon_name(), result_columns_.protection_icon);
        name_column->set_resizable(true);
        trash_tree_->set_tooltip_column(result_columns_.protection_text.index());
        auto *protection_menu = Gtk::make_managed<Gtk::Menu>();
        auto &protect = append_menu_action(
            *protection_menu, "보호",
            [this] {
                const auto selected = trash_selection();
                if (selected.size() == 1) {
                    toggle_trash_protection(selected.front());
                }
            },
            "<Control>p");
        protection_menu->attach_to_widget(*trash_tree_);
        const auto popup = [this, protection_menu, &protect](const GdkEvent *event) {
            const auto ids = trash_selection();
            if (ids.size() != 1) {
                return false;
            }
            protect.set_label(trash_items_.at(ids.front()).is_protected ? "보호 해제" : "보호");
            protect.set_sensitive(!trash_settings_job_ && trash_jobs_.empty() && trash_loaded_ &&
                                  !trash_restore_check_);
            protection_menu->show_all();
            if (event) {
                protection_menu->popup_at_pointer(event);
            } else {
                protection_menu->popup_at_widget(trash_tree_, Gdk::GRAVITY_CENTER,
                                                 Gdk::GRAVITY_NORTH_WEST, nullptr);
                protection_menu->select_first(true);
            }
            return true;
        };
        trash_tree_->signal_popup_menu().connect([popup] { return popup(nullptr); });
        trash_tree_->signal_button_press_event().connect(
            [this, popup](GdkEventButton *event) {
                Gtk::TreeModel::Path path;
                if (event->button != 3 ||
                    !trash_tree_->get_path_at_pos(static_cast<int>(event->x),
                                                  static_cast<int>(event->y), path)) {
                    return false;
                }
                trash_tree_->set_cursor(path);
                return popup(reinterpret_cast<GdkEvent *>(event));
            },
            false);
        append_location_column(*trash_tree_, "원래 위치");
        trash_tree_->append_column("삭제 시각", result_columns_.date);
        trash_tree_->append_column("크기", result_columns_.size);
        trash_tree_->get_column(1)->set_sort_column(result_columns_.name);
        trash_tree_->get_column(2)->set_sort_column(result_columns_.location);
        trash_tree_->get_column(3)->set_sort_column(result_columns_.timestamp);
        trash_tree_->get_column(4)->set_sort_column(result_columns_.raw_size);
        for (int i : {3, 4}) {
            auto *renderer =
                static_cast<Gtk::CellRendererText *>(trash_tree_->get_column(i)->get_first_cell());
            renderer->property_family() = "monospace";
            renderer->property_xalign() = i == 4 ? 1.0F : 0.0F;
        }
        trash_model_->set_sort_func(
            result_columns_.timestamp,
            [this](const Gtk::TreeModel::iterator &a, const Gtk::TreeModel::iterator &b) {
                const bool missing_a = Glib::ustring((*a)[result_columns_.date]) == "—";
                const bool missing_b = Glib::ustring((*b)[result_columns_.date]) == "—";
                if (missing_a != missing_b) {
                    int column_id = 0;
                    Gtk::SortType direction = Gtk::SORT_ASCENDING;
                    trash_model_->get_sort_column_id(column_id, direction);
                    return missing_a == (direction == Gtk::SORT_ASCENDING) ? 1 : -1;
                }
                const std::int64_t first = (*a)[result_columns_.timestamp];
                const std::int64_t second = (*b)[result_columns_.timestamp];
                return first == second ? 0 : first < second ? -1 : 1;
            });
        trash_model_->signal_rows_reordered().connect(
            [this](const Gtk::TreeModel::Path &, const Gtk::TreeModel::iterator &, int *) {
                update_trash_row_accessibility();
            });
        trash_model_->set_sort_column(result_columns_.timestamp, Gtk::SORT_DESCENDING);
        trash_tree_->signal_row_activated().connect(
            [this](const Gtk::TreeModel::Path &, Gtk::TreeViewColumn *) {
                restore_trash(trash_selection(), false);
            });
        trash_selection_changed_ = selection->signal_changed().connect(
            sigc::mem_fun(*this, &Impl::update_trash_selection));
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->add(*trash_tree_);
        trash_message_ = Gtk::make_managed<Gtk::Label>("휴지통을 불러오는 중…");
        trash_message_->set_line_wrap(true);
        add_class(*trash_message_, "fs-empty-title");
        trash_state_ = Gtk::make_managed<Gtk::Stack>();
        trash_state_->add(*trash_message_, "message");
        auto *loading = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        set_accessible(*loading, "휴지통을 불러오는 중…");
        for (int i = 0; i < 6; ++i) {
            auto *line = Gtk::make_managed<Gtk::Box>();
            add_class(*line, "fs-skeleton");
            line->set_size_request(-1, 20);
            loading->pack_start(*line, false, false);
        }
        trash_state_->add(*loading, "loading");
        trash_state_->add(*scroll, "list");
        auto *filtered_empty = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        filtered_empty->set_halign(Gtk::ALIGN_CENTER);
        filtered_empty->set_valign(Gtk::ALIGN_CENTER);
        auto *empty = Gtk::make_managed<Gtk::Label>("거르기에 맞는 항목이 없습니다");
        add_class(*empty, "fs-empty-title");
        filtered_empty->pack_start(*empty, false, false);
        auto *reset = Gtk::make_managed<Gtk::Button>("거르기 해제");
        reset->signal_clicked().connect([this] {
            trash_text_filter_->set_text("");
            trash_dates_[0]->set_text("");
            trash_dates_[1]->set_text("");
            trash_date_presets_.front()->set_active(true);
        });
        filtered_empty->pack_start(*reset, false, false);
        trash_state_->add(*filtered_empty, "filtered-empty");
        auto *retry = Gtk::make_managed<Gtk::Button>("다시 시도");
        retry->set_halign(Gtk::ALIGN_CENTER);
        retry->set_no_show_all(true);
        retry->signal_clicked().connect(sigc::mem_fun(*this, &Impl::refresh_trash));
        trash_retry_ = retry;
        page->pack_start(*trash_state_, true, true);
        page->pack_start(*retry, false, false);
        center_->add(*page, "trash");
    }

    static constexpr std::uint64_t kTrashMb = 1ULL << 20;
    static constexpr std::uint64_t kTrashGb = 1ULL << 30;

    void build_trash_policy(Gtk::Box &actions) {
        trash_settings_button_ = Gtk::make_managed<Gtk::MenuButton>();
        trash_settings_button_->set_label("정리 설정…");
        trash_settings_button_->set_image_from_icon_name("emblem-system-symbolic");
        trash_settings_button_->set_always_show_image(true);
        trash_settings_button_->set_size_request(-1, 26);
        set_accessible(*trash_settings_button_, "휴지통 정리 설정");
        trash_settings_button_->set_sensitive(false);
        actions.pack_start(*trash_settings_button_, false, false);
        auto *popover = Gtk::make_managed<Gtk::Popover>(*trash_settings_button_);
        trash_settings_button_->set_popover(*popover);
        auto *box = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        box->set_size_request(320, -1);
        box->set_border_width(8);
        popover->add(*box);
        trash_policy_warning_ =
            Gtk::make_managed<Gtk::Label>("⚠ 설정 일부를 기본값으로 되돌렸습니다");
        trash_policy_warning_->set_no_show_all(true);
        trash_policy_warning_->set_xalign(0);
        box->pack_start(*trash_policy_warning_, false, false);
        trash_policy_controls_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        box->pack_start(*trash_policy_controls_, false, false);

        auto *age = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        trash_age_switch_ = Gtk::make_managed<Gtk::Switch>();
        trash_age_days_ = Gtk::make_managed<Gtk::SpinButton>();
        trash_age_days_->set_range(1, 3650);
        trash_age_days_->set_increments(1, 10);
        trash_age_days_->set_width_chars(4);
        trash_age_days_->set_numeric(true);
        add_class(*trash_age_days_, "fs-data");
        set_accessible(*trash_age_days_, "삭제 기준 일수");
        set_accessible(*trash_age_switch_, "오래된 항목 자동 삭제");
        age->pack_start(*trash_age_switch_, false, false);
        age->pack_start(*Gtk::make_managed<Gtk::Label>("오래된 항목 자동 삭제"), true, true);
        age->pack_start(*trash_age_days_, false, false);
        age->pack_start(*Gtk::make_managed<Gtk::Label>("일 지난 항목"), false, false);
        trash_policy_controls_->pack_start(*age, false, false);

        auto *size = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        trash_size_switch_ = Gtk::make_managed<Gtk::Switch>();
        trash_size_value_ = Gtk::make_managed<Gtk::SpinButton>();
        trash_size_value_->set_increments(1, 10);
        trash_size_value_->set_width_chars(7);
        trash_size_value_->set_numeric(true);
        add_class(*trash_size_value_, "fs-data");
        trash_size_unit_ = Gtk::make_managed<Gtk::ComboBoxText>();
        trash_size_unit_->append("MB");
        trash_size_unit_->append("GB");
        set_accessible(*trash_size_switch_, "휴지통 크기 제한");
        set_accessible(*trash_size_value_, "휴지통 크기 한도");
        set_accessible(*trash_size_unit_, "휴지통 크기 단위");
        size->pack_start(*trash_size_switch_, false, false);
        size->pack_start(*Gtk::make_managed<Gtk::Label>("휴지통 크기 제한"), true, true);
        size->pack_start(*trash_size_value_, false, false);
        size->pack_start(*trash_size_unit_, false, false);
        trash_policy_controls_->pack_start(*size, false, false);

        auto *copy =
            Gtk::make_managed<Gtk::Label>("켜 두면 FileScope가 실행 중일 때 6시간마다 확인해 영구 "
                                          "삭제합니다. 보호한 항목은 지우지 않습니다.");
        copy->set_line_wrap(true);
        copy->set_xalign(0);
        copy->set_max_width_chars(40);
        add_class(*copy, "fs-dim");
        box->pack_start(*copy, false, false);
        trash_policy_confirmation_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        add_class(*trash_policy_confirmation_, "fs-change-confirm");
        trash_policy_confirmation_->set_no_show_all(true);
        box->pack_start(*trash_policy_confirmation_, false, false);
        auto *warning =
            Gtk::make_managed<Gtk::Label>("자동으로 영구 삭제됩니다. 되돌릴 수 없습니다");
        warning->set_line_wrap(true);
        trash_policy_confirmation_->pack_start(*warning, false, false);
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        trash_policy_confirmation_->pack_start(*buttons, false, false);
        trash_policy_cancel_ = Gtk::make_managed<Gtk::Button>("취소");
        auto *enable = Gtk::make_managed<Gtk::Button>("켜기");
        add_class(*enable, "fs-danger-confirm");
        buttons->pack_start(*trash_policy_cancel_, false, false);
        buttons->pack_end(*enable, false, false);
        trash_policy_cancel_->signal_clicked().connect([this] {
            trash_policy_candidate_.reset();
            sync_trash_policy();
        });
        enable->signal_clicked().connect([this] {
            if (const auto next = std::exchange(trash_policy_candidate_, std::nullopt)) {
                save_trash_policy(*next);
            }
        });
        enable->signal_key_press_event().connect(
            [this](GdkEventKey *event) {
                if (event->keyval == GDK_KEY_Escape) {
                    trash_policy_cancel_->clicked();
                    return true;
                }
                return false;
            },
            false);
        popover->signal_closed().connect([this] {
            if (trash_policy_candidate_) {
                trash_policy_cancel_->clicked();
            }
        });
        const auto switch_policy = [this](bool age, bool enable_policy) {
            if (trash_policy_syncing_) {
                return false;
            }
            auto next = trash_policy_;
            auto &enabled = age ? next.auto_cleanup : next.size_limit;
            if (enabled == enable_policy || trash_policy_candidate_ || trash_settings_job_ ||
                trash_cleanup_job_) {
                return true;
            }
            enabled = enable_policy;
            if (enabled) {
                trash_policy_candidate_ = next;
                sync_trash_policy();
                trash_policy_cancel_->grab_focus();
            } else {
                save_trash_policy(next);
            }
            return true;
        };
        trash_age_switch_->signal_state_set().connect(
            [switch_policy](bool active) { return switch_policy(true, active); }, false);
        trash_size_switch_->signal_state_set().connect(
            [switch_policy](bool active) { return switch_policy(false, active); }, false);
        trash_age_days_->signal_value_changed().connect([this] {
            if (!trash_policy_syncing_) {
                auto next = trash_policy_;
                next.max_age_days = static_cast<std::uint32_t>(trash_age_days_->get_value_as_int());
                save_trash_policy(next);
            }
        });
        trash_size_value_->signal_value_changed().connect([this] {
            if (!trash_policy_syncing_) {
                auto next = trash_policy_;
                const auto unit = trash_policy_gb_ ? kTrashGb : kTrashMb;
                next.max_total_bytes = static_cast<std::uint64_t>(
                    std::llround(trash_size_value_->get_value() * static_cast<double>(unit)));
                save_trash_policy(next);
            }
        });
        trash_size_unit_->signal_changed().connect([this] {
            if (!trash_policy_syncing_) {
                trash_policy_gb_ = trash_size_unit_->get_active_row_number() == 1;
                sync_trash_policy();
            }
        });
        trash_policy_confirmation_->show_all_children();
        box->show_all();
        sync_trash_policy();
    }

    void sync_trash_policy() {
        trash_policy_syncing_ = true;
        const bool confirming = trash_policy_candidate_.has_value();
        trash_policy_controls_->set_sensitive(!trash_settings_job_ && !trash_cleanup_job_ &&
                                              !confirming);
        trash_policy_confirmation_->set_visible(confirming);
        trash_age_switch_->set_active(trash_policy_.auto_cleanup);
        trash_age_days_->set_value(trash_policy_.max_age_days);
        trash_size_switch_->set_active(trash_policy_.size_limit);
        trash_size_unit_->set_active(trash_policy_gb_ ? 1 : 0);
        const auto unit = trash_policy_gb_ ? kTrashGb : kTrashMb;
        trash_size_value_->set_digits(trash_policy_gb_ ? 3 : 0);
        trash_size_value_->set_range(static_cast<double>(kTrashMb) / static_cast<double>(unit),
                                     static_cast<double>(16ULL << 40) / static_cast<double>(unit));
        trash_size_value_->set_value(static_cast<double>(trash_policy_.max_total_bytes) /
                                     static_cast<double>(unit));
        trash_policy_syncing_ = false;
    }

    void submit_trash_settings(job::JobBody body,
                               std::function<void(const std::optional<core::Error> &)> done) {
        const auto result = queue_.submit("휴지통 설정", std::move(body));
        if (!result.ok()) {
            done(result.error());
            return;
        }
        trash_settings_job_ = result.value();
        trash_settings_done_ = std::move(done);
        trash_policy_controls_->set_sensitive(false);
        trash_policy_confirmation_->hide();
        update_trash_selection();
    }

    void load_trash_policy() {
        auto loaded = std::make_shared<trash::LoadedSettings>();
        submit_trash_settings(
            [loaded](job::Job &) -> core::Result<void> {
                *loaded = trash::load_settings();
                return {};
            },
            [this, loaded](const auto &error) {
                if (error) {
                    show_toast(error->message);
                    return;
                }
                trash_policy_ = loaded->settings.policy;
                trash_policy_gb_ = trash_policy_.max_total_bytes % kTrashGb == 0;
                trash_policy_warning_->set_visible(loaded->warning.has_value());
                trash_settings_button_->set_sensitive(true);
            });
    }

    void save_trash_policy(trash::Policy policy) {
        if (trash_settings_job_ || trash_cleanup_job_ || trash_policy_candidate_ ||
            (policy.auto_cleanup == trash_policy_.auto_cleanup &&
             policy.size_limit == trash_policy_.size_limit &&
             policy.max_age_days == trash_policy_.max_age_days &&
             policy.max_total_bytes == trash_policy_.max_total_bytes)) {
            return;
        }
        submit_trash_settings(
            [policy](job::Job &) -> core::Result<void> {
                auto loaded = trash::load_settings();
                if (loaded.warning && loaded.warning->code != core::ErrorCode::FAILED) {
                    return *loaded.warning;
                }
                loaded.settings.policy = policy;
                return trash::save_settings(loaded.settings);
            },
            [this, policy](const auto &error) {
                if (error) {
                    show_toast("휴지통 설정을 저장할 수 없습니다 · " + error->message);
                } else {
                    trash_policy_ = policy;
                    trash_policy_warning_->hide();
                }
            });
    }

    void start_trash_cleanup_timer() {
        const char *test_delay = g_getenv("FILESCOPE_TEST_TRASH_CLEANUP_SECONDS");
        unsigned delay = 60;
        if (test_delay) {
            const auto *end = test_delay + std::char_traits<char>::length(test_delay);
            unsigned seconds = 0;
            const auto parsed = std::from_chars(test_delay, end, seconds);
            if (parsed.ec == std::errc{} && parsed.ptr == end && seconds >= 1 && seconds < 60) {
                delay = seconds;
            }
        }
        schedule_trash_cleanup(delay);
    }

    void schedule_trash_cleanup(unsigned delay) {
        trash_cleanup_timer_ = Glib::signal_timeout().connect_seconds(
            [this] {
                schedule_trash_cleanup(try_trash_cleanup() ? 6 * 60 * 60 : 1);
                return false;
            },
            delay);
    }

    bool try_trash_cleanup() {
        if (trash_settings_job_ || trash_policy_candidate_ || trash_delete_dialog_ ||
            !trash_jobs_.empty() || trash_restore_check_) {
            return false;
        }
        if (!trash_policy_.auto_cleanup && !trash_policy_.size_limit) {
            return true;
        }
        const auto result = trash::cleanup(queue_, trash_policy_, fs::Confirmation::CONFIRMED);
        if (result.ok()) {
            trash_cleanup_job_ = result.value();
            trash_cleanup_size_limit_ = trash_policy_.size_limit;
            trash_jobs_.insert(result.value());
            sync_trash_policy();
            update_trash_selection();
        } else {
            show_toast("휴지통 자동 정리를 시작할 수 없습니다 · " + result.error().message);
        }
        return true;
    }

    void finish_trash_cleanup(job::JobId id, const std::optional<core::Error> &error) {
        const auto results = queue_.results(id);
        const auto deleted = std::count_if(results.begin(), results.end(), [](const auto &item) {
            return !item.error && !item.skipped;
        });
        if (deleted > 0) {
            show_toast("휴지통 자동 정리: " + std::to_string(deleted) + "개 영구 삭제" +
                       (trash_cleanup_size_limit_ ? " · 용량 제한 켜짐" : "") +
                       (error ? " · 일부 실패" : ""));
        } else if (error) {
            show_toast("휴지통 자동 정리 실패 · " + error->message);
        }
        trash_cleanup_job_.reset();
        sync_trash_policy();
        trash_jobs_.erase(id);
        queue_.forget(id);
        refresh_trash();
    }

    void open_trash() {
        leave_results();
        close_address();
        close_quick_look(false);
        git_->enter({});
        center_->set_visible_child("trash");
        location_->set_visible_child("trash");
        trash_error_->hide();
        refresh_trash();
    }

    void refresh_trash() {
        if (trash_cancel_) {
            trash_cancel_->cancel();
        }
        trash_loaded_ = false;
        trash_retry_->hide();
        if (trash_state_->get_visible_child_name() != "list") {
            trash_state_->set_visible_child("loading");
        }
        update_trash_selection();
        trash_cancel_ = Gio::Cancellable::create();
        trash::list_async(trash_cancel_,
                          sigc::bind(sigc::mem_fun(*this, &Impl::finish_trash), trash_cancel_));
    }

    void finish_trash(core::Result<std::vector<trash::Item>> result,
                      const Glib::RefPtr<Gio::Cancellable> &request) {
        if (shutdown_ || request != trash_cancel_) {
            return;
        }
        if (!result.ok()) {
            trash_model_->clear();
            trash_items_.clear();
            trash_hidden_selection_.clear();
            trash_button_->set_label("휴지통");
            const auto message = "⚠ 휴지통을 열 수 없습니다 · " + result.error().message;
            trash_message_->set_text(message);
            set_accessible(*trash_message_, message);
            trash_state_->set_visible_child("message");
            trash_retry_->show();
            update_trash_selection();
            return;
        }
        trash_items_.clear();
        for (auto &item : result.value()) {
            const auto id = item.id;
            trash_items_.emplace(id, std::move(item));
        }
        trash_loaded_ = true;
        trash_button_->set_label("휴지통 " + std::to_string(trash_items_.size()));
        filter_trash();
    }

    bool trash_date_filter(trash::ItemFilter &filter) {
        reset_search_input(*trash_dates_[0]);
        reset_search_input(*trash_dates_[1]);
        Glib::ustring first, last;
        if (trash_date_range_ == 4) {
            first = trash_dates_[0]->get_text();
            last = trash_dates_[1]->get_text();
        } else if (trash_date_range_ != 0) {
            const std::array<int, 4> days{0, 1, 7, 30};
            const auto now = Glib::DateTime::create_now_local();
            first = now.add_days(1 - days.at(trash_date_range_)).format("%Y-%m-%d");
            last = now.format("%Y-%m-%d");
        }
        trash_dates_button_->set_label("삭제 날짜 ▾");
        trash_dates_button_->get_style_context()->remove_class("fs-data");
        const bool valid_first = parse_date(first, false, 1'000'000, filter.deleted_after_us);
        const bool valid_last = parse_date(last, true, 1'000'000, filter.deleted_before_us);
        if (!valid_first || !valid_last) {
            if (!valid_first) {
                search_input_error(*trash_dates_[0], "시작 날짜를 YYYY-MM-DD 형식으로 입력하세요");
            }
            if (!valid_last) {
                search_input_error(*trash_dates_[1], "끝 날짜를 YYYY-MM-DD 형식으로 입력하세요");
            }
            return false;
        }
        if (filter.deleted_after_us && filter.deleted_before_us &&
            filter.deleted_after_us >= filter.deleted_before_us) {
            search_input_error(*trash_dates_[1], "끝 날짜가 시작 날짜보다 빠릅니다");
            return false;
        }
        if (!first.empty() || !last.empty()) {
            trash_dates_button_->set_label((first.empty() ? "—" : first.substr(5)) + " ~ " +
                                           (last.empty() ? "—" : last.substr(5)));
            add_class(*trash_dates_button_, "fs-data");
        }
        return true;
    }

    void filter_trash() {
        if (!trash_loaded_) {
            return;
        }
        trash::ItemFilter filter;
        filter.text = trash_text_filter_->get_text();
        const bool valid = trash_date_filter(filter);
        trash_filter_active_ =
            !filter.text.empty() || filter.deleted_after_us || filter.deleted_before_us || !valid;
        std::vector<trash::Item> items;
        items.reserve(trash_items_.size());
        for (const auto &[id, item] : trash_items_) {
            items.push_back(item);
        }
        const auto visible =
            valid ? trash::filter_items(items, filter) : std::vector<trash::Item>{};
        auto selected = std::move(trash_hidden_selection_);
        const auto visible_selection = trash_selection();
        selected.insert(visible_selection.begin(), visible_selection.end());
        trash_selection_changed_.block();
        trash_model_->clear();
        trash_visible_bytes_ = 0;
        for (const auto &item : visible) {
            const auto iter = trash_model_->append();
            const auto &row = *iter;
            row[result_columns_.key] = item.id;
            row[result_columns_.name] =
                display_path(item.info_missing ? item.id : basename(item.original_path));
            row[result_columns_.location] =
                item.info_missing ? "—" : display_path(Glib::path_get_dirname(item.original_path));
            row[result_columns_.date] =
                item.deleted_at_us ? format_time(*item.deleted_at_us, false) : "—";
            row[result_columns_.timestamp] = item.deleted_at_us.value_or(0);
            row[result_columns_.size] =
                item.type == core::FileType::DIRECTORY ? "—" : format_bytes(item.size);
            row[result_columns_.raw_size] = item.size;
            row[result_columns_.protection_icon] =
                item.is_protected ? "changes-prevent-symbolic" : "";
            row[result_columns_.protection_text] = item.is_protected ? "보호됨" : "";
            trash_visible_bytes_ += item.size;
            if (selected.erase(item.id) != 0U) {
                trash_tree_->get_selection()->select(iter);
            }
        }
        trash_hidden_selection_.clear();
        for (const auto &id : selected) {
            if (trash_items_.count(id) != 0U) {
                trash_hidden_selection_.insert(id);
            }
        }
        update_trash_row_accessibility();
        trash_selection_changed_.unblock();
        trash_message_->set_text("휴지통이 비어 있습니다");
        set_accessible(*trash_message_, trash_message_->get_text());
        trash_state_->set_visible_child(trash_items_.empty() ? "message"
                                        : visible.empty()    ? "filtered-empty"
                                                             : "list");
        update_trash_selection();
    }

    void update_trash_row_accessibility() {
        auto *accessible = trash_tree_->get_accessible()->gobj();
        if (!ATK_IS_TABLE(accessible)) {
            return;
        }
        int index = 0;
        for (const auto &row : trash_model_->children()) {
            if (auto *cell = atk_table_ref_at(ATK_TABLE(accessible), index, 1)) {
                const Glib::ustring name = row[result_columns_.name];
                const Glib::ustring protection = row[result_columns_.protection_text];
                atk_object_set_name(cell, name.c_str());
                atk_object_set_description(cell, protection.c_str());
                g_object_unref(cell);
            }
            ++index;
        }
    }

    std::vector<std::string> trash_selection() const {
        std::vector<std::string> ids;
        for (const auto &path : trash_tree_->get_selection()->get_selected_rows()) {
            if (const auto row = trash_model_->get_iter(path)) {
                ids.push_back((*row)[result_columns_.key]);
            }
        }
        return ids;
    }

    void toggle_trash_protection(const std::string &id) {
        const auto found = trash_items_.find(id);
        if (found == trash_items_.end() || !trash_loaded_ || trash_settings_job_ ||
            !trash_jobs_.empty() || trash_restore_check_) {
            return;
        }
        const bool protect = !found->second.is_protected;
        submit_trash_settings(
            [id, protect](job::Job &) { return trash::set_protected(id, protect); },
            [this, protect](const auto &error) {
                if (error) {
                    show_toast("휴지통 보호 설정을 바꿀 수 없습니다 · " + error->message);
                } else {
                    show_toast(protect ? "보호했습니다" : "보호를 풀었습니다");
                    refresh_trash();
                }
            });
    }

    void update_trash_selection() {
        const auto ids = trash_selection();
        const bool idle =
            trash_loaded_ && trash_jobs_.empty() && !trash_restore_check_ && !trash_settings_job_;
        const bool ready = idle && trash_state_->get_visible_child_name() == "list";
        const bool original =
            ready && !ids.empty() && std::all_of(ids.cbegin(), ids.cend(), [this](const auto &id) {
                return !trash_items_.at(id).info_missing;
            });
        trash_restore_->set_sensitive(original);
        trash_restore_menu_->set_sensitive(ready && !ids.empty());
        trash_delete_->set_sensitive(ready && !ids.empty());
        trash_empty_->set_sensitive(
            idle && std::any_of(trash_items_.begin(), trash_items_.end(),
                                [](const auto &entry) { return !entry.second.is_protected; }));
        if (!in_trash()) {
            return;
        }
        auto text = std::to_string(trash_items_.size()) + "개";
        if (trash_filter_active_) {
            text += " 중 " + std::to_string(trash_model_->children().size()) + "개";
        }
        text += " · " + format_bytes(trash_visible_bytes_);
        if (!ids.empty()) {
            text += " · " + std::to_string(ids.size()) + "개 선택";
        }
        if (trash_policy_.auto_cleanup) {
            text += " · 자동 정리 " + std::to_string(trash_policy_.max_age_days) + "일";
        }
        if (trash_policy_.size_limit) {
            const auto limit = trash_policy_.max_total_bytes;
            if (limit % kTrashGb == 0) {
                text += " · 최대 " + std::to_string(limit / kTrashGb) + " GB";
            } else {
                text += " · 최대 " + format_bytes(limit);
            }
        }
        trash_status_->set_text(text);
        if (trash_loaded_ && ids.size() == 1) {
            const auto found = trash_items_.find(ids.front());
            if (found != trash_items_.end()) {
                const auto &item = found->second;
                sigc::slot<void> restore;
                sigc::slot<void> elsewhere;
                if (original) {
                    restore = [this, id = item.id] { restore_trash({id}, false); };
                }
                if (ready) {
                    elsewhere = [this, id = item.id] { restore_trash({id}, true); };
                }
                sigc::slot<void> protection;
                if (ready) {
                    protection = [this, id = item.id] { toggle_trash_protection(id); };
                }
                panel_->set_trash_target(item.info_missing ? item.id : item.original_path,
                                         item.info_missing, restore, elsewhere, item.is_protected,
                                         protection);
                return;
            }
        }
        panel_->set_trash_target({}, false, {}, {});
    }

    void restore_trash(const std::vector<std::string> &ids, bool elsewhere) {
        if (ids.empty() || !trash_loaded_ || !trash_jobs_.empty() || trash_restore_check_ ||
            (!elsewhere && std::any_of(ids.cbegin(), ids.cend(), [this](const auto &id) {
                return trash_items_.at(id).info_missing;
            }))) {
            return;
        }
        std::optional<std::string> directory;
        if (elsewhere) {
            Gtk::FileChooserDialog dialog(window_, "복원할 폴더 선택",
                                          Gtk::FILE_CHOOSER_ACTION_SELECT_FOLDER);
            dialog.set_modal(true);
            dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
            dialog.add_button("여기에 복원", Gtk::RESPONSE_OK);
            dialog.set_default_response(Gtk::RESPONSE_OK);
            if (const auto *tab = current_tab()) {
                dialog.set_current_folder(tab->history.current());
            }
            if (dialog.run() != Gtk::RESPONSE_OK) {
                return;
            }
            directory = dialog.get_filename();
            if (directory->empty()) {
                return;
            }
        }
        trash_error_->hide();
        trash_restore_check_ = Gio::Cancellable::create();
        std::vector<trash::RestoreRequest> requests;
        requests.reserve(ids.size());
        for (const auto &id : ids) {
            requests.push_back({id, directory});
        }
        auto check = std::make_unique<TrashRestoreCheck>();
        check->requests = std::move(requests);
        check->finish = sigc::mem_fun(*this, &Impl::finish_trash_check);
        const std::unique_ptr<GTask, decltype(&g_object_unref)> task(
            g_task_new(nullptr, trash_restore_check_->gobj(), trash_check_ready, nullptr),
            g_object_unref);
        g_task_set_task_data(task.get(), check.release(), [](gpointer data) {
            const std::unique_ptr<TrashRestoreCheck> owned(static_cast<TrashRestoreCheck *>(data));
        });
        g_task_run_in_thread(task.get(), [](GTask *task, gpointer, gpointer data, GCancellable *) {
            auto &check = *static_cast<TrashRestoreCheck *>(data);
            try {
                check.result = trash::find_conflicts(check.requests);
            } catch (const std::exception &error) {
                check.result = core::make_error(core::ErrorCode::FAILED, error.what());
            }
            g_task_return_boolean(task, TRUE);
        });
        update_trash_selection();
    }

    using TrashConflicts = core::Result<std::vector<std::string>>;
    struct TrashRestoreCheck {
        std::vector<trash::RestoreRequest> requests;
        std::optional<TrashConflicts> result;
        sigc::slot<void(TrashRestoreCheck &)> finish;
    };

    static void trash_check_ready(GObject *, GAsyncResult *result, gpointer) {
        auto *task = G_TASK(result);
        auto &check = *static_cast<TrashRestoreCheck *>(g_task_get_task_data(task));
        if (g_task_propagate_boolean(task, nullptr) && check.finish) {
            check.finish(check);
        }
    }

    void finish_trash_check(TrashRestoreCheck &check) {
        if (shutdown_ || !check.result) {
            return;
        }
        const auto &requests = check.requests;
        const auto &conflicts = *check.result;
        const auto reset = [this] {
            trash_restore_check_.reset();
            update_trash_selection();
        };
        if (!conflicts.ok()) {
            show_band("⚠ 복원을 준비할 수 없습니다 · " + conflicts.error().message, false);
            reset();
            return;
        }
        auto policy = fs::ConflictPolicy::FAIL;
        if (!conflicts.value().empty()) {
            const auto chosen = choose_conflict_policy(conflicts.value().size(), true);
            if (!chosen || shutdown_) {
                reset();
                return;
            }
            policy = *chosen;
        }
        const auto confirmation = policy == fs::ConflictPolicy::OVERWRITE
                                      ? fs::Confirmation::CONFIRMED
                                      : fs::Confirmation::NONE;
        const auto submitted = trash::restore_to(queue_, requests, policy, confirmation);
        if (submitted.ok()) {
            trash_restore_jobs_.emplace(submitted.value(), requests.front().target_dir);
        }
        submit_trash(submitted, "복원");
        reset();
    }

    void confirm_trash_delete(bool all) {
        if (!trash_loaded_ || !trash_jobs_.empty() || trash_restore_check_ || trash_settings_job_) {
            return;
        }
        auto ids = trash_selection();
        std::size_t protected_count = 0;
        if (all) {
            ids.clear();
            for (const auto &[id, item] : trash_items_) {
                if (item.is_protected) {
                    ++protected_count;
                } else {
                    ids.push_back(id);
                }
            }
        } else {
            protected_count = std::count_if(ids.begin(), ids.end(), [this](const auto &id) {
                return trash_items_.at(id).is_protected;
            });
        }
        if (ids.empty()) {
            return;
        }
        std::uint64_t bytes = 0;
        for (const auto &id : ids) {
            bytes += trash_items_.at(id).size;
        }
        const auto &first = trash_items_.at(ids.front());
        const auto name =
            display_path(first.info_missing ? first.id : basename(first.original_path));
        Gtk::MessageDialog dialog(window_, all ? "휴지통을 비울까요?" : "영구 삭제하시겠습니까?",
                                  false, Gtk::MESSAGE_WARNING, Gtk::BUTTONS_NONE, true);
        add_class(dialog, "fs-trash-confirm");
        const auto count = std::to_string(ids.size());
        std::string protection;
        if (protected_count > 0) {
            protection = all ? "보호 항목 " + std::to_string(protected_count) + "개는 남습니다\n"
                             : "⚠ 보호한 항목이 들어 있습니다\n";
        }
        dialog.set_secondary_text(
            protection + count + "개 항목 · " + format_bytes(bytes) +
            "\n삭제하면 되돌릴 수 없습니다.\n" + name +
            (ids.size() > 1 ? " 외 " + std::to_string(ids.size() - 1) + "개" : ""));
        auto *cancel = dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        auto *confirm = dialog.add_button(count + "개 영구 삭제", Gtk::RESPONSE_OK);
        add_class(*confirm, "fs-danger-confirm");
        dialog.set_default_response(Gtk::RESPONSE_CANCEL);
        dialog.set_focus(*cancel);
        dialog.present();
        root_->set_opacity(0.45);
        trash_delete_dialog_ = true;
        const int response = dialog.run();
        trash_delete_dialog_ = false;
        root_->set_opacity(1.0);
        if (response == Gtk::RESPONSE_OK) {
            const auto confirmation = fs::Confirmation::CONFIRMED;
            submit_trash(all ? trash::empty(queue_, confirmation)
                             : trash::delete_items(queue_, ids, confirmation),
                         "영구 삭제");
        }
    }

    void submit_trash(const core::Result<job::JobId> &result, const Glib::ustring &title) {
        if (result.ok()) {
            trash_jobs_.insert(result.value());
            update_trash_selection();
        }
        handle_job_submit(result, title);
    }

    void show_trash_errors(const std::vector<job::ItemResult> &results) {
        std::string details;
        std::size_t count = 0;
        for (const auto &item : results) {
            if (item.error) {
                ++count;
                details += display_path(item.path) + " · " + item.error->message + "\n";
            }
        }
        const auto message = "⚠ " + std::to_string(count) + "개를 복원하지 못했습니다";
        trash_error_message_->set_text(message);
        set_accessible(*trash_error_message_, message);
        trash_error_details_->set_text(details);
        for (auto *child : trash_error_->get_children()) {
            child->show();
        }
        trash_error_->show();
    }

    void open_history() {
        history_dir_ =
            core::canonicalize(Glib::build_filename(Glib::get_user_data_dir(), "filescope"));
        auto result = his::History::open({history_dir_, {}});
        if (!result.ok()) {
            on_history_state(his::State::DISABLED, result.error());
            return;
        }
        history_ = std::move(result).value();
        panel_->set_history(history_.get());
        history_->signal_version_added().connect(
            sigc::mem_fun(*panel_, &ChangePanel::version_added));
        history_->signal_state().connect(sigc::mem_fun(*this, &Impl::on_history_state));
    }

    void on_history_state(his::State state, const std::optional<core::Error> &error) {
        if (state == his::State::DISABLED) {
            for (auto *child : history_band_->get_children()) {
                child->show();
            }
            history_band_->show();
            panel_->set_history(nullptr,
                                display_path(history_dir_) + "\n" +
                                    (error ? error->message : "이력 저장소를 열 수 없습니다"));
            update_status();
        } else if (error) {
            show_band("⚠ 이력 보관 · " + error->message, true);
        }
    }

    void build_bottom() {
        bottom_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        bottom_->set_vexpand(false);
        bottom_->set_size_request(-1, 232);
        add_class(*bottom_, "fs-bottom");
        auto *left = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        bottom_->pack_start(*left, true, true);
        auto *toolbar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        add_class(*toolbar, "fs-bottom-toolbar");
        bottom_switcher_ = Gtk::make_managed<Gtk::StackSwitcher>();
        toolbar->pack_start(*bottom_switcher_, false, false, 8);
        const std::array<std::pair<const char *, LogFilter>, 5> filters{{
            {"전체", LogFilter::ALL},
            {"생성·삭제", LogFilter::CREATE_DELETE},
            {"수정", LogFilter::MODIFY},
            {"이동", LogFilter::MOVE},
            {"속성", LogFilter::ATTRIB},
        }};
        for (const auto &filter : filters) {
            auto *button = Gtk::make_managed<Gtk::ToggleButton>(filter.first);
            add_class(*button, "fs-chip");
            button->set_active(filter.second == LogFilter::ALL);
            button->signal_toggled().connect(
                sigc::bind(sigc::mem_fun(*this, &Impl::set_log_filter), button, filter.second));
            filter_buttons_.push_back(button);
            toolbar->pack_start(*button, false, false);
        }
        log_search_ = Gtk::make_managed<Gtk::SearchEntry>();
        log_search_->set_placeholder_text("경로 거르기");
        set_accessible(*log_search_, "경로 거르기");
        log_search_->set_size_request(200, 26);
        log_search_->signal_search_changed().connect(sigc::mem_fun(*this, &Impl::rebuild_log));
        toolbar->pack_end(*log_search_, false, false, 8);
        left->pack_start(*toolbar, false, false);
        overflow_ = Gtk::make_managed<Gtk::Revealer>();
        auto *overflow_row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*overflow_row, "fs-band");
        add_class(*overflow_row, "quiet");
        overflow_label_ = Gtk::make_managed<Gtk::Label>();
        auto *dismiss = Gtk::make_managed<Gtk::Button>("확인");
        dismiss->signal_clicked().connect([this] { overflow_->set_reveal_child(false); });
        overflow_row->pack_start(*overflow_label_, true, true);
        overflow_row->pack_end(*dismiss, false, false);
        overflow_->add(*overflow_row);
        left->pack_start(*overflow_, false, false);

        bottom_stack_ = Gtk::make_managed<Gtk::Stack>();
        bottom_stack_->set_transition_type(Gtk::STACK_TRANSITION_TYPE_NONE);
        bottom_switcher_->set_stack(*bottom_stack_);
        log_model_ = Gtk::ListStore::create(log_columns_);
        log_tree_ = Gtk::make_managed<Gtk::TreeView>(log_model_);
        set_accessible(*log_tree_, "이벤트 로그 목록");
        log_tree_->set_headers_visible(false);
        log_tree_->append_column("시각", log_columns_.time);
        log_tree_->append_column("이벤트", log_columns_.event);
        log_tree_->append_column("경로", log_columns_.path);
        log_tree_->append_column("값", log_columns_.value);
        log_tree_->get_column(0)->set_fixed_width(118);
        log_tree_->get_column(1)->set_fixed_width(110);
        log_tree_->get_column(3)->set_fixed_width(150);
        for (auto *column : log_tree_->get_columns()) {
            auto *renderer = column->get_first_cell();
            column->set_cell_data_func(*renderer, sigc::mem_fun(*this, &Impl::paint_log_tick));
        }
        log_tree_->signal_row_activated().connect(sigc::mem_fun(*this, &Impl::activate_log));
        log_selection_ = log_tree_->get_selection()->signal_changed().connect([this] {
            const auto row = log_tree_->get_selection()->get_selected();
            if (row) {
                activate_log(Gtk::TreeModel::Path(row), nullptr);
            }
        });
        auto *log_scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        log_scroll->add(*log_tree_);
        bottom_stack_->add(*log_scroll, "log", "이벤트 로그");

        auto *chart_page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        auto *legend = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 12);
        legend->set_margin_start(12);
        legend->set_margin_end(12);
        auto *up = Gtk::make_managed<Gtk::Label>("■ 상승(용량 증가)");
        add_class(*up, "fs-up");
        auto *down = Gtk::make_managed<Gtk::Label>("■ 하락(용량 감소)");
        add_class(*down, "fs-down");
        auto *volume = Gtk::make_managed<Gtk::Label>("거래량: ● 생성 · ▲▼ 수정 · ✕ 삭제");
        add_class(*volume, "fs-dim");
        auto *detach = Gtk::make_managed<Gtk::Button>("새 창으로");
        detach->signal_clicked().connect(sigc::mem_fun(*this, &Impl::open_chart_window));
        legend->pack_start(*up, false, false);
        legend->pack_start(*down, false, false);
        legend->pack_start(*volume, false, false);
        legend->pack_end(*detach, false, false);
        chart_page->pack_start(*legend, false, false);
        chart_ = Gtk::make_managed<CandleChart>(dash_);
        chart_page->pack_start(*chart_, true, true);
        bottom_stack_->add(*chart_page, "chart", "변경량 · 1분봉");
        git_->build_log(*bottom_stack_, *bottom_switcher_);
#if FILESCOPE_HAVE_VTE
        terminal_ = Gtk::make_managed<TerminalPanel>(
            [this](const std::string &path) { navigate(path, true); },
            [this](const std::string &message) { show_toast(message); },
            [this] {
                leave_results();
                if (auto *tab = current_tab()) {
                    if (tab->state->get_visible_child_name() == "empty") {
                        tab->empty_area->grab_focus();
                    } else {
                        tab->tree->grab_focus();
                    }
                }
            });
        bottom_stack_->add(*terminal_, "terminal", "터미널");
        bottom_stack_->property_visible_child_name().signal_changed().connect([this] {
            if (!shutdown_ && bottom_stack_->get_visible_child_name() == "terminal") {
                if (terminal_->empty()) {
                    terminal_->open(terminal_folder());
                }
                terminal_->focus_terminal();
            }
        });
#endif
        const char *preview = g_getenv("FILESCOPE_UI_PREVIEW");
        if (preview != nullptr && std::string(preview) == "chart") {
            window_.signal_map().connect([this] { bottom_stack_->set_visible_child("chart"); });
        }
        left->pack_start(*bottom_stack_, true, true);
        build_session_counts();
        root_->pack_start(*bottom_, false, false);
    }

    void build_session_counts() {
        auto *session = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        add_class(*session, "fs-session");
        auto *title = Gtk::make_managed<Gtk::Label>("이번 세션");
        title->set_xalign(0.0F);
        add_class(*title, "fs-session-title");
        session->pack_start(*title, false, false);
        auto *grid = Gtk::make_managed<Gtk::Grid>();
        grid->set_row_spacing(8);
        grid->set_column_spacing(12);
        const std::array<const char *, 5> labels{{
            "● 생성",
            "▲ 수정",
            "✕ 삭제",
            "→ 이동",
            "◦ 속성",
        }};
        for (std::size_t index = 0; index < labels.size(); ++index) {
            auto *label = Gtk::make_managed<Gtk::Label>(labels[index]);
            label->set_xalign(0.0F);
            auto *value = Gtk::make_managed<Gtk::Label>("0");
            value->set_xalign(0.0F);
            add_class(*value, "fs-figure");
            add_class(*value, "fs-dim");
            set_accessible(*value, Glib::ustring(labels[index]) + " 집계");
            grid->attach(*label, static_cast<int>(index % 2U) * 2, static_cast<int>(index / 2U), 1,
                         1);
            grid->attach(*value, static_cast<int>(index % 2U) * 2 + 1, static_cast<int>(index / 2U),
                         1, 1);
            count_labels_[index] = value;
        }
        session->pack_start(*grid, true, true);
        session_truncated_ = Gtk::make_managed<Gtk::Label>("오래된 기록 일부 제외");
        session_truncated_->set_xalign(0.0F);
        session_truncated_->set_no_show_all(true);
        add_class(*session_truncated_, "fs-dim");
        session->pack_start(*session_truncated_, false, false);
        bottom_->pack_start(*session, false, false);
    }

    void build_status() {
        // design-pending: U-6
        job_box_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*job_box_, "fs-job");
        job_label_ = Gtk::make_managed<Gtk::Label>("작업 준비");
        job_label_->set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
        job_progress_ = Gtk::make_managed<Gtk::ProgressBar>();
        job_progress_->set_hexpand(true);
        job_cancel_ = Gtk::make_managed<Gtk::Button>("취소");
        job_cancel_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::cancel_job));
        job_box_->pack_start(*job_label_, false, false);
        job_box_->pack_start(*job_progress_, true, true);
        job_waiting_ = Gtk::make_managed<Gtk::Button>();
        job_waiting_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::show_waiting_jobs));
        job_box_->pack_start(*job_waiting_, false, false);
        job_box_->pack_start(*job_cancel_, false, false);
        job_box_->show_all();
        job_waiting_->hide();
        job_box_->hide();
        job_box_->signal_size_allocate().connect([this](Gtk::Allocation &allocation) {
            if (job_box_->get_visible()) {
                toast_->set_margin_bottom(kToastBottomMargin + allocation.get_height());
            }
        });
        job_box_->set_no_show_all(true);
        root_->pack_start(*job_box_, false, false);

        status_ = Gtk::make_managed<Gtk::Label>("0개 항목");
        status_->set_xalign(0.0F);
        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
        add_class(*bar, "fs-status");
        disk_free_ = Gtk::make_managed<Gtk::Button>("디스크 사용 가능 —");
        disk_free_->set_tooltip_text("디스크 사용량");
        disk_free_->signal_clicked().connect(sigc::mem_fun(*this, &Impl::open_disk));
        bar->pack_start(*status_, false, false);
        bar->pack_start(*disk_free_, false, false);
        git_->build_status(*bar);
        root_->pack_start(*bar, false, false);
    }

    void connect_models() {
        searcher_->signal_hits().connect(sigc::mem_fun(*this, &Impl::search_hits));
        searcher_->signal_done().connect(sigc::mem_fun(*this, &Impl::search_done));
        queue_state_ = queue_.signal_state().connect(sigc::mem_fun(*this, &Impl::on_job_state));
        queue_progress_ =
            queue_.signal_progress().connect(sigc::mem_fun(*this, &Impl::on_job_progress));
    }

    void load_bookmarks() {
        auto loaded = nav::Bookmarks::load();
        if (loaded.ok()) {
            bookmarks_ = std::move(loaded.value());
        }
        rebuild_bookmarks();
    }

    void rebuild_bookmarks() {
        const auto children = bookmarks_box_->get_children();
        for (Gtk::Widget *child : children) {
            gtk_widget_destroy(child->gobj());
        }
        for (const auto &path : bookmarks_.list()) {
            auto *row = Gtk::make_managed<Gtk::ListBoxRow>();
            auto *label = Gtk::make_managed<Gtk::Label>("☆  " + display_path(path));
            label->set_xalign(0.0F);
            label->set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
            row->add(*label);
            row->set_data("filescope-path", const_cast<char *>(path.c_str()));
            bookmarks_box_->append(*row);
        }
        bookmarks_box_->show_all();
    }

    void activate_bookmark(Gtk::ListBoxRow *row) {
        const int index = row->get_index();
        if (index >= 0 && static_cast<std::size_t>(index) < bookmarks_.list().size()) {
            navigate(bookmarks_.list()[static_cast<std::size_t>(index)], true);
        }
    }

    void create_tab(const std::string &path) {
        leave_results();
        search_->set_text("");
        auto tab = std::make_unique<Tab>(path);
        tab->model = Gtk::ListStore::create(file_columns_);
        tab->tree = Gtk::make_managed<Gtk::TreeView>(tab->model);
        tab->tree->set_headers_visible(true);
        tab->tree->set_enable_search(false);
        set_accessible(*tab->tree, "파일 목록");
        tab->tree->get_selection()->set_mode(Gtk::SELECTION_MULTIPLE);
        tab->tree->append_column("이름", file_columns_.name);
        tab->tree->append_column("크기", file_columns_.size);
        tab->tree->append_column("변동", file_columns_.delta);
        tab->tree->append_column("이벤트", file_columns_.event);
        tab->tree->append_column("수정 시각", file_columns_.modified);
        tab->tree->append_column("권한", file_columns_.mode);
        for (int column : {0, 1}) {
            auto *renderer = dynamic_cast<Gtk::CellRendererText *>(
                tab->tree->get_column(column)->get_first_cell());
            tab->tree->get_column(column)->add_attribute(renderer->property_strikethrough(),
                                                         file_columns_.deleted);
        }
        for (auto *column : tab->tree->get_columns()) {
            auto *renderer = column->get_first_cell();
            column->set_cell_data_func(
                *renderer, sigc::bind(sigc::mem_fun(*this, &Impl::paint_tick), tab.get()));
        }
        tab->tree->get_column(0)->set_expand(true);
        tab->tree->get_column(1)->set_fixed_width(92);
        tab->tree->get_column(2)->set_fixed_width(112);
        tab->tree->get_column(3)->set_fixed_width(96);
        tab->tree->get_column(4)->set_fixed_width(122);
        tab->tree->get_column(5)->set_fixed_width(104);
        build_git_column(*tab);
        tab->tree->signal_row_activated().connect(
            sigc::bind(sigc::mem_fun(*this, &Impl::activate_file), tab.get()));
        tab->selection_changed =
            tab->tree->get_selection()->signal_changed().connect([this, current = tab.get()] {
                if (current && current_tab() == current) {
                    current->scroll_restore.disconnect();
                    update_status();
                    update_panel_target(*current);
                }
            });

        tab->state = Gtk::make_managed<Gtk::Stack>();
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->add(*tab->tree);
        tab->state->add(*scroll, "list");
        auto *empty = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        empty->set_valign(Gtk::ALIGN_CENTER);
        empty->set_halign(Gtk::ALIGN_CENTER);
        auto *empty_title = Gtk::make_managed<Gtk::Label>("이 폴더는 비어 있습니다");
        add_class(*empty_title, "fs-empty-title");
        auto *empty_copy = Gtk::make_managed<Gtk::Label>(
            "감시 중이라 새 파일이 생기면 바로 나타납니다.  touch notes.md");
        add_class(*empty_copy, "fs-empty-copy");
        empty->pack_start(*empty_title, false, false);
        empty->pack_start(*empty_copy, false, false);
        auto *empty_actions = Gtk::make_managed<Gtk::ButtonBox>(Gtk::ORIENTATION_HORIZONTAL);
        auto *new_file = Gtk::make_managed<Gtk::Button>("새 파일");
        auto *new_folder = Gtk::make_managed<Gtk::Button>("새 폴더");
        new_file->signal_clicked().connect([this] { create_entry(false); });
        new_folder->signal_clicked().connect([this] { create_entry(true); });
        empty_actions->add(*new_file);
        empty_actions->add(*new_folder);
        empty->pack_start(*empty_actions, false, false);
        tab->empty_area = Gtk::make_managed<Gtk::EventBox>();
        tab->empty_area->set_visible_window(false);
#if FILESCOPE_HAVE_VTE
        tab->empty_area->set_can_focus(true);
#endif
        tab->empty_area->add(*empty);
        tab->state->add(*tab->empty_area, "empty");
        build_file_menu(*tab);
        auto *loading = Gtk::make_managed<Gtk::Grid>();
        loading->set_valign(Gtk::ALIGN_START);
        loading->set_row_spacing(24);
        loading->set_column_spacing(12);
        loading->set_margin_top(12);
        loading->set_margin_start(12);
        loading->set_margin_end(12);
        set_accessible(*loading, "불러오는 중…");
        const bool motion = Gtk::Settings::get_default()->property_gtk_enable_animations();
        for (int row = 0; row < 9; ++row) {
            for (int column = 0; column < 6; ++column) {
                auto *bar = Gtk::make_managed<Gtk::Box>();
                add_class(*bar, "fs-skeleton");
                if (motion) {
                    add_class(*bar, "animated");
                }
                bar->set_hexpand(true);
                loading->attach(*bar, column, row, 1, 1);
            }
        }
        tab->state->add(*loading, "loading");
        auto *error = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        error->set_valign(Gtk::ALIGN_CENTER);
        error->set_halign(Gtk::ALIGN_CENTER);
        tab->error_label = Gtk::make_managed<Gtk::Label>();
        add_class(*tab->error_label, "fs-empty-copy");
        auto *parent = Gtk::make_managed<Gtk::Button>("상위 폴더로 이동");
        parent->signal_clicked().connect(sigc::mem_fun(*this, &Impl::go_up));
        error->pack_start(*tab->error_label, false, false);
        error->pack_start(*parent, false, false);
        tab->state->add(*error, "error");
        tab->state->set_visible_child("loading");
        auto *tab_label = Gtk::make_managed<Gtk::Label>(display_path(basename(path)));
        notebook_->append_page(*tab->state, *tab_label);
        tabs_.push_back(std::move(tab));
        notebook_->set_current_page(static_cast<int>(tabs_.size() - 1));
        notebook_->show_all();
        load_tab(*tabs_.back());
    }

    static Gtk::MenuItem &append_menu_action(Gtk::Menu &menu, const Glib::ustring &label,
                                             const sigc::slot<void> &action,
                                             const Glib::ustring &shortcut = {}) {
        auto *item = Gtk::make_managed<Gtk::MenuItem>(label);
        if (!shortcut.empty()) {
            const Gtk::AccelKey key(shortcut);
            auto *accel = static_cast<Gtk::AccelLabel *>(item->get_child());
            accel->set_accel(key.get_key(), key.get_mod());
        }
        item->signal_activate().connect(action);
        menu.append(*item);
        return *item;
    }

    void append_create_actions(Gtk::Menu &menu) {
        append_menu_action(menu, "새 파일", [this] { create_entry(false); }, "<Control>n");
        append_menu_action(menu, "새 폴더", [this] { create_entry(true); }, "<Control><Shift>n");
    }

    std::optional<std::string> watched_root(const std::string &path) const {
        if (watcher_) {
            const auto id = watcher_->find_root(path);
            for (const auto &root : watcher_->list_roots()) {
                if (root.id == id) {
                    return root.path;
                }
            }
        }
        return std::nullopt;
    }

    std::optional<std::string> selected_folder(Tab &tab) const {
        const auto selection = tab.tree->get_selection()->get_selected_rows();
        if (selection.size() == 1) {
            if (const auto row = tab.model->get_iter(selection.front());
                row && (*row)[file_columns_.is_dir]) {
                return std::string((*row)[file_columns_.path]);
            }
        }
        return std::nullopt;
    }

    void build_git_column(Tab &tab) {
        auto *renderer = Gtk::make_managed<Gtk::CellRendererText>();
        renderer->property_family() = "monospace";
        renderer->property_size_points() = 12;
        renderer->property_xalign() = 0.5;
        tab.git_column = Gtk::make_managed<Gtk::TreeViewColumn>("Git", *renderer);
        tab.git_column->add_attribute(renderer->property_markup(), file_columns_.git);
        tab.git_column->set_sizing(Gtk::TREE_VIEW_COLUMN_FIXED);
        tab.git_column->set_fixed_width(40);
        tab.git_column->set_visible(false);
        tab.git_heading = Gtk::make_managed<Gtk::Label>("Git");
        tab.git_heading->set_tooltip_text("Git 상태");
        tab.git_heading->show();
        tab.git_column->set_widget(*tab.git_heading);
        tab.tree->insert_column(*tab.git_column, 1);
        tab.tree->set_has_tooltip(true);
        tab.tree->signal_query_tooltip().connect(
            [this, &tab](int x, int y, bool keyboard, const Glib::RefPtr<Gtk::Tooltip> &tip) {
                Gtk::TreeViewColumn *column = nullptr;
                Gtk::TreeModel::Path path;
                if (keyboard) {
                    tab.tree->get_cursor(path, column);
                } else {
                    int bx = 0;
                    int by = 0;
                    int cell_x = 0;
                    int cell_y = 0;
                    tab.tree->convert_widget_to_bin_window_coords(x, y, bx, by);
                    tab.tree->get_path_at_pos(bx, by, path, column, cell_x, cell_y);
                }
                if (column != tab.git_column || path.empty()) {
                    return false;
                }
                const auto row = tab.model->get_iter(path);
                if (!row) {
                    return false;
                }
                const Glib::ustring description = (*row)[file_columns_.git_description];
                tip->set_text(description);
                return !description.empty();
            });
    }

    void refresh_git() {
        auto *tab = current_tab();
        if (!tab) {
            return;
        }
        tab->git_column->set_visible(git_->detected());
        tab->git_heading->set_tooltip_text(
            git_->manual()
                ? "다른 사용자의 저장소라 자동으로 읽지 않습니다. 브랜치 메뉴에서 새로 고침"
                : "Git 상태");
        panel_->set_git_available(git_->has_git() && git_->detected());
        if (!git_->detected()) {
            return;
        }
        auto *table = tab->tree->get_accessible()->gobj();
        int index = 0;
        for (auto &row : tab->model->children()) {
            const auto cell = git_->cell(row[file_columns_.path], row[file_columns_.is_dir]);
            const auto dim = cell.symbol == "?" || cell.symbol == "·";
            const char *style = dim                  ? "foreground='#8a94a3' weight='normal'"
                                : cell.symbol == "U" ? "foreground='#e6e9ee' weight='semibold'"
                                                     : "foreground='#b9c1cc' weight='semibold'";
            const Glib::ustring markup =
                cell.symbol.empty() ? ""
                                    : "<span " + std::string(style) + ">" +
                                          (cell.symbol == "U" ? "⚠U" : cell.symbol) + "</span>";
            if (row.get_value(file_columns_.git) != markup) {
                row[file_columns_.git] = markup;
            }
            if (row.get_value(file_columns_.git_description) != cell.description) {
                row[file_columns_.git_description] = cell.description;
            }
            if (ATK_IS_TABLE(table)) {
                if (auto *accessible = atk_table_ref_at(ATK_TABLE(table), index, 1)) {
                    atk_object_set_name(accessible, cell.description.c_str());
                    g_object_unref(accessible);
                }
            }
            ++index;
        }
    }

    Gtk::Menu *append_editors(Gtk::Menu &menu) {
        auto *item = Gtk::make_managed<Gtk::MenuItem>("편집기로 열기");
        auto *editors = Gtk::make_managed<Gtk::Menu>();
        item->set_submenu(*editors);
        menu.append(*item);
        return editors;
    }

    void create_checkpoint(const std::string &folder) {
        if (!panel_toggle_->get_active()) {
            panel_toggle_->set_active(true);
        }
        panel_->create_checkpoint(folder);
    }

    void create_snapshot(const std::string &folder) {
        panel_toggle_->set_active(true);
        panel_->create_snapshot(folder);
    }

#if FILESCOPE_HAVE_VTE
    std::string terminal_folder() {
        const auto *tab = current_tab();
        return tab ? tab->history.current() : nav::home();
    }

    void open_terminal(const std::string &path) {
        if (terminal_->open(path)) {
            bottom_->show();
            bottom_stack_->set_visible_child(*terminal_);
            terminal_->focus_terminal();
        }
    }
#endif

    void popup_file_menu(Tab &tab, bool on_row, const GdkEvent *event = nullptr) {
        tab.row_paste->set_sensitive(!clipboard_.empty());
        tab.blank_paste->set_sensitive(!clipboard_.empty());
        tab.watch_action->set_visible(static_cast<bool>(watcher_));
        tab.watch_action->set_label(watcher_ && watcher_->find_root(tab.history.current()) != 0
                                        ? "이 폴더 감시 중지"
                                        : "이 폴더 감시 시작");
        auto &menu = on_row ? *tab.menu : *tab.blank_menu;
        const auto folder = selected_folder(tab);
#if FILESCOPE_HAVE_VTE
        tab.terminal_action->set_visible(folder.has_value());
#endif
        tab.checkpoint_action->set_visible(folder.has_value());
        tab.snapshot_action->set_visible(folder.has_value());
        tab.snapshot_action->set_sensitive(history_ && history_->state() != his::State::DISABLED);
        tab.checkpoint_action->set_sensitive(folder && watched_root(*folder).has_value());
        tab.blank_checkpoint_action->set_sensitive(watched_root(tab.history.current()).has_value());
        const auto paths = selected_paths();
        const bool one = on_row && paths.size() == 1;
        tab.git_log_action->set_visible(one && !folder && git_->contains(paths.front()));
        tab.git_log_action->set_sensitive(git_->has_git());
        if (on_row) {
            tab.row_editors->get_attach_widget()->set_sensitive(one);
            if (one) {
                git_->fill_editors(*tab.row_editors, paths.front());
            }
        } else {
            git_->fill_editors(*tab.blank_editors, tab.history.current());
        }
        if (event != nullptr) {
            menu.popup_at_pointer(event);
        } else {
            auto *anchor = tab.state->get_visible_child_name() == "empty"
                               ? static_cast<Gtk::Widget *>(tab.empty_area)
                               : static_cast<Gtk::Widget *>(tab.tree);
            menu.popup_at_widget(anchor, Gdk::GRAVITY_CENTER, Gdk::GRAVITY_NORTH_WEST, nullptr);
            menu.select_first(true);
        }
    }

    void build_file_menu(Tab &tab) {
        tab.menu = std::make_unique<Gtk::Menu>();
        auto &menu = *tab.menu;
        add_class(menu, "fs-file-menu");
        append_menu_action(menu, "기본 앱으로 열기", [this, &tab] {
            const auto rows = tab.tree->get_selection()->get_selected_rows();
            if (rows.size() == 1) {
                activate_file(rows.front(), nullptr, &tab);
            }
        });
        append_menu_action(menu, "텍스트 편집", [this] {
            const auto paths = selected_paths();
            if (paths.size() == 1) {
                edit_text(paths.front());
            }
        });
        tab.row_editors = append_editors(menu);
#if FILESCOPE_HAVE_VTE
        tab.terminal_action = &append_menu_action(menu, "이 폴더에서 터미널 열기", [this, &tab] {
            if (const auto folder = selected_folder(tab)) {
                open_terminal(*folder);
            }
        });
#endif
        tab.git_log_action = &append_menu_action(menu, "Git 로그", [this] {
            const auto paths = selected_paths();
            if (paths.size() == 1) {
                git_->open_log(paths.front());
            }
        });
        append_menu_action(menu, "이름 변경", sigc::mem_fun(*this, &Impl::rename_selected), "F2");
        append_menu_action(menu, "복사", [this] { copy_selection(false); }, "<Control>c");
        append_menu_action(menu, "잘라내기", [this] { copy_selection(true); }, "<Control>x");
        const auto paste = sigc::mem_fun(*this, &Impl::paste_clipboard);
        tab.row_paste = &append_menu_action(menu, "붙여넣기", paste, "<Control>v");
        append_menu_action(menu, "휴지통으로 이동", [this] { remove_selected(false); }, "Delete");
        menu.append(*Gtk::make_managed<Gtk::SeparatorMenuItem>());
        append_create_actions(menu);
        tab.checkpoint_action = &append_menu_action(menu, "체크포인트 만들기…", [this, &tab] {
            if (const auto folder = selected_folder(tab)) {
                create_checkpoint(*folder);
            }
        });
        tab.checkpoint_action->set_tooltip_text("감시 중인 폴더에서만 만들 수 있습니다");
        tab.snapshot_action = &append_menu_action(menu, "스냅샷 만들기…", [this, &tab] {
            if (const auto folder = selected_folder(tab)) {
                create_snapshot(*folder);
            }
        });
        menu.attach_to_widget(*tab.tree);
        menu.show_all();

        tab.blank_menu = std::make_unique<Gtk::Menu>();
        auto &blank = *tab.blank_menu;
        add_class(blank, "fs-file-menu");
        tab.blank_editors = append_editors(blank);
        append_create_actions(blank);
        tab.blank_paste = &append_menu_action(blank, "붙여넣기", paste, "<Control>v");
        append_menu_action(blank, "정리 규칙 실행…", sigc::mem_fun(*this, &Impl::organize));
#if FILESCOPE_HAVE_VTE
        append_menu_action(blank, "이 폴더에서 터미널 열기",
                           [this, &tab] { open_terminal(tab.history.current()); });
#endif
        tab.watch_action = &append_menu_action(blank, "이 폴더 감시 시작",
                                               sigc::mem_fun(*this, &Impl::toggle_folder_watch));
        tab.blank_checkpoint_action =
            &append_menu_action(blank, "체크포인트 만들기…",
                                [this, &tab] { create_checkpoint(tab.history.current()); });
        tab.blank_checkpoint_action->set_tooltip_text("감시 중인 폴더에서만 만들 수 있습니다");
        blank.attach_to_widget(*tab.state);
        blank.show_all();

        tab.tree->signal_popup_menu().connect([this, &tab] {
            popup_file_menu(tab, tab.tree->get_selection()->count_selected_rows() != 0);
            return true;
        });
        tab.tree->signal_button_press_event().connect(
            [this, &tab](GdkEventButton *event) {
                if (event->type != GDK_BUTTON_PRESS || event->button != GDK_BUTTON_SECONDARY) {
                    return false;
                }
                Gtk::TreeModel::Path path;
                const bool on_row = tab.tree->get_path_at_pos(static_cast<int>(event->x),
                                                              static_cast<int>(event->y), path);
                if (on_row) {
                    auto selection = tab.tree->get_selection();
                    if (!selection->is_selected(path)) {
                        tab.tree->set_cursor(path);
                    }
                }
                popup_file_menu(tab, on_row, reinterpret_cast<GdkEvent *>(event));
                return true;
            },
            false);
        tab.empty_area->signal_button_press_event().connect(
            [this, &tab](GdkEventButton *event) {
                if (event->type != GDK_BUTTON_PRESS || event->button != GDK_BUTTON_SECONDARY) {
                    return false;
                }
                popup_file_menu(tab, false, reinterpret_cast<GdkEvent *>(event));
                return true;
            },
            false);
    }

    Tab *current_tab() {
        const int page = notebook_->get_current_page();
        if (page < 0 || static_cast<std::size_t>(page) >= tabs_.size()) {
            return nullptr;
        }
        return tabs_[static_cast<std::size_t>(page)].get();
    }

    void switch_tab(Gtk::Widget *, guint page) {
        if (page < tabs_.size()) {
            close_quick_look(false);
            update_list_monitor(*tabs_[page]);
            search_->set_text("");
            set_session_folder(tabs_[page]->history.current());
            update_navigation(*tabs_[page]);
            update_panel_target(*tabs_[page]);
            update_watch_band();
            update_status();
        }
    }

    void navigate(const std::string &path, bool push, bool keep_disk = false) {
        if (!keep_disk) {
            leave_results();
        }
        search_->set_text("");
        close_address();
        Tab *tab = current_tab();
        if (tab == nullptr) {
            return;
        }
        if (push) {
            tab->pending_change.reset();
            tab->pending_selection.reset();
            tab->pending_history = tab->history;
            tab->pending_history->push(core::canonicalize(path));
        }
        load_tab(*tab);
    }

    void stop_list_monitor() {
        list_refresh_timer_.disconnect();
        list_monitor_changed_.disconnect();
        if (list_monitor_) {
            list_monitor_->cancel();
            list_monitor_.reset();
        }
        list_monitor_path_.clear();
    }

    void update_list_monitor(const Tab &tab) {
        const auto &path = tab.history.current();
        if (tab.pending_history || (watcher_ && watcher_->find_root(path) != 0) ||
            tab.state->get_visible_child_name() == "error") {
            stop_list_monitor();
            return;
        }
        if (path == list_monitor_path_) {
            return;
        }
        stop_list_monitor();
        try {
            list_monitor_ = Gio::File::create_for_path(path)->monitor_directory();
        } catch (const Glib::Error &) {
            return;
        }
        list_monitor_path_ = path;
        list_monitor_changed_ = list_monitor_->signal_changed().connect(
            [this](const Glib::RefPtr<Gio::File> &, const Glib::RefPtr<Gio::File> &,
                   Gio::FileMonitorEvent) {
                git_->refresh_later();
                if (!list_refresh_timer_.connected()) {
                    list_refresh_timer_ = Glib::signal_timeout().connect(
                        [this] {
                            auto *tab = current_tab();
                            if (tab != nullptr && tab->history.current() == list_monitor_path_) {
                                refresh_list(*tab);
                            }
                            return false;
                        },
                        200);
                }
            });
    }

    void refresh_list(Tab &tab) {
        if (!tab.pending_history && can_modify(&tab)) {
            load_tab(tab, true);
        }
    }

    void load_tab(Tab &tab, bool background = false) {
        tab.scroll_restore.disconnect();
        if (tab.pending_history && current_tab() == &tab) {
            close_quick_look(false);
            stop_list_monitor();
        }
        if (tab.cancellable) {
            tab.cancellable->cancel();
        }
        tab.cancellable = Gio::Cancellable::create();
        ++tab.generation;
        if (!background) {
            if (window_.get_focus() == tab.tree) {
                window_.unset_focus();
            }
            tab.state->set_visible_child("loading");
            status_->set_text("불러오는 중…");
            update_navigation(tab);
        }
        if (tab.pending_history && current_tab() == &tab) {
            panel_->set_target({});
        }
        const auto &history = tab.pending_history ? *tab.pending_history : tab.history;
        nav::list_dir_async(
            history.current(), tab.show_hidden, false, tab.cancellable,
            sigc::bind(sigc::mem_fun(*this, &Impl::finish_list), &tab, tab.generation, background));
    }

    void finish_list(core::Result<std::vector<core::Entry>> result, Tab *tab,
                     std::uint64_t generation, bool background) {
        if (shutdown_ || generation != tab->generation) {
            return;
        }
        if (!result.ok()) {
            tab->error_label->set_text(result.error().code == core::ErrorCode::PERMISSION_DENIED
                                           ? "읽을 권한이 없습니다"
                                           : "폴더를 열 수 없습니다");
            tab->state->set_visible_child(tab->pending_history
                                              ? (tab->model->children().empty() ? "empty" : "list")
                                              : "error");
            tab->pending_history.reset();
            tab->pending_selection.reset();
            tab->pending_change.reset();
            if (current_tab() == tab) {
                update_list_monitor(*tab);
                update_navigation(*tab);
                update_status();
                search_->set_text("");
                show_band("⚠ " + tab->error_label->get_text(), false);
            }
            return;
        }
        const bool navigated = tab->pending_history.has_value();
        if (navigated) {
            tab->history = std::move(*tab->pending_history);
            tab->pending_history.reset();
        }
        const auto adjustment = tab->tree->get_vadjustment();
        const double scroll_offset = adjustment->get_value();
        if (background) {
            tab->selection_changed.block();
            const auto selection = tab->tree->get_selection();
            std::unordered_set<std::string> present;
            present.reserve(result.value().size());
            for (const auto &entry : result.value()) {
                present.insert(core::path_join(tab->history.current(), entry.name));
            }
            for (auto iter = tab->rows.begin(); iter != tab->rows.end();) {
                const auto &row = iter->second;
                if (present.count(iter->first) == 0U && !(*row)[file_columns_.deleted] &&
                    !selection->is_selected(row)) {
                    tab->model->erase(row);
                    iter = tab->rows.erase(iter);
                } else {
                    ++iter;
                }
            }
        } else {
            tab->rows.clear();
            tab->model->clear();
        }
        auto entries = std::move(result.value());
        const auto filename_key = [](const std::string &name) {
            const auto folded = Glib::ustring(display_path(name)).casefold();
            return Glib::convert_return_gchar_ptr_to_stdstring(
                g_utf8_collate_key_for_filename(folded.c_str(), -1));
        };
        std::sort(entries.begin(), entries.end(),
                  [&filename_key](const core::Entry &left, const core::Entry &right) {
                      if ((left.type == core::FileType::DIRECTORY) !=
                          (right.type == core::FileType::DIRECTORY)) {
                          return left.type == core::FileType::DIRECTORY;
                      }
                      const int order = filename_key(left.name).compare(filename_key(right.name));
                      return order == 0 ? left.name < right.name : order < 0;
                  });
        // Keep surviving rows so GTK retains selection, cursor, and accessible cells.
        auto next = tab->model->children().begin();
        const auto end = tab->model->children().end();
        for (const auto &entry : entries) {
            const auto path = core::path_join(tab->history.current(), entry.name);
            if (const auto existing = tab->rows.find(path); existing != tab->rows.end()) {
                if (existing->second == next) {
                    ++next;
                } else {
                    tab->model->move(existing->second, next);
                }
                populate_entry(*existing->second, entry);
            } else {
                const auto iter = next == end ? tab->model->append() : tab->model->insert(next);
                (*iter)[file_columns_.name] = display_path(entry.name);
                (*iter)[file_columns_.path] = path;
                tab->rows.emplace(path, iter);
                populate_entry(*iter, entry);
            }
        }
        if (background) {
            tab->selection_changed.unblock();
            if (current_tab() == tab) {
                update_panel_target(*tab);
            }
        }
        const bool empty = tab->model->children().empty();
        tab->state->set_visible_child(empty ? "empty" : "list");
        if (background && !empty && !tab->pending_selection && !tab->pending_change) {
            // shortcut: GTK may validate inserted rows across frames, use a layout completion
            // notification if GTK exposes one.
            tab->scroll_restore = Glib::signal_timeout().connect(
                [adjustment, scroll_offset] {
                    adjustment->set_value(scroll_offset);
                    return false;
                },
                75, Glib::PRIORITY_DEFAULT_IDLE);
        }
        if (tab->pending_selection) {
            if (select_file(*tab, *tab->pending_selection) && current_tab() == tab &&
                tab->tree->get_mapped()) {
                tab->tree->grab_focus();
            }
            tab->pending_selection.reset();
        }
        if (auto change = std::exchange(tab->pending_change, {}); change && current_tab() == tab) {
            focus_change(*tab, *change);
        }
        if (current_tab() == tab) {
            if (navigated && center_->get_visible_child_name() == "disk") {
                disk_view_->open(tab->history.current());
            }
            if (!background) {
                update_navigation(*tab);
                update_watch_band();
            }
            update_list_monitor(*tab);
            refresh_git();
            update_status();
            if (!search_->get_text().empty() && center_->get_visible_child_name() == "folders") {
                start_search();
            }
        }
    }

    void populate_entry(const Gtk::TreeModel::Row &row, const core::Entry &entry) {
        const Glib::ustring size =
            entry.type == core::FileType::DIRECTORY ? "—" : format_bytes(entry.size);
        const Glib::ustring modified = format_time(entry.mtime_ns / 1000, false);
        std::ostringstream mode;
        mode << std::oct << std::setw(4) << std::setfill('0') << (entry.mode & 07777U);
        const Glib::ustring permissions = mode.str();
        const bool is_dir = entry.type == core::FileType::DIRECTORY ||
                            (entry.type == core::FileType::SYMLINK &&
                             entry.target_type == core::FileType::DIRECTORY);
        if (row.get_value(file_columns_.size) != size) {
            row[file_columns_.size] = size;
        }
        if (row.get_value(file_columns_.modified) != modified) {
            row[file_columns_.modified] = modified;
        }
        if (row.get_value(file_columns_.mode) != permissions) {
            row[file_columns_.mode] = permissions;
        }
        if (row.get_value(file_columns_.is_dir) != is_dir) {
            row[file_columns_.is_dir] = is_dir;
        }
        if (row.get_value(file_columns_.delta) != "—") {
            row[file_columns_.delta] = "—";
        }
        if (!row.get_value(file_columns_.event).empty() || row.get_value(file_columns_.deleted)) {
            row[file_columns_.event] = "";
            row[file_columns_.deleted] = false;
            row[file_columns_.tick_start] = 0;
        }
    }

    void update_navigation(Tab &tab) {
        if (current_tab() == &tab) {
            git_->enter(tab.history.current());
            set_session_folder(tab.history.current());
            if (disk_free_cancel_) {
                disk_free_cancel_->cancel();
            }
            disk_free_cancel_ = Gio::Cancellable::create();
            run_worker_task(
                disk_free_cancel_,
                [path = tab.history.current()](GCancellable *) { return disk::usage(path); },
                [this](const auto &usage) {
                    disk_free_->set_label(
                        "디스크 사용 가능 " +
                        (usage ? format_bytes(usage.value().available_bytes) : "—"));
                });
        }
#if FILESCOPE_HAVE_VTE
        terminal_->set_folder(tab.history.current());
#endif
        back_->set_sensitive(tab.history.can_back());
        forward_->set_sensitive(tab.history.can_forward());
        up_->set_sensitive(nav::parent(tab.history.current()).has_value());
        const auto children = breadcrumb_->get_children();
        for (Gtk::Widget *child : children) {
            gtk_widget_destroy(child->gobj());
        }
        const auto crumbs = nav::breadcrumb(tab.history.current());
        for (std::size_t index = 0; index < crumbs.size(); ++index) {
            if (index != 0) {
                breadcrumb_->pack_start(*Gtk::make_managed<Gtk::Label>("›"), false, false);
            }
            auto *button = Gtk::make_managed<Gtk::Button>(
                crumbs[index] == "/" ? "/" : display_path(basename(crumbs[index])));
            button->set_relief(Gtk::RELIEF_NONE);
            button->signal_clicked().connect(
                sigc::bind(sigc::mem_fun(*this, &Impl::navigate), crumbs[index], true, false));
            breadcrumb_->pack_start(*button, false, false);
        }
        auto *address_button = Gtk::make_managed<Gtk::Button>("✎");
        address_button->set_relief(Gtk::RELIEF_NONE);
        set_accessible(*address_button, "경로 표시줄 편집");
        address_button->signal_clicked().connect(sigc::mem_fun(*this, &Impl::edit_address));
        breadcrumb_->pack_start(*address_button, false, false);
        breadcrumb_->show_all();
        show_breadcrumb_end();
        const int page = notebook_->get_current_page();
        if (page >= 0) {
            auto *label = dynamic_cast<Gtk::Label *>(notebook_->get_tab_label(*tab.state));
            if (label != nullptr) {
                label->set_text(display_path(basename(tab.history.current())));
            }
        }
    }

    void show_breadcrumb_end() {
        breadcrumb_scroll_->set_value(breadcrumb_scroll_->get_upper() -
                                      breadcrumb_scroll_->get_page_size());
    }

    void edit_address() {
        auto *tab = current_tab();
        if (tab == nullptr) {
            return;
        }
        location_->set_visible_child("address");
        address_->set_text(display_path(tab->history.current()));
        address_->grab_focus();
        address_->select_region(0, -1);
    }

    void close_address() {
        if (completion_cancel_) {
            completion_cancel_->cancel();
        }
        if (location_->get_visible_child_name() == "address") {
            location_->set_visible_child(in_trash() ? "trash" : "crumbs");
            if (auto *tab = current_tab()) {
                focus_folder(*tab);
            }
        }
    }

    void focus_folder(Tab &tab) {
        if (tab.tree->get_mapped()) {
            tab.tree->grab_focus();
        } else {
            window_.unset_focus();
        }
    }

    void complete_address() {
        if (completion_cancel_) {
            completion_cancel_->cancel();
        }
        completion_model_->clear();
        if (!address_->has_focus()) {
            return;
        }
        completion_cancel_ = Gio::Cancellable::create();
        const Tab *tab = current_tab();
        nav::complete_async(
            address_->get_text(), tab != nullptr && tab->show_hidden, 20, completion_cancel_,
            sigc::bind(sigc::mem_fun(*this, &Impl::finish_completion), completion_cancel_));
    }

    void finish_completion(core::Result<std::vector<std::string>> result,
                           const Glib::RefPtr<Gio::Cancellable> &request) {
        if (shutdown_ || request != completion_cancel_ || request->is_cancelled() || !result.ok()) {
            return;
        }
        for (const auto &path : result.value()) {
            const auto row = *completion_model_->append();
            row[completion_columns_.path] = display_path(path);
            row[completion_columns_.raw] = path;
        }
        completion_->complete();
    }

    void go_back() {
        if (leave_results(true)) {
            return;
        }
        Tab *tab = current_tab();
        if (tab != nullptr && tab->history.can_back()) {
            tab->pending_history = tab->history;
            tab->pending_history->back();
            load_tab(*tab);
        }
    }

    void go_forward() {
        leave_results();
        Tab *tab = current_tab();
        if (tab != nullptr && tab->history.can_forward()) {
            tab->pending_history = tab->history;
            tab->pending_history->forward();
            load_tab(*tab);
        }
    }

    void go_up() {
        Tab *tab = current_tab();
        if (tab == nullptr) {
            return;
        }
        const auto parent = nav::parent(tab->history.current());
        if (parent.has_value()) {
            navigate(parent.value(), true);
        }
    }

    void activate_file(const Gtk::TreeModel::Path &path, Gtk::TreeViewColumn *, Tab *tab) {
        const auto iterator = tab->model->get_iter(path);
        if (!iterator) {
            return;
        }
        const auto &row = *iterator;
        if (row[file_columns_.deleted]) {
            return;
        }
        const std::string selected = row[file_columns_.path];
        if (row[file_columns_.is_dir]) {
            navigate(selected, true);
            return;
        }
        open_default(selected);
    }

    void open_default(const std::string &path) {
        try {
            Gio::AppInfo::launch_default_for_uri(Glib::filename_to_uri(path));
        } catch (const Glib::Error &error) {
            show_band(error.code() == G_IO_ERROR_NOT_SUPPORTED ? "⚠ 기본 앱이 없습니다"
                                                               : "⚠ 파일을 열 수 없습니다",
                      false);
        }
    }

    std::vector<std::string> selected_paths() const {
        if (center_->get_visible_child_name() != "folders") {
            return {};
        }
        const int page = notebook_->get_current_page();
        if (page < 0 || static_cast<std::size_t>(page) >= tabs_.size()) {
            return {};
        }
        const Tab &tab = *tabs_[static_cast<std::size_t>(page)];
        if (!tab.tree->get_sensitive() || tab.state->get_visible_child_name() != "list") {
            return {};
        }
        std::vector<std::string> paths;
        for (const auto &path : tab.tree->get_selection()->get_selected_rows()) {
            const auto iterator = tab.model->get_iter(path);
            if (iterator && !(*iterator)[file_columns_.deleted]) {
                paths.push_back((*iterator)[file_columns_.path]);
            }
        }
        return paths;
    }

    void update_panel_target(const Tab &tab) {
        if (shutdown_ || center_->get_visible_child_name() != "folders") {
            return;
        }
        if (quick_look_ && quick_look_->is_visible()) {
            quick_update_.disconnect();
            quick_update_ =
                Glib::signal_idle().connect(sigc::mem_fun(*this, &Impl::update_quick_look));
        }
        const auto rows = tab.tree->get_selection()->get_selected_rows();
        if (rows.size() != 1) {
            panel_->set_target(rows.empty()
                                   ? ChangePanel::Target{tab.history.current(), true, false, {}, 0}
                                   : ChangePanel::Target{});
            return;
        }
        const auto iter = tab.model->get_iter(rows.front());
        if (iter) {
            const auto &row = *iter;
            const Glib::ustring event = row[file_columns_.event];
            panel_->set_target({row[file_columns_.path], row[file_columns_.is_dir],
                                row[file_columns_.deleted], event.raw(), 0});
        }
    }

    void close_quick_look(bool focus) {
        quick_update_.disconnect();
        if (!quick_look_ || !quick_look_->is_visible()) {
            return;
        }
        quick_preview_->clear();
        quick_look_->hide();
        quick_path_.clear();
        if (focus) {
            window_.present();
            if (auto *tab = current_tab()) {
                tab->tree->grab_focus();
            }
        }
    }

    bool update_quick_look() {
        auto *tab = current_tab();
        if (!tab || center_->get_visible_child_name() != "folders") {
            close_quick_look(false);
            return false;
        }
        const auto rows = tab->tree->get_selection()->get_selected_rows();
        if (rows.empty()) {
            close_quick_look(false);
            return false;
        }
        Gtk::TreeModel::Path cursor;
        Gtk::TreeViewColumn *column = nullptr;
        if (rows.size() > 1) {
            tab->tree->get_cursor(cursor, column);
        }
        if (cursor.empty()) {
            cursor = rows.front();
        }
        const auto row = tab->model->get_iter(cursor);
        if (!row) {
            close_quick_look(false);
            return false;
        }
        const std::string path = (*row)[file_columns_.path];
        const bool deleted = (*row)[file_columns_.deleted];
        const auto name = display_path(basename(path));
        quick_look_->set_title("Quick Look — " + name);
        quick_name_->set_text(name);
        quick_position_->set_text(std::to_string(cursor[0] + 1) + " / " +
                                  std::to_string(tab->model->children().size()));
        quick_open_->set_sensitive(!deleted);
        if (path != quick_path_ || deleted != quick_deleted_) {
            quick_path_ = path;
            quick_deleted_ = deleted;
            quick_preview_->show_file(path, (*row)[file_columns_.is_dir], deleted);
        }
        return false;
    }

    void open_quick_look() {
        if (!quick_look_) {
            quick_look_ = std::make_unique<Gtk::Window>();
            quick_look_->set_transient_for(window_);
            quick_look_->set_default_size(720, 540);
            quick_look_->set_size_request(480, 360);
            quick_look_->set_position(Gtk::WIN_POS_CENTER_ON_PARENT);
            quick_look_->set_focus_on_map(false);
            add_class(*quick_look_, "fs-summary");
            add_class(*quick_look_, "fs-quick-look");
            auto *header = Gtk::make_managed<Gtk::HeaderBar>();
            auto *title = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
            quick_name_ = Gtk::make_managed<Gtk::Label>();
            quick_name_->set_ellipsize(Pango::ELLIPSIZE_END);
            quick_position_ = Gtk::make_managed<Gtk::Label>();
            add_class(*quick_position_, "fs-change-path");
            title->pack_start(*quick_name_);
            title->pack_start(*quick_position_, false, false);
            header->set_custom_title(*title);
            quick_open_ = Gtk::make_managed<Gtk::Button>("기본 프로그램으로 열기");
            auto *close = Gtk::make_managed<Gtk::Button>("닫기");
            add_class(*close, "fs-quick-close");
            set_accessible(*close, "Quick Look 닫기");
            quick_open_->signal_clicked().connect([this] { open_default(quick_path_); });
            close->signal_clicked().connect([this] { close_quick_look(true); });
            header->pack_end(*close);
            header->pack_end(*quick_open_);
            quick_look_->set_titlebar(*header);
            header->show_all();
            quick_preview_ = Gtk::make_managed<Preview>([this] { open_default(quick_path_); });
            add_class(*quick_preview_, "fs-change-body");
            quick_look_->add(*quick_preview_);
            quick_preview_->show();
            quick_look_->signal_delete_event().connect([this](GdkEventAny *) {
                close_quick_look(true);
                return true;
            });
            quick_look_->signal_key_press_event().connect(
                [this](GdkEventKey *event) {
                    if (event->keyval == GDK_KEY_Escape || event->keyval == GDK_KEY_space) {
                        close_quick_look(true);
                        return true;
                    }
                    auto *tab = current_tab();
                    if (tab && (event->keyval == GDK_KEY_Up || event->keyval == GDK_KEY_Down)) {
#if FILESCOPE_HAVE_LIBARCHIVE
                        if (quick_preview_->archive_list_has_focus()) {
                            return false;
                        }
#endif
                        Gtk::TreeModel::Path path;
                        Gtk::TreeViewColumn *column = nullptr;
                        tab->tree->get_cursor(path, column);
                        if (!path.empty()) {
                            const auto next = path[0] + (event->keyval == GDK_KEY_Up ? -1 : 1);
                            if (next >= 0 &&
                                static_cast<std::size_t>(next) < tab->model->children().size()) {
                                path[0] = next;
                                tab->tree->set_cursor(path);
                                tab->tree->scroll_to_row(path);
                            }
                        }
                        return true;
                    }
                    return false;
                },
                false);
        }
        if (auto *tab = current_tab(); tab && tab->tree->get_selection()->count_selected_rows()) {
            quick_look_->show();
            update_quick_look();
        }
    }

    bool on_key(GdkEventKey *event) {
#if FILESCOPE_HAVE_VTE
        const auto mods = event->state & gtk_accelerator_get_default_mod_mask();
        if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK) &&
            gdk_keyval_to_lower(event->keyval) == GDK_KEY_t) {
            open_terminal(terminal_folder());
            return true;
        }
        if (terminal_->has_terminal_focus(window_.get_focus())) {
            gtk_window_propagate_key_event(GTK_WINDOW(window_.gobj()), event);
            return true;
        }
#endif
        if (event->keyval == GDK_KEY_Escape && quick_look_ && quick_look_->is_visible()) {
            close_quick_look(true);
            return true;
        }
        if (center_->get_visible_child_name() == "disk" &&
            location_->get_visible_child_name() != "address" && disk_view_->handle_key(event)) {
            return true;
        }
        if (panel_toggle_->get_active() && panel_->text_key(event)) {
            return true;
        }
        if (event->keyval == GDK_KEY_Escape) {
            const auto *focused = window_.get_focus();
            if (in_trash() && focused == trash_text_filter_) {
                trash_text_filter_->set_text("");
                return true;
            }
            if (open_search_conditions() && focused && focused->is_ancestor(*search_conditions_)) {
                reveal_search_conditions(false);
                search_->grab_focus();
                return true;
            }
            if (location_->get_visible_child_name() == "address") {
                close_address();
                return true;
            }
            if (panel_->cancel_confirmation() || leave_results(true)) {
                return true;
            }
        }
        const bool control = (event->state & GDK_CONTROL_MASK) != 0U;
        const bool shift = (event->state & GDK_SHIFT_MASK) != 0U;
        const bool alt = (event->state & GDK_MOD1_MASK) != 0U;
        if (control && event->keyval == GDK_KEY_t) {
            create_tab(current_tab() == nullptr ? nav::home() : current_tab()->history.current());
            return true;
        }
        if (control && event->keyval == GDK_KEY_l) {
            edit_address();
            return true;
        }
        if (control && gdk_keyval_to_lower(event->keyval) == GDK_KEY_f) {
            if (in_trash() && !shift) {
                trash_text_filter_->grab_focus();
                trash_text_filter_->select_region(0, -1);
                return true;
            }
            if (shift) {
                if (!open_search_conditions()) {
                    toggle_search_conditions();
                }
                return true;
            }
            search_->grab_focus();
            search_->select_region(0, -1);
            return true;
        }
        if (control && event->keyval == GDK_KEY_h) {
            Tab *tab = current_tab();
            if (tab != nullptr) {
                tab->show_hidden = !tab->show_hidden;
                load_tab(*tab);
            }
            return true;
        }
        if (alt && event->keyval == GDK_KEY_Left) {
            go_back();
            return true;
        }
        if (alt && event->keyval == GDK_KEY_Right) {
            go_forward();
            return true;
        }
        if (alt && event->keyval == GDK_KEY_Up) {
            go_up();
            return true;
        }
        auto *focus = window_.get_focus();
        if (event->keyval == GDK_KEY_Tab && !shift) {
            if (focus == search_) {
                search_conditions_button_->grab_focus();
                return true;
            }
            if (focus == search_conditions_button_ && open_search_conditions()) {
                search_modes_.at(static_cast<std::size_t>(search_mode_))->grab_focus();
                return true;
            }
        }
        if ((event->keyval == GDK_KEY_ISO_Left_Tab || (event->keyval == GDK_KEY_Tab && shift)) &&
            std::find(search_modes_.cbegin(), search_modes_.cend(), focus) !=
                search_modes_.cend()) {
            search_conditions_button_->grab_focus();
            return true;
        }
        if (in_trash() && focus == trash_tree_) {
            if (control && !shift && !alt && event->keyval == GDK_KEY_p) {
                const auto selected = trash_selection();
                if (selected.size() == 1) {
                    toggle_trash_protection(selected.front());
                }
                return true;
            }
            if (event->keyval == GDK_KEY_Return || event->keyval == GDK_KEY_KP_Enter) {
                restore_trash(trash_selection(), shift);
                return true;
            }
            if (event->keyval == GDK_KEY_space) {
                Gtk::TreeModel::Path path;
                Gtk::TreeViewColumn *column = nullptr;
                trash_tree_->get_cursor(path, column);
                if (!path.empty()) {
                    const auto selection = trash_tree_->get_selection();
                    if (selection->is_selected(path)) {
                        selection->unselect(path);
                    } else {
                        selection->select(path);
                    }
                }
                return true;
            }
        }
        if (focus == folder_tree_ || (focus != nullptr && focus->is_ancestor(*panel_))) {
            return false;
        }
        if (focus != nullptr && focus->is_ancestor(*bottom_switcher_) &&
            (event->keyval == GDK_KEY_Left || event->keyval == GDK_KEY_Right)) {
            const auto children = bottom_switcher_->get_children();
            auto button = std::find(children.begin(), children.end(), focus);
            if (button != children.end()) {
                const int step = event->keyval == GDK_KEY_Left ? -1 : 1;
                auto next = static_cast<int>(button - children.begin()) + step;
                while (next >= 0 && next < static_cast<int>(children.size())) {
                    if (children[next]->is_visible() && children[next]->is_sensitive()) {
                        children[next]->grab_focus();
                        static_cast<Gtk::Button *>(children[next])->clicked();
                        break;
                    }
                    next += step;
                }
            }
            return true;
        }
        if (focus && bottom_stack_->get_visible_child_name() == "git" &&
            focus->is_ancestor(*bottom_stack_->get_visible_child())) {
            return false;
        }
        if (dynamic_cast<Gtk::Editable *>(focus) != nullptr) {
            return false;
        }
        if (center_->get_visible_child_name() != "folders") {
            return false;
        }
        if (!control && !alt && !shift && event->keyval == GDK_KEY_space) {
            if (auto *tab = current_tab(); tab && focus == tab->tree) {
                if (quick_look_ && quick_look_->is_visible()) {
                    close_quick_look(true);
                } else {
                    open_quick_look();
                }
                return true;
            }
        }
        if (event->keyval == GDK_KEY_Menu || (shift && event->keyval == GDK_KEY_F10)) {
            auto *tab = current_tab();
            if (tab != nullptr && can_modify(tab) &&
                (focus == tab->tree || tab->state->get_visible_child_name() == "empty")) {
                popup_file_menu(*tab, focus == tab->tree &&
                                          tab->tree->get_selection()->count_selected_rows() != 0);
                return true;
            }
        }
        if (control && event->keyval == GDK_KEY_d && current_tab()) {
            const auto result = bookmarks_.add(current_tab()->history.current());
            if (!result.ok() || !bookmarks_.save().ok()) {
                show_band("⚠ 즐겨찾기를 저장할 수 없습니다", false);
            }
            rebuild_bookmarks();
            return true;
        }
        if (event->keyval == GDK_KEY_F4) {
            const auto paths = selected_paths();
            if (paths.size() == 1) {
                edit_text(paths.front());
            }
            return true;
        }
        if (control && event->keyval == GDK_KEY_e) {
            const auto paths = selected_paths();
            if (paths.size() == 1) {
                edit_text(paths.front());
            }
            return true;
        }
        if (event->keyval == GDK_KEY_Delete) {
            remove_selected(shift);
            return true;
        }
        if (event->keyval == GDK_KEY_F2) {
            rename_selected();
            return true;
        }
        if (control && event->keyval == GDK_KEY_c) {
            copy_selection(false);
            return true;
        }
        if (control && event->keyval == GDK_KEY_x) {
            copy_selection(true);
            return true;
        }
        if (control && event->keyval == GDK_KEY_v) {
            paste_clipboard();
            return true;
        }
        if (control && gdk_keyval_to_lower(event->keyval) == GDK_KEY_n) {
            create_entry(shift);
            return true;
        }
        return false;
    }

    void copy_selection(bool cut) {
        clipboard_ = selected_paths();
        clipboard_cut_ = cut;
    }

    void edit_text(const std::string &path) {
        panel_toggle_->set_active(true);
        panel_->open_text(path, true);
    }

    // The title and optional starting value both use GTK text.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    std::optional<std::string> ask_name(const Glib::ustring &title,
                                        const Glib::ustring &initial = {}) {
        // design-pending: U-6
        Gtk::Dialog dialog(title, window_, true);
        dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        dialog.add_button("확인", Gtk::RESPONSE_OK);
        auto *entry = Gtk::make_managed<Gtk::Entry>();
        entry->set_text(initial);
        entry->set_activates_default(true);
        dialog.get_content_area()->pack_start(*entry, false, false, 12);
        dialog.set_default_response(Gtk::RESPONSE_OK);
        dialog.show_all();
        if (dialog.run() != Gtk::RESPONSE_OK) {
            return std::nullopt;
        }
        return entry->get_text();
    }

    void create_entry(bool directory) {
        Tab *tab = current_tab();
        if (!can_modify(tab) || center_->get_visible_child_name() != "folders") {
            return;
        }
        const auto name = ask_name(directory ? "새 폴더" : "새 파일");
        if (!name.has_value()) {
            return;
        }
        const auto result = directory ? fs::create_dir(tab->history.current(), name.value())
                                      : fs::create_file(tab->history.current(), name.value());
        if (!result.ok()) {
            show_band("⚠ 만들 수 없습니다", false);
        } else {
            load_tab(*tab);
        }
    }

    void rename_selected() {
        const auto paths = selected_paths();
        if (paths.size() != 1) {
            return;
        }
        const auto name = ask_name("이름 변경", display_path(basename(paths.front())));
        if (!name.has_value()) {
            return;
        }
        const auto result = fs::rename(paths.front(), name.value());
        if (!result.ok()) {
            show_band("⚠ 이름을 바꿀 수 없습니다", false);
        } else if (current_tab() != nullptr) {
            load_tab(*current_tab());
        }
    }

    void remove_selected(bool permanent) {
        const auto paths = selected_paths();
        if (paths.empty()) {
            return;
        }
        if (!permanent) {
            static_cast<void>(trash_paths(paths));
            return;
        }
        confirm_permanent_delete(paths);
    }

    std::optional<job::JobId> trash_paths(const std::vector<std::string> &paths) {
        auto result = fs::trash_many(queue_, paths);
        if (result) {
            trash_jobs_.insert(result.value());
        }
        handle_job_submit(result, "휴지통으로 이동", true);
        return result ? std::make_optional(result.value()) : std::nullopt;
    }

    bool confirm_permanent_delete(const std::vector<std::string> &paths) {
        if (paths.empty()) {
            return false;
        }
        // design-pending: U-6
        Gtk::MessageDialog dialog(window_, "영구 삭제하시겠습니까?", false, Gtk::MESSAGE_WARNING,
                                  Gtk::BUTTONS_NONE, true);
        dialog.set_secondary_text(std::to_string(paths.size()) + "개 항목 · " +
                                  display_path(basename(paths.front())));
        auto *cancel = dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        dialog.add_button("영구 삭제", Gtk::RESPONSE_OK);
        dialog.set_default_response(Gtk::RESPONSE_CANCEL);
        dialog.set_focus(*cancel);
        if (dialog.run() != Gtk::RESPONSE_OK) {
            return false;
        }
        const auto result = fs::delete_permanently(queue_, paths, fs::Confirmation::CONFIRMED);
        handle_job_submit(result, "영구 삭제");
        return result.ok();
    }

    bool confirm_overwrite(std::size_t count) {
        Gtk::MessageDialog dialog(window_, std::to_string(count) + "개 항목을 덮어씁니다.", false,
                                  Gtk::MESSAGE_WARNING, Gtk::BUTTONS_NONE, true);
        dialog.set_secondary_text("덮어쓴 파일은 감시 중일 때만 이력에 남습니다");
        auto *cancel = dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        auto *overwrite = dialog.add_button("덮어쓰기", Gtk::RESPONSE_OK);
        add_class(*overwrite, "fs-danger-confirm");
        dialog.set_default_response(Gtk::RESPONSE_CANCEL);
        dialog.show_all();
        cancel->grab_focus();
        return dialog.run() == Gtk::RESPONSE_OK;
    }

    std::optional<fs::ConflictPolicy> choose_conflict_policy(std::size_t count, bool restoring) {
        Gtk::Dialog dialog(restoring ? "복원할 위치에 같은 이름이 있습니다" : "같은 이름의 항목",
                           window_, true);
        auto *cancel = dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
        auto *skip = dialog.add_button("건너뛰기", 1);
        auto *keep = dialog.add_button("둘 다 유지", 2);
        auto *overwrite = dialog.add_button(restoring ? "덮어쓰기…" : "덮어쓰기", 3);
        dialog.set_default_response(Gtk::RESPONSE_CANCEL);
        auto text = std::to_string(count) + "개 이름이 겹칩니다";
        if (restoring) {
            text += "\n둘 다 유지하면 이름 (1).확장자 형식으로 복원합니다.";
        }
        auto *label = Gtk::make_managed<Gtk::Label>(text);
        dialog.get_content_area()->pack_start(*label, false, false, 12);
        auto *confirmation = Gtk::make_managed<Gtk::Label>(
            "기존 항목은 영구 삭제하지 않고 휴지통으로 옮긴 뒤 복원합니다");
        confirmation->set_line_wrap(true);
        confirmation->set_no_show_all(true);
        dialog.get_content_area()->pack_start(*confirmation, false, false, 12);
        dialog.show_all();
        for (;;) {
            cancel->grab_focus();
            const int response = dialog.run();
            if (response == 1) {
                return fs::ConflictPolicy::SKIP;
            }
            if (response == 2) {
                return fs::ConflictPolicy::KEEP_BOTH;
            }
            if (response != 3) {
                return std::nullopt;
            }
            if (!restoring) {
                return fs::ConflictPolicy::OVERWRITE;
            }
            confirmation->show();
            skip->hide();
            keep->hide();
            cancel->set_label("돌아가기");
            overwrite->set_label("덮어쓰기");
            add_class(*overwrite, "fs-danger-confirm");
            cancel->grab_focus();
            const int confirmed = dialog.run();
            if (confirmed == 3) {
                return fs::ConflictPolicy::OVERWRITE;
            }
            if (confirmed != Gtk::RESPONSE_CANCEL) {
                return std::nullopt;
            }
            confirmation->hide();
            skip->show();
            keep->show();
            cancel->set_label("취소");
            overwrite->set_label("덮어쓰기…");
            overwrite->get_style_context()->remove_class("fs-danger-confirm");
        }
    }

    void paste_clipboard() {
        Tab *tab = current_tab();
        if (!can_modify(tab) || clipboard_.empty() ||
            center_->get_visible_child_name() != "folders") {
            return;
        }
        fs::ConflictPolicy policy = fs::ConflictPolicy::FAIL;
        const auto conflicts = fs::find_conflicts(clipboard_, tab->history.current());
        if (!conflicts.ok()) {
            show_band("⚠ 붙여넣기를 준비할 수 없습니다", false);
            return;
        }
        if (!conflicts.value().empty()) {
            const auto chosen = choose_conflict_policy(conflicts.value().size(), false);
            if (!chosen) {
                return;
            }
            policy = *chosen;
        }
        if (policy == fs::ConflictPolicy::OVERWRITE &&
            !confirm_overwrite(conflicts.value().size())) {
            return;
        }
        const fs::Confirmation confirmation = policy == fs::ConflictPolicy::OVERWRITE
                                                  ? fs::Confirmation::CONFIRMED
                                                  : fs::Confirmation::NONE;
        const auto result =
            clipboard_cut_
                ? fs::move(queue_, clipboard_, tab->history.current(), policy, confirmation)
                : fs::copy(queue_, clipboard_, tab->history.current(), policy, confirmation);
        handle_job_submit(result, clipboard_cut_ ? "이동" : "복사");
        if (result.ok() && clipboard_cut_) {
            clipboard_.clear();
        }
    }

    void handle_job_submit(const core::Result<job::JobId> &result, const Glib::ustring &title,
                           bool to_trash = false) {
        if (!result.ok()) {
            show_band("⚠ 작업을 시작할 수 없습니다", false);
            return;
        }
        file_jobs_.emplace(result.value(), FileJob{title, to_trash});
        job_result_->set_reveal_child(false);
        if (!active_job_) {
            show_next_job();
        }
        update_waiting_jobs();
    }

    void show_next_job() {
        if (file_jobs_.empty()) {
            active_job_.reset();
            job_pulse_ = false;
            job_box_->hide();
            toast_->set_margin_bottom(kToastBottomMargin);
            return;
        }
        const auto &next = *file_jobs_.begin();
        active_job_ = next.first;
        job_label_->set_text(next.second.title);
        job_cancel_->set_sensitive(true);
        job_progress_->pulse();
        job_pulse_ = true;
        job_box_->show();
    }

    void cancel_job() {
        if (active_job_.has_value()) {
            job_label_->set_text("취소 중…");
            job_cancel_->set_sensitive(false);
            queue_.cancel(active_job_.value());
        }
    }

    void update_waiting_jobs() {
        const auto waiting =
            std::count_if(file_jobs_.begin(), file_jobs_.end(), [this](const auto &job) {
                return job.first != active_job_ && queue_.state(job.first) == job::JobState::QUEUED;
            });
        job_waiting_->set_label("대기 " + std::to_string(waiting) + "개");
        job_waiting_->set_visible(waiting != 0);
    }

    void show_waiting_jobs() {
        Gtk::Dialog dialog("대기 작업", window_, true);
        dialog.add_button("닫기", Gtk::RESPONSE_CLOSE);
        dialog.set_default_response(Gtk::RESPONSE_CLOSE);
        for (const auto &[id, job] : file_jobs_) {
            if (id != active_job_ && queue_.state(id) == job::JobState::QUEUED) {
                auto *cancel = Gtk::make_managed<Gtk::Button>(job.title + " 취소");
                cancel->signal_clicked().connect([this, id, &dialog] {
                    dialog.response(Gtk::RESPONSE_CLOSE);
                    if (queue_.state(id) == job::JobState::QUEUED) {
                        queue_.cancel(id);
                    }
                });
                dialog.get_content_area()->pack_start(*cancel, false, false);
            }
        }
        dialog.show_all();
        dialog.run();
    }

    void on_job_progress(job::JobId id, const job::Progress &progress) {
        if (id != active_job_ || !job_cancel_->get_sensitive()) {
            return;
        }
        if (progress.bytes_total > 0 || progress.items_total > 0) {
            job_pulse_ = false;
            const double fraction = progress.bytes_total > 0
                                        ? static_cast<double>(progress.bytes_done) /
                                              static_cast<double>(progress.bytes_total)
                                        : static_cast<double>(progress.items_done) /
                                              static_cast<double>(progress.items_total);
            job_progress_->set_fraction(std::clamp(fraction, 0.0, 1.0));
        } else {
            job_pulse_ = true;
            job_progress_->pulse();
        }
        if (!progress.current_path.empty()) {
            job_label_->set_text(display_path(progress.current_path));
        }
    }

    void clear_trash_failure() {
        failed_trash_paths_.clear();
        trash_failure_->set_reveal_child(false);
    }

    void show_trash_failure(const std::vector<job::ItemResult> &results) {
        failed_trash_paths_.clear();
        std::string reason;
        for (const auto &item : results) {
            if (item.error && !item.skipped) {
                failed_trash_paths_.push_back(item.path);
                if (reason.empty()) {
                    reason = item.error->code == core::ErrorCode::NOT_SUPPORTED
                                 ? "홈 휴지통으로 옮길 수 없습니다"
                                 : display_path(item.error->message);
                }
            }
        }
        if (!failed_trash_paths_.empty()) {
            trash_failure_label_->set_text("⚠ 휴지통 이동 실패 · " +
                                           std::to_string(failed_trash_paths_.size()) +
                                           "개 항목 · " + reason);
            trash_failure_->set_reveal_child(true);
        }
    }

    void on_job_state(job::JobId id, job::JobState state, const std::optional<core::Error> &error) {
        if (state != job::JobState::DONE && state != job::JobState::FAILED &&
            state != job::JobState::CANCELLED) {
            return;
        }
        if (trash_settings_job_ == id) {
            trash_settings_job_.reset();
            queue_.forget(id);
            std::exchange(trash_settings_done_, {})(error);
            sync_trash_policy();
            update_trash_selection();
            return;
        }
        if (trash_cleanup_job_ == id) {
            finish_trash_cleanup(id, error);
            return;
        }
        if (panel_->finish_text_job(id, error)) {
            queue_.forget(id);
            return;
        }
        const auto file_job = file_jobs_.find(id);
        if (file_job == file_jobs_.end()) {
            return;
        }
        const auto results = queue_.results(id);
        const bool duplicate_trash = disk_view_->finish_trash(id, results);
        const bool trash_job = trash_jobs_.erase(id) != 0U;
        const auto restored = trash_restore_jobs_.extract(id);
        if (trash_job) {
            refresh_trash();
        }
        if (state == job::JobState::FAILED) {
            if (in_trash() && !restored.empty()) {
                show_trash_errors(results);
            } else if (file_job->second.to_trash) {
                show_trash_failure(results);
            } else {
                show_band("⚠ 일부 항목을 처리하지 못했습니다 (" + std::to_string(results.size()) +
                              "개 결과)",
                          false);
            }
        } else if (state == job::JobState::CANCELLED) {
            const auto complete =
                std::count_if(results.begin(), results.end(), [](const job::ItemResult &item) {
                    return !item.error && !item.skipped;
                });
            job_result_label_->set_text("작업을 취소했습니다 · 완료된 항목 " +
                                        std::to_string(complete) + "개");
            job_result_->set_reveal_child(true);
        } else {
            const auto complete =
                std::count_if(results.begin(), results.end(), [](const job::ItemResult &item) {
                    return !item.error && !item.skipped;
                });
            if (!restored.empty() && restored.mapped() && complete > 0) {
                const auto &folder = *restored.mapped();
                show_toast(std::to_string(complete) + "개를 " + display_path(folder) +
                           "에 복원했습니다");
                toast_folder_ = folder;
                toast_action_->show();
            } else {
                if (!duplicate_trash) {
                    show_toast("파일 작업을 완료했습니다");
                }
            }
        }
        if (duplicate_trash) {
            const auto moved = std::count_if(results.begin(), results.end(), [](const auto &item) {
                return !item.error && !item.skipped;
            });
            if (moved > 0) {
                show_toast(std::to_string(moved) + "개를 휴지통으로 옮겼습니다");
                toast_trash_ = true;
                toast_action_->set_label("휴지통 열기");
                toast_action_->show();
            }
        }
        queue_.forget(id);
        file_jobs_.erase(file_job);
        if (active_job_ == id) {
            show_next_job();
        }
        update_waiting_jobs();
        if (current_tab() != nullptr) {
            refresh_list(*current_tab());
        }
    }

    void show_toast(const std::string &message) {
        toast_label_->set_text(message);
        toast_folder_.clear();
        toast_trash_ = false;
        toast_action_->set_label("폴더 열기");
        toast_action_->hide();
        toast_->set_reveal_child(true);
        toast_timer_.disconnect();
        toast_timer_ = Glib::signal_timeout().connect_seconds(
            [this] {
                toast_->set_reveal_child(false);
                return false;
            },
            5);
    }

    void on_events(const std::vector<core::EventPtr> &events) {
        if (history_) {
            history_->record_events(events);
        }
        if (index_) {
            index_->apply_events(events);
        }
        std::vector<core::EventPtr> visible_events;
        visible_events.reserve(events.size());
        bool log_changed = false;
        for (const auto &event : events) {
            const bool excluded = event_in_folder(*event, history_dir_);
            if (!excluded) {
                visible_events.push_back(event);
                log_changed = add_session_event(event) || log_changed;
                if (event->kind == core::EventKind::OVERFLOW) {
                    begin_overflow();
                } else if (event->kind == core::EventKind::RESYNC_DONE) {
                    overflow_state_ = TrayState::RESYNCED;
                    overflow_notice_ = "⚠ " + format_time(event->observed_at_us, false) +
                                       " 대기열이 넘쳐 다시 검사해 맞췄습니다";
                }
            }
            for (auto &tab : tabs_) {
                apply_event(*tab, *event);
            }
            if (excluded) {
                continue;
            }
            const std::int64_t now_ns = g_get_monotonic_time() * 1000;
            if (event->monotonic_ns > 0 && now_ns >= event->monotonic_ns) {
                const auto latency = now_ns - event->monotonic_ns;
                dash_.record_latency(latency);
                g_debug("FileScope event-to-model latency: %" G_GINT64_FORMAT " ns", latency);
            }
        }
        update_status();
        if (visible_events.empty()) {
            return;
        }
        dash_.add_events(visible_events);
        start_tick_timer();
        if (log_changed) {
            rebuild_log();
        }
        panel_->update_events(visible_events);
        git_->events(visible_events);
        if (quick_look_ && quick_look_->is_visible()) {
            update_quick_look();
        }
        update_counts();
        update_metrics();
        update_tray();
        chart_->queue_draw();
        for (CandleChart *chart : detached_charts_) {
            chart->queue_draw();
        }
    }

    bool add_session_event(const core::EventPtr &event) {
        session_events_.push_front(event);
        const bool in_scope = event_in_folder(*event, session_folder_);
        if (in_scope) {
            count_event(session_counts_, event->kind, 1);
            scoped_log_.push_front(event);
            if (scoped_log_.size() > kMaxLogRows) {
                scoped_log_.pop_back();
            }
        }
        bool log_changed = in_scope;
        if (session_events_.size() > kMaxSessionEvents) {
            const auto &oldest = session_events_.back();
            if (event_in_folder(*oldest, session_folder_)) {
                count_event(session_counts_, oldest->kind, -1);
            }
            if (!scoped_log_.empty() && scoped_log_.back() == oldest) {
                scoped_log_.pop_back();
                log_changed = true;
            }
            session_events_.pop_back();
            session_truncated_->show();
        }
        return log_changed;
    }

    void set_session_folder(const std::string &folder) {
        if (session_folder_ == folder) {
            return;
        }
        session_folder_ = folder;
        session_counts_.fill(0);
        scoped_log_.clear();
        for (const auto &event : session_events_) {
            if (event_in_folder(*event, folder)) {
                count_event(session_counts_, event->kind, 1);
                if (scoped_log_.size() < kMaxLogRows) {
                    scoped_log_.push_back(event);
                }
            }
        }
        rebuild_log();
        update_counts();
    }

    void paint_tick(Gtk::CellRenderer *cell, const Gtk::TreeModel::iterator &row, Tab *tab) {
        auto &text = static_cast<Gtk::CellRendererText &>(*cell);
        const bool stale = !tab->tree->get_sensitive();
        const bool deleted = (*row)[file_columns_.deleted];
        text.property_foreground_set() = false;
        if (stale || deleted) {
            text.property_foreground() = "#8a94a3";
        }
        const int direction = (*row)[file_columns_.tick_direction];
        const std::int64_t start = (*row)[file_columns_.tick_start];
        const auto elapsed = g_get_monotonic_time() - start;
        text.property_cell_background_set() = false;
        if (!stale && !tab->tree->get_selection()->is_selected(row)) {
            if (const auto color = tick_color(direction, elapsed)) {
                text.property_cell_background_rgba() = *color;
            }
        }
    }

    void mark_tick(const Gtk::TreeModel::Row &row, int direction) {
        row[file_columns_.tick_direction] = direction;
        row[file_columns_.tick_start] = g_get_monotonic_time();
        if (direction == 0) {
            return;
        }
        start_tick_timer();
    }

    void paint_log_tick(Gtk::CellRenderer *cell, const Gtk::TreeModel::iterator &row) {
        auto &text = static_cast<Gtk::CellRendererText &>(*cell);
        const std::int64_t start = (*row)[log_columns_.tick_start];
        const auto elapsed = g_get_monotonic_time() - start;
        text.property_cell_background_set() = false;
        if (elapsed >= 0 && elapsed < 1200000 &&
            Gtk::Settings::get_default()->property_gtk_enable_animations() &&
            !log_tree_->get_selection()->is_selected(row)) {
            Gdk::RGBA color("#243041");
            color.set_alpha(1.0 - static_cast<double>(elapsed) / 1200000.0);
            text.property_cell_background_rgba() = color;
        }
    }

    void start_tick_timer() {
        last_tick_ = g_get_monotonic_time();
        if (!tick_timer_.connected()) {
            tick_timer_ =
                Glib::signal_timeout().connect(sigc::mem_fun(*this, &Impl::redraw_ticks), 33);
        }
    }

    bool redraw_ticks() {
        if (auto *tab = current_tab()) {
            tab->tree->queue_draw();
        }
        log_tree_->queue_draw();
        if (summary_ && summary_->get_visible()) {
            summary_->redraw_changes();
        }
        return g_get_monotonic_time() - last_tick_ < 13600000;
    }

    void apply_event(Tab &tab, const core::Event &event) {
        const auto &directory = tab.history.current();
        if (event.kind == core::EventKind::RESYNC_DONE) {
            if (watcher_ && watcher_->find_root(directory) == event.watch_id) {
                load_tab(tab);
                if (current_tab() == &tab) {
                    hide_band();
                    overflow_label_->set_text("대기열이 넘쳐 다시 검사해 맞췄습니다 · " +
                                              format_time(event.observed_at_us, false));
                    overflow_->set_reveal_child(true);
                }
            }
            return;
        }
        const auto parent = nav::parent(event.path);
        const auto old_parent = event.old_path.empty() ? std::nullopt : nav::parent(event.old_path);
        const auto name = basename(event.path);
        const bool visible_destination =
            parent == directory && !name.empty() && (tab.show_hidden || name.front() != '.');
        const bool visible_source = old_parent == directory;
        if (!visible_destination && !visible_source) {
            return;
        }
        const auto &source_path = visible_source ? event.old_path : event.path;
        const auto source = tab.rows.find(source_path);
        auto found = source != tab.rows.end() ? source->second : Gtk::TreeModel::iterator{};
        if (!visible_destination || event.kind == core::EventKind::DELETE ||
            event.kind == core::EventKind::MOVED_OUT) {
            if (found) {
                (*found)[file_columns_.deleted] = true;
                (*found)[file_columns_.delta] = "✕ 삭제";
                (*found)[file_columns_.event] = event_label(event.kind);
                mark_tick(*found, -1);
                if (!Gtk::Settings::get_default()->property_gtk_enable_animations().get_value()) {
                    tab.rows.erase(source_path);
                    tab.model->erase(found);
                } else {
                    const Gtk::TreeRowReference reference(tab.model, Gtk::TreeModel::Path(found));
                    Glib::signal_timeout().connect(
                        sigc::bind(sigc::mem_fun(*this, &Impl::remove_deleted_row), &tab,
                                   reference),
                        30600);
                }
            }
        } else {
            const auto destination = tab.rows.find(event.path);
            if (destination != tab.rows.end()) {
                if (!found) {
                    found = destination->second;
                } else if (source_path != event.path) {
                    tab.model->erase(destination->second);
                }
            }
            if (!found &&
                (event.kind == core::EventKind::CREATE || event.kind == core::EventKind::MOVED_IN ||
                 visible_source || old_parent.has_value())) {
                found = tab.model->append();
            }
            if (found) {
                if (source_path != event.path) {
                    tab.rows.erase(source_path);
                }
                tab.rows.insert_or_assign(event.path, found);
                const auto &row = *found;
                row[file_columns_.deleted] = false;
                row[file_columns_.name] = display_path(basename(event.path));
                row[file_columns_.path] = event.path;
                row[file_columns_.is_dir] = event.is_dir;
                if (event.stat.has_value()) {
                    row[file_columns_.size] = format_bytes(event.stat->size);
                }
                row[file_columns_.delta] = format_delta(event);
                if (!event.size_delta && (event.kind == core::EventKind::MODIFY ||
                                          event.kind == core::EventKind::CLOSE_WRITE)) {
                    set_unknown_delta(tab, found);
                }
                row[file_columns_.event] = event_label(event.kind);
                row[file_columns_.modified] = format_time(event.observed_at_us, false);
                const auto delta = event.size_delta.value_or(0);
                const bool created = event.kind == core::EventKind::CREATE ||
                                     event.kind == core::EventKind::MOVED_IN;
                mark_tick(row, created || delta > 0 ? 1 : delta < 0 ? -1 : 0);
            }
        }
        update_list_visibility(tab);
    }

    static void set_unknown_delta(Tab &tab, const Gtk::TreeModel::iterator &row) {
        const auto accessible = tab.tree->get_accessible();
        auto *object = accessible->gobj();
        if (ATK_IS_TABLE(object)) {
            const auto path = Gtk::TreeModel::Path(row);
            if (auto *cell = atk_table_ref_at(ATK_TABLE(object), path[0],
                                              tab.git_column->get_visible() ? 3 : 2)) {
                atk_object_set_name(cell, "변동 알 수 없음");
                g_object_unref(cell);
            }
        }
    }

    bool remove_deleted_row(Tab *tab, const Gtk::TreeRowReference &reference) {
        if (!shutdown_ && reference.is_valid()) {
            const auto path = reference.get_path();
            const auto row = tab->model->get_iter(path);
            if (row && (*row)[file_columns_.deleted]) {
                if (tab->tree->get_selection()->is_selected(path)) {
                    return true;
                }
                const std::string file_path = (*row)[file_columns_.path];
                tab->rows.erase(file_path);
                tab->model->erase(row);
                update_list_visibility(*tab);
                update_status();
            }
        }
        return false;
    }

    static void update_list_visibility(Tab &tab) {
        const auto child = tab.state->get_visible_child_name();
        if (child == "list" || child == "empty") {
            tab.state->set_visible_child(tab.model->children().empty() ? "empty" : "list");
        }
    }

    void on_watch_state(const mon::WatchInfo &info, const std::optional<core::Error> &) {
        auto &previous = watch_states_[info.id];
        const bool resumed =
            previous == mon::WatchState::PAUSED &&
            (info.state == mon::WatchState::ACTIVE || info.state == mon::WatchState::DEGRADED);
        if (history_ &&
            (info.state == mon::WatchState::ACTIVE || info.state == mon::WatchState::DEGRADED) &&
            (previous == mon::WatchState::REGISTERING || previous == mon::WatchState::RESYNCING ||
             previous == mon::WatchState::PAUSED)) {
            history_->scan_root(info.path, info.mode == mon::WatchMode::RECURSIVE);
        }
        if (index_ && previous != info.state) {
            if (watch_active(info) && !core::is_ancestor(nav::home(), info.path)) {
                const auto rows = tree_model_->children();
                const bool exists =
                    std::any_of(rows.begin(), rows.end(), [this, &info](const auto &row) {
                        return std::string(row[tree_columns_.path]) == info.path;
                    });
                if (!exists) {
                    append_folder(tree_model_->append(), info.path);
                }
            }
            if (watch_active(info)) {
                index_->set_watched(info.path, true);
            } else if (info.state == mon::WatchState::STOPPED ||
                       info.state == mon::WatchState::ERROR ||
                       info.state == mon::WatchState::PAUSED) {
                index_->set_watched(info.path, false);
            }
        }
        previous = info.state;
        if (info.state == mon::WatchState::STOPPED) {
            watch_states_.erase(info.id);
            if (info.reason == mon::WatchReason::USER) {
                deleted_roots_.erase(info.path);
                update_watch_band();
                show_toast("감시를 중지했습니다: " + display_path(info.path));
            }
        }
        if (info.reason == mon::WatchReason::ROOT_DELETED) {
            deleted_roots_.insert(info.path);
            overflow_->set_reveal_child(false);
            update_watch_band();
        } else if (info.state == mon::WatchState::DEGRADED ||
                   info.state == mon::WatchState::ERROR) {
            show_band(info.reason == mon::WatchReason::WATCH_LIMIT
                          ? "⚠ 감시 한도 때문에 일부 하위 폴더를 감시하지 못합니다"
                          : "⚠ 감시 중 오류가 발생했습니다",
                      false);
        } else if (info.state == mon::WatchState::ACTIVE) {
            deleted_roots_.erase(info.path);
            g_debug("FileScope watch active");
            dash_.set_root_total(info.id,
                                 info.total_known ? std::optional<std::uint64_t>(info.total_bytes)
                                                  : std::nullopt,
                                 g_get_real_time());
            update_watch_band();
        } else if (info.state == mon::WatchState::RESYNCING) {
            begin_overflow();
            show_band("대기열이 넘쳐 다시 검사하고 있습니다", true);
        }
        if (resumed) {
            for (auto &tab : tabs_) {
                if (tab->pending_history ||
                    watcher_->find_root(tab->history.current()) != info.id) {
                    continue;
                }
                const auto selected = tab->tree->get_selection()->get_selected_rows();
                if (selected.size() == 1) {
                    const auto row = tab->model->get_iter(selected.front());
                    tab->pending_selection = (*row)[file_columns_.path];
                }
                load_tab(*tab);
            }
        }
        if (auto *tab = current_tab()) {
            update_list_monitor(*tab);
        }
        update_metrics();
        update_tray();
    }

    void stop_folder_watch(core::WatchId id) {
        if (watcher_ && !watcher_->remove_root(id)) {
            show_band("⚠ 감시를 중지할 수 없습니다", false);
        }
    }

    void toggle_folder_watch() {
        auto *tab = current_tab();
        if (!watcher_ || tab == nullptr) {
            return;
        }
        const auto &path = tab->history.current();
        if (const auto root = watcher_->find_root(path); root != 0) {
            const auto roots = watcher_->list_roots();
            const auto info = std::find_if(roots.begin(), roots.end(),
                                           [root](const auto &entry) { return entry.id == root; });
            if (info == roots.end()) {
                return;
            }
            if (core::canonicalize(path) != info->path) {
                Gtk::MessageDialog dialog(
                    window_,
                    display_path(info->path) +
                        " 감시를 중지할까요? 하위 폴더 전체의 감시가 꺼집니다",
                    false, Gtk::MESSAGE_WARNING, Gtk::BUTTONS_NONE, true);
                auto *cancel = dialog.add_button("취소", Gtk::RESPONSE_CANCEL);
                dialog.add_button("중지", Gtk::RESPONSE_OK);
                dialog.set_default_response(Gtk::RESPONSE_CANCEL);
                dialog.show_all();
                cancel->grab_focus();
                if (dialog.run() != Gtk::RESPONSE_OK) {
                    return;
                }
            }
            stop_folder_watch(root);
            return;
        }
        const auto result = watcher_->add_root(path, mon::WatchMode::RECURSIVE);
        if (!result.ok()) {
            show_band("⚠ 감시를 시작할 수 없습니다", false);
        } else {
            watch_start_failed_ = false;
            update_list_monitor(*tab);
        }
        update_tray();
    }

    void update_watch_band() {
        auto *tab = current_tab();
        if (!watcher_ || tab == nullptr || tab->state->get_visible_child_name() == "error") {
            return;
        }
        const auto &path = tab->history.current();
        for (const auto &root : deleted_roots_) {
            if (core::is_ancestor(root, path)) {
                tab->tree->set_sensitive(false);
                show_band("⚠ 감시 폴더가 삭제되었습니다", false);
                stale_parent_->show();
                return;
            }
        }
        tab->tree->set_sensitive(true);
        const bool watched = watcher_->find_root(path) != 0;
        if (!watched || watch_start_->get_visible() || stale_parent_->get_visible() ||
            !band_->get_reveal_child()) {
            show_band(watched ? "이 폴더를 감시하고 있습니다" : "이 폴더를 감시하지 않습니다",
                      true);
        }
        watch_start_->set_label(watched ? "감시 중지" : "감시 시작");
        watch_start_->show();
    }

    void show_band(const Glib::ustring &message, bool quiet) {
        watch_start_->hide();
        stale_parent_->hide();
        band_label_->set_text(message);
        if (quiet) {
            add_class(*band_box_, "quiet");
        } else {
            band_box_->get_style_context()->remove_class("quiet");
        }
        band_->set_reveal_child(true);
    }

    static bool can_modify(const Tab *tab) {
        if (tab == nullptr || !tab->tree->get_sensitive()) {
            return false;
        }
        const auto state = tab->state->get_visible_child_name();
        return state == "list" || state == "empty";
    }

    void hide_band() {
        watch_start_->hide();
        stale_parent_->hide();
        band_->set_reveal_child(false);
    }

    void set_log_filter(Gtk::ToggleButton *button, LogFilter filter) {
        if (!button->get_active()) {
            if (log_filter_ == filter) {
                button->set_active(true);
            }
            return;
        }
        log_filter_ = filter;
        for (Gtk::ToggleButton *other : filter_buttons_) {
            if (other != button) {
                other->set_active(false);
            }
        }
        rebuild_log();
    }

    void rebuild_log() {
        const auto selection = log_tree_->get_selection();
        const auto selected = selection->get_selected();
        const std::uint64_t sequence =
            selected ? static_cast<std::uint64_t>((*selected)[log_columns_.sequence]) : 0;
        log_selection_.block();
        log_model_->clear();
        const std::string needle = log_search_->get_text();
        for (const auto &event : scoped_log_) {
            if (!matches_filter(event->kind, log_filter_) ||
                (!needle.empty() && event->path.find(needle) == std::string::npos)) {
                continue;
            }
            const auto iter = log_model_->append();
            const auto &row = *iter;
            row[log_columns_.time] = format_time(event->observed_at_us, true);
            row[log_columns_.event] = event_label(event->kind);
            row[log_columns_.path] = display_path(event->path);
            row[log_columns_.raw_path] = event->path;
            row[log_columns_.sequence] = event->seq;
            row[log_columns_.value] = format_signed_delta(event->size_delta.value_or(0));
            row[log_columns_.tick_start] = event->monotonic_ns / 1000;
            if (event->seq == sequence) {
                selection->select(iter);
            }
        }
        log_selection_.unblock();
    }

    void activate_log(const Gtk::TreeModel::Path &path, Gtk::TreeViewColumn *) {
        const auto iterator = log_model_->get_iter(path);
        Tab *tab = current_tab();
        if (!iterator || tab == nullptr) {
            return;
        }
        const std::string path_key = (*iterator)[log_columns_.raw_path];
        const std::uint64_t sequence = (*iterator)[log_columns_.sequence];
        const auto record =
            std::find_if(scoped_log_.begin(), scoped_log_.end(),
                         [sequence](const auto &event) { return event->seq == sequence; });
        if (record != scoped_log_.end() && !(*record)->is_dir &&
            ((*record)->kind == core::EventKind::DELETE ||
             (*record)->kind == core::EventKind::MOVED_OUT)) {
            select_file(*tab, path_key);
            panel_toggle_->set_active(true);
            panel_->set_target(
                {path_key, false, true, event_label((*record)->kind), (*record)->observed_at_us});
            return;
        }
        if (select_file(*tab, path_key)) {
            return;
        }
        if (const auto directory = nav::parent(path_key);
            directory && *directory != tab->history.current()) {
            navigate(*directory, true);
            tab->pending_selection = path_key;
        }
    }

    static bool select_file(Tab &tab, const std::string &path) {
        const auto row = tab.rows.find(path);
        if (row == tab.rows.end()) {
            return false;
        }
        tab.tree->get_selection()->unselect_all();
        tab.tree->get_selection()->select(row->second);
        tab.tree->scroll_to_row(Gtk::TreeModel::Path(row->second));
        return true;
    }

    void release_tray_hold() {
        if (std::exchange(held_for_tray_, false)) {
            application_->release();
        }
    }

    bool paused() const { return watcher_ && watcher_->paused(); }

    std::uint32_t recent_rate() const {
        return paused() ? 0 : dash_.events_last_minute(g_get_real_time());
    }

    void begin_overflow() {
        if (overflow_state_ != TrayState::RESYNCING) {
            overflow_acknowledged_ = false;
            overflow_state_ = TrayState::RESYNCING;
            overflow_notice_ = "⚠ 대기열이 넘쳐 다시 검사하고 있습니다";
        }
    }

    void update_tray() {
        auto roots = watcher_ ? watcher_->list_roots() : std::vector<mon::WatchInfo>{};
        roots.erase(
            std::remove_if(roots.begin(), roots.end(),
                           [](const auto &root) { return root.state == mon::WatchState::STOPPED; }),
            roots.end());
        const bool error = watch_start_failed_ || !deleted_roots_.empty() ||
                           std::any_of(roots.begin(), roots.end(), [](const auto &root) {
                               return root.state == mon::WatchState::ERROR ||
                                      (root.state == mon::WatchState::DEGRADED &&
                                       root.reason != mon::WatchReason::OVERFLOW);
                           });
        auto state = overflow_acknowledged_ ? TrayState::ACTIVE : overflow_state_;
        if (roots.empty() && !error) {
            state = TrayState::IDLE;
        } else if (paused()) {
            state = TrayState::PAUSED;
        } else if (error) {
            state = TrayState::ERROR;
        }
        std::vector<core::EventPtr> changes;
        const auto limit = std::min(kMaxLogRows, session_events_.size());
        for (std::size_t i = 0; i < limit; ++i) {
            const auto &event = session_events_[i];
            if (event->path.empty() || event->kind == core::EventKind::RESYNC_DONE ||
                event->kind == core::EventKind::UNMOUNT) {
                continue;
            }
            changes.push_back(event);
            if (changes.size() == 5) {
                break;
            }
        }
        const bool can_pause = !roots.empty();
        tray_->update(state, tray_items(state, roots, changes, can_pause));
        if (summary_) {
            const auto notice = error ? "⚠ 감시 중 오류가 발생했습니다" : overflow_notice_;
            summary_->update(state, roots, dash_.counts(), recent_rate(), notice, changes,
                             can_pause);
        }
    }

    void on_tray_action(TrayAction action, const core::EventPtr &event) {
        if (shutdown_) {
            return;
        }
        switch (action) {
        case TrayAction::SUMMARY:
            if (!summary_) {
                summary_ =
                    std::make_unique<SummaryWindow>(sigc::mem_fun(*this, &Impl::on_tray_action),
                                                    sigc::mem_fun(*this, &Impl::stop_folder_watch));
            }
            overflow_acknowledged_ = true;
            update_tray();
            summary_->open();
            break;
        case TrayAction::CHANGE:
        case TrayAction::MAIN:
        case TrayAction::FOLDERS:
            window_.present();
            if (summary_) {
                summary_->hide();
            }
            if (event) {
                open_recent(event);
            }
            break;
        case TrayAction::PAUSE:
            if (watcher_) {
                const bool pause = !paused();
                if (pause) {
                    watcher_->pause();
                } else {
                    watcher_->resume();
                }
                if (history_) {
                    history_->note_pause(pause);
                }
                update_tray();
                update_metrics();
            }
            break;
        case TrayAction::QUIT:
            application_->quit();
            break;
        case TrayAction::INFO:
        case TrayAction::SEPARATOR:
            break;
        }
    }

    void open_recent(const core::EventPtr &event) {
        auto *tab = current_tab();
        const auto directory = nav::parent(event->path);
        if (!tab || !directory) {
            return;
        }
        panel_toggle_->set_active(true);
        const auto name = basename(event->path);
        const bool reveal_hidden = !tab->show_hidden && !name.empty() && name.front() == '.';
        tab->show_hidden = tab->show_hidden || reveal_hidden;
        if (*directory != tab->history.current() || reveal_hidden || tab->pending_history) {
            navigate(*directory, true);
            tab->pending_change = event;
            return;
        }
        focus_change(*tab, *event);
    }

    void focus_change(Tab &tab, const core::Event &event) {
        const bool deleted = event.kind == core::EventKind::DELETE ||
                             event.kind == core::EventKind::MOVED_OUT ||
                             event.kind == core::EventKind::DELETE_SELF;
        if (!select_file(tab, event.path)) {
            tab.tree->get_selection()->unselect_all();
        }
        panel_->set_target(
            {event.path, event.is_dir, deleted, event_label(event.kind), event.observed_at_us});
    }

    void update_counts() {
        const std::array colors{"fs-up", "fs-up", "fs-down", "fs-dim", "fs-dim"};
        for (std::size_t index = 0; index < session_counts_.size(); ++index) {
            auto *label = count_labels_[index];
            const auto value = session_counts_[index];
            label->set_text(std::to_string(value));
            label->get_style_context()->remove_class(colors[index]);
            label->get_style_context()->remove_class("fs-dim");
            add_class(*label, value > 0 ? colors[index] : "fs-dim");
        }
    }

    void update_metrics() {
        const auto roots = watcher_ ? watcher_->list_roots() : std::vector<mon::WatchInfo>{};
        const auto count = std::count_if(roots.begin(), roots.end(), [](const auto &root) {
            return root.state != mon::WatchState::STOPPED;
        });
        const auto latency = dash_.latency_p95_ns();
        std::ostringstream text;
        text << "감시 경로 " << count << "   최근 1분 " << recent_rate();
        if (latency.has_value()) {
            text << "   반영 지연 P95 " << latency.value() / 1000000 << "ms";
        }
        metrics_->set_text(text.str());
        if (summary_ && summary_->get_visible()) {
            summary_->update_rate(recent_rate());
        }
    }

    void update_status() {
        Tab *tab = current_tab();
        if (tab == nullptr) {
            return;
        }
        const std::size_t total = tab->model->children().size();
        const std::size_t selected = tab->tree->get_selection()->count_selected_rows();
        const mon::WatchUsage usage = watcher_ ? watcher_->usage() : mon::WatchUsage{};
        std::ostringstream text;
        text << total << "개 항목 · " << selected << "개 선택        inotify " << usage.used << '/'
             << usage.limit
             << (history_band_->get_visible() ? "        ⚠ 이력 꺼짐" : "        이력 보관");
        status_->set_text(text.str());
    }

    void open_chart_window() {
        if (!chart_windows_.empty()) {
            chart_windows_.front()->present();
            return;
        }
        auto chart_window = std::make_unique<Gtk::Window>();
        chart_window->set_title("FileScope · 변경량 1분봉");
        chart_window->set_default_size(900, 420);
        auto *chart = Gtk::make_managed<CandleChart>(dash_);
        chart_window->add(*chart);
        chart_window->set_transient_for(window_);
        chart_window->signal_delete_event().connect([window = chart_window.get()](GdkEventAny *) {
            window->hide();
            return true;
        });
        chart_window->show_all();
        detached_charts_.push_back(chart);
        chart_windows_.push_back(std::move(chart_window));
    }

    MainWindow &window_;
    Glib::RefPtr<Gtk::Application> application_;
    bool shutdown_ = false;
    std::unique_ptr<GitView> git_;
    std::unique_ptr<Gtk::Window> quick_look_;
    Preview *quick_preview_ = nullptr;
    Gtk::Label *quick_name_ = nullptr;
    Gtk::Label *quick_position_ = nullptr;
    Gtk::Button *quick_open_ = nullptr;
    sigc::connection quick_update_;
    std::string quick_path_;
    bool quick_deleted_ = false;
    Gtk::Box *root_ = nullptr;
    Gtk::HeaderBar *header_ = nullptr;
    Gtk::Button *back_ = nullptr;
    Gtk::Button *forward_ = nullptr;
    Gtk::Button *up_ = nullptr;
    Gtk::Box *breadcrumb_ = nullptr;
    Glib::RefPtr<Gtk::Adjustment> breadcrumb_scroll_;
    Gtk::SearchEntry *search_ = nullptr;
    Gtk::ToggleButton *search_conditions_button_ = nullptr;
    Gtk::Label *search_condition_count_ = nullptr;
    Gtk::Box *folder_page_ = nullptr;
    Gtk::Box *search_page_ = nullptr;
    Gtk::Box *search_bar_ = nullptr;
    Gtk::Revealer *search_conditions_ = nullptr;
    Gtk::Box *search_condition_ranges_ = nullptr;
    Gtk::Entry *search_content_ = nullptr;
    std::array<Gtk::RadioButton *, 3> search_modes_{};
    std::array<Gtk::Entry *, 2> search_sizes_{};
    std::array<Gtk::ComboBoxText *, 2> search_units_{};
    std::array<Gtk::Entry *, 2> search_dates_{};
    Gtk::Label *search_name_hint_ = nullptr;
    Gtk::Button *search_conditions_clear_ = nullptr;
    Gtk::Button *search_retry_ = nullptr;
    Gtk::MenuButton *search_details_ = nullptr;
    Gtk::Label *search_empty_summary_ = nullptr;
    Gtk::Button *search_empty_clear_ = nullptr;
    search::NameMode search_mode_ = search::NameMode::SUBSTRING;
    search::Query search_active_options_;
    sigc::connection search_timer_;
    sigc::connection search_condition_click_;
    Gtk::Stack *location_ = nullptr;
    Gtk::Entry *address_ = nullptr;
    Gtk::Stack *center_ = nullptr;
    std::unique_ptr<search::Searcher> searcher_ = std::make_unique<search::Searcher>();
    search::SearchId search_id_ = 0;
    std::unique_ptr<search::Index> index_;
    sigc::connection index_spinner_timer_;
    std::uint64_t index_search_generation_ = 0;
    std::uint64_t index_pending_ = 0;
    bool indexed_result_ = false;
    bool index_result_stale_ = false;
    Gtk::Label *search_index_tag_ = nullptr;
    Gtk::Button *search_walk_ = nullptr;
    std::optional<search::Summary> search_summary_;
    std::map<Glib::ustring, std::pair<Gtk::ToggleButton *, std::size_t>> search_extensions_;
    Gtk::Box *search_chips_ = nullptr;
    Gtk::Button *search_clear_ = nullptr;
    Gtk::Label *search_title_ = nullptr;
    Gtk::Label *search_status_ = nullptr;
    Gtk::Spinner *search_spinner_ = nullptr;
    Gtk::Button *search_back_ = nullptr;
    Gtk::TreeView *results_tree_ = nullptr;
    Gtk::Stack *search_state_ = nullptr;
    Gtk::Label *search_empty_ = nullptr;
    Glib::RefPtr<Gtk::ListStore> search_model_;
    Glib::RefPtr<Gtk::TreeModelFilter> search_filter_;
    std::string search_root_;
    Glib::ustring search_query_;
    std::size_t search_count_ = 0;
    struct ResultColumns : Gtk::TreeModel::ColumnRecord {
        ResultColumns() {
            add(key);
            add(name);
            add(markup);
            add(location);
            add(size);
            add(date);
            add(extension);
            add(timestamp);
            add(raw_size);
            add(protection_icon);
            add(protection_text);
        }
        Gtk::TreeModelColumn<std::string> key;
        Gtk::TreeModelColumn<Glib::ustring> protection_icon, protection_text;
        Gtk::TreeModelColumn<Glib::ustring> name, markup, location, size, date, extension;
        Gtk::TreeModelColumn<std::int64_t> timestamp;
        Gtk::TreeModelColumn<std::uint64_t> raw_size;
    } result_columns_;

    Gtk::Button *trash_button_ = nullptr;
    Gtk::Button *trash_restore_ = nullptr;
    Gtk::MenuButton *trash_restore_menu_ = nullptr;
    Gtk::Button *trash_delete_ = nullptr;
    Gtk::Button *trash_empty_ = nullptr;
    Gtk::SearchEntry *trash_text_filter_ = nullptr;
    Gtk::MenuButton *trash_dates_button_ = nullptr;
    std::array<Gtk::Entry *, 2> trash_dates_{};
    std::array<Gtk::RadioButton *, 5> trash_date_presets_{};
    std::size_t trash_date_range_ = 0;
    bool trash_loaded_ = false;
    bool trash_filter_active_ = false;
    std::uint64_t trash_visible_bytes_ = 0;
    Gtk::Label *trash_status_ = nullptr;
    Gtk::MenuButton *trash_settings_button_ = nullptr;
    Gtk::Label *trash_policy_warning_ = nullptr;
    Gtk::Box *trash_policy_controls_ = nullptr;
    Gtk::Box *trash_policy_confirmation_ = nullptr;
    Gtk::Button *trash_policy_cancel_ = nullptr;
    Gtk::Switch *trash_age_switch_ = nullptr;
    Gtk::Switch *trash_size_switch_ = nullptr;
    Gtk::SpinButton *trash_age_days_ = nullptr;
    Gtk::SpinButton *trash_size_value_ = nullptr;
    Gtk::ComboBoxText *trash_size_unit_ = nullptr;
    trash::Policy trash_policy_;
    std::optional<trash::Policy> trash_policy_candidate_;
    std::optional<job::JobId> trash_settings_job_;
    std::optional<job::JobId> trash_cleanup_job_;
    std::function<void(const std::optional<core::Error> &)> trash_settings_done_;
    sigc::connection trash_cleanup_timer_;
    bool trash_policy_syncing_ = false;
    bool trash_policy_gb_ = true;
    bool trash_cleanup_size_limit_ = false;
    bool trash_delete_dialog_ = false;
    Gtk::Label *trash_message_ = nullptr;
    Gtk::Button *trash_retry_ = nullptr;
    Gtk::TreeView *trash_tree_ = nullptr;
    Gtk::Box *trash_error_ = nullptr;
    Gtk::Label *trash_error_message_ = nullptr;
    Gtk::Label *trash_error_details_ = nullptr;
    Gtk::Stack *trash_state_ = nullptr;
    Glib::RefPtr<Gtk::ListStore> trash_model_;
    sigc::connection trash_selection_changed_;
    Glib::RefPtr<Gio::Cancellable> trash_cancel_;
    Glib::RefPtr<Gio::Cancellable> trash_restore_check_;
    std::unordered_set<job::JobId> trash_jobs_;
    std::unordered_map<job::JobId, std::optional<std::string>> trash_restore_jobs_;
    std::unordered_map<std::string, trash::Item> trash_items_;
    std::unordered_set<std::string> trash_hidden_selection_;
    struct CompletionColumns : Gtk::TreeModel::ColumnRecord {
        CompletionColumns() {
            add(path);
            add(raw);
        }
        Gtk::TreeModelColumn<Glib::ustring> path;
        Gtk::TreeModelColumn<std::string> raw;
    } completion_columns_;
    Glib::RefPtr<Gtk::EntryCompletion> completion_;
    Glib::RefPtr<Gtk::ListStore> completion_model_;
    Glib::RefPtr<Gio::Cancellable> completion_cancel_;
    Gtk::Label *metrics_ = nullptr;
    Gtk::ToggleButton *panel_toggle_ = nullptr;
    ChangePanel *panel_ = nullptr;
    Gtk::Box *history_band_ = nullptr;
    Gtk::Paned *content_ = nullptr;
    Gtk::Box *sidebar_ = nullptr;
    Gtk::ListBox *bookmarks_box_ = nullptr;
    Gtk::TreeView *folder_tree_ = nullptr;
    std::unique_ptr<Gtk::Menu> index_menu_;
    struct FolderColumns : Gtk::TreeModel::ColumnRecord {
        FolderColumns() {
            add(name);
            add(path);
            add(loaded);
            add(index_status);
            add(index_details);
        }
        Gtk::TreeModelColumn<Glib::ustring> name, index_status, index_details;
        Gtk::TreeModelColumn<std::string> path;
        Gtk::TreeModelColumn<bool> loaded;
    } tree_columns_;
    Glib::RefPtr<Gtk::TreeStore> tree_model_;
    Glib::RefPtr<Gio::Cancellable> tree_cancel_;
    Gtk::Revealer *band_ = nullptr;
    Gtk::Box *band_box_ = nullptr;
    Gtk::Label *band_label_ = nullptr;
    Gtk::Revealer *job_result_ = nullptr;
    Gtk::Label *job_result_label_ = nullptr;
    Gtk::Revealer *trash_failure_ = nullptr;
    Gtk::Label *trash_failure_label_ = nullptr;
    std::vector<std::string> failed_trash_paths_;
    Gtk::Button *watch_start_ = nullptr;
    Gtk::Button *stale_parent_ = nullptr;
    Gtk::Notebook *notebook_ = nullptr;
    Gtk::Box *bottom_ = nullptr;
    Gtk::StackSwitcher *bottom_switcher_ = nullptr;
    Gtk::Stack *bottom_stack_ = nullptr;
#if FILESCOPE_HAVE_VTE
    TerminalPanel *terminal_ = nullptr;
#endif
    Gtk::SearchEntry *log_search_ = nullptr;
    Gtk::TreeView *log_tree_ = nullptr;
    CandleChart *chart_ = nullptr;
    Gtk::Label *status_ = nullptr;
    Gtk::Button *disk_free_ = nullptr;
    Glib::RefPtr<Gio::Cancellable> disk_free_cancel_;
    std::unique_ptr<disk::Analyzer> disk_analyzer_ = std::make_unique<disk::Analyzer>();
    std::unique_ptr<disk::DuplicateFinder> duplicate_finder_ =
        std::make_unique<disk::DuplicateFinder>();
    DiskView *disk_view_ = nullptr;
    Gtk::Revealer *overflow_ = nullptr;
    Gtk::Label *overflow_label_ = nullptr;
    Gtk::Revealer *toast_ = nullptr;
    Gtk::Label *toast_label_ = nullptr;
    Gtk::Button *toast_action_ = nullptr;
    std::string toast_folder_;
    bool toast_trash_ = false;
    Gtk::Box *job_box_ = nullptr;
    Gtk::Label *job_label_ = nullptr;
    Gtk::ProgressBar *job_progress_ = nullptr;
    Gtk::Button *job_cancel_ = nullptr;
    Gtk::Button *job_waiting_ = nullptr;
    std::array<Gtk::Label *, 5> count_labels_{};
    Gtk::Label *session_truncated_ = nullptr;
    std::vector<Gtk::ToggleButton *> filter_buttons_;
    FileColumns file_columns_;
    LogColumns log_columns_;
    Glib::RefPtr<Gtk::ListStore> log_model_;
    std::vector<std::unique_ptr<Tab>> tabs_;
    nav::Bookmarks bookmarks_;
    std::unique_ptr<mon::Watcher> watcher_;
    std::unique_ptr<his::History> history_;
    std::string history_dir_;
    std::unordered_map<core::WatchId, mon::WatchState> watch_states_;
    std::unordered_set<std::string> deleted_roots_;
    job::JobQueue queue_;
    dash::Dash dash_;
    sigc::connection watcher_events_;
    sigc::connection log_selection_;
    sigc::connection tick_timer_;
    sigc::connection metrics_timer_;
    sigc::connection toast_timer_;
    std::int64_t last_tick_ = 0;
    sigc::connection watcher_state_;
    sigc::connection queue_state_;
    sigc::connection queue_progress_;
    Glib::RefPtr<Gio::FileMonitor> list_monitor_;
    std::string list_monitor_path_;
    sigc::connection list_monitor_changed_;
    sigc::connection list_refresh_timer_;
    std::deque<core::EventPtr> session_events_;
    std::deque<core::EventPtr> scoped_log_;
    std::string session_folder_;
    std::array<int, 5> session_counts_{};
    LogFilter log_filter_ = LogFilter::ALL;
    std::vector<std::string> clipboard_;
    bool clipboard_cut_ = false;
    std::optional<job::JobId> active_job_;
    struct FileJob {
        Glib::ustring title;
        bool to_trash;
    };
    std::map<job::JobId, FileJob> file_jobs_;
    bool job_pulse_ = false;
    std::vector<std::unique_ptr<Gtk::Window>> chart_windows_;
    std::vector<CandleChart *> detached_charts_;
    std::unique_ptr<Tray> tray_;
    std::unique_ptr<SummaryWindow> summary_;
    bool held_for_tray_ = false;
    bool watch_start_failed_ = false;
    bool overflow_acknowledged_ = false;
    TrayState overflow_state_ = TrayState::ACTIVE;
    std::string overflow_notice_;
};

core::Result<std::unique_ptr<MainWindow>>
MainWindow::create(const Glib::RefPtr<Gtk::Application> &app) {
    try {
        return std::make_unique<MainWindow>(app);
    } catch (const Glib::Error &error) {
        return core::error_from_glib(error);
    } catch (const std::exception &error) {
        return core::make_error(core::ErrorCode::FAILED, error.what());
    }
}

MainWindow::MainWindow(const Glib::RefPtr<Gtk::Application> &app)
    : Gtk::ApplicationWindow(app), impl_(std::make_unique<Impl>(*this, app)) {}

MainWindow::~MainWindow() { shutdown(); }

void MainWindow::shutdown() {
    if (impl_) {
        impl_->shutdown();
    }
}

} // namespace filescope::ui
