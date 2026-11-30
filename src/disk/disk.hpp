#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <sigc++/sigc++.h>

#include "core/error.hpp"

namespace filescope::disk {

struct Usage {
    std::uint64_t total_bytes = 0;
    std::uint64_t free_bytes = 0;
    std::uint64_t available_bytes = 0;
    std::uint64_t total_inodes = 0;
    std::uint64_t free_inodes = 0;
    bool read_only = false;
};
core::Result<Usage> usage(const std::string &path);

// NOLINTNEXTLINE(performance-enum-size) -- Keep the documented enum declaration.
enum class Metric { LOGICAL, ALLOCATED };

struct Size {
    std::uint64_t logical = 0;
    std::uint64_t allocated = 0;
};

struct Options {
    std::string root;
    Metric metric = Metric::ALLOCATED;
    bool show_hidden = true;
    std::size_t top_n = 50;
    std::uint32_t tree_depth = 4;
    std::size_t max_nodes = 20000;
    std::size_t max_listed = 1000;
};

struct DirNode {
    std::string path;
    Size size{};
    std::uint64_t files = 0;
    std::vector<std::uint32_t> children;
};
struct DirTotal {
    std::string path;
    Size size{};
    std::uint64_t files = 0;
};
struct FileItem {
    std::string path;
    Size size{};
    std::int64_t mtime_ns = 0;
};
struct ExtStat {
    std::string ext;
    std::uint64_t files = 0;
    Size size{};
};

struct Report {
    Metric metric = Metric::ALLOCATED;
    std::vector<DirNode> nodes;
    std::vector<ExtStat> extensions;
    std::vector<FileItem> largest_files;
    std::vector<DirTotal> largest_dirs;
    std::vector<std::string> empty_files;
    std::vector<std::string> empty_dirs;
    std::vector<std::string> broken_links;
    std::uint64_t empty_files_count = 0;
    std::uint64_t empty_dirs_count = 0;
    std::uint64_t broken_links_count = 0;
    std::uint64_t files = 0;
    std::uint64_t dirs = 0;
    std::uint64_t hardlinks_deduplicated = 0;
    std::vector<std::string> mount_points;
    std::vector<std::string> denied;
    bool denied_more = false;
    std::uint64_t errors = 0;
};

struct Progress {
    std::uint64_t files = 0;
    std::uint64_t dirs = 0;
    Size size{};
    std::string current_dir;
};
using AnalysisId = std::uint64_t;

// Main-thread API. Signal arguments are valid during delivery on the default main context.
class Analyzer {
  public:
    Analyzer();
    ~Analyzer();
    Analyzer(const Analyzer &) = delete;
    Analyzer &operator=(const Analyzer &) = delete;

    core::Result<AnalysisId> start(Options options);
    bool cancel(AnalysisId id);

    sigc::signal<void(AnalysisId, const Progress &)> &signal_progress();
    sigc::signal<void(AnalysisId, const core::Result<Report> &)> &signal_done();

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

struct TreemapRect {
    std::uint32_t node = 0;
    std::uint32_t depth = 1;
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};
std::vector<TreemapRect> layout_treemap(const Report &report, std::uint32_t node, double x,
                                        double y, double width, double height,
                                        std::uint32_t depth = 1, double min_area = 16.0);

} // namespace filescope::disk
