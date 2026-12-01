#include "ui/change_panel.hpp"
#include "ui/preview.hpp"

#include <gdk/gdkkeysyms.h>
#include <giomm/appinfo.h>
#include <sys/stat.h>
#include <unordered_map>
#include <unordered_set>

#include "core/path.hpp"
#include "diff/diff.hpp"
#include "pre/pre.hpp"

#if FILESCOPE_HAVE_LIBARCHIVE
#include "arc/arc.hpp"
#endif

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <sstream>
#include <utility>

#include <giomm/contenttype.h>
#include <gtkmm.h>

namespace filescope::ui {
namespace {

using namespace presentation;

struct Unref {
    void operator()(void *object) const noexcept { g_object_unref(object); }
};

using Pixbuf = std::unique_ptr<GdkPixbuf, Unref>;

struct TextRun {
    diff::LineOp op;
    bool heading;
    std::string text;
};

struct Comparison {
    diff::ContentKind kind = diff::ContentKind::BINARY;
    std::string summary;
    std::vector<TextRun> text;
    Pixbuf before;
    Pixbuf after;
    diff::ImageDiff image;
    std::optional<diff::BinaryDiff> binary;
#if FILESCOPE_HAVE_LIBARCHIVE
    bool paragraphs = false;
    std::string document_error;
#endif
};

// The stored byte limit alone cannot bound the memory needed to decode a PNG.
void check_image_size(GdkPixbufLoader *loader, int width, int height, gboolean *oversized) {
    constexpr std::int64_t kMaxPixels = 16LL * 1024 * 1024;
    if (width <= 0 || height <= 0 || static_cast<std::int64_t>(width) * height > kMaxPixels) {
        *oversized = TRUE;
        gdk_pixbuf_loader_set_size(loader, 1, 1);
    }
}

Pixbuf decode_image(const std::string &bytes) {
    const std::unique_ptr<GdkPixbufLoader, Unref> loader(gdk_pixbuf_loader_new());
    gboolean oversized = FALSE;
    g_signal_connect(loader.get(), "size-prepared", G_CALLBACK(check_image_size), &oversized);
    const auto *data = reinterpret_cast<const guchar *>(bytes.data());
    const bool written = gdk_pixbuf_loader_write(loader.get(), data, bytes.size(), nullptr);
    const bool closed = gdk_pixbuf_loader_close(loader.get(), nullptr);
    if (!written || !closed || oversized) {
        return {};
    }
    auto *image = gdk_pixbuf_loader_get_pixbuf(loader.get());
    return Pixbuf(image ? gdk_pixbuf_add_alpha(image, FALSE, 0, 0, 0) : nullptr);
}

diff::ImageView image_view(const Pixbuf &image) {
    return {static_cast<std::uint32_t>(gdk_pixbuf_get_width(image.get())),
            static_cast<std::uint32_t>(gdk_pixbuf_get_height(image.get())),
            static_cast<std::size_t>(gdk_pixbuf_get_rowstride(image.get())),
            gdk_pixbuf_read_pixels(image.get())};
}

std::string dimensions(const Pixbuf &image) {
    const auto view = image_view(image);
    return std::to_string(view.width) + " × " + std::to_string(view.height);
}

void add_text_run(Comparison &comparison, diff::LineOp op, bool heading, std::string line) {
    // Batch adjacent lines without delaying the next main-loop dispatch.
    if (comparison.text.empty() || comparison.text.back().op != op ||
        comparison.text.back().heading != heading ||
        comparison.text.back().text.size() + line.size() > 4096) {
        comparison.text.push_back({op, heading, std::move(line)});
    } else {
        comparison.text.back().text += line;
    }
}

std::string numbered_line(const diff::Line &line) {
    std::ostringstream text;
    const char *symbol = line.op == diff::LineOp::ADD      ? "+"
                         : line.op == diff::LineOp::DELETE ? "−"
                                                           : " ";
    text << std::setw(5) << (line.old_number ? std::to_string(line.old_number) : "") << ' '
         << std::setw(5) << (line.new_number ? std::to_string(line.new_number) : "") << ' '
         << symbol << ' ' << line.text << '\n';
    return text.str();
}

Comparison compare_text(const std::string &before, const std::string &after, bool first,
                        GCancellable *cancel) {
    Comparison comparison;
    comparison.kind = diff::ContentKind::TEXT;
    // A first version has no edit-distance limit: each line is an insertion.
    if (first) {
        std::uint32_t number = 0;
        for (std::size_t start = 0; start < after.size();) {
            if (g_cancellable_is_cancelled(cancel)) {
                return {};
            }
            const auto end = after.find('\n', start);
            add_text_run(
                comparison, diff::LineOp::ADD, false,
                numbered_line({diff::LineOp::ADD, 0, ++number, after.substr(start, end - start)}));
            start = end == std::string::npos ? after.size() : end + 1;
        }
        comparison.summary = "새 파일 · 이전 버전 없음 · +" + std::to_string(number) + " 줄 추가";
        if (!after.empty() && after.back() != '\n') {
            add_text_run(comparison, diff::LineOp::CONTEXT, true,
                         "현재 버전의 마지막 줄바꿈 없음\n");
        }
        return comparison;
    }
    const auto result = diff::diff_lines(before, after);
    if (!result.ok()) {
        comparison.summary = "줄 Diff를 표시할 수 없습니다 · " + result.error().message;
        return comparison;
    }
    const auto &diff = result.value();
    comparison.summary = "+" + std::to_string(diff.added) + " 줄 추가    −" +
                         std::to_string(diff.deleted) + " 줄 삭제";
    if (diff.too_complex) {
        comparison.summary += " · 변경 범위가 커서 줄 Diff를 생략했습니다";
    } else if (diff.hunks.empty()) {
        comparison.summary += " · 내용이 같습니다";
    }
    for (const auto &hunk : diff.hunks) {
        add_text_run(comparison, diff::LineOp::CONTEXT, true,
                     "@@ -" + std::to_string(hunk.old_start) + "," +
                         std::to_string(hunk.old_count) + " +" + std::to_string(hunk.new_start) +
                         "," + std::to_string(hunk.new_count) + " @@\n");
        for (const auto &line : hunk.lines) {
            if (g_cancellable_is_cancelled(cancel)) {
                return {};
            }
            add_text_run(comparison, line.op, false, numbered_line(line));
        }
    }
    if (diff.old_missing_newline || diff.new_missing_newline) {
        add_text_run(comparison, diff::LineOp::CONTEXT, true,
                     std::string(diff.old_missing_newline && diff.new_missing_newline ? "두 버전의"
                                 : diff.old_missing_newline ? "이전 버전의"
                                                            : "현재 버전의") +
                         " 마지막 줄바꿈 없음\n");
    }
    return comparison;
}

#if FILESCOPE_HAVE_LIBARCHIVE
core::Result<std::string> read_paragraph_lines(const std::string &bytes) {
    const auto paragraphs = arc::document_paragraphs(bytes);
    if (!paragraphs) {
        return paragraphs.error();
    }
    std::string lines;
    for (const auto &paragraph : paragraphs.value()) {
        // Keep document line breaks inside the paragraph's diff line.
        for (const char ch : paragraph) {
            if (ch == '\n' || ch == '\r') {
                lines += "\u2028";
            } else {
                lines += ch;
            }
        }
        lines += '\n';
    }
    return lines;
}
#endif

Comparison compare_content(const std::optional<std::string> &old_bytes, const std::string &after,
#if FILESCOPE_HAVE_LIBARCHIVE
                           bool document,
#endif
                           GCancellable *cancel) {
    const std::string empty;
    const auto &before = old_bytes ? *old_bytes : empty;
    const auto kind = diff::classify(after);
    const auto old_kind = diff::classify(before);
    if (kind == diff::ContentKind::TEXT && old_kind == kind) {
        return compare_text(before, after, !old_bytes, cancel);
    }
    Comparison comparison;
#if FILESCOPE_HAVE_LIBARCHIVE
    if (document && old_bytes && kind == diff::ContentKind::BINARY && old_kind == kind) {
        auto old_lines = read_paragraph_lines(before);
        if (g_cancellable_is_cancelled(cancel)) {
            return {};
        }
        if (!old_lines) {
            comparison.document_error = old_lines.error().message;
        } else {
            auto new_lines = read_paragraph_lines(after);
            if (new_lines) {
                comparison = compare_text(old_lines.value(), new_lines.value(), false, cancel);
                comparison.paragraphs = true;
                return comparison;
            }
            comparison.document_error = new_lines.error().message;
        }
    }
#endif
    if (kind == diff::ContentKind::IMAGE && (!old_bytes || old_kind == kind)) {
        comparison.kind = kind;
        comparison.before = old_bytes ? decode_image(before) : Pixbuf{};
        if (!g_cancellable_is_cancelled(cancel)) {
            comparison.after = decode_image(after);
        }
        if (!comparison.after || (old_bytes && !comparison.before)) {
            comparison.summary = "이미지를 읽을 수 없거나 해상도 한도를 초과했습니다";
        } else if (comparison.before) {
            diff::ImageOptions options;
            options.max_regions = std::numeric_limits<std::uint32_t>::max();
            auto result = diff::compare_images(image_view(comparison.before),
                                               image_view(comparison.after), options);
            if (result.ok()) {
                comparison.image = std::move(result).value();
            }
        }
    } else if (old_bytes) {
        comparison.binary = diff::compare_binary(before, after);
    }
    return comparison;
}

class ImageComparison final : public Gtk::DrawingArea {
  public:
    ImageComparison(Comparison comparison, Gtk::Scale &slider)
        : comparison_(std::move(comparison)), slider_(slider) {
        set_size_request(-1, 180);
        get_accessible()->set_name("이미지 비교");
        get_accessible()->set_description("바뀐 영역 점선 상자 " +
                                          std::to_string(comparison_.image.regions.size()) + "개");
        slider_.signal_value_changed().connect(sigc::mem_fun(*this, &ImageComparison::queue_draw));
    }

    void set_overlay(bool overlay) {
        overlay_ = overlay;
        slider_.set_visible(overlay);
        queue_draw();
    }

  private:
    static void paint(const Cairo::RefPtr<Cairo::Context> &context, const Pixbuf &image,
                      std::pair<double, double> position, double scale) {
        context->save();
        context->translate(position.first, position.second);
        context->scale(scale, scale);
        gdk_cairo_set_source_pixbuf(context->cobj(), image.get(), 0, 0);
        context->paint();
        context->restore();
    }

    bool on_draw(const Cairo::RefPtr<Cairo::Context> &context) override {
        const auto after = image_view(comparison_.after);
        const auto before = comparison_.before ? image_view(comparison_.before) : after;
        constexpr double kGap = 8.0;
        const double width = get_allocated_width();
        const double height = get_allocated_height();
        const bool pair = comparison_.before && !overlay_;
        const double box = pair ? (width - kGap) / 2.0 : width;
        const double scale = std::min(box / std::max(before.width, after.width),
                                      height / std::max(before.height, after.height));
        const double right = pair ? box + kGap : 0.0;
        const double x = right + (box - after.width * scale) / 2.0;
        const double y = (height - after.height * scale) / 2.0;
        paint(context, comparison_.after, {x, y}, scale);
        if (comparison_.before) {
            const double left = (box - before.width * scale) / 2.0;
            const double top = (height - before.height * scale) / 2.0;
            if (overlay_) {
                const double boundary = width * slider_.get_value() / 100.0;
                context->save();
                context->rectangle(0, 0, boundary, height);
                context->clip();
                paint(context, comparison_.before, {left, top}, scale);
                context->restore();
                context->set_source_rgb(230.0 / 255, 233.0 / 255, 238.0 / 255);
                context->set_line_width(2.0);
                context->move_to(boundary, 0);
                context->line_to(boundary, height);
                context->stroke();
            } else {
                paint(context, comparison_.before, {left, top}, scale);
                context->set_line_width(1.0);
                context->set_source_rgba(248.0 / 255, 81.0 / 255, 73.0 / 255, 0.5);
                context->rectangle(left, top, before.width * scale, before.height * scale);
                context->stroke();
                context->set_source_rgba(63.0 / 255, 185.0 / 255, 80.0 / 255, 0.5);
                context->rectangle(x, y, after.width * scale, after.height * scale);
                context->stroke();
            }
        }
        context->set_source_rgb(29.0 / 255, 39.0 / 255, 51.0 / 255);
        context->set_line_width(1.0);
        context->set_dash(std::vector<double>{4.0, 3.0}, 0);
        for (const auto &rect : comparison_.image.regions) {
            context->rectangle(x + rect.x * scale, y + rect.y * scale, rect.width * scale,
                               rect.height * scale);
        }
        context->stroke();
        return true;
    }

    Comparison comparison_;
    Gtk::Scale &slider_;
    bool overlay_ = false;
};

Gtk::Label &append_label(Gtk::Box &parent, const std::string &text, const char *style = "") {
    auto *label = Gtk::make_managed<Gtk::Label>(text);
    label->set_xalign(0.0F);
    label->set_line_wrap(true);
    label->set_line_wrap_mode(Pango::WRAP_WORD_CHAR);
    label->set_max_width_chars(38);
    if (*style != '\0') {
        label->get_style_context()->add_class(style);
    }
    parent.pack_start(*label, false, false);
    label->show();
    return *label;
}

Gtk::Button &append_button(Gtk::Box &parent, const std::string &text,
                           const sigc::slot<void> &action) {
    auto *button = Gtk::make_managed<Gtk::Button>(text);
    button->get_accessible()->set_name(text);
    button->signal_clicked().connect(action);
    parent.pack_start(*button, false, false);
    button->show();
    return *button;
}

void clear(Gtk::Box &box) {
    for (auto *child : box.get_children()) {
        gtk_widget_destroy(child->gobj());
    }
}

struct Rows : Gtk::TreeModel::ColumnRecord {
    Rows() {
        add(name);
        add(time);
        add(size);
        add(delta);
        add(detail);
        add(color);
        add(index);
    }
    Gtk::TreeModelColumn<Glib::ustring> name, time, size, delta, detail, color;
    Gtk::TreeModelColumn<std::size_t> index;
};

std::string version_name(const his::Version &version) {
    return "v" + std::to_string(version.number);
}

std::string capture_time(std::int64_t time) {
    return Glib::DateTime::create_now_local(time / G_USEC_PER_SEC).format("%Y-%m-%d %H:%M:%S");
}

std::string hex_offset(std::uint64_t offset) {
    std::ostringstream text;
    text << "0x" << std::hex << std::setfill('0') << std::setw(8) << offset;
    return text.str();
}

void show_hex_window(Gtk::TextView &view, std::string_view bytes, std::string_view other,
                     std::size_t offset, bool after) {
    const auto buffer = view.get_buffer();
    const auto mark_end = [&view, &buffer] {
        auto tag = buffer->get_tag_table()->lookup("파일 끝");
        if (!tag) {
            tag = buffer->create_tag("파일 끝");
            Gdk::RGBA dim;
            if (view.get_style_context()->lookup_color("fs_dim", dim)) {
                tag->property_foreground_rgba() = dim;
            }
        }
        buffer->insert_with_tag(buffer->end(), "(파일 끝)", tag);
    };
    if (offset >= bytes.size()) {
        buffer->set_text("");
        mark_end();
        return;
    }
    const auto window = bytes.substr(offset, 256);
    const auto formatted = pre::format_hex(window, offset, {8, 2});
    if (!formatted.ok()) {
        buffer->set_text(formatted.error().message);
        return;
    }
    buffer->set_text(formatted.value());
    auto tag = buffer->get_tag_table()->lookup("바뀐 바이트");
    if (!tag) {
        tag = buffer->create_tag("바뀐 바이트");
        tag->property_underline() = Pango::UNDERLINE_SINGLE;
        tag->property_background_rgba() =
            Gdk::RGBA(after ? "rgba(63,185,80,0.14)" : "rgba(248,81,73,0.14)");
    }
    std::size_t line = 0;
    for (std::size_t i = 0; i < window.size(); i += 8) {
        const auto start = formatted.value().find(':', line) + 2;
        for (std::size_t j = 0; j < std::min<std::size_t>(8, window.size() - i); ++j) {
            const auto position = offset + i + j;
            if (position >= other.size() || bytes[position] != other[position]) {
                const auto digit = static_cast<int>(start + 2 * j + j / 2);
                buffer->apply_tag(tag, buffer->get_iter_at_offset(digit),
                                  buffer->get_iter_at_offset(digit + 2));
            }
        }
        line = formatted.value().find('\n', line) + 1;
    }
    if (window.size() < 256 && other.size() > offset + window.size()) {
        mark_end();
    }
}

std::string deletion_error(const core::Error &error) {
    if (error.code == core::ErrorCode::EXISTS) {
        return "같은 이름의 파일이 이미 있습니다";
    }
    return error.message;
}

} // namespace

class ChangePanel::Impl : public sigc::trackable {
  public:
    Impl(Gtk::Box &owner, job::JobQueue &queue, Notify notify, FolderEvents folder_events,
         WatchRoot watch_root, OpenGitLog open_git_log, sigc::slot<void> refresh_trash)
        : owner_(owner), queue_(queue), notify_(std::move(notify)),
          folder_events_(std::move(folder_events)), watch_root_(std::move(watch_root)),
          open_git_log_(std::move(open_git_log)), refresh_trash_(std::move(refresh_trash)) {
        owner_.get_accessible()->set_name("변경 내용");
        owner_.get_style_context()->add_class("fs-change-panel");

        views_ = Gtk::make_managed<Gtk::Stack>();
        views_->set_homogeneous(false);
        owner_.pack_start(*views_, true, true);
        auto *changes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        views_->add(*changes, "changes");
        head_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        head_->get_style_context()->add_class("fs-change-head");
        changes->pack_start(*head_, false, false);
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->set_policy(Gtk::POLICY_NEVER, Gtk::POLICY_AUTOMATIC);
        body_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        body_->get_style_context()->add_class("fs-change-body");
        scroll->add(*body_);
        changes->pack_start(*scroll, true, true);
        build_text();
        changes->show_all();
        views_->set_visible_child("changes");
        refresh();
    }

    void set_history(his::History *history, const std::string &reason) {
        history_ = history;
        reason_ = reason;
        refresh();
    }

    void set_target(Target target) {
        const bool was_trash = std::exchange(trash_mode_, false);
        if (!was_trash && target.path == target_.path && target.deleted == target_.deleted &&
            target.directory == target_.directory &&
            target.observed_at_us <= target_.observed_at_us) {
            return;
        }
        const bool follow_preview = showing_text() && !text_editing_ && preview_mode_;
        target_ = std::move(target);
        if (showing_text() && !text_editing_) {
            if (follow_preview && !target_.path.empty()) {
                show_preview();
            } else if (target_.path != text_path_) {
                close_text();
            }
        }
        selected_ = 0;
        compare_at_.reset();
        checkpoint_.reset();
        checkpoint_folder_.reset();
        snapshot_.reset();
        snapshot_failures_.reset();
        history_page_ = HistoryPage::CHANGES;
        versions_only_ = false;
        refresh();
    }

    void set_enabled(bool enabled) {
        enabled_ = enabled;
        owner_.set_visible(enabled_);
        refresh();
    }

    void set_git_available(bool available) {
        if (std::exchange(git_available_, available) != available) {
            refresh();
        }
    }

    void update_events(const std::vector<core::EventPtr> &events) {
        if (trash_mode_ || !enabled_ || !history_ || target_.path.empty()) {
            return;
        }
        if (target_.directory) {
            if (history_page_ == HistoryPage::CHANGES &&
                std::any_of(events.begin(), events.end(), [this](const auto &e) {
                    return core::is_ancestor(target_.path, e->path) ||
                           (!e->old_path.empty() && core::is_ancestor(target_.path, e->old_path));
                })) {
                draw_folder();
            }
            return;
        }
        if (std::any_of(events.begin(), events.end(), [](const auto &event) {
                return event->kind == core::EventKind::OVERFLOW;
            })) {
            refresh();
            return;
        }
        for (auto it = events.rbegin(); it != events.rend(); ++it) {
            const auto &event = **it;
            if (event.path == target_.path || event.old_path == target_.path) {
                target_.event = event_label(event.kind);
                target_.observed_at_us = event.observed_at_us;
                if (event.kind == core::EventKind::DELETE ||
                    event.kind == core::EventKind::MOVED_OUT || event.old_path == target_.path ||
                    event.kind == core::EventKind::CREATE ||
                    event.kind == core::EventKind::MOVED_IN) {
                    refresh();
                }
                return;
            }
        }
    }

    void version_added(const his::Version &version) {
        if (enabled_ && history_page_ == HistoryPage::CHANGES && !target_.directory &&
            version.path == target_.path) {
            refresh();
        }
    }

    bool cancel_confirmation() {
        if (!confirmation_) {
            return false;
        }
        gtk_widget_destroy(GTK_WIDGET(confirmation_->gobj()));
        confirmation_ = nullptr;
        if (restore_) {
            restore_->grab_focus();
        } else if (checkpoint_create_) {
            checkpoint_create_->grab_focus();
        }
        return true;
    }

    void create_checkpoint(const std::string &folder) {
        if (!can_checkpoint(folder)) {
            return;
        }
        if (showing_text()) {
            close_text();
        }
        set_target({folder, true, false, {}, 0});
        if (history_page_ != HistoryPage::TIMELINE && history_page_ != HistoryPage::CHECKPOINTS) {
            switch_history(HistoryPage::TIMELINE);
        }
        draw_checkpoint_confirmation();
    }

    void create_snapshot(const std::string &folder) {
        if (!history_ || history_->state() == his::State::DISABLED || snapshot_work_) {
            return;
        }
        if (showing_text()) {
            close_text();
        }
        set_target({folder, true, false, {}, 0});
        snapshot_.reset();
        snapshot_failures_.reset();
        switch_history(HistoryPage::SNAPSHOTS);
        draw_checkpoint_confirmation(true);
    }

    void open_text(const std::string &path, bool edit) {
        if (text_editing_ || path.empty()) {
            return;
        }
        preview_mode_ = false;
        preview_->clear();
        preview_->hide();
        text_path_ = path;
        read_text(edit);
    }

    bool text_key(GdkEventKey *event) {
        if (event->keyval == GDK_KEY_Escape && text_conflict_) {
            if (text_overwrite_confirmation_) {
                draw_text_conflict(false);
            } else {
                close_text_conflict();
                text_editor_->grab_focus();
            }
            return true;
        }
        if (event->keyval == GDK_KEY_F4 && showing_text() && text_file_ && !text_job_) {
            begin_text_edit();
            return true;
        }
        if (event->keyval == GDK_KEY_s && (event->state & GDK_CONTROL_MASK) != 0U &&
            showing_text() && text_editing_) {
            save_text(false);
            return true;
        }
        return false;
    }

    bool finish_text_job(job::JobId id, const std::optional<core::Error> &error) {
        if (text_jobs_.erase(id) == 0U) {
            return false;
        }
        if (text_job_ != id) {
            return true;
        }
        text_job_.reset();
        if (writing_text_) {
            finish_text_save(error);
        } else {
            auto file = std::move(*text_file_result_);
            text_file_result_.reset();
            if (file && !error) {
#if FILESCOPE_HAVE_GTKSOURCEVIEW
                text_language_ = set_preview_language(*text_editor_, text_path_);
#endif
                set_preview_text(*text_editor_, file->contents);
                text_file_ = std::move(file);
                text_editor_->get_buffer()->set_modified(false);
                text_scroll_->show();
                text_editing_ = edit_after_read_;
                update_text_mode();
                if (text_editing_) {
                    text_editor_->grab_focus();
                }
            } else {
                show_text_error(error.value_or(core::make_error(core::ErrorCode::FAILED, "")));
            }
        }
        return true;
    }

    void set_trash_target(const std::string &path, bool info_missing,
                          const sigc::slot<void> &restore, const sigc::slot<void> &elsewhere,
                          bool is_protected, const sigc::slot<void> &protection) {
        const bool same = trash_mode_ && trash_path_ == path &&
                          trash_info_missing_ == info_missing && trash_protected_ == is_protected &&
                          trash_protection_.empty() == protection.empty() &&
                          trash_restore_.empty() == restore.empty() &&
                          trash_elsewhere_.empty() == elsewhere.empty();
        trash_restore_ = restore;
        trash_elsewhere_ = elsewhere;
        trash_protection_ = protection;
        trash_protected_ = is_protected;
        if (same) {
            return;
        }
        trash_path_ = path;
        trash_mode_ = true;
        trash_info_missing_ = info_missing;
        if (showing_text() && !text_editing_) {
            close_text();
        }
        refresh();
    }

    void shutdown() {
        if (!life_) {
            return;
        }
        preview_->clear();
        life_.reset();
        cancel();
    }

  private:
    bool showing_text() const { return views_->get_visible_child_name() == "text"; }

    void open_default() {
        try {
            Gio::AppInfo::launch_default_for_uri(Glib::filename_to_uri(text_path_));
        } catch (const Glib::Error &) {
            notify_("⚠ 파일을 열 수 없습니다", false);
        }
    }

    void show_preview() {
        if (text_job_) {
            queue_.cancel(*text_job_);
            text_job_.reset();
        }
        preview_mode_ = true;
        text_path_ = target_.path;
        text_file_.reset();
        update_text_mode();
        text_mode_->hide();
        text_open_->hide();
        text_scroll_->hide();
        text_name_->set_text(display_path(Glib::path_get_basename(text_path_)));
        text_location_->set_text(display_path(text_path_));
        views_->set_visible_child("text");
        preview_->show();
        preview_->show_file(text_path_, target_.directory, target_.deleted);
    }

    void build_text() {
        auto *page = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 8);
        page->get_style_context()->add_class("fs-change-body");
        text_name_ = &append_label(*page, "", "fs-empty-title");
        text_location_ = &append_label(*page, "", "fs-change-path");
        auto *tabs = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        page->pack_start(*tabs, false, false);
        text_changes_ = &append_button(*tabs, "변경 내용", [this] { close_text(); });
        auto *active = Gtk::make_managed<Gtk::ToggleButton>("미리보기");
        active->set_active(true);
        active->signal_toggled().connect([active] { active->set_active(true); });
        tabs->pack_start(*active, false, false);
        text_mode_ = &append_label(*page, "", "fs-change-meta");
        auto *actions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        page->pack_start(*actions, false, false);
        text_edit_button_ = &append_button(*actions, "편집 (F4)", [this] { begin_text_edit(); });
        text_save_ = &append_button(*actions, "저장 (Ctrl+S)", [this] { save_text(false); });
        text_cancel_ = &append_button(*actions, "편집 취소", [this] {
            if (text_file_) {
                set_preview_text(*text_editor_, text_file_->contents);
                text_editor_->get_buffer()->set_modified(false);
            }
            text_editing_ = false;
            close_text_conflict();
            if (target_.path != text_path_ || trash_mode_) {
                close_text();
            } else {
                update_text_mode();
            }
        });
        text_open_ = &append_button(*actions, "기본 프로그램으로 열기", [this] { open_default(); });
        text_confirmation_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        text_confirmation_->get_style_context()->add_class("fs-change-confirm");
        page->pack_start(*text_confirmation_, false, false);

        text_scroll_ = Gtk::make_managed<Gtk::ScrolledWindow>();
        text_editor_ = &make_preview_text_view();
        text_editor_->get_accessible()->set_name("파일 내용");
        text_editor_->get_style_context()->add_class("fs-change-diff");
        text_editor_->set_monospace(true);
        text_editor_->set_editable(false);
        text_editor_->get_buffer()->signal_modified_changed().connect([this] {
            if (showing_text() && text_editing_) {
                update_text_mode();
            }
        });
        text_scroll_->add(*text_editor_);
        page->pack_start(*text_scroll_, true, true);
        preview_ = Gtk::make_managed<Preview>([this] { open_default(); },
                                              [this] {
                                                  preview_->hide();
                                                  read_text(false);
                                              });
        preview_->set_no_show_all(true);
        page->pack_start(*preview_);
        views_->add(*page, "text");
        page->show_all();
        for (auto *widget :
             std::array<Gtk::Widget *, 6>{text_edit_button_, text_save_, text_cancel_, text_open_,
                                          text_confirmation_, text_scroll_}) {
            widget->set_no_show_all(true);
        }
    }

    void read_text(bool edit) {
        text_mode_->show();
        close_text_conflict();
        if (!text_editing_) {
            text_file_.reset();
            text_scroll_->hide();
        }
        text_open_->hide();
        text_name_->set_text(display_path(Glib::path_get_basename(text_path_)));
        text_location_->set_text(display_path(text_path_));
        views_->set_visible_child("text");
        auto file = std::make_shared<std::optional<fs::TextFile>>();
        const auto task = queue_.submit(
            "텍스트 열기", [file, path = text_path_](job::Job &) -> core::Result<void> {
                auto result = fs::read_text(path);
                if (!result.ok()) {
                    return result.error();
                }
                auto &text = result.value().contents;
                if (text.find('\0') != std::string::npos ||
                    !g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr)) {
                    return core::make_error(
                        core::ErrorCode::NOT_SUPPORTED,
                        "텍스트로 열 수 없음 · UTF-8이 아니거나 NUL 문자가 있습니다 · " +
                            format_bytes(text.size()));
                }
                file->emplace(std::move(result).value());
                return {};
            });
        if (!task.ok()) {
            show_text_error(task.error());
            return;
        }
        track_text_job(task.value());
        text_file_result_ = std::move(file);
        writing_text_ = false;
        edit_after_read_ = edit;
        update_text_mode();
        text_mode_->set_text("불러오는 중…");
    }

    void track_text_job(job::JobId id) {
        text_job_ = id;
        text_jobs_.insert(id);
    }

    void show_text_error(const core::Error &error) {
        if (text_editing_) {
            notify_("⚠ 파일을 다시 읽을 수 없습니다 · " + error.message, false);
            update_text_mode();
            text_editor_->grab_focus();
            return;
        }
        text_open_->show();
        if (error.code == core::ErrorCode::TOO_LARGE) {
            text_mode_->set_text("미리보기 한도(4 MiB)를 넘는 파일입니다");
        } else if (error.code == core::ErrorCode::NOT_SUPPORTED) {
            text_mode_->set_text(error.message.find("텍스트로 열 수 없음") == 0
                                     ? error.message
                                     : "텍스트로 열 수 없음 · " + error.message);
        } else {
            text_mode_->set_text("파일을 열 수 없습니다 · " + error.message);
        }
        update_text_mode();
    }

    void close_text() {
        if (text_editing_) {
            return;
        }
        if (text_job_) {
            queue_.cancel(*text_job_);
            text_job_.reset();
        }
        preview_->clear();
        preview_->hide();
        preview_mode_ = false;
        close_text_conflict();
        views_->set_visible_child("changes");
    }

    void begin_text_edit() {
        if (text_file_ && !text_job_ && !text_conflict_) {
            text_editing_ = true;
            update_text_mode();
            text_editor_->grab_focus();
        }
    }

    void update_text_mode() {
        const auto stamp = text_file_ ? std::optional(text_file_->stamp) : std::nullopt;
        const bool usable = stamp.has_value();
        text_edit_button_->set_visible(usable && !text_editing_);
        text_save_->set_visible(usable && text_editing_);
        text_cancel_->set_visible(usable && text_editing_);
        text_changes_->set_sensitive(!text_editing_);
        text_save_->set_sensitive(!text_job_ && !text_conflict_);
        text_cancel_->set_sensitive(!text_job_ && !text_conflict_);
        text_editor_->set_editable(text_editing_ && !text_job_ && !text_conflict_);
        text_editor_->set_opacity(text_conflict_ ? 0.55 : 1.0);
        if (text_editing_) {
            text_editor_->get_style_context()->add_class("fs-text-editing");
        } else {
            text_editor_->get_style_context()->remove_class("fs-text-editing");
        }
        text_editor_->get_accessible()->set_description(text_editing_ ? "편집 가능" : "읽기 전용");
        if (!stamp) {
            return;
        }
        if (text_editing_) {
            text_mode_->set_text(
                (text_editor_->get_buffer()->get_modified() ? "● 저장 안 됨 · " : "편집 중 · ") +
                text_facts(*stamp));
        } else {
            text_mode_->set_text("텍스트 · 읽기 전용 · UTF-8 · " +
                                 std::to_string(text_editor_->get_buffer()->get_line_count()) +
                                 "줄 · " + format_bytes(stamp->size));
        }
#if FILESCOPE_HAVE_GTKSOURCEVIEW
        if (!text_language_.empty()) {
            text_mode_->set_text(text_mode_->get_text() + " · " + text_language_);
        }
#endif
    }

    std::string text_facts(const fs::FileStamp &stamp) const {
        std::string version;
        if (file_.path == text_path_) {
            const auto found = std::find_if(
                file_.versions.begin(), file_.versions.end(), [&stamp](const auto &value) {
                    return value.mtime_ns == stamp.mtime_ns && value.size == stamp.size;
                });
            if (found != file_.versions.end()) {
                version = version_name(*found) + " · ";
            }
        }
        return version + capture_time(stamp.mtime_ns / 1000) + " · " + format_bytes(stamp.size);
    }

    void save_text(bool overwrite) {
        if (!text_file_ || text_job_ || !text_editing_ || (text_conflict_ && !overwrite)) {
            return;
        }
        const auto expected = overwrite ? std::optional<fs::FileStamp>{} : text_file_->stamp;
        const auto contents = text_editor_->get_buffer()->get_text().raw();
        const auto confirmation = overwrite ? fs::Confirmation::CONFIRMED : fs::Confirmation::NONE;
        auto result = std::make_shared<TextSave>();
        const auto task = queue_.submit(
            "텍스트 저장",
            [result, path = text_path_, contents, expected,
             confirmation](job::Job &) -> core::Result<void> {
                const auto written = fs::write_text(path, contents, expected, confirmation);
                if (written.ok()) {
                    result->written = written.value();
                    return {};
                }
                if (written.error().code == core::ErrorCode::CONFLICT) {
                    struct stat status {};
                    if (lstat(path.c_str(), &status) == 0 && S_ISREG(status.st_mode)) {
                        result->disk = fs::FileStamp{
                            static_cast<std::uint64_t>(status.st_dev),
                            static_cast<std::uint64_t>(status.st_ino),
                            static_cast<std::uint64_t>(status.st_size),
                            static_cast<std::int64_t>(status.st_mtim.tv_sec) * 1000000000 +
                                status.st_mtim.tv_nsec};
                    }
                }
                return written.error();
            });
        if (!task.ok()) {
            notify_("⚠ 저장을 시작할 수 없습니다", false);
            return;
        }
        text_save_result_ = std::move(result);
        track_text_job(task.value());
        writing_text_ = true;
        close_text_conflict();
        update_text_mode();
    }

    void finish_text_save(const std::optional<core::Error> &error) {
        const auto written = text_save_result_->written;
        if (error && error->code == core::ErrorCode::CONFLICT) {
            draw_text_conflict(false);
            if (history_) {
                history_->load_history_async(text_path_,
                                             sigc::mem_fun(*this, &Impl::load_conflict_versions));
            }
        } else if (error || !written) {
            notify_("⚠ 파일을 저장할 수 없습니다", false);
            update_text_mode();
        } else {
            text_editing_ = false;
            text_file_ = fs::TextFile{text_editor_->get_buffer()->get_text().raw(), *written};
            text_editor_->get_buffer()->set_modified(false);
            notify_("파일을 저장했습니다", true);
            if (target_.path != text_path_ || trash_mode_) {
                close_text();
            } else {
                update_text_mode();
            }
        }
    }

    void load_conflict_versions(core::Result<his::FileHistory> history) {
        if (!life_ || !history.ok() || history.value().path != text_path_) {
            return;
        }
        if (text_conflict_ && !text_overwrite_confirmation_ && text_file_) {
            const auto base = text_file_->stamp;
            const auto disk = text_save_result_->disk;
            file_ = std::move(history).value();
            text_conflict_base_->set_text("편집 기준 · " + text_facts(base));
            if (disk) {
                text_conflict_disk_->set_text("디스크 지금 · " + text_facts(*disk));
            }
        }
    }

    void close_text_conflict() {
        text_conflict_ = false;
        clear(*text_confirmation_);
        text_confirmation_->hide();
        if (showing_text() && text_editing_) {
            update_text_mode();
        }
    }

    void draw_text_conflict(bool overwrite) {
        if (!text_file_) {
            return;
        }
        const auto base = text_file_->stamp;
        const auto disk = text_save_result_->disk;
        clear(*text_confirmation_);
        text_conflict_ = true;
        text_overwrite_confirmation_ = overwrite;
        append_label(*text_confirmation_, "편집하는 동안 다른 프로그램이 이 파일을 바꿨습니다");
        text_conflict_base_ = &append_label(*text_confirmation_, "편집 기준 · " + text_facts(base));
        text_conflict_disk_ = &append_label(
            *text_confirmation_,
            "디스크 지금 · " + (disk ? text_facts(*disk) : std::string("확인할 수 없음")));
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        text_confirmation_->pack_start(*buttons, false, false);
        Gtk::Button *focus = nullptr;
        if (overwrite) {
            append_label(*text_confirmation_, "보관된 이전 버전은 이력에서 확인할 수 있습니다");
            focus = &append_button(*buttons, "돌아가기", [this] { draw_text_conflict(false); });
            append_button(*buttons, "덮어쓰기 확정", [this] { save_text(true); });
        } else {
            focus = &append_button(*buttons, "취소", [this] {
                close_text_conflict();
                text_editor_->grab_focus();
            });
            append_button(*buttons, "다시 읽기", [this] { read_text(false); });
            append_button(*buttons, "덮어쓰기…", [this] { draw_text_conflict(true); });
        }
        buttons->show();
        text_confirmation_->show();
        update_text_mode();
        focus->grab_focus();
    }

    struct Input {
        std::optional<std::string> before;
        std::string after;
#if FILESCOPE_HAVE_LIBARCHIVE
        bool document = false;
#endif
    };

    struct Request {
        std::weak_ptr<int> life;
        Impl *owner = nullptr;
        std::uint64_t generation = 0;
        Input input;
        std::optional<Comparison> comparison;
        std::atomic<bool> submitted{false};
        std::atomic<bool> completed{false};
    };

    void cancel() {
        ++generation_;
        if (cancellable_) {
            cancellable_->cancel();
            cancellable_.reset();
        }
        queued_.reset();
        text_idle_.disconnect();
        text_runs_.clear();
        text_buffer_.reset();
    }

    void reset_body() {
        cancel();
        confirmation_ = nullptr;
        restore_ = nullptr;
        checkpoint_create_ = nullptr;
        clear(*head_);
        clear(*body_);
        if (!trash_mode_ && !target_.path.empty()) {
            append_label(*head_, display_path(Glib::path_get_basename(target_.path)),
                         "fs-empty-title");
            append_label(*head_, display_path(target_.path), "fs-change-path");
            if (!target_.deleted) {
                auto *modes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
                head_->pack_start(*modes, false, false);
                auto *current = Gtk::make_managed<Gtk::ToggleButton>("변경 내용");
                current->set_active(true);
                current->signal_toggled().connect([current] { current->set_active(true); });
                modes->pack_start(*current, false, false);
                current->show();
                append_button(*modes, "미리보기", [this] { show_preview(); });
                if (git_available_ && !target_.directory) {
                    append_button(*modes, "Git 로그", [this] { open_git_log_(target_.path); });
                }
                modes->show();
            }
        }
    }

    void refresh() {
        reset_body();
        if (!enabled_ || !life_) {
            return;
        }
        if (trash_mode_) {
            draw_trash();
            return;
        }
        if (!history_ || history_->state() == his::State::DISABLED) {
            append_label(*body_, "보관된 버전 없음", "fs-empty-title");
            append_label(*body_,
                         reason_ + "\n이력 폴더에 접근할 수 있는지 확인한 뒤 다시 시작하세요.",
                         "fs-empty-copy");
            return;
        }
        if (target_.path.empty()) {
            append_label(*body_, "변경 내용을 볼 파일이나 폴더를 선택하세요");
            return;
        }
        if (target_.directory) {
            if (history_page_ == HistoryPage::CHANGES) {
                append_button(*head_, "폴더 이력",
                              [this] { switch_history(HistoryPage::TIMELINE); });
                draw_folder();
            } else if (history_page_ == HistoryPage::TIMELINE) {
                draw_timeline();
            } else if (history_page_ == HistoryPage::SNAPSHOTS) {
                draw_snapshots();
            } else {
                draw_checkpoints();
            }
            return;
        }
        append_label(*body_, "불러오는 중…");
        history_->load_history_async(target_.path,
                                     sigc::bind(sigc::mem_fun(*this, &Impl::loaded), generation_));
    }

    void draw_trash() {
        if (trash_path_.empty()) {
            append_label(*body_, "휴지통 항목을 고르면 원래 위치와 보관 버전을 볼 수 있습니다");
            return;
        }
        append_label(*head_, display_path(Glib::path_get_basename(trash_path_)), "fs-empty-title");
        if (!trash_info_missing_) {
            append_label(*head_, display_path(trash_path_), "fs-change-path");
        }
        auto &restore = append_button(*head_, "원래 위치로 복원", [this] { trash_restore_(); });
        restore.get_style_context()->add_class("suggested-action");
        restore.set_sensitive(!trash_restore_.empty());
        auto &elsewhere =
            append_button(*head_, "다른 위치로 복원…", [this] { trash_elsewhere_(); });
        elsewhere.set_sensitive(!trash_elsewhere_.empty());
        auto &protect = append_button(*head_, trash_protected_ ? "보호 해제" : "보호",
                                      [this] { trash_protection_(); });
        protect.set_sensitive(!trash_protection_.empty());
        if (trash_protected_) {
            append_label(*body_, "보호됨 · 자동 정리와 비우기에서 빠집니다", "fs-empty-copy");
        }
        if (trash_info_missing_) {
            append_label(*body_, "원래 위치 정보가 없어 다른 위치로만 복원할 수 있습니다");
            return;
        }
        auto &versions = append_label(*body_, history_ ? "보관 버전을 불러오는 중…" : "이력 꺼짐");
        if (history_) {
            history_->load_history_async(
                trash_path_, sigc::bind(sigc::mem_fun(*this, &Impl::show_trash_versions),
                                        generation_, &versions));
        }
    }

    void show_trash_versions(core::Result<his::FileHistory> result, std::uint64_t generation,
                             Gtk::Label *label) {
        if (generation != generation_ || !life_) {
            return;
        }
        label->set_text(result.ok()
                            ? "보관 버전 " + std::to_string(result.value().versions.size()) + "개"
                            : "보관 버전을 불러올 수 없습니다");
    }

    void loaded(core::Result<his::FileHistory> result, std::uint64_t generation) {
        if (generation != generation_ || !life_) {
            return;
        }
        clear(*body_);
        if (!result.ok()) {
            append_label(*body_, "이력을 불러올 수 없습니다 · " + result.error().message);
            return;
        }
        file_ = std::move(result).value();
        const bool deleted = target_.deleted || file_.deleted_at_us.has_value();
        if (history_page_ == HistoryPage::TIMELINE) {
            // Keep recovery available while browsing a deleted file's timeline.
            if (deleted && !file_.versions.empty()) {
                const auto &latest = file_.versions.front();
                append_button(*head_, version_name(latest) + " 복원",
                              sigc::bind(sigc::mem_fun(*this, &Impl::perform), latest.id, true));
            }
            draw_timeline();
            return;
        }
        if (checkpoint_folder_) {
            append_button(*head_, "← 체크포인트 이후 바뀐 파일", [this] {
                target_ = *checkpoint_folder_;
                selected_ = 0;
                compare_at_.reset();
                switch_history(HistoryPage::CHECKPOINT_CHANGES);
            });
        }
        if (deleted) {
            const auto time = file_.deleted_at_us.value_or(target_.observed_at_us);
            append_label(*head_, "✕ 삭제" + (time > 0 ? " · " + capture_time(time) : ""));
        }
        if (checkpoint_ && compare_at_ && (file_.versions.empty() || !previous_version())) {
            append_label(*body_, "체크포인트 시점 버전 없음", "fs-empty-title");
            append_label(*body_, "보관 한도 정리로 지워졌거나 그 뒤에 생긴 파일입니다",
                         "fs-empty-copy");
            return;
        }
        if (file_.versions.empty()) {
            append_button(*head_, "전체 이력", [this] { switch_history(HistoryPage::TIMELINE); });
            append_label(*body_, deleted ? "복구할 버전이 없습니다" : "보관된 버전 없음",
                         "fs-empty-title");
            append_label(*body_, "이 파일에서 보관한 내용이 없습니다");
            show_gap();
            return;
        }
        const auto &latest = file_.versions.front();
        const auto *before = previous_version();
        const bool deleted_facts = deleted && selected_ == 0 && !compare_at_;
        std::string meta;
        if (!deleted) {
            meta = (target_.event.empty() ? "◦ 기록" : target_.event) + " · ";
        }
        if (before && !deleted_facts) {
            meta += version_name(*before) + " → " + version_name(latest) + " · " +
                    capture_time(before->captured_at_us);
        } else {
            meta += version_name(latest);
        }
        if (checkpoint_ && compare_at_ && before) {
            meta = "체크포인트 시점 " + version_name(*before) + " ↔ 현재 " + version_name(latest);
        }
        append_label(*head_, meta, "fs-change-meta");
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        head_->pack_start(*buttons, false, false);
        buttons->show();
        if (deleted) {
            append_button(*buttons, version_name(latest) + " 복원",
                          sigc::bind(sigc::mem_fun(*this, &Impl::perform), latest.id, true));
        } else if (before && before->id != latest.id) {
            restore_ = &append_button(*buttons, version_name(*before) + "으로 되돌리기",
                                      sigc::bind(sigc::mem_fun(*this, &Impl::confirm), *before));
        }
        append_button(*buttons, "전체 이력", [this] { switch_history(HistoryPage::TIMELINE); });
        show_gap();
        if (deleted_facts) {
            append_label(*body_, "보관된 파일", "fs-empty-title");
            draw_facts(latest, nullptr, true);
        } else {
            progress_ = &append_label(*body_, "비교하는 중…");
            cancellable_ = Gio::Cancellable::create();
            history_->read_content_async(
                latest.id, sigc::bind(sigc::mem_fun(*this, &Impl::read_after), generation_,
                                      before ? before->id : his::VersionId{0}));
        }
    }

    void show_gap() {
        if (file_.gap_after_latest) {
            append_label(*body_, "최신 버전 뒤에 감시하지 못한 구간이 있습니다");
        }
    }

    void read_after(core::Result<std::string> result, std::uint64_t generation, his::VersionId id) {
        if (generation != generation_ || !life_) {
            return;
        }
        if (!result.ok()) {
            progress_->set_text("현재 버전을 읽을 수 없습니다 · " + result.error().message);
        } else if (id != 0) {
            history_->read_content_async(id, sigc::bind(sigc::mem_fun(*this, &Impl::read_before),
                                                        generation, std::move(result).value()));
        } else {
            start_comparison({std::nullopt, std::move(result).value()});
        }
    }

    void read_before(core::Result<std::string> result, std::uint64_t generation,
                     std::string after) {
        if (generation != generation_ || !life_) {
            return;
        }
        if (!result.ok()) {
            progress_->set_text("이전 버전을 읽을 수 없습니다 · " + result.error().message);
        } else {
            Input input{std::move(result).value(), std::move(after)};
#if FILESCOPE_HAVE_LIBARCHIVE
            const auto dot = file_.path.find_last_of('.');
            if (dot != std::string::npos) {
                const auto *extension = file_.path.c_str() + dot;
                input.document = g_ascii_strcasecmp(extension, ".docx") == 0 ||
                                 g_ascii_strcasecmp(extension, ".odt") == 0;
            }
#endif
            start_comparison(std::move(input));
        }
    }

    void start_comparison(Input input) {
        // Keep only the latest waiting comparison while the current diff releases its buffers.
        if (comparing_) {
            queued_ = std::move(input);
            return;
        }
        auto request = std::make_unique<Request>();
        request->life = life_;
        request->owner = this;
        request->generation = generation_;
        request->input = std::move(input);
        const std::unique_ptr<GTask, Unref> task(
            g_task_new(nullptr, cancellable_->gobj(), comparison_ready, nullptr));
        request->submitted.store(true, std::memory_order_release);
        g_task_set_task_data(task.get(), request.release(), [](void *data) {
            const std::unique_ptr<Request> owned(static_cast<Request *>(data));
        });
        comparing_ = true;
        g_task_run_in_thread(task.get(), compute_comparison);
    }

    static void compute_comparison(GTask *task, gpointer, gpointer data, GCancellable *cancel) {
        auto &request = *static_cast<Request *>(data);
        g_assert_true(request.submitted.load(std::memory_order_acquire));
        try {
            if (!g_cancellable_is_cancelled(cancel)) {
                request.comparison.emplace(compare_content(request.input.before,
                                                           request.input.after,
#if FILESCOPE_HAVE_LIBARCHIVE
                                                           request.input.document,
#endif
                                                           cancel));
            }
        } catch (const std::exception &error) {
            g_debug("FileScope comparison failed: %s", error.what());
        }
        const bool success = request.comparison.has_value();
        request.completed.store(true, std::memory_order_release);
        g_task_return_boolean(task, success);
    }

    static void comparison_ready(GObject *, GAsyncResult *result, gpointer) {
        auto *task = G_TASK(result);
        auto &request = *static_cast<Request *>(g_task_get_task_data(task));
        g_assert_true(request.completed.load(std::memory_order_acquire));
        const bool success = g_task_propagate_boolean(task, nullptr);
        if (request.life.expired()) {
            return;
        }
        auto &owner = *request.owner;
        owner.comparing_ = false;
        try {
            if (owner.generation_ == request.generation) {
                if (success && request.comparison) {
                    owner.render_comparison(std::move(*request.comparison),
                                            std::move(request.input));
                } else {
                    owner.progress_->set_text("버전을 비교할 수 없습니다");
                }
            }
            if (owner.queued_) {
                auto next = std::move(*owner.queued_);
                owner.queued_.reset();
                owner.start_comparison(std::move(next));
            }
        } catch (const std::exception &error) {
            g_warning("FileScope could not display the comparison: %s", error.what());
        }
    }

    const his::Version *previous_version() const {
        if (compare_at_) {
            const auto before = std::find_if(
                file_.versions.begin(), file_.versions.end(),
                [this](const auto &version) { return version.captured_at_us <= *compare_at_; });
            return before == file_.versions.end() ? nullptr : &*before;
        }
        const auto selected = std::find_if(file_.versions.begin(), file_.versions.end(),
                                           [this](const auto &v) { return v.id == selected_; });
        if (selected != file_.versions.end()) {
            return &*selected;
        }
        return file_.versions.size() > 1 ? &file_.versions[1] : nullptr;
    }

    void render_comparison(Comparison comparison, Input input) {
        const auto &latest = file_.versions.front();
        const auto *before = previous_version();
        const std::string first = before ? "" : "새 파일 · 이전 버전 없음 · ";
#if FILESCOPE_HAVE_LIBARCHIVE
        if (comparison.paragraphs) {
            auto &mode = append_label(*body_, "문단 비교", "fs-preview-mode");
            mode.set_tooltip_text("글자만 비교합니다. 서식·그림은 비교하지 않습니다");
        } else if (!comparison.document_error.empty()) {
            append_label(*body_,
                         "문서 내용을 읽지 못해 바이트로 비교합니다: " +
                             display_path(comparison.document_error.substr(
                                 0, comparison.document_error.find('\n'))),
                         "fs-dim");
        }
#endif
        switch (comparison.kind) {
        case diff::ContentKind::TEXT:
            progress_->set_text(comparison.summary);
            if (!comparison.text.empty()) {
                draw_text(std::move(comparison.text));
            }
            break;
        case diff::ContentKind::IMAGE:
            if (!comparison.summary.empty()) {
                progress_->set_text(first + comparison.summary);
                break;
            }
            progress_->set_text(
                first + (comparison.before ? dimensions(comparison.before) + " → " : "") +
                dimensions(comparison.after) + "\n" +
                (before ? format_bytes(before->size) + " → " : "") + format_bytes(latest.size) +
                " · 바뀐 영역 " + std::to_string(comparison.image.region_count) + "곳");
            draw_images(std::move(comparison), latest, before);
            break;
        case diff::ContentKind::BINARY:
            progress_->set_text(first + "바이너리 변경");
            if (comparison.binary && before) {
                draw_binary(*before, latest, std::move(*comparison.binary), std::move(input));
            } else {
                draw_facts(latest, before, false);
            }
            break;
        }
    }

    void draw_binary(const his::Version &before, const his::Version &latest, diff::BinaryDiff diff,
                     Input input) {
        const auto first = diff.first_difference;
        if (!first) {
            append_label(*body_, "내용이 같습니다");
            draw_facts(latest, &before, false);
            return;
        }
        const auto delta =
            static_cast<std::int64_t>(diff.new_size) - static_cast<std::int64_t>(diff.old_size);
        append_label(*body_,
                     "크기 " + format_signed_delta(delta) + "(" + format_bytes(diff.old_size) +
                         " → " + format_bytes(diff.new_size) + ") · 바뀐 바이트 " +
                         std::to_string(diff.changed_bytes) + " · 구간 " +
                         std::to_string(diff.range_count) + " · 첫 차이 " + hex_offset(*first),
                     "fs-data");
        append_label(*body_,
                     "같은 위치의 바이트끼리 비교합니다. 앞에 바이트가 끼어들면 그 뒤가 "
                     "모두 바뀐 것으로 보입니다.",
                     "fs-dim");
        draw_facts(latest, &before, false);
        const auto model = Gtk::ListStore::create(rows_);
        auto &table = append_table("바뀐 구간 목록", model);
        static_cast<Gtk::ScrolledWindow *>(table.get_parent())->set_min_content_height(80);
        table.append_column("#", rows_.name);
        table.append_column("오프셋", rows_.time);
        table.append_column("길이", rows_.size);
        for (std::size_t i = 0; i < diff.ranges.size(); ++i) {
            const auto row = *model->append();
            row[rows_.index] = i;
            row[rows_.name] = std::to_string(i + 1);
            row[rows_.time] = hex_offset(diff.ranges[i].offset);
            row[rows_.size] = std::to_string(diff.ranges[i].length);
        }
        for (auto *column : table.get_columns()) {
            static_cast<Gtk::CellRendererText *>(column->get_first_cell())->property_family() =
                "monospace";
        }
        table.get_parent()->show_all();
        table.get_parent()->set_visible(!diff.ranges.empty());
        if (diff.ranges.size() < diff.range_count) {
            append_label(*body_,
                         "전체 " + std::to_string(diff.range_count) + "개 중 " +
                             std::to_string(diff.ranges.size()) + "개",
                         "fs-data");
        }
        auto &old_hex = append_hex_box("− 이전 " + version_name(before), "이전 버전 HEX");
        auto &new_hex = append_hex_box("+ 현재 " + version_name(latest), "현재 버전 HEX");
        auto show_pair = [old_hex = &old_hex, new_hex = &new_hex,
                          input = std::move(input)](std::uint64_t start) {
            const auto offset = static_cast<std::size_t>(start > 16 ? start - 16 : 0);
            show_hex_window(*old_hex, *input.before, input.after, offset, false);
            show_hex_window(*new_hex, input.after, *input.before, offset, true);
        };
        if (diff.ranges.empty()) {
            show_pair(*first);
            return;
        }
        const auto selection = table.get_selection();
        selection->signal_changed().connect([this, selection = selection.get(),
                                             ranges = std::move(diff.ranges),
                                             show_pair = std::move(show_pair)] {
            const auto selected = selection->get_selected();
            if (selected) {
                show_pair(ranges[(*selected)[rows_.index]].offset);
            }
        });
        table.set_cursor(Gtk::TreeModel::Path("0"));
    }

    Gtk::TextView &append_hex_box(const std::string &title, const char *accessible) {
        append_label(*body_, title, "fs-data");
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->get_style_context()->add_class("fs-change-diff");
        scroll->set_min_content_height(92);
        auto *view = Gtk::make_managed<Gtk::TextView>();
        view->set_editable(false);
        view->set_cursor_visible(false);
        view->set_monospace(true);
        view->get_accessible()->set_name(accessible);
        scroll->add(*view);
        body_->pack_start(*scroll, true, true);
        scroll->show_all();
        return *view;
    }

    void draw_text(std::vector<TextRun> runs) {
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->get_style_context()->add_class("fs-change-diff");
        scroll->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
        scroll->set_min_content_height(180);
        auto *view = Gtk::make_managed<Gtk::TextView>();
        view->set_editable(false);
        view->set_cursor_visible(false);
        view->set_monospace(true);
        view->set_wrap_mode(Gtk::WRAP_CHAR);
        view->get_accessible()->set_name("통합 줄 Diff");
        text_buffer_ = view->get_buffer();
        add_tag_ = text_buffer_->create_tag("추가");
        add_tag_->property_paragraph_background_rgba() = Gdk::RGBA("rgba(63,185,80,0.14)");
        add_tag_->property_foreground() = "#b6f0bf";
        delete_tag_ = text_buffer_->create_tag("삭제");
        delete_tag_->property_paragraph_background_rgba() = Gdk::RGBA("rgba(248,81,73,0.14)");
        delete_tag_->property_foreground() = "#ffc2bd";
        heading_tag_ = text_buffer_->create_tag("덩어리");
        heading_tag_->property_paragraph_background() = "#18202a";
        heading_tag_->property_foreground() = "#8a94a3";
        scroll->add(*view);
        body_->pack_start(*scroll, true, true);
        scroll->show_all();
        text_runs_ = std::move(runs);
        next_text_ = 0;
        text_idle_ = Glib::signal_idle().connect(sigc::mem_fun(*this, &Impl::insert_text));
    }

    bool insert_text() {
        const auto limit = std::min(text_runs_.size(), next_text_ + 8);
        while (next_text_ < limit) {
            const auto &run = text_runs_[next_text_++];
            const auto tag = run.heading                      ? heading_tag_
                             : run.op == diff::LineOp::ADD    ? add_tag_
                             : run.op == diff::LineOp::DELETE ? delete_tag_
                                                              : Glib::RefPtr<Gtk::TextTag>{};
            if (tag) {
                text_buffer_->insert_with_tag(text_buffer_->end(), run.text, tag);
            } else {
                text_buffer_->insert(text_buffer_->end(), run.text);
            }
        }
        if (next_text_ < text_runs_.size()) {
            return true;
        }
        text_runs_.clear();
        return false;
    }

    void draw_images(Comparison comparison, const his::Version &latest,
                     const his::Version *before) {
        auto *modes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        modes->get_style_context()->add_class("linked");
        auto *pair = Gtk::make_managed<Gtk::RadioButton>("나란히");
        auto *overlay = Gtk::make_managed<Gtk::RadioButton>("겹쳐 밀기");
        auto group = pair->get_group();
        overlay->set_group(group);
        pair->set_mode(false);
        overlay->set_mode(false);
        pair->get_accessible()->set_name("나란히");
        overlay->get_accessible()->set_name("겹쳐 밀기");
        modes->pack_start(*pair, false, false);
        modes->pack_start(*overlay, false, false);
        body_->pack_start(*modes, false, false);
        auto *slider = Gtk::make_managed<Gtk::Scale>(Gtk::ORIENTATION_HORIZONTAL);
        slider->set_range(0, 100);
        slider->set_increments(1, 10);
        slider->set_value(50);
        slider->set_draw_value(false);
        slider->get_accessible()->set_name("겹쳐 밀기 위치");
        slider->set_no_show_all(true);
        auto *image = Gtk::make_managed<ImageComparison>(std::move(comparison), *slider);
        body_->pack_start(*image, false, false);
        body_->pack_start(*slider, false, false);
        image->show();
        if (before) {
            pair->set_active(true);
            overlay->signal_toggled().connect(
                [overlay, image] { image->set_overlay(overlay->get_active()); });
            modes->show_all();
            auto *captions = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 8);
            captions->set_homogeneous(true);
            append_label(*captions, version_name(*before) + " · " + format_bytes(before->size),
                         "fs-data")
                .set_xalign(0.5F);
            append_label(*captions, version_name(latest) + " · " + format_bytes(latest.size),
                         "fs-data")
                .set_xalign(0.5F);
            body_->pack_start(*captions, false, false);
            captions->show();
        }
    }

    void draw_facts(const his::Version &latest, const his::Version *before, bool deleted) {
        auto *facts = Gtk::make_managed<Gtk::Grid>();
        facts->set_column_spacing(16);
        facts->set_row_spacing(4);
        body_->pack_start(*facts, false, false);
        const auto delta = static_cast<std::int64_t>(latest.size) -
                           (before ? static_cast<std::int64_t>(before->size) : 0);
        bool uncertain = false;
        const auto type = Gio::content_type_guess(target_.path, nullptr, 0, uncertain);
        const std::pair<const char *, std::string> entries[] = {
            {"종류", uncertain ? "파일" : Gio::content_type_get_description(type).raw()},
            {"마지막 크기",
             format_bytes(latest.size) + (deleted ? "" : " · " + format_signed_delta(delta))},
            {"SHA-256", latest.sha256},
            {"보관 버전", std::to_string(file_.versions.size()) + "개 · " + version_name(latest)},
        };
        int row = 0;
        for (const auto &[key, value] : entries) {
            auto *name = Gtk::make_managed<Gtk::Label>(key);
            name->set_xalign(0.0F);
            auto *text = Gtk::make_managed<Gtk::Label>(value);
            text->set_xalign(0.0F);
            text->set_line_wrap(true);
            text->set_line_wrap_mode(Pango::WRAP_CHAR);
            text->set_max_width_chars(28);
            text->set_selectable(true);
            text->get_style_context()->add_class("fs-data");
            facts->attach(*name, 0, row, 1, 1);
            facts->attach(*text, 1, row++, 1, 1);
        }
        facts->show_all();
    }

    Gtk::TreeView &append_table(const char *name, const Glib::RefPtr<Gtk::ListStore> &model) {
        auto *view = Gtk::make_managed<Gtk::TreeView>(model);
        view->get_accessible()->set_name(name);
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        scroll->set_policy(Gtk::POLICY_AUTOMATIC, Gtk::POLICY_AUTOMATIC);
        scroll->set_min_content_height(160);
        scroll->add(*view);
        body_->pack_start(*scroll, true, true);
        return *view;
    }

    enum class HistoryPage : std::uint8_t {
        CHANGES,
        TIMELINE,
        CHECKPOINTS,
        CHECKPOINT_CHANGES,
        SNAPSHOTS
    };

    void switch_history(HistoryPage page) {
        history_page_ = page;
        refresh();
    }

    static std::string timeline_time(std::int64_t time, const char *format = "%m-%d %H:%M:%S") {
        return Glib::DateTime::create_now_local(time / G_USEC_PER_SEC).format(format);
    }

    static std::string relative_path(const std::string &root, const std::string &path) {
        if (root == path) {
            return ".";
        }
        if (core::is_ancestor(root, path)) {
            return display_path(path.substr(root == "/" ? 1 : root.size() + 1));
        }
        return display_path(path);
    }

    bool can_checkpoint(const std::string &path) const {
        return !path.empty() && history_ && history_->state() != his::State::DISABLED &&
               watch_root_(path).has_value();
    }

    void folder_history_actions() {
        auto *modes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
        modes->get_style_context()->add_class("linked");
        append_button(*modes, "타임라인", [this] {
            switch_history(HistoryPage::TIMELINE);
        }).set_sensitive(history_page_ != HistoryPage::TIMELINE);
        append_button(*modes, "체크포인트", [this] {
            switch_history(HistoryPage::CHECKPOINTS);
        }).set_sensitive(history_page_ != HistoryPage::CHECKPOINTS);
        append_button(*modes, "스냅샷", [this] {
            snapshot_.reset();
            snapshot_failures_.reset();
            switch_history(HistoryPage::SNAPSHOTS);
        }).set_sensitive(history_page_ != HistoryPage::SNAPSHOTS);
        body_->pack_start(*modes, false, false);
        modes->show();
        if (history_page_ == HistoryPage::SNAPSHOTS) {
            checkpoint_create_ = &append_button(*body_, "스냅샷 만들기…",
                                                [this] { draw_checkpoint_confirmation(true); });
            checkpoint_create_->set_sensitive(!snapshot_work_);
            return;
        }
        checkpoint_create_ =
            &append_button(*body_, "체크포인트 만들기", [this] { draw_checkpoint_confirmation(); });
        const bool watched = can_checkpoint(target_.path);
        checkpoint_create_->set_sensitive(watched);
        if (!watched) {
            checkpoint_create_->set_tooltip_text("감시 중인 폴더에서만 만들 수 있습니다");
        }
    }

    Gtk::Box &history_skeleton() {
        auto *skeleton = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        skeleton->get_accessible()->set_name("불러오는 중…");
        for (int i = 0; i < 6; ++i) {
            auto *line = Gtk::make_managed<Gtk::Box>();
            line->get_style_context()->add_class("fs-skeleton");
            line->get_style_context()->add_class("animated");
            line->set_size_request(-1, 20);
            skeleton->pack_start(*line, false, false);
        }
        body_->pack_start(*skeleton, false, false);
        skeleton->show_all();
        return *skeleton;
    }

    void history_error(Gtk::Box &parent, const core::Error &error, const sigc::slot<void> &retry) {
        parent.get_style_context()->add_class("fs-band");
        auto &message = append_label(parent, "⚠ 이력을 불러올 수 없습니다 · " + error.message);
        message.get_accessible()->set_name(message.get_text());
        append_button(parent, "다시 시도", retry);
    }

    void draw_timeline() {
        append_button(*body_, "← 변경 내용으로", [this] {
            selected_ = 0;
            if (!checkpoint_folder_) {
                compare_at_.reset();
            }
            switch_history(HistoryPage::CHANGES);
        });
        if (target_.directory) {
            append_label(*body_,
                         "폴더 이력 · " + display_path(Glib::path_get_basename(target_.path)),
                         "fs-empty-title");
            folder_history_actions();
        } else {
            const auto bytes =
                std::accumulate(file_.versions.begin(), file_.versions.end(), std::uint64_t{0},
                                [](auto size, const auto &version) { return size + version.size; });
            append_label(*body_,
                         "전체 이력 · 보관 " + std::to_string(file_.versions.size()) + "개 · " +
                             format_bytes(bytes),
                         "fs-empty-title");
            if (!file_.previous_paths.empty()) {
                std::string old_names = "이전 이름: ";
                for (const auto &path : file_.previous_paths) {
                    if (path != file_.previous_paths.front()) {
                        old_names += " ← ";
                    }
                    old_names += display_path(Glib::path_get_basename(path));
                }
                append_label(*body_, old_names, "fs-change-meta");
            }
            auto *modes = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL);
            modes->get_accessible()->set_name("타임라인 보기");
            modes->get_style_context()->add_class("linked");
            Gtk::RadioButton::Group group;
            auto *all = Gtk::make_managed<Gtk::RadioButton>(group, "모두");
            auto *versions = Gtk::make_managed<Gtk::RadioButton>(group, "버전만");
            for (auto *mode : {all, versions}) {
                mode->set_mode(false);
                modes->pack_start(*mode, false, false);
            }
            versions->set_active(versions_only_);
            versions->signal_toggled().connect([this, versions] {
                versions_only_ = versions->get_active();
                rebuild_timeline();
            });
            body_->pack_start(*modes, false, false);
            modes->show_all();
        }
        timeline_entries_.clear();
        timeline_root_ = watch_root_(target_.path).value_or(target_.path);
        timeline_model_ = Gtk::ListStore::create(rows_);
        auto &table = append_table(target_.directory ? "폴더 이력 타임라인" : "전체 이력 버전 목록",
                                   timeline_model_);
        timeline_table_ = &table;
        table.set_enable_search(false);
        table.get_style_context()->add_class("fs-history-table");
        table.append_column("시각", rows_.time);
        table.append_column("종류", rows_.size);
        table.append_column("내용", rows_.name);
        table.append_column("값", rows_.delta);
        table.set_tooltip_column(rows_.detail.index());
        table.get_column(2)->set_expand(true);
        table.get_column(0)->set_min_width(118);
        for (const auto index : {0, 2, 3}) {
            auto *cell =
                static_cast<Gtk::CellRendererText *>(table.get_column(index)->get_first_cell());
            cell->property_family() = "monospace";
            if (index == 2) {
                cell->property_ellipsize() = Pango::ELLIPSIZE_MIDDLE;
            }
            if (index == 3) {
                cell->property_xalign() = 1.0F;
            }
        }
        auto *kind_column = table.get_column(1);
        auto *kind_cell = static_cast<Gtk::CellRendererText *>(kind_column->get_first_cell());
        kind_column->set_cell_data_func(*kind_cell, [this](Gtk::CellRenderer *renderer,
                                                           const Gtk::TreeModel::iterator &iter) {
            auto &text = *static_cast<Gtk::CellRendererText *>(renderer);
            const Glib::ustring color = (*iter)[rows_.color];
            Gdk::RGBA rgba;
            const bool colored =
                !color.empty() && timeline_table_->get_style_context()->lookup_color(color, rgba);
            if (colored) {
                text.property_foreground_rgba() = rgba;
            }
            text.property_foreground_set() = colored;
        });
        table.signal_row_activated().connect([this](const auto &path, auto *) {
            if (const auto row = timeline_model_->get_iter(path)) {
                activate_timeline(timeline_entries_[(*row)[rows_.index]]);
            }
        });
        timeline_empty_ = &append_label(*body_, "", "fs-empty-copy");
        timeline_feedback_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        body_->pack_start(*timeline_feedback_, false, false);
        timeline_feedback_->show();
        timeline_more_ = &append_button(*body_, "더 보기", [this] { load_timeline_page(true); });
        timeline_more_->get_accessible()->set_name("이전 기록 더 보기");
        timeline_more_->hide();
        timeline_table_->get_parent()->hide();
        if (!target_.directory) {
            append_label(*body_, "보관 한도에 도달하면 오래된 버전부터 정리합니다",
                         "fs-change-meta");
        }
        timeline_skeleton_ = &history_skeleton();
        load_timeline_page(false);
    }

    void load_timeline_page(bool more) {
        clear(*timeline_feedback_);
        timeline_feedback_->get_style_context()->remove_class("fs-band");
        timeline_more_->hide();
        if (more) {
            auto *loading = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
            auto *spinner = Gtk::make_managed<Gtk::Spinner>();
            spinner->start();
            loading->pack_start(*spinner, false, false);
            append_label(*loading, "불러오는 중…");
            timeline_feedback_->pack_start(*loading, false, false);
            loading->show_all();
        } else {
            timeline_skeleton_->show();
        }
        his::TimelineQuery query;
        query.path = target_.path;
        query.subtree = target_.directory;
        if (more) {
            query.until_us = timeline_entries_.back().at_us;
            query.until_id = timeline_entries_.back().id;
        }
        history_->load_timeline_async(
            std::move(query),
            sigc::bind(sigc::mem_fun(*this, &Impl::timeline_loaded), generation_, more));
    }

    void timeline_loaded(core::Result<his::Timeline> result, std::uint64_t generation, bool more) {
        if (!life_ || generation != generation_) {
            return;
        }
        timeline_skeleton_->hide();
        clear(*timeline_feedback_);
        if (!result.ok()) {
            history_error(*timeline_feedback_, result.error(),
                          [this, more] { load_timeline_page(more); });
            return;
        }
        const auto first_new = timeline_entries_.size();
        for (auto &entry : result.value().entries) {
            timeline_entries_.push_back(std::move(entry));
        }
        for (std::size_t i = first_new; i < timeline_entries_.size(); ++i) {
            append_timeline_entry(i);
        }
        update_timeline_empty();
        timeline_more_->set_visible(result.value().truncated && !timeline_entries_.empty());
        if (!more && !confirmation_ && timeline_table_->get_mapped()) {
            timeline_table_->grab_focus();
        }
    }

    void rebuild_timeline() {
        timeline_model_->clear();
        for (std::size_t i = 0; i < timeline_entries_.size(); ++i) {
            append_timeline_entry(i);
        }
        update_timeline_empty();
    }

    void update_timeline_empty() {
        const bool empty = timeline_model_->children().empty();
        if (!empty) {
            timeline_table_->get_parent()->show_all();
        } else {
            timeline_table_->get_parent()->hide();
        }
        timeline_empty_->set_text(timeline_entries_.empty()
                                      ? "아직 기록이 없습니다\n감시 시작 뒤부터 기록이 쌓입니다"
                                      : "아직 보관한 버전이 없습니다");
        timeline_empty_->set_visible(empty);
    }

    void append_timeline_entry(std::size_t index) {
        const auto &entry = timeline_entries_[index];
        if (versions_only_ && !target_.directory && !entry.version) {
            return;
        }
        const auto row = *timeline_model_->append();
        row[rows_.index] = index;
        row[rows_.time] = timeline_time(entry.at_us);
        auto desc = [this](const std::string &path) {
            return target_.directory ? relative_path(timeline_root_, path)
                                     : display_path(Glib::path_get_basename(path));
        };
        if (entry.version) {
            const auto &version = *entry.version;
            const bool current = !target_.directory && !file_.versions.empty() &&
                                 version.id == file_.versions.front().id;
            std::string name = target_.directory ? desc(entry.path) : format_bytes(version.size);
            if (target_.directory) {
                name += " · " + format_bytes(version.size);
            } else if (entry.path != target_.path) {
                name += " (" + desc(entry.path) + ")";
            }
            row[rows_.size] = version_name(version) + (current ? " 현재" : "");
            row[rows_.name] = name;
            if (!target_.directory) {
                const auto found =
                    std::find_if(file_.versions.begin(), file_.versions.end(),
                                 [&version](const auto &old) { return old.id == version.id; });
                if (found != file_.versions.end() && std::next(found) != file_.versions.end()) {
                    row[rows_.delta] =
                        format_signed_delta(static_cast<std::int64_t>(version.size) -
                                            static_cast<std::int64_t>(std::next(found)->size));
                }
            }
        } else if (entry.checkpoint) {
            row[rows_.size] = "⚑ 체크포인트";
            row[rows_.name] = entry.checkpoint->label;
        } else if (entry.kind == his::TimelineKind::GAP) {
            row[rows_.size] = "┄ 감시 공백";
            row[rows_.name] =
                timeline_time(entry.at_us, "%H:%M") + " ~ " +
                (entry.gap_ended_at_us ? timeline_time(*entry.gap_ended_at_us, "%H:%M") : "지금");
            row[rows_.detail] = "이 사이 변경은 기록되지 않았습니다";
            row[rows_.color] = "fs_dim";
        } else if (entry.event_kind) {
            const bool rename = !entry.old_path.empty();
            const auto kind = *entry.event_kind;
            row[rows_.size] = rename ? "→ 이름 변경" : event_label(kind);
            row[rows_.name] =
                rename ? desc(entry.old_path) + " → " + desc(entry.path) : desc(entry.path);
            if (entry.size_delta) {
                row[rows_.delta] = format_signed_delta(*entry.size_delta);
            }
            if (!rename) {
                if (kind == core::EventKind::DELETE || kind == core::EventKind::MOVED_OUT) {
                    row[rows_.color] = "fs_down";
                } else if (kind == core::EventKind::MODIFY || kind == core::EventKind::CREATE) {
                    row[rows_.color] = "fs_up";
                }
            }
        }
    }

    void activate_timeline(const his::TimelineEntry &entry) {
        if (entry.checkpoint) {
            open_checkpoint(*entry.checkpoint);
        } else if (target_.directory && !entry.is_dir && (entry.version || entry.event_kind) &&
                   entry.path != target_.path) {
            std::string path = entry.path;
            for (auto it = timeline_entries_.rbegin(); it != timeline_entries_.rend(); ++it) {
                if (it->at_us >= entry.at_us && it->old_path == path && !it->path.empty()) {
                    path = it->path;
                }
            }
            target_ = {std::move(path), false, false, {}, 0};
            selected_ = entry.version ? entry.version->id : 0;
            compare_at_ = entry.version ? std::nullopt : std::optional<std::int64_t>(entry.at_us);
            switch_history(HistoryPage::CHANGES);
        } else if (entry.version) {
            selected_ = entry.version->id;
            compare_at_.reset();
            switch_history(HistoryPage::CHANGES);
        }
    }

    struct ChangedFile {
        std::int64_t latest = 0;
        std::optional<core::EventKind> event;
        std::size_t versions = 0;
    };
    using ChangedFiles = std::map<std::string, ChangedFile>;

    struct CheckpointChanges {
        his::TimelineQuery query;
        ChangedFiles files;
        std::unordered_map<std::string, std::string> aliases;
        sigc::slot<void(core::Result<ChangedFiles>)> done;
    };

    void collect_checkpoint_changes(const his::Checkpoint &checkpoint,
                                    const sigc::slot<void(core::Result<ChangedFiles>)> &done) {
        auto changes = std::make_shared<CheckpointChanges>();
        changes->query.path = checkpoint.root;
        changes->query.subtree = true;
        changes->query.since_us = checkpoint.created_at_us;
        changes->query.limit = 5000;
        changes->done = done;
        load_checkpoint_changes(changes);
    }

    void load_checkpoint_changes(const std::shared_ptr<CheckpointChanges> &changes) {
        history_->load_timeline_async(
            changes->query,
            sigc::bind(sigc::mem_fun(*this, &Impl::checkpoint_changes_page), changes, generation_));
    }

    void checkpoint_changes_page(core::Result<his::Timeline> result,
                                 const std::shared_ptr<CheckpointChanges> &changes,
                                 std::uint64_t generation) {
        if (!life_ || generation != generation_) {
            return;
        }
        if (!result.ok()) {
            changes->done(result.error());
            return;
        }
        const auto &timeline = result.value();
        for (const auto &entry : timeline.entries) {
            if (entry.is_dir || (!entry.event_kind && !entry.version) || entry.path.empty()) {
                continue;
            }
            const auto alias = changes->aliases.find(entry.path);
            const auto path = alias == changes->aliases.end() ? entry.path : alias->second;
            if (!entry.old_path.empty()) {
                changes->aliases.insert_or_assign(entry.old_path, path);
            }
            auto &file = changes->files[path];
            file.latest = std::max(file.latest, entry.at_us);
            if (!file.event && entry.event_kind) {
                file.event = entry.event_kind;
            }
            if (entry.version) {
                ++file.versions;
            }
        }
        if (timeline.truncated && !timeline.entries.empty()) {
            changes->query.until_us = timeline.entries.back().at_us;
            changes->query.until_id = timeline.entries.back().id;
            load_checkpoint_changes(changes);
        } else {
            changes->done(std::move(changes->files));
        }
    }

    void draw_checkpoints() {
        if (history_page_ == HistoryPage::CHECKPOINT_CHANGES && checkpoint_) {
            append_button(*body_, "← 체크포인트 목록", [this] {
                checkpoint_.reset();
                checkpoint_folder_.reset();
                switch_history(HistoryPage::CHECKPOINTS);
            });
            auto &loading = history_skeleton();
            collect_checkpoint_changes(
                *checkpoint_,
                sigc::bind(sigc::mem_fun(*this, &Impl::draw_changed_files), &loading));
            return;
        }
        append_button(*body_, "← 변경 내용으로", [this] { switch_history(HistoryPage::CHANGES); });
        append_label(*body_, "폴더 이력 · " + display_path(Glib::path_get_basename(target_.path)),
                     "fs-empty-title");
        folder_history_actions();
        const auto root = watch_root_(target_.path);
        if (!root) {
            append_label(*body_, "체크포인트가 없습니다", "fs-empty-title");
            append_label(*body_, "감시 중인 폴더에서만 만들 수 있습니다", "fs-empty-copy");
            return;
        }
        auto &loading = history_skeleton();
        history_->list_checkpoints_async(
            *root,
            sigc::bind(sigc::mem_fun(*this, &Impl::checkpoints_loaded), generation_, &loading));
    }

    void checkpoints_loaded(core::Result<std::vector<his::Checkpoint>> result,
                            std::uint64_t generation, Gtk::Box *loading) {
        if (!life_ || generation != generation_) {
            return;
        }
        clear(*loading);
        if (!result.ok()) {
            history_error(*loading, result.error(), [this] { refresh(); });
            return;
        }
        auto checkpoints = std::move(result).value();
        if (checkpoints.empty()) {
            append_label(*loading, "체크포인트가 없습니다", "fs-empty-title");
            append_button(*loading, "체크포인트 만들기",
                          [this] { draw_checkpoint_confirmation(); });
            return;
        }
        auto *list = Gtk::make_managed<Gtk::ListBox>();
        list->get_accessible()->set_name("체크포인트 목록");
        body_->pack_start(*list, false, false);
        std::vector<Gtk::Label *> counts;
        for (const auto &checkpoint : checkpoints) {
            auto *row = Gtk::make_managed<Gtk::ListBoxRow>();
            row->get_accessible()->set_name(checkpoint.label);
            row->set_size_request(-1, 44);
            auto *line = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
            auto *title = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
            append_label(*title, "⚑ " + checkpoint.label);
            append_label(*title, timeline_time(checkpoint.created_at_us), "fs-change-meta");
            line->pack_start(*title, true, true);
            counts.push_back(&append_label(*line, "…", "fs-data"));
            auto &remove =
                append_button(*line, "×", [this, id = checkpoint.id] { delete_checkpoint(id); });
            remove.set_size_request(22, 22);
            remove.get_accessible()->set_name("체크포인트 삭제: " + checkpoint.label);
            row->add(*line);
            list->append(*row);
        }
        list->signal_row_activated().connect([this, checkpoints](Gtk::ListBoxRow *row) {
            open_checkpoint(checkpoints.at(static_cast<std::size_t>(row->get_index())));
        });
        list->signal_key_press_event().connect(
            [this, list, checkpoints](GdkEventKey *event) {
                if (event->keyval != GDK_KEY_Delete) {
                    return false;
                }
                if (const auto *row = list->get_selected_row()) {
                    delete_checkpoint(
                        checkpoints.at(static_cast<std::size_t>(row->get_index())).id);
                }
                return true;
            },
            false);
        list->show_all();
        append_label(*body_, "감시 루트마다 체크포인트를 최대 100개 보관합니다", "fs-dim");
        collect_checkpoint_changes(checkpoints.back(), [this, loading, checkpoints, counts](
                                                           core::Result<ChangedFiles> changed) {
            if (!changed.ok()) {
                history_error(*loading, changed.error(), [this] { refresh(); });
                return;
            }
            std::vector<std::int64_t> dates;
            dates.reserve(changed.value().size());
            for (const auto &[path, file] : changed.value()) {
                dates.push_back(file.latest);
            }
            std::sort(dates.begin(), dates.end());
            for (std::size_t i = 0; i < checkpoints.size(); ++i) {
                const auto first =
                    std::upper_bound(dates.begin(), dates.end(), checkpoints[i].created_at_us);
                counts[i]->set_text("이후 변경 " + std::to_string(dates.end() - first) + "개");
            }
        });
    }

    void draw_checkpoint_confirmation(bool snapshot = false) {
        const auto root =
            snapshot ? std::optional<std::string>(target_.path) : watch_root_(target_.path);
        if (confirmation_ || !root ||
            (snapshot ? snapshot_work_.has_value() : !can_checkpoint(target_.path))) {
            return;
        }
        confirmation_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        confirmation_->get_style_context()->add_class("fs-change-confirm");
        body_->pack_start(*confirmation_, false, false);
        body_->reorder_child(*confirmation_, 0);
        append_label(*confirmation_, snapshot ? "스냅샷 만들기" : "체크포인트 만들기",
                     "fs-empty-title");
        auto &label = append_label(*confirmation_, "메모");
        auto *memo = Gtk::make_managed<Gtk::Entry>();
        memo->set_placeholder_text("예: 발표 리허설 전");
        memo->get_accessible()->set_name(snapshot ? "스냅샷 메모" : "체크포인트 메모");
        label.set_mnemonic_widget(*memo);
        confirmation_->pack_start(*memo, false, false);
        auto &bytes = append_label(*confirmation_, "0 / 200 바이트", "fs-change-meta");
        bytes.set_xalign(1.0F);
        append_label(
            *confirmation_,
            snapshot ? "이 폴더 아래 파일 내용을 지금 상태로 보관합니다. "
                       "큰 파일(8 MiB 초과)·민감 파일·.git 같은 폴더는 내용 없이 목록만 남습니다"
                     : "지금 시각을 표시합니다. 버전을 따로 고정하지 않아 "
                       "보관 한도에 따라 이전 버전이 정리될 수 있습니다",
            "fs-empty-copy");
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        confirmation_->pack_start(*buttons, false, false);
        auto &cancel = append_button(*buttons, "취소", [this] { cancel_confirmation(); });
        auto &create = append_button(*buttons, "만들기", [this, root = *root, memo, snapshot] {
            const auto text = memo->get_text();
            if (text.empty() || text.bytes() > 200) {
                return;
            }
            if (snapshot) {
                begin_snapshot(root, text);
                return;
            }
            if (!can_checkpoint(target_.path) || watch_root_(target_.path) != root) {
                return;
            }
            cancel_confirmation();
            history_->create_checkpoint_async(
                root, text,
                sigc::bind(sigc::mem_fun(*this, &Impl::checkpoint_created), generation_));
        });
        create.get_style_context()->add_class("suggested-action");
        create.set_sensitive(false);
        memo->signal_changed().connect([memo, &bytes, &create] {
            const auto size = memo->get_text().bytes();
            const auto message = (size > 200 ? "⚠ " : "") + std::to_string(size) + " / 200 바이트";
            bytes.set_text(message);
            bytes.get_accessible()->set_name(message);
            create.set_sensitive(size > 0 && size <= 200);
        });
        confirmation_->show_all();
        cancel.grab_focus();
    }

    void begin_snapshot(const std::string &root, const Glib::ustring &memo) {
        if (snapshot_work_ || !life_ || !history_) {
            return;
        }
        snapshot_work_ = root;
        snapshot_.reset();
        snapshot_failures_.reset();
        refresh();
        history_->create_dir_snapshot_async(root, memo,
                                            sigc::mem_fun(*this, &Impl::snapshot_created));
    }

    bool finish_snapshot_work() {
        const bool current = snapshot_work_ && target_.path == *snapshot_work_ && !trash_mode_ &&
                             history_page_ == HistoryPage::SNAPSHOTS;
        snapshot_work_.reset();
        snapshot_restoring_ = false;
        if (!current && checkpoint_create_ && history_page_ == HistoryPage::SNAPSHOTS) {
            checkpoint_create_->set_sensitive(true);
        }
        return current;
    }

    void snapshot_created(core::Result<his::DirSnapshot> result) {
        if (!life_) {
            return;
        }
        if (finish_snapshot_work()) {
            refresh();
        }
        if (result.ok()) {
            const auto &snapshot = result.value();
            notify_("스냅샷을 만들었습니다: " + snapshot.label + " · 파일 " +
                        std::to_string(snapshot.files) + " · " + format_bytes(snapshot.total_bytes),
                    true);
        } else if (result.error().code == core::ErrorCode::TOO_LARGE) {
            notify_("⚠ 폴더가 커서 스냅샷을 만들 수 없습니다(파일 2만 개 또는 256 MB 넘음)", false);
        } else {
            notify_("⚠ 스냅샷을 만들 수 없습니다 · " + result.error().message, false);
        }
    }

    void draw_snapshots() {
        if (snapshot_work_ == target_.path) {
            auto *row = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
            auto *spinner = Gtk::make_managed<Gtk::Spinner>();
            row->pack_start(*spinner, false, false);
            append_label(*row, snapshot_restoring_ ? "되돌리는 중…" : "스냅샷 만드는 중…",
                         "fs-data");
            body_->pack_start(*row, false, false);
            row->show_all();
            spinner->start();
            return;
        }
        if (snapshot_) {
            draw_snapshot_preview(*snapshot_);
            return;
        }
        append_button(*body_, "← 변경 내용으로", [this] { switch_history(HistoryPage::CHANGES); });
        append_label(*body_, "폴더 이력 · " + display_path(Glib::path_get_basename(target_.path)),
                     "fs-empty-title");
        folder_history_actions();
        auto &loading = history_skeleton();
        history_->list_dir_snapshots_async(
            target_.path,
            sigc::bind(sigc::mem_fun(*this, &Impl::snapshots_loaded), generation_, &loading));
    }

    void snapshots_loaded(core::Result<std::vector<his::DirSnapshot>> result,
                          std::uint64_t generation, Gtk::Box *loading) {
        if (!life_ || generation != generation_) {
            return;
        }
        clear(*loading);
        if (!result.ok()) {
            history_error(*loading, result.error(), [this] { refresh(); });
            return;
        }
        const auto snapshots = std::move(result).value();
        if (snapshots.empty()) {
            append_label(*loading, "스냅샷이 없습니다", "fs-empty-title");
            return;
        }
        auto *list = Gtk::make_managed<Gtk::ListBox>();
        list->get_accessible()->set_name("스냅샷 목록");
        list->set_activate_on_single_click(false);
        body_->pack_start(*list, false, false);
        for (const auto &snapshot : snapshots) {
            auto *row = Gtk::make_managed<Gtk::ListBoxRow>();
            row->get_accessible()->set_name(snapshot.label);
            row->set_size_request(-1, 44);
            auto *line = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
            auto *title = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
            append_label(*title, "◫ " + snapshot.label);
            auto facts = timeline_time(snapshot.created_at_us) + " · 파일 " +
                         std::to_string(snapshot.files) + " · " +
                         format_bytes(snapshot.total_bytes);
            if (snapshot.not_stored > 0) {
                facts += " · 내용 없음 " + std::to_string(snapshot.not_stored);
            }
            append_label(*title, facts, "fs-change-meta");
            line->pack_start(*title, true, true);
            auto &remove =
                append_button(*line, "×", [this, id = snapshot.id] { delete_snapshot(id); });
            remove.set_size_request(22, 22);
            remove.get_accessible()->set_name("스냅샷 삭제: " + snapshot.label);
            row->add(*line);
            list->append(*row);
        }
        list->signal_row_activated().connect([this, snapshots](Gtk::ListBoxRow *row) {
            snapshot_ = snapshots.at(static_cast<std::size_t>(row->get_index()));
            snapshot_trash_extra_ = false;
            refresh();
        });
        list->signal_key_press_event().connect(
            [this, list, snapshots](GdkEventKey *event) {
                const auto *focused = dynamic_cast<Gtk::ListBoxRow *>(list->get_focus_child());
                const auto *row = focused ? focused : list->get_selected_row();
                if (event->keyval != GDK_KEY_Delete || !row) {
                    return false;
                }
                delete_snapshot(snapshots.at(static_cast<std::size_t>(row->get_index())).id);
                return true;
            },
            false);
        list->show_all();
        append_label(*body_, "폴더당 최근 스냅샷 20개를 보관합니다", "fs-change-meta");
    }

    void delete_snapshot(his::DirSnapshotId id) {
        history_->delete_dir_snapshot_async(
            id, [this, generation = generation_](const auto &result) {
                if (!life_) {
                    return;
                }
                if (result.ok()) {
                    notify_("스냅샷을 지웠습니다", true);
                } else {
                    notify_("⚠ 스냅샷을 지울 수 없습니다 · " + result.error().message, false);
                }
                if (generation == generation_) {
                    refresh();
                }
            });
    }

    void draw_snapshot_preview(const his::DirSnapshot &snapshot) {
        append_button(*body_, "← 스냅샷 목록", [this] {
            snapshot_.reset();
            snapshot_failures_.reset();
            refresh();
        });
        append_label(*body_, "◫ " + snapshot.label + "로 되돌리기", "fs-empty-title");
        auto *extra = Gtk::make_managed<Gtk::CheckButton>("스냅샷에 없는 새 파일은 휴지통으로");
        extra->get_accessible()->set_name(extra->get_label());
        extra->set_active(snapshot_trash_extra_);
        body_->pack_start(*extra, false, false);
        extra->show();
        if (snapshot_failures_) {
            draw_snapshot_failures(snapshot.root, *snapshot_failures_);
        }
        auto &loading = history_skeleton();
        auto plan = [this, extra, &loading, id = snapshot.id] {
            snapshot_trash_extra_ = extra->get_active();
            extra->set_sensitive(false);
            history_->plan_dir_restore_async(
                id, snapshot_trash_extra_,
                sigc::bind(sigc::mem_fun(*this, &Impl::snapshot_plan_loaded), generation_, &loading,
                           extra));
        };
        extra->signal_toggled().connect([this, &loading, plan] {
            cancel_confirmation();
            restore_ = nullptr;
            clear(loading);
            auto *spinner = Gtk::make_managed<Gtk::Spinner>();
            loading.pack_start(*spinner, false, false);
            spinner->show();
            spinner->start();
            plan();
        });
        plan();
    }

    struct SnapshotColumns : Gtk::TreeModel::ColumnRecord {
        SnapshotColumns() {
            add(action);
            add(path);
            add(size);
            add(reason);
        }
        Gtk::TreeModelColumn<Glib::ustring> action, path, size, reason;
    };

    void snapshot_plan_loaded(core::Result<his::DirRestorePlan> result, std::uint64_t generation,
                              Gtk::Box *loading, Gtk::CheckButton *extra) {
        if (!life_ || generation != generation_) {
            return;
        }
        extra->set_sensitive(true);
        clear(*loading);
        if (!result.ok()) {
            history_error(*loading, result.error(), [this] { refresh(); });
            return;
        }
        const auto &plan = result.value();
        append_label(*loading,
                     "되돌릴 파일 " + std::to_string(plan.restore_count) + " · 만들 폴더 " +
                         std::to_string(plan.create_dir_count) + " · 휴지통으로 " +
                         std::to_string(plan.trash_count) + " · 되돌릴 수 없음 " +
                         std::to_string(plan.unrestorable_count) + " · 같음 " +
                         std::to_string(plan.unchanged),
                     "fs-data");
        if (plan.items.empty()) {
            append_label(*loading, "지금 폴더가 스냅샷과 같습니다");
        } else {
            auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
            scroll->set_propagate_natural_height(true);
            scroll->set_max_content_height(288);
            const auto model = Gtk::ListStore::create(snapshot_columns_);
            auto *table = Gtk::make_managed<Gtk::TreeView>(model);
            table->get_accessible()->set_name("스냅샷 복원 미리보기");
            table->set_tooltip_column(snapshot_columns_.reason.index());
            const std::array<const char *, 4> actions{"↺ 되돌림", "+ 폴더", "→ 휴지통", "– 불가"};
            for (const auto &item : plan.items) {
                const auto row = *model->append();
                row[snapshot_columns_.action] = actions.at(static_cast<std::size_t>(item.action));
                row[snapshot_columns_.path] = relative_path(target_.path, item.path);
                row[snapshot_columns_.size] =
                    item.action == his::DirRestoreAction::RESTORE ? format_bytes(item.size) : "—";
                row[snapshot_columns_.reason] = Glib::Markup::escape_text(item.reason);
            }
            table->append_column("동작", snapshot_columns_.action);
            table->append_column("상대 경로", snapshot_columns_.path);
            table->append_column("크기", snapshot_columns_.size);
            for (int i = 0; i < 3; ++i) {
                auto *column = table->get_column(i);
                auto *cell = static_cast<Gtk::CellRendererText *>(column->get_first_cell());
                cell->set_fixed_size(-1, 24);
                if (i != 0) {
                    cell->property_family() = "monospace";
                }
                if (i == 1) {
                    cell->property_ellipsize() = Pango::ELLIPSIZE_MIDDLE;
                    column->set_expand(true);
                    column->set_resizable(true);
                }
            }
            scroll->add(*table);
            loading->pack_start(*scroll, true, true);
            scroll->show_all();
        }
        if (plan.truncated) {
            append_label(*loading, "처음 5,000개만 보입니다", "fs-change-meta");
        }
        restore_ = &append_button(*loading, "복원…",
                                  [this, files = plan.restore_count, trash = plan.trash_count] {
                                      confirm_snapshot_restore(files, trash);
                                  });
        restore_->get_style_context()->add_class("suggested-action");
        restore_->set_sensitive(!snapshot_work_ &&
                                (plan.restore_count || plan.create_dir_count || plan.trash_count));
    }

    void confirm_snapshot_restore(std::uint32_t files, std::uint32_t trash) {
        if (confirmation_ || snapshot_work_ || !snapshot_) {
            return;
        }
        confirmation_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        confirmation_->get_style_context()->add_class("fs-change-confirm");
        body_->pack_start(*confirmation_, false, false);
        body_->reorder_child(*confirmation_, 0);
        append_label(
            *confirmation_,
            std::to_string(files) +
                "개 파일을 스냅샷 내용으로 되돌립니다. 지금 내용은 이력에 버전으로 남습니다");
        if (trash > 0) {
            append_label(*confirmation_,
                         std::to_string(trash) +
                             "개는 휴지통으로 옮깁니다. 휴지통에서 되살릴 수 있습니다");
        }
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        confirmation_->pack_start(*buttons, false, false);
        auto &back = append_button(*buttons, "돌아가기", [this] { cancel_confirmation(); });
        auto &restore = append_button(*buttons, "되돌리기", [this, id = snapshot_->id] {
            snapshot_work_ = target_.path;
            snapshot_restoring_ = true;
            snapshot_failures_.reset();
            const bool extra = snapshot_trash_extra_;
            refresh();
            history_->restore_dir_async(id, extra, fs::Confirmation::CONFIRMED,
                                        sigc::mem_fun(*this, &Impl::snapshot_restored));
        });
        restore.get_style_context()->add_class("fs-danger-confirm");
        confirmation_->show_all();
        back.grab_focus();
    }

    void snapshot_restored(core::Result<his::DirRestoreResult> result) {
        if (!life_) {
            return;
        }
        const bool current = finish_snapshot_work();
        if (result.ok()) {
            const auto &restored = result.value();
            if (restored.trashed > 0) {
                refresh_trash_();
            }
            notify_("되돌렸습니다: 파일 " + std::to_string(restored.restored) + " · 폴더 " +
                        std::to_string(restored.created_dirs) + " · 휴지통 " +
                        std::to_string(restored.trashed),
                    true);
            if (!restored.failed.empty() && current && snapshot_) {
                snapshot_failures_ = std::move(result).value();
            } else if (!restored.failed.empty()) {
                notify_("⚠ 일부 항목을 되돌리지 못했습니다", false);
            }
        } else {
            notify_("⚠ 스냅샷을 되돌릴 수 없습니다 · " + result.error().message, false);
        }
        if (current) {
            refresh();
        }
    }

    void draw_snapshot_failures(const std::string &root, const his::DirRestoreResult &result) {
        auto *band = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 4);
        band->get_style_context()->add_class("fs-band");
        body_->pack_start(*band, false, false);
        append_label(*band, std::to_string(result.failed.size()) +
                                (result.failed_more ? "+개" : "개") + "를 되돌리지 못했습니다");
        auto *details = Gtk::make_managed<Gtk::Expander>("자세히");
        details->get_accessible()->set_name("복원 실패 자세히");
        auto *rows = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        for (const auto &[path, reason] : result.failed) {
            append_label(*rows, relative_path(root, path) + " · " + reason.message);
        }
        details->add(*rows);
        band->pack_start(*details, false, false);
        band->show_all();
    }

    void checkpoint_created(core::Result<his::Checkpoint> result, std::uint64_t generation) {
        if (!life_) {
            return;
        }
        if (result.ok()) {
            notify_("체크포인트를 만들었습니다: " + result.value().label, true);
            if (generation == generation_) {
                switch_history(HistoryPage::CHECKPOINTS);
            }
        } else {
            notify_("⚠ 체크포인트를 만들 수 없습니다 · " + result.error().message, false);
        }
    }

    void delete_checkpoint(his::CheckpointId id) {
        history_->delete_checkpoint_async(
            id, sigc::bind(sigc::mem_fun(*this, &Impl::checkpoint_deleted), generation_));
    }

    void checkpoint_deleted(const core::Result<void> &result, std::uint64_t generation) {
        if (!life_) {
            return;
        }
        if (result.ok()) {
            notify_("체크포인트를 지웠습니다(버전은 그대로입니다)", true);
            if (generation == generation_) {
                refresh();
            }
        } else {
            notify_("⚠ 체크포인트를 지울 수 없습니다 · " + result.error().message, false);
        }
    }

    void open_checkpoint(his::Checkpoint checkpoint) {
        if (!target_.directory) {
            target_ = {checkpoint.root, true, false, {}, 0};
        }
        checkpoint_folder_ = target_;
        checkpoint_ = std::move(checkpoint);
        switch_history(HistoryPage::CHECKPOINT_CHANGES);
    }

    void draw_changed_files(core::Result<ChangedFiles> result, Gtk::Box *loading) {
        clear(*loading);
        const auto checkpoint = checkpoint_;
        if (!checkpoint) {
            return;
        }
        if (!result.ok()) {
            history_error(*loading, result.error(), [this] { refresh(); });
            return;
        }
        auto files = std::move(result).value();
        append_label(*body_,
                     "⚑ " + checkpoint->label + " 이후 바뀐 파일 · " +
                         std::to_string(files.size()) + "개",
                     "fs-empty-title");
        if (files.empty()) {
            append_label(*body_, "체크포인트 이후 바뀐 파일이 없습니다", "fs-empty-copy");
            return;
        }
        const auto model = Gtk::ListStore::create(rows_);
        auto &table = append_table("체크포인트 이후 바뀐 파일", model);
        table.append_column("경로", rows_.name);
        table.append_column("마지막 이벤트", rows_.size);
        table.append_column("이후 버전", rows_.delta);
        table.get_column(0)->set_expand(true);
        std::vector<std::string> paths;
        paths.reserve(files.size());
        for (const auto &[path, file] : files) {
            const auto row = *model->append();
            row[rows_.index] = paths.size();
            row[rows_.name] = relative_path(checkpoint->root, path);
            row[rows_.size] = file.event ? event_label(*file.event) : "◦ 기록";
            row[rows_.delta] = std::to_string(file.versions);
            paths.push_back(path);
        }
        table.signal_row_activated().connect(
            [this, model, paths = std::move(paths),
             at = checkpoint->created_at_us](const auto &path, auto *) {
                if (const auto row = model->get_iter(path)) {
                    target_ = {paths[(*row)[rows_.index]], false, false, {}, 0};
                    selected_ = 0;
                    compare_at_ = at;
                    switch_history(HistoryPage::CHANGES);
                }
            });
        table.get_parent()->show_all();
        table.grab_focus();
    }

    void draw_folder() {
        clear(*body_);
        const auto events = folder_events_(target_.path);
        if (events.empty()) {
            append_label(*body_, "이 세션에서 하위 변경 없음");
            return;
        }
        const auto model = Gtk::ListStore::create(rows_);
        auto &view = append_table("폴더 하위 변경", model);
        view.append_column("시각", rows_.time);
        view.append_column("이벤트", rows_.size);
        view.append_column("경로", rows_.name);
        view.append_column("값", rows_.delta);
        for (std::size_t i = 0; i < events.size(); ++i) {
            const auto &event = *events[i];
            const auto row = *model->append();
            row[rows_.time] = format_time(event.observed_at_us, true);
            row[rows_.size] = event_label(event.kind);
            row[rows_.name] = display_path(event.path);
            row[rows_.delta] = format_signed_delta(event.size_delta.value_or(0));
            row[rows_.index] = i;
        }
        view.signal_row_activated().connect([this, model, events](const auto &path, auto *) {
            const auto row = model->get_iter(path);
            if (row) {
                const auto &event = *events[(*row)[rows_.index]];
                if (event.path != target_.path) {
                    set_target({event.path, event.is_dir,
                                event.kind == core::EventKind::DELETE ||
                                    event.kind == core::EventKind::MOVED_OUT,
                                event_label(event.kind), event.observed_at_us});
                }
            }
        });
        view.get_parent()->show_all();
    }

    void confirm(const his::Version &version) {
        if (confirmation_ || pending_write_) {
            return;
        }
        confirmation_ = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        confirmation_->get_style_context()->add_class("fs-change-confirm");
        body_->pack_start(*confirmation_, false, false);
        body_->reorder_child(*confirmation_, 0);
        if (version.path == target_.path) {
            append_label(*confirmation_, version_name(version) + "으로 되돌릴까요?");
        } else {
            append_label(*confirmation_, display_path(Glib::path_get_basename(version.path)) +
                                             " 시절 " + version_name(version) + " 내용으로 지금 " +
                                             display_path(Glib::path_get_basename(target_.path)) +
                                             "를 되돌립니다");
        }
        append_label(*confirmation_, "지금 버전도 이력에 남습니다");
        auto *buttons = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        confirmation_->pack_start(*buttons, false, false);
        auto &cancel = append_button(*buttons, "취소", [this] { cancel_confirmation(); });
        append_button(*buttons, "되돌리기 확정",
                      sigc::bind(sigc::mem_fun(*this, &Impl::perform), version.id, false));
        confirmation_->show_all();
        cancel.grab_focus();
    }

    void perform(his::VersionId id, bool recover) {
        if (pending_write_ || !life_ || !history_) {
            return;
        }
        cancel_confirmation();
        pending_write_ = true;
        auto done = sigc::bind(sigc::mem_fun(*this, &Impl::write_done), target_.path, recover);
        if (recover) {
            history_->recover_async(id, done);
        } else {
            history_->restore_to_async(id, target_.path, fs::Confirmation::CONFIRMED, done);
        }
    }

    void write_done(const core::Result<fs::FileStamp> &result, const std::string &path,
                    bool recover) {
        pending_write_ = false;
        if (!life_) {
            return;
        }
        if (!result.ok()) {
            notify_("⚠ " + std::string(recover ? "복원 실패 · " : "되돌리기 실패 · ") +
                        deletion_error(result.error()),
                    false);
            return;
        }
        notify_(recover ? "파일을 복원했습니다" : "파일을 되돌렸습니다", true);
        if (target_.path == path) {
            target_.deleted = false;
            target_.event = "↶ 복원";
            selected_ = 0;
            compare_at_.reset();
            switch_history(HistoryPage::CHANGES);
        }
    }

    struct TextSave {
        std::optional<fs::FileStamp> written, disk;
    };
    Gtk::Box &owner_;
    job::JobQueue &queue_;
    Gtk::Stack *views_ = nullptr;
    Gtk::TextView *text_editor_ = nullptr;
#if FILESCOPE_HAVE_GTKSOURCEVIEW
    std::string text_language_;
#endif
    Gtk::ScrolledWindow *text_scroll_ = nullptr;
    Preview *preview_ = nullptr;
    bool preview_mode_ = false;
    Gtk::Box *text_confirmation_ = nullptr;
    Gtk::Label *text_conflict_base_ = nullptr, *text_conflict_disk_ = nullptr;
    Gtk::Label *text_mode_ = nullptr, *text_name_ = nullptr, *text_location_ = nullptr;
    Gtk::Button *text_changes_ = nullptr, *text_edit_button_ = nullptr, *text_save_ = nullptr;
    Gtk::Button *text_cancel_ = nullptr, *text_open_ = nullptr;
    std::optional<fs::TextFile> text_file_;
    std::optional<job::JobId> text_job_;
    std::unordered_set<job::JobId> text_jobs_;
    std::shared_ptr<std::optional<fs::TextFile>> text_file_result_;
    std::shared_ptr<TextSave> text_save_result_;
    std::string text_path_, trash_path_;
    bool trash_info_missing_ = false;
    bool trash_protected_ = false;
    sigc::slot<void> trash_protection_;
    sigc::slot<void> trash_restore_, trash_elsewhere_;
    bool text_editing_ = false, edit_after_read_ = false, writing_text_ = false;
    bool text_conflict_ = false, text_overwrite_confirmation_ = false, trash_mode_ = false;

    Notify notify_;
    FolderEvents folder_events_;
    WatchRoot watch_root_;
    OpenGitLog open_git_log_;
    sigc::slot<void> refresh_trash_;
    bool git_available_ = false;
    his::History *history_ = nullptr;
    Target target_;
    his::FileHistory file_;
    std::string reason_;
    Gtk::Box *head_ = nullptr;
    Gtk::Box *body_ = nullptr;
    Gtk::Box *confirmation_ = nullptr;
    Gtk::Button *restore_ = nullptr;
    Gtk::Button *checkpoint_create_ = nullptr;
    Gtk::Label *progress_ = nullptr;
    Glib::RefPtr<Gio::Cancellable> cancellable_;
    std::optional<Input> queued_;
    std::uint64_t generation_ = 0;
    std::shared_ptr<int> life_ = std::make_shared<int>(0);
    Glib::RefPtr<Gtk::TextBuffer> text_buffer_;
    Glib::RefPtr<Gtk::TextTag> add_tag_, delete_tag_, heading_tag_;
    sigc::connection text_idle_;
    std::vector<TextRun> text_runs_;
    std::size_t next_text_ = 0;
    Rows rows_;
    his::VersionId selected_ = 0;
    std::optional<std::int64_t> compare_at_;
    HistoryPage history_page_ = HistoryPage::CHANGES;
    bool versions_only_ = false;
    std::vector<his::TimelineEntry> timeline_entries_;
    std::string timeline_root_;
    Glib::RefPtr<Gtk::ListStore> timeline_model_;
    Gtk::TreeView *timeline_table_ = nullptr;
    Gtk::Box *timeline_feedback_ = nullptr;
    Gtk::Box *timeline_skeleton_ = nullptr;
    Gtk::Button *timeline_more_ = nullptr;
    Gtk::Label *timeline_empty_ = nullptr;
    std::optional<his::Checkpoint> checkpoint_;
    std::optional<Target> checkpoint_folder_;
    SnapshotColumns snapshot_columns_;
    std::optional<his::DirSnapshot> snapshot_;
    std::optional<std::string> snapshot_work_;
    std::optional<his::DirRestoreResult> snapshot_failures_;
    bool snapshot_trash_extra_ = false;
    bool snapshot_restoring_ = false;
    bool enabled_ = true;
    bool comparing_ = false;
    bool pending_write_ = false;
};

ChangePanel::ChangePanel(job::JobQueue &queue, Notify notify, FolderEvents folder_events,
                         WatchRoot watch_root, OpenGitLog open_git_log,
                         sigc::slot<void> refresh_trash)
    : Gtk::Box(Gtk::ORIENTATION_VERTICAL),
      impl_(std::make_unique<Impl>(*this, queue, std::move(notify), std::move(folder_events),
                                   std::move(watch_root), std::move(open_git_log),
                                   std::move(refresh_trash))) {
    set_no_show_all(true);
    for (auto *child : get_children()) {
        child->show_all();
    }
}

ChangePanel::~ChangePanel() { shutdown(); }

void ChangePanel::set_history(his::History *history, const std::string &reason) {
    impl_->set_history(history, reason);
}

void ChangePanel::set_target(Target target) { impl_->set_target(std::move(target)); }

void ChangePanel::set_git_available(bool available) { impl_->set_git_available(available); }

void ChangePanel::set_enabled(bool enabled) { impl_->set_enabled(enabled); }

void ChangePanel::update_events(const std::vector<core::EventPtr> &events) {
    impl_->update_events(events);
}

void ChangePanel::version_added(const his::Version &version) { impl_->version_added(version); }

bool ChangePanel::cancel_confirmation() { return impl_->cancel_confirmation(); }

void ChangePanel::create_checkpoint(const std::string &folder) { impl_->create_checkpoint(folder); }

void ChangePanel::create_snapshot(const std::string &folder) { impl_->create_snapshot(folder); }

void ChangePanel::open_text(const std::string &path, bool edit) { impl_->open_text(path, edit); }

bool ChangePanel::text_key(GdkEventKey *event) { return impl_->text_key(event); }

bool ChangePanel::finish_text_job(job::JobId id, const std::optional<core::Error> &error) {
    return impl_->finish_text_job(id, error);
}

void ChangePanel::set_trash_target(const std::string &path, bool info_missing,
                                   const sigc::slot<void> &restore,
                                   const sigc::slot<void> &elsewhere, bool is_protected,
                                   const sigc::slot<void> &protection) {
    impl_->set_trash_target(path, info_missing, restore, elsewhere, is_protected, protection);
}

void ChangePanel::shutdown() { impl_->shutdown(); }

} // namespace filescope::ui
