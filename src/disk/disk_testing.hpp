#pragma once

#include <functional>
#include <map>
#include <string>
#include <sys/types.h>

namespace filescope::disk::testing {

// Captured at start(). after_open runs on the worker and returns errno or 0.
void set_walk_hooks(std::map<std::string, dev_t> devices = {},
                    std::function<int(const std::string &)> after_open = {});

} // namespace filescope::disk::testing
