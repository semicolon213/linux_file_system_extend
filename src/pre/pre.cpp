#include "pre/pre.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <utility>

#include <fcntl.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/fd.hpp"
#include "core/path.hpp"

namespace filescope::pre {
namespace {

bool at_record_end(std::string_view text) {
    return !text.empty() && (text.front() == '\n' || text.substr(0, 2) == "\r\n");
}

// Each piece starts and ends on a UTF-8 boundary, including escaped quotes.
void append_field(std::string &field, std::string_view piece, std::size_t limit, bool &truncated) {
    if (truncated) {
        return;
    }
    auto count = limit - field.size();
    if (piece.size() > count) {
        truncated = true;
        while (count > 0 && (static_cast<unsigned char>(piece[count]) & 0xc0U) == 0x80U) {
            --count;
        }
    }
    field.append(piece.substr(0, count));
}

bool read_field(std::string_view &text, char delimiter, std::string &field, std::size_t limit,
                bool &truncated) {
    if (text.empty() || text.front() != '"') {
        std::size_t end = 0;
        while (end < text.size() && text[end] != delimiter && !at_record_end(text.substr(end))) {
            ++end;
        }
        append_field(field, text.substr(0, end), limit, truncated);
        text.remove_prefix(end);
        return true;
    }

    text.remove_prefix(1);
    while (true) {
        const auto quote = text.find('"');
        if (quote == std::string_view::npos) {
            return false;
        }
        const bool escaped = quote + 1 < text.size() && text[quote + 1] == '"';
        append_field(field, text.substr(0, quote + escaped), limit, truncated);
        text.remove_prefix(quote + 1 + escaped);
        if (!escaped) {
            return text.empty() || text.front() == delimiter || at_record_end(text);
        }
    }
}

} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): public contract fixes the order.
core::Result<Window> read_window(const std::string &path, std::uint64_t offset,
                                 std::size_t max_bytes) {
    constexpr std::size_t kMaxWindowBytes = std::size_t{4} * 1024 * 1024;
    if (max_bytes > kMaxWindowBytes) {
        return core::make_error(core::ErrorCode::TOO_LARGE, "Preview window exceeds 4 MiB");
    }
    if (const auto valid = core::validate_absolute(path); !valid) {
        return valid.error();
    }
    const core::UniqueFd fd(open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    if (!fd) {
        const int error = errno;
        if (error == ELOOP) {
            return core::make_error(core::ErrorCode::NOT_SUPPORTED, "Cannot preview a symlink");
        }
        return core::error_from_errno(error, "open", path);
    }
    struct stat status {};
    if (fstat(fd.get(), &status) != 0) {
        return core::error_from_errno(errno, "fstat", path);
    }
    if (!S_ISREG(status.st_mode)) {
        return core::make_error(core::ErrorCode::NOT_SUPPORTED, "Preview requires a regular file");
    }

    Window window{{}, offset, static_cast<std::uint64_t>(status.st_size)};
    if (offset >= window.file_size) {
        return window;
    }
    window.bytes.resize(std::min<std::uint64_t>(max_bytes, window.file_size - offset));
    std::size_t total = 0;
    while (total < window.bytes.size()) {
        const auto count = pread(fd.get(), window.bytes.data() + total, window.bytes.size() - total,
                                 static_cast<off_t>(offset + total));
        if (count == 0) {
            break;
        }
        if (count < 0) {
            const int error = errno;
            if (error == EINTR) {
                continue;
            }
            return core::error_from_errno(error, "pread", path);
        }
        total += static_cast<std::size_t>(count);
    }
    window.bytes.resize(total);
    return window;
}

core::Result<CsvTable> parse_csv(std::string_view text, const CsvOptions &options) {
    const auto requested_delimiter = options.delimiter;
    if (requested_delimiter == '"' || requested_delimiter == '\r' || requested_delimiter == '\n' ||
        requested_delimiter == '\0') {
        return core::make_error(core::ErrorCode::FAILED, "Invalid CSV delimiter");
    }
    if (!text.empty() && !g_utf8_validate_len(text.data(), text.size(), nullptr)) {
        return core::make_error(core::ErrorCode::NOT_SUPPORTED, "CSV input is not UTF-8 text");
    }
    constexpr std::string_view kBom = "\xef\xbb\xbf";
    if (text.substr(0, kBom.size()) == kBom) {
        text.remove_prefix(kBom.size());
    }
    // Only ASCII has a one-byte representation in validated UTF-8 text.
    const char delimiter =
        static_cast<unsigned char>(requested_delimiter) < 0x80U ? requested_delimiter : '\0';
    constexpr CsvOptions kLimits;
    const auto max_rows = std::min(options.max_rows, kLimits.max_rows);
    const auto max_columns = std::min(options.max_columns, kLimits.max_columns);
    const auto max_field_bytes = std::min(options.max_field_bytes, kLimits.max_field_bytes);
    CsvTable table;
    while (!text.empty() && table.rows.size() < max_rows) {
        std::vector<std::string> row;
        bool row_truncated = false;
        while (true) {
            std::string field;
            const bool keep_field = row.size() < max_columns;
            bool field_truncated = !keep_field;
            if (!read_field(text, delimiter, field, max_field_bytes, field_truncated)) {
                table.error_record = table.rows.size() + 1;
                return table;
            }
            row_truncated |= field_truncated;
            if (keep_field) {
                row.push_back(std::move(field));
            }
            if (text.empty() || at_record_end(text)) {
                if (!text.empty()) {
                    text.remove_prefix(text.front() == '\r' ? 2 : 1);
                }
                break;
            }
            text.remove_prefix(1);
        }
        table.columns = std::max(table.columns, row.size());
        table.truncated |= row_truncated;
        table.rows.push_back(std::move(row));
    }
    table.truncated |= !text.empty();
    return table;
}

core::Result<std::string> format_hex(std::string_view bytes, std::uint64_t base_offset,
                                     const HexOptions &options) {
    const auto width = options.bytes_per_line;
    const auto group = options.group_bytes;
    if (width == 0 || width > 64 || group == 0 || group > width) {
        return core::make_error(core::ErrorCode::FAILED, "Invalid HEX options");
    }
    constexpr std::string_view kDigits = "0123456789abcdef";
    const auto hex_width = 2 * width + (width + group - 1) / group;
    std::string formatted;
    std::size_t start = 0;
    while (start < bytes.size()) {
        const auto line = bytes.substr(start, width);
        const auto offset = base_offset + start;
        const bool carry = offset < base_offset;
        std::array<char, 16> digits{};
        const auto end =
            std::to_chars(digits.data(), digits.data() + digits.size(), offset, 16).ptr;
        const auto digit_count = static_cast<std::size_t>(end - digits.data());
        if (carry) {
            formatted += '1';
        }
        formatted.append(std::max<std::size_t>(digit_count, carry ? 16 : 8) - digit_count, '0');
        formatted.append(digits.data(), digit_count);
        formatted += ": ";

        const auto hex_start = formatted.size();
        for (std::size_t i = 0; i < line.size(); ++i) {
            const auto byte = static_cast<unsigned char>(line[i]);
            formatted += kDigits[byte >> 4U];
            formatted += kDigits[byte & 0xfU];
            if ((i + 1) % group == 0 || i + 1 == line.size()) {
                formatted += ' ';
            }
        }
        formatted.append(hex_width - (formatted.size() - hex_start) + 1, ' ');
        for (const auto ch : line) {
            const auto byte = static_cast<unsigned char>(ch);
            formatted += (byte >= 0x20 && byte <= 0x7e) ? ch : '.';
        }
        formatted += '\n';
        start += line.size();
    }
    return formatted;
}

} // namespace filescope::pre
