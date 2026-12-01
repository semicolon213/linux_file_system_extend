#include "preview.hpp"

#include "change_panel.hpp"
#include "core/fd.hpp"
#include "diff/diff.hpp"
#include "pre/pre.hpp"

#include <giomm/appinfo.h>
#include <gtkmm.h>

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

enum class View : std::uint8_t { MESSAGE, TEXT, IMAGE, CSV, HEX };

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
    auto extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), g_ascii_tolower);
    const bool csv = extension == ".csv" || extension == ".tsv";
    const auto window =
        pre::read_window(path, hex_offset.value_or(0), hex_offset ? kPage : kReadLimit);
    if (!window) {
        return window.error().code == core::ErrorCode::NOT_FOUND
                   ? message("파일이 없어졌습니다")
                   : message("파일을 열 수 없습니다", window.error().message, true);
    }
    const auto &data = window.value();
    auto sample = std::string_view(data.bytes);
    if (!hex_offset && data.file_size > sample.size()) {
        const char *end = nullptr;
        if (!g_utf8_validate_len(sample.data(), sample.size(), &end) &&
            sample.data() + sample.size() - end < 4 &&
            g_utf8_get_char_validated(end, sample.data() + sample.size() - end) == -2U) {
            sample = sample.substr(0, end - sample.data());
        }
    }
    const auto kind = diff::classify(sample);
    if (!hex_offset && kind == diff::ContentKind::IMAGE) {
        return image_content(path, data.file_size, cancel);
    }
    Content content;
    if (!hex_offset && kind == diff::ContentKind::TEXT) {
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
            content.text = data.bytes;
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

std::string hex_address(std::uint64_t value) {
    std::ostringstream text;
    text << "0x" << std::hex << std::setfill('0') << std::setw(8) << value;
    return text.str();
}

void name(Gtk::Widget &widget, const Glib::ustring &value) {
    widget.get_accessible()->set_name(value);
}

} // namespace

void enable_preview_line_numbers(Gtk::TextView &editor) {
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
}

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
        header_.signal_toggled().connect([this] { render_csv(); });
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
    }

    void cancel_request() {
        pending_.reset();
        if (cancel_) {
            cancel_->cancel();
            cancel_.reset();
        }
    }

    void load(std::string path, bool directory, bool deleted,
              std::optional<std::uint64_t> offset = {}) {
        cancel_request();
        path_ = std::move(path);
        if (path_.empty()) {
            return;
        }
        directory_ = directory;
        deleted_ = deleted;
        if (!offset) {
            content_ = {};
            focus_hex_ = false;
            show_loading();
        }
        auto request = std::make_unique<Request>();
        request->owner = this;
        request->life = life_;
        request->path = path_;
        request->directory = directory;
        request->deleted = deleted;
        request->offset = offset;
        pending_ = std::move(request);
        start_pending();
    }

  private:
    struct Request {
        Impl *owner = nullptr;
        std::weak_ptr<int> life;
        std::string path;
        bool directory = false;
        bool deleted = false;
        std::optional<std::uint64_t> offset;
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
                request.content = read_content(request.path, request.directory, request.deleted,
                                               request.offset, cancel);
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

    void render(Content content) {
        content_ = std::move(content);
        reset_body();
        set_mode(content_.mode,
                 content_.view == View::CSV || content_.view == View::HEX ? content_.detail : "",
                 content_.view == View::CSV);
        switch (content_.view) {
        case View::MESSAGE:
            label(content_.message, "fs-empty-title");
            if (!content_.detail.empty()) {
                label(content_.detail, "fs-change-path");
            }
            break;
        case View::TEXT:
            if (show_text_) {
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
        }
        if (content_.open && (content_.view != View::HEX || show_text_)) {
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
        name(*well,
             "이미지 미리보기: " + presentation::display_path(Glib::path_get_basename(path_)) +
                 ", " + std::to_string(width) + "×" + std::to_string(height));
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
        well->add_events(Gdk::BUTTON_PRESS_MASK);
        well->signal_button_press_event().connect([this](GdkEventButton *event) {
            if (event->type == GDK_2BUTTON_PRESS && event->button == GDK_BUTTON_PRIMARY) {
                open_default_();
                return true;
            }
            return false;
        });
        body_.pack_start(*well);
        label(content_.detail, "fs-change-path");
    }

    void render_csv() {
        if (content_.view != View::CSV) {
            return;
        }
        reset_body();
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
        name(*table, "CSV 표: " + presentation::display_path(Glib::path_get_basename(path_)) +
                         ", " + std::to_string(csv.rows.size()) + "행 " +
                         std::to_string(csv.columns) + "열");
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
        auto *code = Gtk::make_managed<Gtk::TextView>();
        auto *scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
        code->set_editable(false);
        code->set_monospace(true);
        code->get_buffer()->set_text(content_.text);
        code->get_style_context()->add_class("fs-change-diff");
        code->get_style_context()->add_class("fs-preview-code");
        if (text) {
            enable_preview_line_numbers(*code);
        }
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
            load(path_, directory_, deleted_, offset);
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
            load(path_, directory_, deleted_,
                 forward ? offset + kPage : offset - std::min<std::uint64_t>(offset, kPage));
        }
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

} // namespace filescope::ui
