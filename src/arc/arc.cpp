#include "arc/arc.hpp"

#if FILESCOPE_HAVE_LIBARCHIVE

#include <algorithm>
#include <array>
#include <cerrno>
#include <memory>

#include <archive.h>
#include <archive_entry.h>
#include <fcntl.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "arc/document.hpp"
#include "core/fd.hpp"
#include "core/path.hpp"

namespace filescope::arc {
namespace {

using core::ErrorCode;
using core::FileType;
using core::make_error;
using Archive = std::unique_ptr<archive, decltype(&archive_read_free)>;
using Cancellable = Glib::RefPtr<Gio::Cancellable>;
constexpr std::size_t block_size = std::size_t{64} * 1024;
constexpr std::string_view zip_end_signature = "PK\x05\x06";
constexpr std::size_t zip_end_size = 22;
constexpr std::array<char, 16> empty_zip_fields{};

bool cancelled(const Cancellable &cancellable) {
    return cancellable && cancellable->is_cancelled();
}

core::Error cancel_error() { return make_error(ErrorCode::CANCELLED, "archive read cancelled"); }

core::Error archive_error(archive *reader, bool known_format = true) {
    const char *error = archive_error_string(reader);
    const std::string_view message = error ? error : "archive read failed";
    const auto code = !known_format && message == "Unrecognized archive format"
                          ? ErrorCode::NOT_SUPPORTED
                          : ErrorCode::FAILED;
    return make_error(code, std::string(message.substr(0, message.find_first_of("\r\n"))));
}

bool zip_signature(std::string_view bytes) {
    const auto signature = bytes.substr(0, 4);
    return signature == "PK\x03\x04" || signature == zip_end_signature || signature == "PK\x07\x08";
}

void support_zip(archive *reader, std::string_view prefix) {
    // Libarchive's seekable bidder misses an empty ZIP whose end record is at offset zero.
    if (prefix.size() >= zip_end_size && prefix.substr(0, 4) == zip_end_signature &&
        prefix.substr(4, empty_zip_fields.size()) ==
            std::string_view(empty_zip_fields.data(), empty_zip_fields.size())) {
        archive_read_support_format_zip_streamable(reader);
    } else {
        archive_read_support_format_zip_seekable(reader);
    }
}

struct FileReader {
    core::UniqueFd fd;
    Archive reader{nullptr, archive_read_free};

    core::Status open(const std::string &path, const Limits &limits,
                      const Cancellable &cancellable);
};

core::Status FileReader::open(const std::string &path, const Limits &limits,
                              const Cancellable &cancellable) {
    if (const auto valid = core::validate_absolute(path); !valid) {
        return valid.error();
    }
    if (cancelled(cancellable)) {
        return cancel_error();
    }
    fd.reset(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW));
    if (!fd) {
        return core::error_from_errno(errno, "open", path);
    }
    struct stat metadata {};
    if (fstat(fd.get(), &metadata) != 0) {
        return core::error_from_errno(errno, "fstat", path);
    }
    if (!S_ISREG(metadata.st_mode)) {
        return make_error(ErrorCode::NOT_SUPPORTED, "archive must be a regular file");
    }
    if (static_cast<std::uint64_t>(metadata.st_size) > limits.max_archive_bytes) {
        return make_error(ErrorCode::TOO_LARGE, "archive exceeds size limit");
    }
    std::array<char, zip_end_size> header{};
    const auto count = pread(fd.get(), header.data(), header.size(), 0);
    if (count < 0) {
        return core::error_from_errno(errno, "pread", path);
    }
    const std::string_view prefix(header.data(), static_cast<std::size_t>(count));
    const bool zip = zip_signature(prefix);
    reader.reset(archive_read_new());
    if (!reader) {
        return make_error(ErrorCode::FAILED, "could not allocate archive reader");
    }
    archive_read_support_filter_all(reader.get());
    // The streaming ZIP reader can accept a truncated ZIP without its central directory.
    if (zip) {
        support_zip(reader.get(), prefix);
    } else {
        archive_read_support_format_all(reader.get());
    }
    if (archive_read_open_fd(reader.get(), fd.get(), block_size) != ARCHIVE_OK) {
        return archive_error(reader.get(), zip);
    }
    return {};
}

// A successful call with a null entry means the archive ended normally.
core::Status next_entry(archive *reader, archive_entry *&entry,
                        const Cancellable &cancellable = {}) {
    if (cancelled(cancellable)) {
        return cancel_error();
    }
    const int status = archive_read_next_header(reader, &entry);
    if (status == ARCHIVE_EOF) {
        if (archive_format(reader) == ARCHIVE_FORMAT_EMPTY) {
            return make_error(ErrorCode::NOT_SUPPORTED, "empty input is not an archive");
        }
        entry = nullptr;
        return {};
    }
    if (status != ARCHIVE_OK) {
        return archive_error(reader);
    }
    return {};
}

FileType entry_type(archive_entry *entry) {
    if (archive_entry_hardlink(entry) || archive_entry_filetype(entry) == AE_IFLNK) {
        return FileType::SYMLINK;
    }
    switch (archive_entry_filetype(entry)) {
    case AE_IFREG:
        return FileType::REGULAR;
    case AE_IFDIR:
        return FileType::DIRECTORY;
    default:
        return FileType::OTHER;
    }
}

std::string_view entry_name(archive_entry *entry) {
    const char *name = archive_entry_pathname(entry);
    return name ? name : "";
}

std::optional<std::int64_t> mtime_ns(archive_entry *entry) {
    if (!archive_entry_mtime_is_set(entry)) {
        return std::nullopt;
    }
    constexpr std::int64_t second = 1000000000;
    const std::int64_t seconds = archive_entry_mtime(entry);
    const std::int64_t nanos = archive_entry_mtime_nsec(entry);
    const bool negative = seconds < 0;
    std::int64_t time = 0;
    if (__builtin_mul_overflow(seconds + negative, second, &time) ||
        __builtin_add_overflow(time, nanos - (negative ? second : 0), &time)) {
        return std::nullopt;
    }
    return time;
}

Entry describe_entry(archive_entry *raw) {
    Entry entry;
    entry.name = entry_name(raw);
    entry.type = entry_type(raw);
    entry.size = static_cast<std::uint64_t>(std::max<la_int64_t>(0, archive_entry_size(raw)));
    entry.mtime_ns = mtime_ns(raw);
    entry.encrypted = archive_entry_is_encrypted(raw) != 0;
    if (is_safe_entry_name(entry.name, &entry.unsafe_reason)) {
        if (entry.type == FileType::SYMLINK) {
            entry.unsafe_reason = "링크";
        } else if (entry.type == FileType::OTHER) {
            entry.unsafe_reason = "특수 파일";
        }
    }
    entry.unsafe = !entry.unsafe_reason.empty();
    return entry;
}

core::Status read_data(archive *reader, archive_entry *entry, std::uint64_t limit,
                       std::string &bytes, const Cancellable &cancellable = {}) {
    if (archive_entry_is_encrypted(entry)) {
        return make_error(ErrorCode::NOT_SUPPORTED, "encrypted");
    }
    if (entry_type(entry) != FileType::REGULAR || !is_safe_entry_name(entry_name(entry))) {
        return make_error(ErrorCode::NOT_SUPPORTED, "entry is not a safe regular file");
    }
    std::array<char, block_size> buffer{};
    for (;;) {
        if (cancelled(cancellable)) {
            return cancel_error();
        }
        const auto remaining = limit - bytes.size();
        const auto request = remaining < buffer.size() ? remaining + 1 : buffer.size();
        const auto count = archive_read_data(reader, buffer.data(), request);
        if (count < 0) {
            return archive_error(reader);
        }
        if (count == 0) {
            return {};
        }
        if (static_cast<std::uint64_t>(count) > remaining) {
            return make_error(ErrorCode::TOO_LARGE, "entry exceeds uncompressed size limit");
        }
        bytes.append(buffer.data(), static_cast<std::size_t>(count));
    }
}

} // namespace

bool is_safe_entry_name(std::string_view name, std::string *reason) {
    const auto reject = [reason](const char *message) {
        if (reason) {
            *reason = message;
        }
        return false;
    };
    if (name.empty()) {
        return reject("빈 이름");
    }
    if (name.front() == '/' || name.front() == '\\' ||
        (name.size() >= 2 && g_ascii_isalpha(name.front()) && name[1] == ':')) {
        return reject("절대 경로");
    }
    if (name.find('\0') != std::string_view::npos) {
        return reject("NUL 포함");
    }
    bool has_name = false;
    while (!name.empty()) {
        const auto end = name.find_first_of("/\\");
        const auto part = name.substr(0, end);
        if (part == "..") {
            return reject("상위 경로(..)");
        }
        has_name |= !part.empty() && part != ".";
        name.remove_prefix(end == std::string_view::npos ? name.size() : end + 1);
    }
    if (!has_name) {
        return reject("이름에 경로 요소가 없음");
    }
    if (reason) {
        reason->clear();
    }
    return true;
}

core::Result<Listing> list(const std::string &path, const Limits &limits,
                           const Cancellable &cancellable) {
    FileReader source;
    if (const auto opened = source.open(path, limits, cancellable); !opened) {
        return opened.error();
    }
    auto *archive = source.reader.get();
    Listing listing;
    archive_entry *entry = nullptr;
    for (;;) {
        if (const auto next = next_entry(archive, entry, cancellable); !next) {
            return next.error();
        }
        if (!entry || listing.entries.size() == limits.max_entries) {
            const char *format = archive_format_name(archive);
            listing.format = format ? format : "";
            listing.truncated = entry != nullptr;
            return listing;
        }
        listing.entries.push_back(describe_entry(entry));
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): public DESIGN §16 signature.
core::Result<std::string> read_entry(const std::string &path, const std::string &name,
                                     const Limits &limits, const Cancellable &cancellable) {
    FileReader source;
    if (const auto opened = source.open(path, limits, cancellable); !opened) {
        return opened.error();
    }
    auto *archive = source.reader.get();
    archive_entry *entry = nullptr;
    for (;;) {
        if (const auto next = next_entry(archive, entry, cancellable); !next) {
            return next.error();
        }
        if (!entry) {
            return make_error(ErrorCode::NOT_FOUND, "entry not found");
        }
        if (entry_name(entry) == name) {
            std::string bytes;
            if (const auto read =
                    read_data(archive, entry, limits.max_entry_bytes, bytes, cancellable);
                !read) {
                return read.error();
            }
            return bytes;
        }
    }
}

core::Result<std::vector<std::string>> document_paragraphs(std::string_view bytes,
                                                           const Limits &limits) {
    if (bytes.size() > limits.max_archive_bytes) {
        return make_error(ErrorCode::TOO_LARGE, "archive exceeds size limit");
    }
    if (bytes.empty()) {
        return make_error(ErrorCode::NOT_SUPPORTED, "empty input is not a document archive");
    }
    Archive reader(archive_read_new(), archive_read_free);
    if (!reader) {
        return make_error(ErrorCode::FAILED, "could not allocate archive reader");
    }
    support_zip(reader.get(), bytes);
    if (archive_read_open_memory(reader.get(), bytes.data(), bytes.size()) != ARCHIVE_OK) {
        return archive_error(reader.get(), zip_signature(bytes));
    }
    archive_entry *entry = nullptr;
    for (;;) {
        if (const auto next = next_entry(reader.get(), entry); !next) {
            return next.error();
        }
        if (!entry) {
            return make_error(ErrorCode::NOT_SUPPORTED, "archive has no docx or odt body");
        }
        const auto name = entry_name(entry);
        const bool docx = name == "word/document.xml";
        if (docx || name == "content.xml") {
            std::string xml;
            if (const auto read =
                    read_data(reader.get(), entry, limits.max_document_xml_bytes, xml);
                !read) {
                return read.error();
            }
            return parse_paragraphs(xml, docx);
        }
    }
}

} // namespace filescope::arc

#endif
