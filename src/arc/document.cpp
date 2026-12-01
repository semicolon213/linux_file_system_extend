#include "arc/document.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <memory>

#include <glib.h>

namespace filescope::arc {
namespace {

constexpr std::size_t max_paragraphs = 50000;
constexpr std::size_t max_paragraph_bytes = std::size_t{64} * 1024;

struct Paragraphs {
    bool docx;
    std::vector<std::string> lines;
    std::size_t depth = 0;
    std::size_t paragraph_depth = 0;
    std::size_t text_depth = 0;

    void append(std::string_view text) {
        auto &line = lines.back();
        auto length = std::min(text.size(), max_paragraph_bytes - line.size());
        while (length > 0 && length < text.size() && (text[length] & 0xc0) == 0x80) {
            --length;
        }
        line.append(text.substr(0, length));
        if (length < text.size()) {
            text_truncated = true;
        }
    }

    bool text_truncated = false;
};

std::size_t space_count(const gchar **names, const gchar **values) {
    for (; *names; ++names, ++values) {
        if (std::string_view(*names) == "text:c") {
            const std::string_view value(*values);
            const auto *end = value.data() + value.size();
            std::size_t count = 0;
            const auto parsed = std::from_chars(value.data(), end, count);
            if (parsed.ptr == end && parsed.ec == std::errc::result_out_of_range) {
                return max_paragraph_bytes;
            }
            return parsed.ptr == end && parsed.ec == std::errc{} ? count : 1;
        }
    }
    return 1;
}

void start_element(GMarkupParseContext *, const gchar *name, const gchar **attributes,
                   const gchar **values, gpointer data, GError **) {
    auto &state = *static_cast<Paragraphs *>(data);
    const std::string_view tag(name);
    ++state.depth;
    if (state.paragraph_depth == 0) {
        const bool paragraph = state.docx ? tag == "w:p" : tag == "text:p" || tag == "text:h";
        if (paragraph && state.lines.size() < max_paragraphs) {
            state.lines.emplace_back();
            state.paragraph_depth = state.depth;
            state.text_truncated = false;
        }
        return;
    }
    if (state.text_truncated) {
        return;
    }
    if (state.docx && tag == "w:t" && state.text_depth == 0) {
        state.text_depth = state.depth;
    } else if (tag == (state.docx ? "w:tab" : "text:tab")) {
        state.append("\t");
    } else if (tag == (state.docx ? "w:br" : "text:line-break")) {
        state.append("\n");
    } else if (!state.docx && tag == "text:s") {
        auto &line = state.lines.back();
        line.append(std::min(space_count(attributes, values), max_paragraph_bytes - line.size()),
                    ' ');
    }
}

void end_element(GMarkupParseContext *, const gchar *, gpointer data, GError **) {
    auto &state = *static_cast<Paragraphs *>(data);
    if (state.depth == state.text_depth) {
        state.text_depth = 0;
    }
    if (state.depth == state.paragraph_depth) {
        state.paragraph_depth = 0;
    }
    --state.depth;
}

void text_content(GMarkupParseContext *, const gchar *text, gsize length, gpointer data,
                  GError **) {
    auto &state = *static_cast<Paragraphs *>(data);
    if (state.paragraph_depth && !state.text_truncated && (!state.docx || state.text_depth)) {
        state.append({text, length});
    }
}

void passthrough(GMarkupParseContext *, const gchar *text, gsize length, gpointer, GError **error) {
    if (std::string_view(text, length).substr(0, 9) == "<!DOCTYPE") {
        g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                            "document XML cannot contain a DOCTYPE");
    }
}

} // namespace

core::Result<std::vector<std::string>> parse_paragraphs(std::string_view xml, bool docx) {
    if (xml.size() > static_cast<std::size_t>(std::numeric_limits<gssize>::max())) {
        return core::make_error(core::ErrorCode::TOO_LARGE,
                                "document XML exceeds parser size limit");
    }
    constexpr GMarkupParser parser{start_element, end_element, text_content, passthrough, nullptr};
    Paragraphs paragraphs{docx, {}};
    const std::unique_ptr<GMarkupParseContext, decltype(&g_markup_parse_context_free)> context(
        g_markup_parse_context_new(&parser, G_MARKUP_TREAT_CDATA_AS_TEXT, &paragraphs, nullptr),
        g_markup_parse_context_free);
    GError *raw_error = nullptr;
    if (!g_markup_parse_context_parse(context.get(), xml.data(), static_cast<gssize>(xml.size()),
                                      &raw_error) ||
        !g_markup_parse_context_end_parse(context.get(), &raw_error)) {
        const std::unique_ptr<GError, decltype(&g_error_free)> error(raw_error, g_error_free);
        return core::make_error(core::ErrorCode::FAILED, error->message);
    }
    return std::move(paragraphs.lines);
}

} // namespace filescope::arc
