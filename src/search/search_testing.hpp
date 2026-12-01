#pragma once

#include <cstddef>

namespace filescope::search::testing {

std::size_t content_files_read() noexcept;
std::size_t index_body_reads() noexcept;
void fail_index_fts(bool fail) noexcept;

} // namespace filescope::search::testing
