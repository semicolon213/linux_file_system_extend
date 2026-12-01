#pragma once

#include "automation/automation.hpp"

#include <gtkmm/window.h>

namespace filescope::ui {

struct OrganizeRequest {
    automation::Plan plan;
    fs::ConflictPolicy policy;
};

std::optional<OrganizeRequest> preview_organize(Gtk::Window &parent, const std::string &folder);

} // namespace filescope::ui
