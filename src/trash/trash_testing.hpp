#pragma once

#include "trash/trash.hpp"

namespace filescope::trash::testing {

core::Result<void> save_with_failed_rename(const Settings &settings);

} // namespace filescope::trash::testing
