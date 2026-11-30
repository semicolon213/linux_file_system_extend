#pragma once

#include "core/error.hpp"

#include <memory>

#include <gio/gio.h>

namespace filescope::dev::detail {

template <typename T> using GObjectPtr = std::unique_ptr<T, decltype(&g_object_unref)>;

inline core::Error consume_error(GError *error) {
    return core::error_from_glib(Glib::Error(error, false));
}

} // namespace filescope::dev::detail
