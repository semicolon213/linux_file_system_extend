#include "preview.hpp"

#include "change_panel.hpp"
#include "core/fd.hpp"
#include "diff/diff.hpp"
#include "pre/pre.hpp"

#if FILESCOPE_HAVE_LIBARCHIVE
#include "arc/arc.hpp"
#endif

#include <giomm/appinfo.h>
#include <gtkmm.h>

#if FILESCOPE_HAVE_GTKSOURCEVIEW
#include <gtksourceview/gtksource.h>
#endif
#if FILESCOPE_HAVE_POPPLER
#include <cmath>
#include <poppler.h>
#endif

#include <algorithm>
#include <atomic>
#include <charconv>
#include <filesystem>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <unordered_map>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace filescope::ui {
namespace {

constexpr std::size_t kPage = std::size_t{64} * 1024;
constexpr std::size_t kReadLimit = std::size_t{4} * 1024 * 1024;
constexpr std::size_t kImageLimit = std::size_t{32} * 1024 * 1024;
constexpr int kImageSide = 8192;

enum class View : std::uint8_t {
    MESSAGE,
    TEXT,
    IMAGE,
    CSV,
    HEX,
#if FILESCOPE_HAVE_LIBARCHIVE
    ARCHIVE,
#endif
#if FILESCOPE_HAVE_POPPLER
    PDF,
#endif
};

struct Content {
    View view = View::MESSAGE;
    std::string mode;
    std::string message;
    std::string detail;
    std::string text;
    Glib::RefPtr<Gdk::Pixbuf> image;
    pre::CsvTable csv;
    std::uint64_t size = 0;
    std::uint64_t offset = 0;
    bool open = false;
#if FILESCOPE_HAVE_LIBARCHIVE
    arc::Listing archive;
#endif
#if FILESCOPE_HAVE_POPPLER
    Cairo::RefPtr<Cairo::ImageSurface> pdf;
    int page = 0;
    int pages = 0;
#endif
};

Content message(std::string title, std::string detail = {}, bool open = false,
                std::string mode = {}) {
    Content content;
    content.mode = std::move(mode);
    content.message = std::move(title);
    content.detail = std::move(detail);
    content.open = open;
    return content;
}

std::string dimensions(int width, int height) {
    return std::to_string(width) + " × " + std::to_string(height);
}

#if FILESCOPE_HAVE_POPPLER
Content pdf_content(const std::string &path, int requested) {
    const core::UniqueFd fd(open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    struct stat info {};
    if (!fd || fstat(fd.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
        return message("PDF를 읽을 수 없습니다", {}, true, "PDF");
    }
    const auto size = static_cast<std::uint64_t>(info.st_size);
    const auto bytes = presentation::format_bytes(size);
    if (size > std::uint64_t{64} * 1024 * 1024) {
        return message("PDF가 커서 미리 보지 않습니다", bytes, true, "PDF");
    }
    const auto uri = "file:///proc/self/fd/" + std::to_string(fd.get());
    GError *raw_error = nullptr;
    const auto unref = [](void *object) { g_object_unref(object); };
    const std::unique_ptr<PopplerDocument, decltype(unref)> doc(
        poppler_document_new_from_file(uri.c_str(), nullptr, &raw_error), unref);
    const std::unique_ptr<GError, decltype(&g_error_free)> error(raw_error, g_error_free);
    if (!doc) {
        if (g_error_matches(error.get(), POPPLER_ERROR, POPPLER_ERROR_ENCRYPTED)) {
            return message("암호로 보호된 PDF입니다", {}, true, "PDF");
        }
        return message("PDF를 읽을 수 없습니다", error ? error->message : "", true, "PDF");
    }
    Content content;
    content.pages = poppler_document_get_n_pages(doc.get());
    if (content.pages <= 0) {
        return message("빈 PDF입니다", {}, true, "PDF");
    }
    content.page = std::clamp(requested, 0, content.pages - 1);
    const std::unique_ptr<PopplerPage, decltype(unref)> page(
        poppler_document_get_page(doc.get(), content.page), unref);
    double width = 0, height = 0;
    if (page) {
        poppler_page_get_size(page.get(), &width, &height);
    }
    if (!std::isfinite(width) || width <= 0 || !std::isfinite(height) || height <= 0) {
        return message("PDF 페이지를 읽을 수 없습니다", {}, true, "PDF");
    }
    const auto scale = std::min(2048 / std::max(1.0, width), 4096 / std::max(1.0, height));
    content.pdf = Cairo::ImageSurface::create(Cairo::FORMAT_RGB24,
                                              std::max(1, static_cast<int>(width * scale)),
                                              std::max(1, static_cast<int>(height * scale)));
    const auto context = Cairo::Context::create(content.pdf);
    context->set_source_rgb(1, 1, 1);
    context->paint();
    context->scale(scale, scale);
    poppler_page_render(page.get(), context->cobj());
    content.pdf->flush();
    content.view = View::PDF;
    content.mode = "PDF";
    const bool a4 = (std::abs(width - 595) < 2 && std::abs(height - 842) < 2) ||
                    (std::abs(height - 595) < 2 && std::abs(width - 842) < 2);
    const auto paper = a4 ? "A4"
                          : dimensions(static_cast<int>(std::min(width, 1000000.0)),
                                       static_cast<int>(std::min(height, 1000000.0))) +
                                " pt";
    content.detail = paper + " · " + bytes;
    return content;
}
#endif

Content image_content(const std::string &path, std::uint64_t size, GCancellable *cancel) {
    if (size > kImageLimit) {
        return message("이미지가 커서 미리 보지 않습니다", presentation::format_bytes(size), true,
                       "이미지");
    }
    const core::UniqueFd fd(open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    struct stat info {};
    if (!fd || fstat(fd.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0 ||
        static_cast<std::uint64_t>(info.st_size) != size) {
        return message("이미지를 읽을 수 없습니다", "읽는 중 파일이 바뀌었습니다", true, "이미지");
    }
    const auto bytes = presentation::format_bytes(size);
    int width = 0;
    int height = 0;
    const auto pinned_path = "/proc/self/fd/" + std::to_string(fd.get());
    auto *format = gdk_pixbuf_get_file_info(pinned_path.c_str(), &width, &height);
    const auto facts = dimensions(width, height) + " · " + bytes;
    if (width > kImageSide || height > kImageSide) {
        return message("이미지가 커서 미리 보지 않습니다", facts, true, "이미지");
    }
    if (!format || width <= 0 || height <= 0) {
        return message("이미지를 읽을 수 없습니다", "이미지 머리글을 읽을 수 없습니다", false,
                       "이미지");
    }
    try {
        const std::unique_ptr<char, decltype(&g_free)> mime(gdk_pixbuf_format_get_name(format),
                                                            g_free);
        bool oversized = false;
        auto loader = Gdk::PixbufLoader::create(mime.get());
        const auto close = [loader](Gdk::PixbufLoader *) {
            gdk_pixbuf_loader_close(loader->gobj(), nullptr);
        };
        std::unique_ptr<Gdk::PixbufLoader, decltype(close)> cleanup(loader.get(), close);
        loader->signal_size_prepared().connect([&](int w, int h) {
            oversized = w > kImageSide || h > kImageSide;
            if (oversized) {
                loader->set_size(1, 1);
            }
        });
        std::vector<guint8> buffer(kPage);
        for (std::uint64_t offset = 0; offset < size && !g_cancellable_is_cancelled(cancel);) {
            const auto count = read(fd.get(), buffer.data(),
                                    std::min<std::uint64_t>(buffer.size(), size - offset));
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                return message("이미지를 읽을 수 없습니다", "읽는 중 파일이 바뀌었습니다", true,
                               "이미지");
            }
            loader->write(buffer.data(), count);
            if (oversized) {
                break;
            }
            offset += count;
        }
        cleanup.release()->close();
        if (oversized) {
            return message("이미지가 커서 미리 보지 않습니다", facts, true, "이미지");
        }
        Content content;
        content.view = View::IMAGE;
        content.mode = "이미지";
        content.image = loader->get_pixbuf();
        if (content.image) {
            content.detail = dimensions(width, height) + " · " +
                             Glib::ustring(mime.get()).uppercase().raw() + " · " + bytes;
            return content;
        }
    } catch (const Glib::Error &error) {
        const auto reason = error.what();
        return message("이미지를 읽을 수 없습니다", reason.substr(0, reason.find('\n')), false,
                       "이미지");
    }
    return message("이미지를 읽을 수 없습니다", "이미지 데이터가 없습니다", false, "이미지");
}

std::string lower_extension(const std::string &path) {
    auto extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), g_ascii_tolower);
    return extension;
}

Content window_content(pre::Window data, const std::string &extension, bool hex_only) {
    const bool csv = extension == ".csv" || extension == ".tsv";
    auto sample = std::string_view(data.bytes);
    if (!hex_only && data.file_size > sample.size()) {
        const char *end = nullptr;
        if (!g_utf8_validate_len(sample.data(), sample.size(), &end) &&
            sample.data() + sample.size() - end < 4 &&
            g_utf8_get_char_validated(end, sample.data() + sample.size() - end) == -2U) {
            sample = sample.substr(0, end - sample.data());
        }
    }
    Content content;
    if (!hex_only && diff::classify(sample) == diff::ContentKind::TEXT) {
        if (csv) {
            pre::CsvOptions options;
            options.delimiter = extension == ".tsv" ? '\t' : ',';
            auto table = pre::parse_csv(sample, options);
            if (table) {
                content.view = View::CSV;
                content.mode = "CSV 표";
                content.detail = options.delimiter == '\t' ? "탭 구분" : "쉼표 구분";
                content.csv = std::move(table).value();
                // shortcut: a CSV preview reads one 4 MiB window, extend with streaming CSV for
                // larger inputs.
                if (data.file_size > data.bytes.size()) {
                    content.csv.truncated = true;
                }
                return content;
            }
        } else {
            if (data.file_size > kReadLimit) {
                return message("미리보기 한도(4 MiB)를 넘는 파일입니다", {}, true, "텍스트");
            }
            content.view = View::TEXT;
            content.mode = "텍스트";
            content.text = std::move(data.bytes);
            return content;
        }
    }
    const auto offset = data.file_size == 0 ? 0 : std::min(data.offset, data.file_size - 1);
    if (offset < data.offset) {
        return message("오프셋이 파일 범위를 벗어났습니다", {}, false, "HEX");
    }
    const auto hex = pre::format_hex(std::string_view(data.bytes).substr(0, kPage), offset);
    if (!hex) {
        return message("파일을 열 수 없습니다", hex.error().message, true, "HEX");
    }
    content.view = View::HEX;
    content.mode = "HEX";
    content.size = data.file_size;
    content.offset = offset;
    content.text = hex.value();
    if (csv) {
        content.detail = "텍스트가 아니어서 HEX로 보입니다";
    } else if (extension == ".txt") {
        content.detail =
            data.file_size > kReadLimit ? "텍스트 미리보기 한도(4 MiB)" : "텍스트로 열 수 없음";
        content.open = true;
    }
    return content;
}

Content read_content(const std::string &path, bool directory, bool deleted,
                     std::optional<std::uint64_t> hex_offset, GCancellable *cancel) {
    if (deleted) {
        return message("파일이 없어졌습니다");
    }
    if (directory) {
        std::error_code error;
        std::filesystem::directory_iterator next(path, error), end;
        std::size_t count = 0;
        while (!error && next != end && !g_cancellable_is_cancelled(cancel)) {
            ++count;
            next.increment(error);
        }
        return message("폴더는 미리 보지 않습니다" +
                           (error ? std::string{} : " · 항목 " + std::to_string(count) + "개"),
                       error ? error.message() : "");
    }
    const auto extension = lower_extension(path);
#if FILESCOPE_HAVE_POPPLER
    if (!hex_offset && extension == ".pdf") {
        return pdf_content(path, 0);
    }
#endif
    auto window = pre::read_window(path, hex_offset.value_or(0), hex_offset ? kPage : kReadLimit);
    if (!window) {
        return window.error().code == core::ErrorCode::NOT_FOUND
                   ? message("파일이 없어졌습니다")
                   : message("파일을 열 수 없습니다", window.error().message, true);
    }
    auto data = std::move(window).value();
    if (!hex_offset) {
#if FILESCOPE_HAVE_POPPLER
        if (data.bytes.compare(0, 5, "%PDF-") == 0) {
            return pdf_content(path, 0);
        }
#endif
        if (diff::classify(data.bytes) == diff::ContentKind::IMAGE) {
            return image_content(path, data.file_size, cancel);
        }
#if FILESCOPE_HAVE_LIBARCHIVE
        const bool archive_extension = extension == ".zip" || extension == ".tar" ||
                                       extension == ".7z" || extension == ".gz" ||
                                       extension == ".xz" || extension == ".rar";
        const auto cancellable = Glib::wrap(cancel, true);
        auto listing = arc::list(path, {}, cancellable);
        // A zero-filled file is indistinguishable from an empty, uncompressed tar.
        if (listing && (archive_extension || !listing.value().entries.empty() ||
                        data.bytes.find_first_not_of('\0') != std::string::npos)) {
            Content content;
            content.view = View::ARCHIVE;
            content.mode = "압축 목록";
            content.archive = std::move(listing).value();
            content.detail = presentation::display_path(content.archive.format);
            if (content.detail.compare(0, 3, "ZIP") == 0) {
                content.detail = "ZIP";
            }
            return content;
        }
        if (!listing && archive_extension &&
            listing.error().code != core::ErrorCode::NOT_SUPPORTED) {
            return message("압축 목록을 읽을 수 없습니다",
                           presentation::display_path(listing.error().message), true, "압축 목록");
        }
#endif
    }
    return window_content(std::move(data), extension, hex_offset.has_value());
}

#if FILESCOPE_HAVE_LIBARCHIVE
Content read_archive_entry(const std::string &path, const std::string &entry,
                           std::optional<std::uint64_t> offset, GCancellable *cancel) {
    const auto cancellable = Glib::wrap(cancel, true);
    auto result = arc::read_entry(path, entry, {}, cancellable);
    if (!result) {
        return message(result.error().code == core::ErrorCode::TOO_LARGE
                           ? "미리보기 한도(4 MiB)를 넘는 항목입니다"
                           : "압축 항목을 읽을 수 없습니다",
                       presentation::display_path(result.error().message));
    }
    auto bytes = std::move(result).value();
    const auto size = bytes.size();
    if (!offset && diff::classify(bytes) == diff::ContentKind::IMAGE) {
        try {
            auto loader = Gdk::PixbufLoader::create();
            int width = 0, height = 0;
            loader->signal_size_prepared().connect([&](int w, int h) {
                width = w;
                height = h;
                if (w > kImageSide || h > kImageSide) {
                    loader->set_size(1, 1);
                }
            });
            const bool written = gdk_pixbuf_loader_write(
                loader->gobj(), reinterpret_cast<const guchar *>(bytes.data()), size, nullptr);
            const bool closed = gdk_pixbuf_loader_close(loader->gobj(), nullptr);
            if (width > kImageSide || height > kImageSide) {
                return message("이미지가 커서 미리 보지 않습니다", dimensions(width, height), false,
                               "이미지");
            }
            if (written && closed && loader->get_pixbuf()) {
                Content content;
                content.view = View::IMAGE;
                content.mode = "이미지";
                content.image = loader->get_pixbuf();
                content.detail =
                    dimensions(width, height) + " · " + presentation::format_bytes(size);
                return content;
            }
        } catch (const Glib::Error &error) {
            return message("이미지를 읽을 수 없습니다", error.what(), false, "이미지");
        }
        return message("이미지를 읽을 수 없습니다", {}, false, "이미지");
    }
    if (offset) {
        bytes.erase(0, std::min<std::uint64_t>(*offset, size));
    }
    return window_content({std::move(bytes), offset.value_or(0), size}, lower_extension(entry),
                          offset.has_value());
}
#endif

std::string hex_address(std::uint64_t value) {
    std::ostringstream text;
    text << "0x" << std::hex << std::setfill('0') << std::setw(8) << value;
    return text.str();
}

void name(Gtk::Widget &widget, const Glib::ustring &value) {
    widget.get_accessible()->set_name(value);
}

} // namespace

void set_preview_text(Gtk::TextView &editor, const Glib::ustring &text) {
    const auto buffer = editor.get_buffer();
#if FILESCOPE_HAVE_GTKSOURCEVIEW
    auto *source = GTK_SOURCE_BUFFER(buffer->gobj());
    gtk_source_buffer_begin_not_undoable_action(source);
#endif
    buffer->set_text(text);
#if FILESCOPE_HAVE_GTKSOURCEVIEW
    gtk_source_buffer_end_not_undoable_action(source);
#endif
}

#if FILESCOPE_HAVE_GTKSOURCEVIEW
Gtk::TextView &make_preview_text_view() {
    auto *source = GTK_SOURCE_VIEW(gtk_source_view_new());
    gtk_source_view_set_show_line_numbers(source, true);
    gtk_source_view_set_highlight_current_line(source, true);
    auto *manager = gtk_source_style_scheme_manager_get_default();
    auto *scheme = gtk_source_style_scheme_manager_get_scheme(manager, "oblivion");
    if (!scheme) {
        scheme = gtk_source_style_scheme_manager_get_scheme(manager, "classic");
    }
    auto *buffer = GTK_SOURCE_BUFFER(gtk_text_view_get_buffer(GTK_TEXT_VIEW(source)));
    gtk_source_buffer_set_style_scheme(buffer, scheme);
    auto &editor = *Gtk::manage(Glib::wrap(GTK_TEXT_VIEW(source)));
    editor.get_style_context()->add_class("fs-source-preview");
    return editor;
}

std::string set_preview_language(Gtk::TextView &editor, const std::string &path) {
    auto *language = gtk_source_language_manager_guess_language(
        gtk_source_language_manager_get_default(), path.c_str(), nullptr);
    auto *buffer = GTK_SOURCE_BUFFER(gtk_text_view_get_buffer(editor.gobj()));
    gtk_source_buffer_set_language(buffer, language);
    return language ? gtk_source_language_get_name(language) : "";
}
#else
Gtk::TextView &make_preview_text_view() {
    auto &editor = *Gtk::make_managed<Gtk::TextView>();
    editor.set_border_window_size(Gtk::TEXT_WINDOW_LEFT, 38);
    editor.signal_draw().connect(
        [&editor](const Cairo::RefPtr<Cairo::Context> &cr) {
            const auto gutter = editor.get_window(Gtk::TEXT_WINDOW_LEFT);
            if (!gutter || !gtk_cairo_should_draw_window(cr->cobj(), gutter->gobj())) {
                return false;
            }
            cr->save();
            gtk_cairo_transform_to_window(cr->cobj(), GTK_WIDGET(editor.gobj()), gutter->gobj());
            const auto style = editor.get_style_context();
            Gdk::RGBA color;
            if (style->lookup_color("fs_bg", color)) {
                cr->set_source_rgba(color.get_red(), color.get_green(), color.get_blue(),
                                    color.get_alpha());
                cr->rectangle(0, 0, 38, editor.get_allocated_height());
                cr->fill();
            }
            if (!style->lookup_color("fs_dim", color)) {
                color = style->get_color(Gtk::STATE_FLAG_NORMAL);
            }
            cr->set_source_rgba(color.get_red(), color.get_green(), color.get_blue(),
                                color.get_alpha());
            Gdk::Rectangle visible;
            editor.get_visible_rect(visible);
            Gtk::TextBuffer::iterator line;
            int y = 0;
            editor.get_line_at_y(line, visible.get_y(), y);
            auto layout = editor.create_pango_layout("");
            do {
                layout->set_text(std::to_string(line.get_line() + 1));
                int width = 0, height = 0;
                layout->get_pixel_size(width, height);
                int line_height = 0, window_x = 0, window_y = 0;
                editor.get_line_yrange(line, y, line_height);
                editor.buffer_to_window_coords(Gtk::TEXT_WINDOW_LEFT, 0, y, window_x, window_y);
                cr->move_to(34 - width, window_y + (line_height - height) / 2.0);
                layout->show_in_cairo_context(cr);
            } while (y < visible.get_y() + visible.get_height() && line.forward_line());
            cr->restore();
            return false;
        },
        true);
    return editor;
}
#endif

class Preview::Impl final {
  public:
    Impl(Gtk::Box &box, Action open_default, Action show_text)
        : box_(box), open_default_(std::move(open_default)), show_text_(std::move(show_text)) {
        box_.pack_start(mode_, false, false);
        mode_.pack_start(view_, false, false);
        mode_.pack_start(detail_, true, true);
        mode_.pack_start(header_, false, false);
        detail_.set_xalign(0);
        detail_.set_line_wrap(true);
        view_.get_style_context()->add_class("fs-preview-mode");
        detail_.get_style_context()->add_class("fs-dim");
        header_.set_active(true);
        header_.signal_toggled().connect([this] {
            if (content_.view == View::CSV) {
                reset_body();
#if FILESCOPE_HAVE_LIBARCHIVE
                render_entry_header();
#endif
                render_csv();
            }
        });
        box_.pack_start(body_);
    }

    ~Impl() {
        life_.reset();
        cancel_request();
    }

    void clear() {
        cancel_request();
        reset_body();
        content_ = {};
#if FILESCOPE_HAVE_LIBARCHIVE
        entry_.clear();
#endif
    }

#if FILESCOPE_HAVE_LIBARCHIVE
    bool archive_list_has_focus() const {
        const auto *window = dynamic_cast<const Gtk::Window *>(box_.get_toplevel());
        const auto *focus = window ? window->get_focus() : nullptr;
        return content_.view == View::ARCHIVE && dynamic_cast<const Gtk::TreeView *>(focus) &&
               focus->is_ancestor(box_);
    }
#endif

    void cancel_request() {
        pending_.reset();
        if (cancel_) {
            cancel_->cancel();
            cancel_.reset();
        }
    }

    void load(std::string path, bool directory, bool deleted) {
        path_ = std::move(path);
        directory_ = directory;
        deleted_ = deleted;
#if FILESCOPE_HAVE_LIBARCHIVE
        entry_.clear();
        focus_archive_ = false;
#endif
#if FILESCOPE_HAVE_POPPLER
        pdf_focus_ = PdfFocus::NONE;
#endif
        request_content();
    }

  private:
    void request_content(std::optional<std::uint64_t> offset = {}
#if FILESCOPE_HAVE_POPPLER
                         ,
                         std::optional<int> pdf_page = {}
#endif
    ) {
        cancel_request();
        if (path_.empty()) {
            return;
        }
        if (!offset) {
            content_ = {};
            focus_hex_ = false;
#if FILESCOPE_HAVE_POPPLER
            if (pdf_page || (!directory_ && !deleted_ && lower_extension(preview_path()) == ".pdf"
#if FILESCOPE_HAVE_LIBARCHIVE
                             && entry_.empty()
#endif
                                 )) {
                show_pdf_loading();
            } else
#endif
            {
                show_loading();
            }
        }
        auto request = std::make_unique<Request>();
        request->owner = this;
        request->life = life_;
        request->path = path_;
        request->directory = directory_;
        request->deleted = deleted_;
        request->offset = offset;
#if FILESCOPE_HAVE_LIBARCHIVE
        request->entry = entry_;
#endif
#if FILESCOPE_HAVE_POPPLER
        request->pdf_page = pdf_page;
#endif
        pending_ = std::move(request);
        start_pending();
    }

    struct Request {
        Impl *owner = nullptr;
        std::weak_ptr<int> life;
        std::string path;
        bool directory = false;
        bool deleted = false;
        std::optional<std::uint64_t> offset;
#if FILESCOPE_HAVE_LIBARCHIVE
        std::string entry;
#endif
#if FILESCOPE_HAVE_POPPLER
        std::optional<int> pdf_page;
#endif
        Content content;
        std::atomic<bool> submitted{false};
        std::atomic<bool> completed{false};
    };

    void start_pending() {
        if (running_ || !pending_) {
            return;
        }
        running_ = true;
        cancel_ = Gio::Cancellable::create();
        auto *task = g_task_new(nullptr, cancel_->gobj(), ready, nullptr);
        pending_->submitted.store(true, std::memory_order_release);
        g_task_set_task_data(task, pending_.release(), [](gpointer p) {
            const std::unique_ptr<Request> owned(static_cast<Request *>(p));
        });
        g_task_run_in_thread(task, compute);
        g_object_unref(task);
    }

    static void compute(GTask *task, gpointer, gpointer data, GCancellable *cancel) {
        auto &request = *static_cast<Request *>(data);
        g_assert_true(request.submitted.load(std::memory_order_acquire));
        try {
            if (!g_cancellable_is_cancelled(cancel)) {
#if FILESCOPE_HAVE_LIBARCHIVE
                if (!request.entry.empty()) {
                    request.content =
                        read_archive_entry(request.path, request.entry, request.offset, cancel);
                } else
#endif
#if FILESCOPE_HAVE_POPPLER
                    if (request.pdf_page) {
                    request.content = pdf_content(request.path, *request.pdf_page);
                } else
#endif
                {
                    request.content = read_content(request.path, request.directory, request.deleted,
                                                   request.offset, cancel);
                }
            }
        } catch (const std::exception &error) {
            request.content = message("파일을 열 수 없습니다", error.what(), true);
        }
        request.completed.store(true, std::memory_order_release);
        g_task_return_boolean(task, true);
    }

    static void ready(GObject *, GAsyncResult *result, gpointer) {
        auto *task = G_TASK(result);
        auto &request = *static_cast<Request *>(g_task_get_task_data(task));
        g_assert_true(request.completed.load(std::memory_order_acquire));
        const bool success = g_task_propagate_boolean(task, nullptr);
        if (request.life.expired()) {
            return;
        }
        auto &owner = *request.owner;
        owner.running_ = false;
        if (success) {
            owner.render(std::move(request.content));
        }
        owner.start_pending();
    }

    void reset_body() {
        for (auto *child : body_.get_children()) {
            body_.remove(*child);
        }
    }

    void set_mode(const std::string &mode, const std::string &detail, bool header) {
        view_.set_text(mode);
        detail_.set_text(detail);
        view_.set_visible(!mode.empty());
        detail_.set_visible(!detail.empty());
        header_.set_visible(header);
        mode_.set_visible(!mode.empty() || !detail.empty() || header);
    }

    void label(const std::string &text, const char *style) {
        auto *widget = Gtk::make_managed<Gtk::Label>(presentation::display_path(text));
        widget->set_xalign(0);
        widget->set_line_wrap(true);
        widget->get_style_context()->add_class(style);
        body_.pack_start(*widget, false, false);
    }

    void show_loading() {
        reset_body();
        set_mode({}, {}, false);
#if FILESCOPE_HAVE_LIBARCHIVE
        render_entry_header();
#endif
        auto *skeleton = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL, 6);
        name(*skeleton, "불러오는 중…");
        for (int i = 0; i < 6; ++i) {
            auto *line = Gtk::make_managed<Gtk::Box>();
            line->get_style_context()->add_class("fs-skeleton");
            skeleton->pack_start(*line, false, false);
        }
        body_.pack_start(*skeleton, false, false);
        body_.show_all();
    }

#if FILESCOPE_HAVE_LIBARCHIVE
    struct ArchiveColumns : Gtk::TreeModel::ColumnRecord {
        Gtk::TreeModelColumn<unsigned> index;
        Gtk::TreeModelColumn<Glib::ustring> path, folder_icon, size, time, status_icon, reason;
        Gtk::TreeModelColumn<bool> unsafe;

        ArchiveColumns() {
            add(index);
            add(path);
            add(folder_icon);
            add(size);
            add(time);
            add(status_icon);
            add(reason);
            add(unsafe);
        }
    };

    void render_entry_header() {
        if (entry_.empty()) {
            return;
        }
        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 6);
        auto *back = Gtk::make_managed<Gtk::Button>("← 압축 목록");
        name(*back, "압축 목록으로 돌아가기");
        back->signal_clicked().connect([this] {
            entry_.clear();
            focus_archive_ = true;
            request_content();
        });
        auto *path = Gtk::make_managed<Gtk::Label>(presentation::display_path(entry_));
        path->set_ellipsize(Pango::ELLIPSIZE_MIDDLE);
        path->set_xalign(0);
        path->get_style_context()->add_class("fs-data");
        bar->pack_start(*back, false, false);
        bar->pack_start(*path);
        body_.pack_start(*bar, false, false);
    }

    void render_archive() {
        if (content_.archive.truncated) {
            label("처음 10,000개 항목만 보입니다", "fs-preview-notice");
        }
        auto *table = Gtk::make_managed<Gtk::TreeView>();
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        const auto model = Gtk::ListStore::create(archive_columns_);
        table->set_model(model);
        table->get_style_context()->add_class("fs-preview-csv");
        name(*table,
             "압축 파일 목록: " + presentation::display_path(Glib::path_get_basename(path_)) +
                 ", " + std::to_string(content_.archive.entries.size()) + "개");

        auto *path = Gtk::make_managed<Gtk::TreeViewColumn>("이름");
        auto *folder = Gtk::make_managed<Gtk::CellRendererPixbuf>();
        auto *name_cell = Gtk::make_managed<Gtk::CellRendererText>();
        name_cell->set_fixed_size(-1, 24);
        name_cell->property_ellipsize() = Pango::ELLIPSIZE_MIDDLE;
        path->pack_start(*folder, false);
        path->add_attribute(*folder, "icon-name", archive_columns_.folder_icon);
        path->pack_start(*name_cell);
        path->add_attribute(*name_cell, "text", archive_columns_.path);
        Gdk::RGBA dim;
        if (table->get_style_context()->lookup_color("fs_dim", dim)) {
            name_cell->property_foreground_rgba() = dim;
            path->add_attribute(*name_cell, "foreground-set", archive_columns_.unsafe);
        }
        path->set_expand(true);
        table->append_column(*path);
        table->append_column("크기", archive_columns_.size);
        table->append_column("수정 시각", archive_columns_.time);
        auto columns = table->get_columns();
        for (auto *column : {columns[1], columns[2]}) {
            static_cast<Gtk::CellRendererText *>(column->get_first_cell())->property_family() =
                "monospace";
        }
        if (table->get_style_context()->lookup_color("fs_dim", dim)) {
            static_cast<Gtk::CellRendererText *>(columns[2]->get_first_cell())
                ->property_foreground_rgba() = dim;
        }
        auto *status = Gtk::make_managed<Gtk::CellRendererPixbuf>();
        auto *flags = Gtk::make_managed<Gtk::TreeViewColumn>("표시", *status);
        flags->add_attribute(*status, "icon-name", archive_columns_.status_icon);
        flags->set_sizing(Gtk::TREE_VIEW_COLUMN_FIXED);
        flags->set_fixed_width(22);
        table->append_column(*flags);
        table->set_tooltip_column(archive_columns_.reason.index());

        for (unsigned i = 0; i < content_.archive.entries.size(); ++i) {
            const auto &entry = content_.archive.entries[i];
            const auto row = *model->append();
            row[archive_columns_.index] = i;
            row[archive_columns_.path] = presentation::display_path(entry.name);
            row[archive_columns_.folder_icon] =
                entry.type == core::FileType::DIRECTORY ? "folder-symbolic" : "";
            row[archive_columns_.size] = presentation::format_bytes(entry.size);
            row[archive_columns_.time] =
                entry.mtime_ns ? presentation::format_time(*entry.mtime_ns / 1000, false) : "";
            row[archive_columns_.unsafe] = entry.unsafe;
            row[archive_columns_.reason] = entry.unsafe ? "위험한 경로: " + entry.unsafe_reason
                                           : entry.encrypted ? "암호화된 항목"
                                                             : "";
            row[archive_columns_.status_icon] = entry.unsafe      ? "dialog-warning-symbolic"
                                                : entry.encrypted ? "changes-prevent-symbolic"
                                                                  : "";
        }
        table->get_selection()->signal_changed().connect([this, table] {
            const auto row = table->get_selection()->get_selected();
            const Glib::ustring reason = row ? Glib::ustring((*row)[archive_columns_.reason]) : "";
            table->get_accessible()->set_description(reason);
            set_mode(content_.mode,
                     reason.empty() ? content_.detail : "이 항목은 열지 않습니다: " + reason.raw(),
                     false);
        });
        table->signal_row_activated().connect(
            [this, model](const Gtk::TreeModel::Path &selected, Gtk::TreeViewColumn *) {
                const auto row = model->get_iter(selected);
                const auto &entry = content_.archive.entries[(*row)[archive_columns_.index]];
                if (!entry.unsafe && !entry.encrypted && entry.type == core::FileType::REGULAR) {
                    entry_ = entry.name;
                    request_content();
                }
            });
        scroll->add(*table);
        body_.pack_start(*scroll);
        if (std::exchange(focus_archive_, false)) {
            body_.show_all();
            table->grab_focus();
        }
    }
#endif

#if FILESCOPE_HAVE_POPPLER
    enum class PdfFocus : std::uint8_t { NONE, WELL, PREVIOUS, NEXT };

    void show_pdf_loading() {
        reset_body();
        set_mode("PDF", {}, false);
        auto *well = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_VERTICAL);
        well->get_style_context()->add_class("fs-preview-image");
        auto *spinner = Gtk::make_managed<Gtk::Spinner>();
        spinner->set_halign(Gtk::ALIGN_CENTER);
        spinner->set_valign(Gtk::ALIGN_CENTER);
        name(*spinner, "PDF 페이지를 그리는 중");
        spinner->start();
        well->pack_start(*spinner);
        body_.pack_start(*well);
        body_.show_all();
    }

    void move_pdf(int page, PdfFocus focus) {
        if (page >= 0 && page < content_.pages && page != content_.page) {
            pdf_focus_ = focus;
            request_content({}, page);
        }
    }

    void render_pdf() {
        auto *well = Gtk::make_managed<Gtk::DrawingArea>();
        well->get_style_context()->add_class("fs-preview-image");
        well->set_can_focus(true);
        const auto page = std::to_string(content_.page + 1);
        const auto pages = std::to_string(content_.pages);
        name(*well, "PDF 미리보기: " + presentation::display_path(Glib::path_get_basename(path_)) +
                        ", " + pages + "쪽 중 " + page + "쪽");
        well->signal_draw().connect(
            [well, surface = content_.pdf](const Cairo::RefPtr<Cairo::Context> &cr) {
                const auto w = well->get_allocated_width();
                const auto h = well->get_allocated_height();
                const auto width = surface->get_width();
                const auto height = surface->get_height();
                const auto scale =
                    std::min(static_cast<double>(w) / width, static_cast<double>(h) / height);
                auto *style = well->get_style_context()->gobj();
                gtk_render_background(style, cr->cobj(), 0, 0, w, h);
                cr->save();
                cr->translate((w - width * scale) / 2, (h - height * scale) / 2);
                cr->scale(scale, scale);
                cr->set_source(surface, 0, 0);
                cr->paint();
                cr->restore();
                if (well->has_visible_focus()) {
                    gtk_render_focus(style, cr->cobj(), 0, 0, w, h);
                }
                return true;
            });
        well->signal_key_press_event().connect(
            [this](GdkEventKey *event) {
                switch (event->keyval) {
                case GDK_KEY_Page_Up:
                case GDK_KEY_Left:
                    move_pdf(content_.page - 1, PdfFocus::WELL);
                    return true;
                case GDK_KEY_Page_Down:
                case GDK_KEY_Right:
                    move_pdf(content_.page + 1, PdfFocus::WELL);
                    return true;
                case GDK_KEY_Home:
                    move_pdf(0, PdfFocus::WELL);
                    return true;
                case GDK_KEY_End:
                    move_pdf(content_.pages - 1, PdfFocus::WELL);
                    return true;
                default:
                    return false;
                }
            },
            false);
        body_.pack_start(*well);

        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        bar->set_size_request(-1, 30);
        auto *prev = Gtk::make_managed<Gtk::Button>("이전");
        prev->set_size_request(26, -1);
        name(*prev, "이전 페이지");
        prev->set_sensitive(content_.page > 0);
        prev->signal_clicked().connect([this] { move_pdf(content_.page - 1, PdfFocus::PREVIOUS); });
        bar->pack_start(*prev, false, false);

        auto *number = Gtk::make_managed<Gtk::Stack>();
        auto *counter = Gtk::make_managed<Gtk::Button>(page + " / " + pages);
        name(*counter, page + " / " + pages);
        counter->get_accessible()->set_description("페이지 번호로 이동");
        counter->get_style_context()->add_class("fs-data");
        auto *entry = Gtk::make_managed<Gtk::Entry>();
        entry->set_width_chars(3);
        entry->set_size_request(56, -1);
        entry->set_input_purpose(Gtk::INPUT_PURPOSE_DIGITS);
        name(*entry, "페이지 번호로 이동");
        number->add(*counter, "counter");
        number->add(*entry, "entry");
        counter->signal_clicked().connect([number, entry, page] {
            entry->set_text(page);
            entry->unset_icon(Gtk::ENTRY_ICON_SECONDARY);
            number->set_visible_child("entry");
            entry->grab_focus();
            entry->select_region(0, -1);
        });
        entry->signal_activate().connect([this, entry, number, counter] {
            const auto input = entry->get_text().raw();
            const auto end = input.data() + input.size();
            int value = 0;
            const auto parsed = std::from_chars(input.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end || value < 1 ||
                value > content_.pages) {
                entry->set_icon_from_icon_name("dialog-warning-symbolic",
                                               Gtk::ENTRY_ICON_SECONDARY);
                entry->set_icon_tooltip_text("페이지 번호가 범위를 벗어났습니다",
                                             Gtk::ENTRY_ICON_SECONDARY);
            } else if (value - 1 == content_.page) {
                number->set_visible_child("counter");
                counter->grab_focus();
            } else {
                move_pdf(value - 1, PdfFocus::WELL);
            }
        });
        bar->pack_start(*number, false, false);
        auto *next = Gtk::make_managed<Gtk::Button>("다음");
        name(*next, "다음 페이지");
        next->set_sensitive(content_.page + 1 < content_.pages);
        next->signal_clicked().connect([this] { move_pdf(content_.page + 1, PdfFocus::NEXT); });
        bar->pack_start(*next, false, false);

        auto *facts = Gtk::make_managed<Gtk::Label>(content_.detail);
        facts->get_style_context()->add_class("fs-dim");
        facts->set_xalign(1);
        bar->pack_start(*facts);
        body_.pack_start(*bar, false, false);
        body_.show_all();
        number->set_visible_child("counter");
        const auto focus = std::exchange(pdf_focus_, PdfFocus::NONE);
        if (focus != PdfFocus::NONE) {
            auto *control = focus == PdfFocus::PREVIOUS && prev->get_sensitive() ? prev
                            : focus == PdfFocus::NEXT && next->get_sensitive()   ? next
                                                                                 : nullptr;
            (control ? static_cast<Gtk::Widget *>(control) : well)->grab_focus();
        }
    }
#endif

    void render(Content content) {
        content_ = std::move(content);
        reset_body();
        bool detail = content_.view == View::CSV || content_.view == View::HEX;
#if FILESCOPE_HAVE_LIBARCHIVE
        detail |= content_.view == View::ARCHIVE;
#endif
        set_mode(content_.mode, detail ? content_.detail : "", content_.view == View::CSV);
#if FILESCOPE_HAVE_LIBARCHIVE
        render_entry_header();
#endif
        switch (content_.view) {
        case View::MESSAGE:
            label(content_.message, "fs-empty-title");
            if (!content_.detail.empty()) {
                label(content_.detail, "fs-change-path");
            }
            break;
        case View::TEXT:
            if (show_text_
#if FILESCOPE_HAVE_LIBARCHIVE
                && entry_.empty()
#endif
            ) {
                show_text_();
                return;
            }
            if (content_.text.empty()) {
                label("빈 파일입니다", "fs-empty-title");
            } else {
                draw_code(true);
            }
            break;
        case View::IMAGE:
            render_image();
            break;
        case View::CSV:
            render_csv();
            return;
        case View::HEX:
            render_hex();
            break;
#if FILESCOPE_HAVE_LIBARCHIVE
        case View::ARCHIVE:
            render_archive();
            break;
#endif
#if FILESCOPE_HAVE_POPPLER
        case View::PDF:
            render_pdf();
            break;
#endif
        }
        if (content_.open && (content_.view != View::HEX || show_text_)
#if FILESCOPE_HAVE_LIBARCHIVE
            && entry_.empty()
#endif
        ) {
            auto *open = Gtk::make_managed<Gtk::Button>("기본 프로그램으로 열기");
            open->signal_clicked().connect(open_default_);
            body_.pack_start(*open, false, false);
        }
        body_.show_all();
    }

    void render_image() {
        auto *well = Gtk::make_managed<Gtk::DrawingArea>();
        well->get_style_context()->add_class("fs-preview-image");
        const auto image = content_.image;
        const int width = image->get_width();
        const int height = image->get_height();
        name(*well, "이미지 미리보기: " +
                        presentation::display_path(Glib::path_get_basename(preview_path())) + ", " +
                        std::to_string(width) + "×" + std::to_string(height));
        well->signal_draw().connect([well, image, width, height, fitted = image](
                                        const Cairo::RefPtr<Cairo::Context> &cr) mutable {
            const auto w = well->get_allocated_width();
            const auto h = well->get_allocated_height();
            const auto ratio =
                std::min({1.0, static_cast<double>(w) / width, static_cast<double>(h) / height});
            const int fitted_width = std::max(1, static_cast<int>(width * ratio));
            const int fitted_height = std::max(1, static_cast<int>(height * ratio));
            if (fitted->get_width() != fitted_width || fitted->get_height() != fitted_height) {
                fitted = ratio == 1.0 ? image
                                      : image->scale_simple(fitted_width, fitted_height,
                                                            Gdk::INTERP_BILINEAR);
            }
            gtk_render_background(well->get_style_context()->gobj(), cr->cobj(), 0, 0, w, h);
            Gdk::Cairo::set_source_pixbuf(cr, fitted, (w - fitted_width) / 2.0,
                                          (h - fitted_height) / 2.0);
            cr->paint();
            return true;
        });
#if FILESCOPE_HAVE_LIBARCHIVE
        if (entry_.empty())
#endif
        {
            well->add_events(Gdk::BUTTON_PRESS_MASK);
            well->signal_button_press_event().connect([this](GdkEventButton *event) {
                if (event->type == GDK_2BUTTON_PRESS && event->button == GDK_BUTTON_PRIMARY) {
                    open_default_();
                    return true;
                }
                return false;
            });
        }
        body_.pack_start(*well);
        label(content_.detail, "fs-change-path");
    }

    void render_csv() {
        if (content_.view != View::CSV) {
            return;
        }
        const auto &csv = content_.csv;
        if (csv.truncated) {
            label("처음 10,000행·256열만 보입니다", "fs-preview-notice");
        }
        if (csv.error_record) {
            label(std::to_string(*csv.error_record) +
                      "번째 레코드에서 형식이 깨졌습니다. 그 앞까지 보입니다",
                  "fs-preview-notice");
        }
        if (csv.rows.empty()) {
            label("빈 CSV입니다", "fs-empty-title");
            body_.show_all();
            return;
        }
        auto *table = Gtk::make_managed<Gtk::TreeView>();
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        std::vector<GType> types(csv.columns + 1, G_TYPE_STRING);
        auto model = Glib::wrap(gtk_list_store_newv(static_cast<int>(types.size()), types.data()));
        table->set_fixed_height_mode(true);
        table->get_style_context()->add_class("fs-preview-csv");
        name(*table,
             "CSV 표: " + presentation::display_path(Glib::path_get_basename(preview_path())) +
                 ", " + std::to_string(csv.rows.size()) + "행 " + std::to_string(csv.columns) +
                 "열");
        const std::size_t first = header_.get_active() ? 1 : 0;
        auto layout = table->create_pango_layout("");
        std::unordered_map<std::string_view, int> widths;
        const auto text_width = [&layout, &widths](const std::string &field) {
            if (const auto found = widths.find(field); found != widths.end()) {
                return found->second;
            }
            int width = 0;
            int height = 0;
            layout->set_text(field);
            layout->get_pixel_size(width, height);
            width = std::min(240, width + 18);
            if (widths.size() < 1024) {
                widths.emplace(field, width);
            }
            return width;
        };
        for (std::size_t col = 0; col < types.size(); ++col) {
            auto *renderer = Gtk::make_managed<Gtk::CellRendererText>();
            renderer->property_ellipsize() = Pango::ELLIPSIZE_END;
            renderer->set_fixed_size(-1, 24);
            const auto title = col == 0                                  ? "#"
                               : first && col <= csv.rows.front().size() ? csv.rows.front()[col - 1]
                                                                         : std::to_string(col);
            auto *column = Gtk::make_managed<Gtk::TreeViewColumn>(title, *renderer);
            column->add_attribute(*renderer, "text", static_cast<int>(col));
            column->set_sizing(Gtk::TREE_VIEW_COLUMN_FIXED);
            int width = 44;
            if (col == 0) {
                renderer->property_family() = "monospace";
                renderer->property_size_points() = 12;
            } else {
                width = std::max(48, text_width(title));
                for (const auto &row : csv.rows) {
                    if (width == 240) {
                        break;
                    }
                    if (col <= row.size()) {
                        width = std::max(width, text_width(row[col - 1]));
                    }
                }
            }
            column->set_fixed_width(width);
            table->append_column(*column);
        }
        std::vector<int> indices(types.size());
        std::iota(indices.begin(), indices.end(), 0);
        std::vector<GValue> values(types.size());
        for (auto &value : values) {
            g_value_init(&value, G_TYPE_STRING);
        }
        for (std::size_t i = first; i < csv.rows.size(); ++i) {
            const auto number = std::to_string(i + 1);
            g_value_set_static_string(values.data(), number.c_str());
            for (std::size_t col = 0; col < csv.rows[i].size(); ++col) {
                g_value_set_static_string(&values[col + 1], csv.rows[i][col].c_str());
            }
            gtk_list_store_insert_with_valuesv(model->gobj(), nullptr, -1, indices.data(),
                                               values.data(),
                                               static_cast<int>(csv.rows[i].size() + 1));
        }
        for (auto &value : values) {
            g_value_unset(&value);
        }
        table->set_model(model);
        table->set_has_tooltip(true);
        table->signal_query_tooltip().connect(
            [table](int x, int y, bool keyboard, const Glib::RefPtr<Gtk::Tooltip> &tooltip) {
                Gtk::TreeModel::Path path;
                Gtk::TreeViewColumn *column = nullptr;
                if (keyboard) {
                    table->get_cursor(path, column);
                } else {
                    int bx = 0;
                    int by = 0;
                    int cell_x = 0;
                    int cell_y = 0;
                    table->convert_widget_to_bin_window_coords(x, y, bx, by);
                    table->get_path_at_pos(bx, by, path, column, cell_x, cell_y);
                }
                const auto columns = table->get_columns();
                const auto found = std::find(columns.begin(), columns.end(), column);
                if (path.empty() || found == columns.end() || found == columns.begin()) {
                    return false;
                }
                const auto row = table->get_model()->get_iter(path);
                Glib::ustring value;
                row->get_value(static_cast<int>(found - columns.begin()), value);
                tooltip->set_text(value);
                return !value.empty();
            });
        scroll->add(*table);
        body_.pack_start(*scroll);
        body_.show_all();
    }

    Gtk::TextView &draw_code(bool text) {
        auto *code = text ? &make_preview_text_view() : Gtk::make_managed<Gtk::TextView>();
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        code->set_editable(false);
        code->set_monospace(true);
        code->get_buffer()->set_text(content_.text);
        code->get_style_context()->add_class("fs-change-diff");
        code->get_style_context()->add_class("fs-preview-code");
#if FILESCOPE_HAVE_GTKSOURCEVIEW
        if (text) {
            detail_.set_text(set_preview_language(*code, preview_path()));
            detail_.set_visible(!detail_.get_text().empty());
        }
#endif
        name(*code, text ? "파일 내용" : "HEX");
        scroll->add(*code);
        body_.pack_start(*scroll);
        return *code;
    }

    void render_hex() {
        if (content_.size == 0) {
            label("빈 파일입니다", "fs-empty-title");
            return;
        }
        auto *bar = Gtk::make_managed<Gtk::Box>(Gtk::ORIENTATION_HORIZONTAL, 4);
        body_.pack_start(*bar, false, false);
        auto *prev = Gtk::make_managed<Gtk::Button>("이전");
        auto *next = Gtk::make_managed<Gtk::Button>("다음");
        name(*prev, "이전 64 KiB");
        name(*next, "다음 64 KiB");
        prev->set_sensitive(content_.offset != 0);
        next->set_sensitive(content_.size - content_.offset > kPage);
        prev->signal_clicked().connect([this] { move_hex(false); });
        next->signal_clicked().connect([this] { move_hex(true); });
        bar->pack_start(*prev, false, false);
        bar->pack_start(*next, false, false);
        const auto last =
            content_.offset + std::min<std::uint64_t>(kPage, content_.size - content_.offset) - 1;
        auto *page = Gtk::make_managed<Gtk::Label>(
            "페이지 " + std::to_string(content_.offset / kPage + 1) + " / " +
            std::to_string((content_.size - 1) / kPage + 1) + " · " + hex_address(content_.offset) +
            "–" + hex_address(last));
        page->get_style_context()->add_class("fs-change-path");
        page->set_line_wrap(true);
        bar->pack_start(*page, true, true);
        auto *entry = Gtk::make_managed<Gtk::Entry>();
        entry->set_width_chars(8);
        entry->set_size_request(96, -1);
        entry->set_placeholder_text("오프셋");
        entry->get_style_context()->add_class("fs-data");
        name(*entry, "오프셋으로 이동");
        entry->signal_changed().connect([entry] {
            entry->unset_icon(Gtk::ENTRY_ICON_SECONDARY);
            entry->get_style_context()->remove_class("fs-hex-error");
        });
        entry->signal_activate().connect([this, entry] {
            const auto raw = entry->get_text().raw();
            std::string_view input(raw);
            const bool hex = input.substr(0, 2) == "0x" || input.substr(0, 2) == "0X";
            input.remove_prefix(hex ? 2 : 0);
            std::uint64_t offset = 0;
            const auto end = input.data() + input.size();
            const auto parsed = std::from_chars(input.data(), end, offset, hex ? 16 : 10);
            if (parsed.ec != std::errc{} || parsed.ptr != end || offset >= content_.size) {
                entry->get_style_context()->add_class("fs-hex-error");
                entry->set_icon_from_icon_name("dialog-warning-symbolic",
                                               Gtk::ENTRY_ICON_SECONDARY);
                entry->set_icon_tooltip_text(
                    "오프셋이 파일 범위를 벗어났거나 형식이 잘못되었습니다",
                    Gtk::ENTRY_ICON_SECONDARY);
                return;
            }
            focus_hex_ = true;
            request_content(offset);
        });
        bar->pack_start(*entry, false, false);
        auto &code = draw_code(false);
        code.signal_key_press_event().connect(
            [this, entry](GdkEventKey *event) {
                if ((event->state & GDK_CONTROL_MASK) != 0 && event->keyval == GDK_KEY_g) {
                    entry->grab_focus();
                    return true;
                }
                if (event->keyval == GDK_KEY_Page_Up || event->keyval == GDK_KEY_Page_Down) {
                    focus_hex_ = true;
                    move_hex(event->keyval == GDK_KEY_Page_Down);
                    return true;
                }
                return false;
            },
            false);
        if (std::exchange(focus_hex_, false)) {
            code.show();
            code.grab_focus();
        }
    }

    void move_hex(bool forward) {
        const auto offset = content_.offset;
        if ((forward && content_.size - offset > kPage) || (!forward && offset != 0)) {
            request_content(forward ? offset + kPage
                                    : offset - std::min<std::uint64_t>(offset, kPage));
        }
    }

    const std::string &preview_path() const {
#if FILESCOPE_HAVE_LIBARCHIVE
        if (!entry_.empty()) {
            return entry_;
        }
#endif
        return path_;
    }

    Gtk::Box &box_;
    Action open_default_;
    Action show_text_;
    Gtk::Box mode_{Gtk::ORIENTATION_HORIZONTAL, 6};
    Gtk::Label view_;
    Gtk::Label detail_;
    Gtk::CheckButton header_{"첫 행은 머리글"};
    Gtk::Box body_{Gtk::ORIENTATION_VERTICAL, 4};
    Glib::RefPtr<Gio::Cancellable> cancel_;
    std::shared_ptr<int> life_ = std::make_shared<int>();
    std::unique_ptr<Request> pending_;
    bool running_ = false;
    std::string path_;
    bool directory_ = false;
    bool deleted_ = false;
    bool focus_hex_ = false;
#if FILESCOPE_HAVE_LIBARCHIVE
    ArchiveColumns archive_columns_;
    std::string entry_;
    bool focus_archive_ = false;
#endif
#if FILESCOPE_HAVE_POPPLER
    PdfFocus pdf_focus_ = PdfFocus::NONE;
#endif
    Content content_;
};

Preview::Preview(Action open_default, Action show_text)
    : Gtk::Box(Gtk::ORIENTATION_VERTICAL, 4),
      impl_(std::make_unique<Impl>(*this, std::move(open_default), std::move(show_text))) {}
Preview::~Preview() = default;
void Preview::show_file(std::string path, bool directory, bool deleted) {
    impl_->load(std::move(path), directory, deleted);
}
void Preview::clear() { impl_->clear(); }
#if FILESCOPE_HAVE_LIBARCHIVE
bool Preview::archive_list_has_focus() const { return impl_->archive_list_has_focus(); }
#endif

} // namespace filescope::ui
