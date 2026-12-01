#pragma once

#include <dirent.h>
#include <sys/stat.h>

#include "core/fd.hpp"
#include "search/search.hpp"

namespace filescope::search::internal {

struct DirectoryCloser {
    void operator()(DIR *directory) const noexcept { closedir(directory); }
};
using DirectoryPtr = std::unique_ptr<DIR, DirectoryCloser>;

core::UniqueFd open_directory(int parent, const char *name);
DirectoryPtr read_directory(core::UniqueFd fd);
std::int64_t mtime_ns(const timespec &time);
core::Entry make_entry(std::string name, const struct stat &status, dev_t root_device);
std::string extension(const Glib::ustring &folded);

} // namespace filescope::search::internal
