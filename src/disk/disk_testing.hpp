#pragma once

#include <functional>
#include <map>
#include <string>
#include <sys/types.h>

#include "disk/disk.hpp"

namespace filescope::disk::testing {

std::vector<Partition> partitions_from_mountinfo(std::string_view text,
                                                 const PartitionOptions &options = {});

// Captured at start(). after_open runs on the worker and returns errno or 0.
void set_walk_hooks(std::map<std::string, dev_t> devices = {},
                    std::function<int(const std::string &)> after_open = {});

// Captured at start(). Runs on the worker after the first read of a file in each hash pass.
void set_hash_hook(std::function<void(const std::string &, DuplicateStage)> after_read = {});

} // namespace filescope::disk::testing
