#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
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

struct MountEntry {
    std::uint32_t mount_id = 0;
    std::string mount_point;
    std::string root;
    std::string fs_type;
    std::string source;
    bool read_only = false;
    std::uint32_t major = 0, minor = 0;
};

struct MountTable {
    std::vector<MountEntry> entries;
    std::uint32_t skipped_lines = 0;
};
MountTable parse_mountinfo(std::string_view text);

// NOLINTNEXTLINE(performance-enum-size) -- Keep the documented enum declaration.
enum class PartitionKind { DEVICE, VIRTUAL, REMOTE };

struct Partition {
    MountEntry mount;
    PartitionKind kind = PartitionKind::DEVICE;
    std::optional<Usage> usage;
    std::optional<core::Error> usage_error;
};

struct PartitionOptions {
    bool include_virtual = false;
    bool query_remote = false;
};
core::Result<std::vector<Partition>> list_partitions(const PartitionOptions &options = {});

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

struct DuplicateOptions {
    std::string root;
    std::uint64_t min_size = 1;
    bool show_hidden = true;
    std::size_t max_groups = 1000;
    std::uint32_t partial_bytes = 64U * 1024U;
};

struct DuplicateGroup {
    std::uint64_t size = 0;
    std::string sha256;
    std::vector<std::string> paths;
    std::uint64_t wasted_bytes = 0;
};

struct DuplicateReport {
    std::vector<DuplicateGroup> groups;
    std::uint64_t group_count = 0;
    std::uint64_t wasted_bytes = 0;
    std::uint64_t files_scanned = 0, files_hashed = 0, bytes_hashed = 0;
    std::uint64_t changed_during_scan = 0;
    std::uint64_t hardlinks_skipped = 0;
    std::vector<std::string> denied;
    bool denied_more = false;
    std::uint64_t errors = 0;
};

// NOLINTNEXTLINE(performance-enum-size) -- Keep the documented enum declaration.
enum class DuplicateStage { COLLECT, PARTIAL_HASH, FULL_HASH };

struct DuplicateProgress {
    DuplicateStage stage = DuplicateStage::COLLECT;
    std::uint64_t files = 0, bytes = 0, total = 0;
};

// The same main-thread and signal lifetime rules as Analyzer apply.
class DuplicateFinder {
  public:
    DuplicateFinder();
    ~DuplicateFinder();
    DuplicateFinder(const DuplicateFinder &) = delete;
    DuplicateFinder &operator=(const DuplicateFinder &) = delete;

    core::Result<AnalysisId> start(DuplicateOptions options);
    bool cancel(AnalysisId id);
    sigc::signal<void(AnalysisId, const DuplicateProgress &)> &signal_progress();
    sigc::signal<void(AnalysisId, const core::Result<DuplicateReport> &)> &signal_done();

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
