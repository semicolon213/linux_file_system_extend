#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/error.hpp"

namespace filescope::pre {

struct Window {
    std::string bytes;
    std::uint64_t offset = 0;
    std::uint64_t file_size = 0;
};

core::Result<Window> read_window(const std::string &path, std::uint64_t offset,
                                 std::size_t max_bytes);

struct CsvOptions {
    char delimiter = ',';
    std::size_t max_rows = 10000;
    std::size_t max_columns = 256;
    std::size_t max_field_bytes = std::size_t{64} * 1024;
};

struct CsvTable {
    std::vector<std::vector<std::string>> rows;
    std::size_t columns = 0;
    bool truncated = false;
    std::optional<std::size_t> error_record;
};

core::Result<CsvTable> parse_csv(std::string_view text, const CsvOptions &options = {});

struct HexOptions {
    std::size_t bytes_per_line = 16;
    std::size_t group_bytes = 2;
};

core::Result<std::string> format_hex(std::string_view bytes, std::uint64_t base_offset = 0,
                                     const HexOptions &options = {});

} // namespace filescope::pre
