#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <giomm/cancellable.h>

#include "core/error.hpp"
#include "core/types.hpp"

namespace filescope::arc {

struct Limits {
    std::uint64_t max_archive_bytes = 2ull * 1024 * 1024 * 1024;
    std::uint32_t max_entries = 10000;
    std::uint64_t max_entry_bytes = std::uint64_t{4} * 1024 * 1024;
    std::uint64_t max_document_xml_bytes = std::uint64_t{16} * 1024 * 1024;
};

struct Entry {
    std::string name;
    core::FileType type = core::FileType::OTHER;
    std::uint64_t size = 0;
    std::optional<std::int64_t> mtime_ns;
    bool encrypted = false;
    bool unsafe = false;
    std::string unsafe_reason;
};

struct Listing {
    std::string format;
    std::vector<Entry> entries;
    bool truncated = false;
};

bool is_safe_entry_name(std::string_view name, std::string *reason = nullptr);
core::Result<Listing> list(const std::string &path, const Limits &limits = {},
                           const Glib::RefPtr<Gio::Cancellable> &cancellable = {});
core::Result<std::string> read_entry(const std::string &path, const std::string &name,
                                     const Limits &limits = {},
                                     const Glib::RefPtr<Gio::Cancellable> &cancellable = {});
core::Result<std::vector<std::string>> document_paragraphs(std::string_view bytes,
                                                           const Limits &limits = {});

} // namespace filescope::arc
