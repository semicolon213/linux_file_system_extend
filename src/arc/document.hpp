#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/error.hpp"

namespace filescope::arc {

core::Result<std::vector<std::string>> parse_paragraphs(std::string_view xml, bool docx);

} // namespace filescope::arc
