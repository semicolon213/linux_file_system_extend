#include "disk/disk.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <dirent.h>
#include <exception>
#include <fcntl.h>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

#include <gio/gio.h>
#include <glibmm/checksum.h>
#include <glibmm/dispatcher.h>
#include <glibmm/exceptionhandler.h>

#include "core/fd.hpp"
#include "core/path.hpp"

namespace filescope::disk {
namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kProgressInterval = std::chrono::milliseconds(100);
constexpr std::size_t kMaxDepth = 256;
constexpr std::size_t kBoundaryLimit = 100;
constexpr auto kNoNode = std::numeric_limits<std::uint32_t>::max();
struct WalkHooks {
    std::map<std::string, dev_t> devices;
    std::function<int(const std::string &)> after_open;
    std::function<void(const std::string &, DuplicateStage)> after_read;

    dev_t device(const std::string &path, dev_t actual) const {
        const auto found = devices.find(path);
        return found == devices.end() ? actual : found->second;
    }
};
thread_local WalkHooks walk_hooks;

struct DirectoryCloser {
    void operator()(DIR *directory) const noexcept { closedir(directory); }
};
using Directory = std::unique_ptr<DIR, DirectoryCloser>;

core::UniqueFd open_directory(int parent, const char *name) {
    int fd = -1;
    do {
        fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    return core::UniqueFd(fd);
}

struct OpenedDirectory {
    Directory directory;
    int error = 0;
    bool boundary = false;
};

OpenedDirectory read_directory(core::UniqueFd fd, const std::string &path, const WalkHooks &hooks) {
    Directory directory(fdopendir(fd.get()));
    if (!directory) {
        return {nullptr, errno};
    }
    fd.release();
    if (hooks.after_open) {
        const int error = hooks.after_open(path);
        if (error != 0) {
            return {nullptr, error};
        }
    }
    return {std::move(directory), 0};
}

OpenedDirectory open_child(int parent, const char *name, const std::string &path, dev_t root_device,
                           const WalkHooks &hooks) {
    auto fd = open_directory(parent, name);
    struct stat status {};
    if (!fd || fstat(fd.get(), &status) != 0) {
        return {nullptr, errno};
    }
    // The name may have changed between fstatat and openat.
    if (hooks.device(path, status.st_dev) != root_device) {
        return {nullptr, 0, true};
    }
    return read_directory(std::move(fd), path, hooks);
}

template <typename Summary>
void record_walk_error(Summary &report, int error, const std::string *directory = nullptr) {
    switch (core::error_code_from_errno(error)) {
    case core::ErrorCode::PERMISSION_DENIED:
        if (directory != nullptr) {
            if (report.denied.size() < kBoundaryLimit) {
                report.denied.push_back(*directory);
            } else {
                report.denied_more = true;
            }
        }
        break;
    case core::ErrorCode::NOT_FOUND:
    case core::ErrorCode::NOT_DIRECTORY:
        break;
    default:
        ++report.errors;
        break;
    }
}

std::uint64_t size_sum(std::uint64_t first, std::uint64_t second) {
    std::uint64_t sum = 0;
    return __builtin_add_overflow(first, second, &sum) ? std::numeric_limits<std::uint64_t>::max()
                                                       : sum;
}

void add_size(Size &sum, Size size) {
    sum.logical = size_sum(sum.logical, size.logical);
    sum.allocated = size_sum(sum.allocated, size.allocated);
}

Size file_size(const struct stat &status) {
    std::uint64_t allocated = 0;
    if (__builtin_mul_overflow(static_cast<std::uint64_t>(status.st_blocks), 512, &allocated)) {
        allocated = std::numeric_limits<std::uint64_t>::max();
    }
    return {static_cast<std::uint64_t>(status.st_size), allocated};
}

std::int64_t mtime_ns(const timespec &time) {
    constexpr std::int64_t scale = 1'000'000'000;
    constexpr auto min = std::numeric_limits<std::int64_t>::min();
    constexpr auto max = std::numeric_limits<std::int64_t>::max();
    if (time.tv_sec < min / scale) {
        if (time.tv_sec == min / scale - 1 && time.tv_nsec >= scale + min % scale) {
            return min + (time.tv_nsec - (scale + min % scale));
        }
        return min;
    }
    if (time.tv_sec > max / scale || (time.tv_sec == max / scale && time.tv_nsec > max % scale)) {
        return max;
    }
    return time.tv_sec * scale + time.tv_nsec;
}

std::uint64_t weight(Size size, Metric metric) {
    return metric == Metric::LOGICAL ? size.logical : size.allocated;
}

template <typename Item> void keep_largest(std::vector<Item> &heap, Item item, const Options &opt) {
    const auto greater = [&opt](const Item &a, const Item &b) {
        return weight(a.size, opt.metric) > weight(b.size, opt.metric);
    };
    if (heap.size() == opt.top_n) {
        if (!greater(item, heap.front())) {
            return;
        }
        std::pop_heap(heap.begin(), heap.end(), greater);
        heap.pop_back();
    }
    heap.push_back(std::move(item));
    std::push_heap(heap.begin(), heap.end(), greater);
}

std::string extension(std::string_view name) {
    const auto dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == name.size() ||
        name.size() - dot - 1 > 16) {
        return {};
    }
    std::string ext(name.substr(dot + 1));
    for (char &byte : ext) {
        if (byte >= 'A' && byte <= 'Z') {
            byte = static_cast<char>(byte + ('a' - 'A'));
        }
    }
    return ext;
}

void list_path(std::vector<std::string> &paths, const std::string &path, std::size_t limit) {
    if (paths.size() < limit) {
        paths.push_back(path);
    }
}

core::Error cancelled_error() {
    return core::make_error(core::ErrorCode::CANCELLED, "disk analysis cancelled");
}

using Cancellable = std::unique_ptr<GCancellable, decltype(&g_object_unref)>;

template <typename Settings> struct ScanRequest {
    AnalysisId id;
    Settings options;
    core::UniqueFd root;
    WalkHooks hooks;
    GCancellable *cancel;
};
using Request = ScanRequest<Options>;
using DuplicateRequest = ScanRequest<DuplicateOptions>;

struct Frame {
    Directory directory;
    DirTotal total;
    std::uint32_t node;
    bool has_entries = false;
};

using Inode = std::pair<dev_t, ino_t>;
struct InodeHash {
    std::size_t operator()(const Inode &inode) const noexcept {
        return std::hash<dev_t>{}(inode.first) ^ (std::hash<ino_t>{}(inode.second) << 1U);
    }
};

class Walk {
  public:
    explicit Walk(const Request &request) : options_(request.options), hooks_(request.hooks) {
        report_.metric = options_.metric;
    }

    template <typename Publish> core::Result<Report> run(Request &request, const Publish &publish) {
        struct stat root_status {};
        if (fstat(request.root.get(), &root_status) != 0) {
            return core::error_from_errno(errno, "fstat", options_.root);
        }
        root_device_ = hooks_.device(options_.root, root_status.st_dev);
        auto root = read_directory(std::move(request.root), options_.root, hooks_);
        if (!root.directory) {
            return core::error_from_errno(root.error, "read analysis root", options_.root);
        }
        push(std::move(root.directory), options_.root);
        auto next_progress = Clock::now();
        while (!stack_.empty()) {
            if (g_cancellable_is_cancelled(request.cancel)) {
                return cancelled_error();
            }
            auto &frame = stack_.back();
            const auto now = Clock::now();
            if (now >= next_progress) {
                publish(Progress{report_.files, report_.dirs, size_, frame.total.path});
                next_progress = now + kProgressInterval;
            }

            errno = 0;
            const auto *entry = readdir(frame.directory.get());
            if (entry == nullptr) {
                const int error = errno;
                if (error != 0) {
                    record_walk_error(report_, error, &frame.total.path);
                }
                finish_directory(error == 0);
                continue;
            }
            const std::string_view name(entry->d_name);
            if (name == "." || name == "..") {
                continue;
            }
            frame.has_entries = true;
            if (options_.show_hidden || name.front() != '.') {
                visit(frame, entry->d_name);
            }
        }
        return finish_report();
    }

  private:
    void visit(Frame &frame, const char *name) {
        const int fd = dirfd(frame.directory.get());
        struct stat status {};
        if (fstatat(fd, name, &status, AT_SYMLINK_NOFOLLOW) != 0) {
            record_walk_error(report_, errno);
            return;
        }
        if (S_ISDIR(status.st_mode)) {
            enter(fd, name, core::path_join(frame.total.path, name), status.st_dev);
        } else if (S_ISREG(status.st_mode)) {
            count_file(frame, name, status);
        } else if (S_ISLNK(status.st_mode) && fstatat(fd, name, &status, 0) != 0) {
            const int error = errno;
            if (error == ENOENT || error == ENOTDIR || error == ELOOP) {
                ++report_.broken_links_count;
                if (report_.broken_links.size() < options_.max_listed) {
                    report_.broken_links.push_back(core::path_join(frame.total.path, name));
                }
            } else {
                record_walk_error(report_, error);
            }
        }
    }

    void enter(int parent, const char *name, std::string path, dev_t observed_device) {
        if (hooks_.device(path, observed_device) != root_device_) {
            list_path(report_.mount_points, path, kBoundaryLimit);
            return;
        }
        if (stack_.size() > kMaxDepth) {
            ++report_.errors;
            return;
        }
        auto directory = open_child(parent, name, path, root_device_, hooks_);
        if (directory.boundary) {
            list_path(report_.mount_points, path, kBoundaryLimit);
            return;
        }
        if (!directory.directory) {
            record_walk_error(report_, directory.error, &path);
            return;
        }
        push(std::move(directory.directory), std::move(path));
    }

    void push(Directory directory, std::string path) {
        const auto parent = stack_.empty() ? kNoNode : stack_.back().node;
        auto node = kNoNode;
        if (stack_.empty() || (parent != kNoNode && stack_.size() <= options_.tree_depth &&
                               report_.nodes.size() < options_.max_nodes)) {
            node = static_cast<std::uint32_t>(report_.nodes.size());
            report_.nodes.push_back({path, {}, 0, {}});
            if (parent != kNoNode) {
                report_.nodes[parent].children.push_back(node);
            }
        }
        ++report_.dirs;
        stack_.push_back({std::move(directory), {std::move(path), {}, 0}, node});
    }

    void count_file(Frame &frame, const char *name, const struct stat &status) {
        const auto path = core::path_join(frame.total.path, name);
        if (status.st_nlink > 1 && !inodes_.emplace(status.st_dev, status.st_ino).second) {
            ++report_.hardlinks_deduplicated;
            return;
        }
        if (status.st_size == 0) {
            ++report_.empty_files_count;
            list_path(report_.empty_files, path, options_.max_listed);
        }
        const auto size = file_size(status);
        ++report_.files;
        ++frame.total.files;
        add_size(frame.total.size, size);
        add_size(size_, size);
        auto &stat = extensions_[extension(name)];
        ++stat.files;
        add_size(stat.size, size);
        keep_largest(report_.largest_files, FileItem{path, size, mtime_ns(status.st_mtim)},
                     options_);
    }

    void finish_directory(bool complete) {
        auto frame = std::move(stack_.back());
        stack_.pop_back();
        if (complete && !frame.has_entries) {
            ++report_.empty_dirs_count;
            list_path(report_.empty_dirs, frame.total.path, options_.max_listed);
        }
        if (frame.node != kNoNode) {
            auto &node = report_.nodes[frame.node];
            node.size = frame.total.size;
            node.files = frame.total.files;
            std::sort(node.children.begin(), node.children.end(), [this](auto a, auto b) {
                return weight(report_.nodes[a].size, options_.metric) >
                       weight(report_.nodes[b].size, options_.metric);
            });
        }
        if (!stack_.empty()) {
            auto &parent = stack_.back().total;
            add_size(parent.size, frame.total.size);
            parent.files += frame.total.files;
            keep_largest(report_.largest_dirs, std::move(frame.total), options_);
        }
    }

    Report finish_report() {
        for (const auto &[ext, stat] : extensions_) {
            report_.extensions.push_back({ext, stat.files, stat.size});
        }
        const auto larger = [this](const auto &a, const auto &b) {
            return weight(a.size, options_.metric) > weight(b.size, options_.metric);
        };
        std::sort(report_.extensions.begin(), report_.extensions.end(), larger);
        std::sort_heap(report_.largest_files.begin(), report_.largest_files.end(), larger);
        std::sort_heap(report_.largest_dirs.begin(), report_.largest_dirs.end(), larger);
        return std::move(report_);
    }

    const Options &options_;
    const WalkHooks &hooks_;
    Report report_;
    Size size_{};
    dev_t root_device_ = 0;
    std::vector<Frame> stack_;
    std::unordered_set<Inode, InodeHash> inodes_;
    std::unordered_map<std::string, ExtStat> extensions_;
};

struct Candidate {
    std::string relative;
    Inode inode;
    timespec modified;
};

using Candidates = std::vector<Candidate>;
using HashBuckets = std::map<std::string, Candidates>;

bool larger_group(const DuplicateGroup &a, const DuplicateGroup &b) {
    if (a.wasted_bytes != b.wasted_bytes) {
        return a.wasted_bytes > b.wasted_bytes;
    }
    return a.paths.front() < b.paths.front();
}

class DuplicateScan {
  public:
    explicit DuplicateScan(const DuplicateRequest &request) : request_(request) {}

    core::Result<DuplicateReport> run(DuplicateRequest &request,
                                      const std::function<void(DuplicateProgress)> &publish) {
        publish_ = publish;
        struct stat status {};
        if (fstat(request.root.get(), &status) != 0) {
            return core::error_from_errno(errno, "fstat", request.options.root);
        }
        physical_root_device_ = status.st_dev;
        root_device_ = request.hooks.device(request.options.root, status.st_dev);
        auto directory = open_directory(request.root.get(), ".");
        if (!directory) {
            return core::error_from_errno(errno, "reopen duplicate root", request.options.root);
        }
        auto root = read_directory(std::move(directory), request.options.root, request.hooks);
        if (!root.directory) {
            return core::error_from_errno(root.error, "read duplicate root", request.options.root);
        }
        collect(std::move(root.directory));
        if (cancelled()) {
            return cancelled_error();
        }
        hash_candidates();
        if (cancelled()) {
            return cancelled_error();
        }
        std::sort_heap(report_.groups.begin(), report_.groups.end(), larger_group);
        return std::move(report_);
    }

  private:
    struct ScanDirectory {
        Directory handle;
        std::string relative;
    };

    bool cancelled() const { return g_cancellable_is_cancelled(request_.cancel) != 0; }

    std::string absolute(const std::string &relative) const {
        return relative.empty() ? request_.options.root
                                : core::path_join(request_.options.root, relative);
    }

    static std::string relative_path(const std::string &directory, const std::string &name) {
        return directory.empty() ? name : core::path_join(directory, name);
    }

    void publish_progress() {
        const auto now = Clock::now();
        if (now >= next_progress_) {
            publish_(progress_);
            next_progress_ = now + kProgressInterval;
        }
    }

    void collect(Directory root) {
        std::vector<ScanDirectory> stack;
        stack.push_back({std::move(root), {}});
        while (!stack.empty() && !cancelled()) {
            publish_progress();
            const auto &frame = stack.back();
            const int parent = dirfd(frame.handle.get());
            errno = 0;
            const auto *entry = readdir(frame.handle.get());
            if (entry == nullptr) {
                const int error = errno;
                if (error != 0) {
                    const auto path = absolute(frame.relative);
                    record_walk_error(report_, error, &path);
                }
                stack.pop_back();
                continue;
            }
            const std::string_view name(entry->d_name);
            if (name == "." || name == ".." ||
                (!request_.options.show_hidden && name.front() == '.')) {
                continue;
            }
            struct stat status {};
            if (fstatat(parent, entry->d_name, &status, AT_SYMLINK_NOFOLLOW) != 0) {
                record_walk_error(report_, errno);
            } else if (S_ISDIR(status.st_mode)) {
                auto relative = relative_path(frame.relative, entry->d_name);
                const auto path = absolute(relative);
                if (request_.hooks.device(path, status.st_dev) != root_device_) {
                    continue;
                }
                if (stack.size() > kMaxDepth) {
                    ++report_.errors;
                    continue;
                }
                auto child = open_child(parent, entry->d_name, path, root_device_, request_.hooks);
                if (child.directory) {
                    stack.push_back({std::move(child.directory), std::move(relative)});
                } else if (!child.boundary) {
                    record_walk_error(report_, child.error, &path);
                }
            } else if (S_ISREG(status.st_mode) && status.st_size > 0 &&
                       status.st_dev == physical_root_device_) {
                collect_file(frame.relative, entry->d_name, status);
            }
        }
    }

    void collect_file(const std::string &directory, const char *name, const struct stat &status) {
        const auto size = static_cast<std::uint64_t>(status.st_size);
        if (size < request_.options.min_size) {
            return;
        }
        const Inode inode{status.st_dev, status.st_ino};
        if (status.st_nlink > 1 && !inodes_.insert(inode).second) {
            ++report_.hardlinks_skipped;
            return;
        }
        sizes_[size].push_back({relative_path(directory, name), inode, status.st_mtim});
        ++report_.files_scanned;
        ++progress_.files;
        progress_.bytes = size_sum(progress_.bytes, size);
    }

    core::UniqueFd open_candidate(const std::string &relative) {
        core::UniqueFd directory;
        int parent = request_.root.get();
        std::size_t start = 0;
        for (auto slash = relative.find('/'); slash != std::string::npos;
             slash = relative.find('/', start)) {
            auto child = open_directory(parent, relative.substr(start, slash - start).c_str());
            struct stat status {};
            if (!child || fstat(child.get(), &status) != 0) {
                record_walk_error(report_, errno);
                return {};
            }
            if (status.st_dev != physical_root_device_) {
                return {};
            }
            directory = std::move(child);
            parent = directory.get();
            start = slash + 1;
        }
        int fd = -1;
        do {
            fd = openat(parent, relative.c_str() + start,
                        O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        } while (fd < 0 && errno == EINTR && !cancelled());
        if (fd < 0) {
            record_walk_error(report_, errno);
        }
        return core::UniqueFd(fd);
    }

    bool unchanged(int fd, const Candidate &file, std::uint64_t size) {
        struct stat status {};
        if (fstat(fd, &status) != 0) {
            record_walk_error(report_, errno);
            return false;
        }
        if (!S_ISREG(status.st_mode) || Inode{status.st_dev, status.st_ino} != file.inode ||
            status.st_size < 0 || static_cast<std::uint64_t>(status.st_size) != size ||
            status.st_mtim.tv_sec != file.modified.tv_sec ||
            status.st_mtim.tv_nsec != file.modified.tv_nsec) {
            ++report_.changed_during_scan;
            return false;
        }
        return true;
    }

    std::optional<std::string> hash(const Candidate &file, std::uint64_t size,
                                    std::uint64_t limit) {
        const auto fd = open_candidate(file.relative);
        if (!fd || !unchanged(fd.get(), file, size)) {
            return std::nullopt;
        }
        Glib::Checksum checksum(Glib::Checksum::CHECKSUM_SHA256);
        std::uint64_t read_bytes = 0;
        while (read_bytes < limit) {
            if (cancelled()) {
                return std::nullopt;
            }
            const auto wanted = static_cast<std::size_t>(
                std::min<std::uint64_t>(buffer_.size(), limit - read_bytes));
            const auto count = read(fd.get(), buffer_.data(), wanted);
            if (count == 0) {
                break;
            }
            if (count < 0) {
                if (errno == EINTR && !cancelled()) {
                    continue;
                }
                record_walk_error(report_, errno);
                return std::nullopt;
            }
            const auto bytes = static_cast<std::size_t>(count);
            checksum.update(buffer_.data(), bytes);
            if (read_bytes == 0 && request_.hooks.after_read) {
                request_.hooks.after_read(absolute(file.relative), progress_.stage);
            }
            read_bytes += bytes;
            progress_.bytes = size_sum(progress_.bytes, bytes);
            report_.bytes_hashed = size_sum(report_.bytes_hashed, bytes);
            publish_progress();
        }
        if (!unchanged(fd.get(), file, size) || read_bytes != limit) {
            return std::nullopt;
        }
        return checksum.get_string();
    }

    HashBuckets hash_bucket(Candidates &files, std::uint64_t size, std::uint64_t limit) {
        HashBuckets hashes;
        for (auto &file : files) {
            if (cancelled()) {
                break;
            }
            if (auto digest = hash(file, size, limit)) {
                hashes[*digest].push_back(std::move(file));
                if (progress_.stage == DuplicateStage::PARTIAL_HASH) {
                    ++report_.files_hashed;
                }
            }
            ++progress_.files;
            publish_progress();
        }
        return hashes;
    }

    void hash_candidates() {
        progress_ = {DuplicateStage::PARTIAL_HASH};
        for (const auto &[size, files] : sizes_) {
            if (files.size() >= 2) {
                add_work(progress_.total,
                         std::min<std::uint64_t>(size, request_.options.partial_bytes),
                         files.size());
            }
        }
        std::vector<std::pair<std::uint64_t, Candidates>> full_candidates;
        std::uint64_t full_bytes = 0;
        for (auto &[size, files] : sizes_) {
            if (cancelled()) {
                return;
            }
            if (files.size() < 2) {
                continue;
            }
            const auto limit = std::min<std::uint64_t>(size, request_.options.partial_bytes);
            for (auto &[digest, matches] : hash_bucket(files, size, limit)) {
                if (matches.size() < 2) {
                    continue;
                }
                if (size == limit) {
                    keep_group(size, digest, matches);
                } else {
                    add_work(full_bytes, size, matches.size());
                    full_candidates.emplace_back(size, std::move(matches));
                }
            }
            files.clear();
        }
        progress_ = {DuplicateStage::FULL_HASH, 0, 0, full_bytes};
        for (auto &[size, files] : full_candidates) {
            if (cancelled()) {
                return;
            }
            for (const auto &[digest, matches] : hash_bucket(files, size, size)) {
                if (matches.size() >= 2) {
                    keep_group(size, digest, matches);
                }
            }
        }
    }

    static void add_work(std::uint64_t &total, std::uint64_t size, std::size_t count) {
        std::uint64_t bytes = 0;
        if (__builtin_mul_overflow(size, count, &bytes)) {
            bytes = std::numeric_limits<std::uint64_t>::max();
        }
        total = size_sum(total, bytes);
    }

    void keep_group(std::uint64_t size, const std::string &digest, const Candidates &files) {
        DuplicateGroup group{size, digest, {}, 0};
        add_work(group.wasted_bytes, size, files.size() - 1);
        ++report_.group_count;
        report_.wasted_bytes = size_sum(report_.wasted_bytes, group.wasted_bytes);
        auto &groups = report_.groups;
        if (groups.size() == request_.options.max_groups &&
            group.wasted_bytes < groups.front().wasted_bytes) {
            return;
        }
        group.paths.reserve(files.size());
        for (const auto &file : files) {
            group.paths.push_back(absolute(file.relative));
        }
        std::sort(group.paths.begin(), group.paths.end());
        if (groups.size() == request_.options.max_groups) {
            if (!larger_group(group, groups.front())) {
                return;
            }
            std::pop_heap(groups.begin(), groups.end(), larger_group);
            groups.pop_back();
        }
        groups.push_back(std::move(group));
        std::push_heap(groups.begin(), groups.end(), larger_group);
    }

    const DuplicateRequest &request_;
    std::function<void(DuplicateProgress)> publish_;
    DuplicateReport report_;
    DuplicateProgress progress_;
    Clock::time_point next_progress_{};
    dev_t root_device_ = 0;
    dev_t physical_root_device_ = 0;
    std::map<std::uint64_t, Candidates> sizes_;
    std::unordered_set<Inode, InodeHash> inodes_;
    std::array<unsigned char, std::size_t{64} * 1024> buffer_{};
};

core::Status validate_options(Options &options) {
    if (options.top_n == 0 || options.top_n > 1000) {
        return core::make_error(core::ErrorCode::FAILED, "top_n must be between 1 and 1000");
    }
    options.max_nodes = std::min(options.max_nodes, std::size_t{20000});
    options.max_listed = std::min(options.max_listed, std::size_t{1000});
    return {};
}

core::Status validate_options(DuplicateOptions &options) {
    if (options.max_groups == 0 || options.max_groups > 10000) {
        return core::make_error(core::ErrorCode::FAILED, "max_groups must be between 1 and 10000");
    }
    if (options.partial_bytes < 4096U || options.partial_bytes > 1024U * 1024U) {
        return core::make_error(core::ErrorCode::FAILED,
                                "partial_bytes must be between 4 KiB and 1 MiB");
    }
    return {};
}

} // namespace

core::Result<Usage> usage(const std::string &path) {
    if (const auto valid = core::validate_absolute(path); !valid) {
        return valid.error();
    }
    struct statvfs status {};
    if (statvfs(path.c_str(), &status) != 0) {
        return core::error_from_errno(errno, "statvfs", path);
    }
    Usage result;
    if (__builtin_mul_overflow(status.f_blocks, status.f_frsize, &result.total_bytes) ||
        __builtin_mul_overflow(status.f_bfree, status.f_frsize, &result.free_bytes) ||
        __builtin_mul_overflow(status.f_bavail, status.f_frsize, &result.available_bytes)) {
        return core::make_error(core::ErrorCode::TOO_LARGE, "filesystem size exceeds uint64");
    }
    result.total_inodes = status.f_files;
    result.free_inodes = status.f_favail;
    result.read_only = (status.f_flag & ST_RDONLY) != 0;
    return result;
}

namespace {

template <typename Settings, typename Update, typename Summary, typename Scan> class ScanWorker {
  public:
    ScanWorker() {
        connection_ = dispatcher_.connect(sigc::mem_fun(*this, &ScanWorker::dispatch));
        worker_ = std::thread([this] { run(); });
    }

    ~ScanWorker() {
        cancel(active_);
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            stopping_ = true;
        }
        ready_.notify_one();
        worker_.join();
        connection_.disconnect();
    }

    core::Result<AnalysisId> start(Settings options) {
        if (const auto valid = core::validate_absolute(options.root); !valid) {
            return valid.error();
        }
        if (const auto valid = validate_options(options); !valid) {
            return valid.error();
        }
        const auto last = options.root.find_last_not_of('/');
        options.root.resize(last == std::string::npos ? 1 : last + 1);
        auto root = open_directory(AT_FDCWD, options.root.c_str());
        if (!root) {
            return core::error_from_errno(errno, "open analysis root", options.root);
        }
        cancel(active_);
        active_ = next_id_++;
        if (active_ == 0) {
            active_ = next_id_++;
        }
        auto token =
            cancellables_.emplace(active_, Cancellable(g_cancellable_new(), g_object_unref));
        core::UniqueFd superseded_root;
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            if (!commands_.empty()) {
                superseded_root = std::move(commands_.back().root);
            }
            commands_.push_back({active_, std::move(options), std::move(root), walk_hooks,
                                 token.first->second.get()});
        }
        ready_.notify_one();
        return active_;
    }

    bool cancel(AnalysisId id) {
        if (id == 0 || id != active_) {
            return false;
        }
        auto *token = cancellables_.at(id).get();
        if (g_cancellable_is_cancelled(token)) {
            return false;
        }
        g_cancellable_cancel(token);
        return true;
    }

    sigc::signal<void(AnalysisId, const Update &)> progress;
    sigc::signal<void(AnalysisId, const core::Result<Summary> &)> done;

  private:
    using Command = ScanRequest<Settings>;
    struct Message {
        AnalysisId id;
        std::variant<Update, core::Result<Summary>> value;
    };

    void run() {
        for (;;) {
            std::optional<Command> request;
            {
                std::unique_lock<std::mutex> lock(command_mutex_);
                ready_.wait(lock, [this] { return stopping_ || !commands_.empty(); });
                if (stopping_) {
                    return;
                }
                request.emplace(std::move(commands_.front()));
                commands_.pop_front();
            }
            publish({request->id, analyze(*request)});
        }
    }

    core::Result<Summary> analyze(Command &request) {
        if (g_cancellable_is_cancelled(request.cancel)) {
            return cancelled_error();
        }
        try {
            return Scan(request).run(request, [this, id = request.id](Update current) {
                publish({id, std::move(current)});
            });
        } catch (const std::exception &error) {
            return core::make_error(core::ErrorCode::FAILED, error.what());
        } catch (...) {
            return core::make_error(core::ErrorCode::FAILED, "unexpected disk analysis error");
        }
    }

    void publish(Message message) {
        bool notify = false;
        {
            const std::lock_guard<std::mutex> lock(delivery_mutex_);
            notify = messages_.empty();
            if (!notify && messages_.back().id == message.id &&
                std::holds_alternative<Update>(messages_.back().value) &&
                std::holds_alternative<Update>(message.value)) {
                messages_.back() = std::move(message);
            } else {
                messages_.push_back(std::move(message));
            }
        }
        if (notify) {
            dispatcher_.emit();
        }
    }

    void dispatch() {
        std::deque<Message> messages;
        {
            const std::lock_guard<std::mutex> lock(delivery_mutex_);
            messages.swap(messages_);
        }
        while (!messages.empty()) {
            auto message = std::move(messages.front());
            messages.pop_front();
            try {
                deliver(message);
            } catch (...) {
                Glib::exception_handlers_invoke();
            }
        }
    }

    void deliver(const Message &message) {
        const auto id = message.id;
        const bool cancelled = g_cancellable_is_cancelled(cancellables_.at(id).get()) != 0;
        if (const auto *current = std::get_if<Update>(&message.value)) {
            if (!cancelled && Clock::now() >= next_progress_) {
                next_progress_ = Clock::now() + kProgressInterval;
                progress.emit(id, *current);
                next_progress_ = Clock::now() + kProgressInterval;
            }
            return;
        }
        cancellables_.erase(id);
        if (id == active_) {
            active_ = 0;
        }
        if (cancelled) {
            done.emit(id, cancelled_error());
        } else {
            done.emit(id, std::get<core::Result<Summary>>(message.value));
        }
    }

    AnalysisId active_ = 0;
    AnalysisId next_id_ = 1;
    std::map<AnalysisId, Cancellable> cancellables_;
    Clock::time_point next_progress_{};

    std::mutex command_mutex_;
    std::condition_variable ready_;
    std::deque<Command> commands_;
    bool stopping_ = false;

    std::mutex delivery_mutex_;
    std::deque<Message> messages_;
    Glib::Dispatcher dispatcher_;
    sigc::connection connection_;
    std::thread worker_;
};

} // namespace

class Analyzer::Impl : public ScanWorker<Options, Progress, Report, Walk> {};

Analyzer::Analyzer() : impl_(std::make_unique<Impl>()) {}
Analyzer::~Analyzer() = default;

core::Result<AnalysisId> Analyzer::start(Options options) {
    return impl_->start(std::move(options));
}
bool Analyzer::cancel(AnalysisId id) { return impl_->cancel(id); }
sigc::signal<void(AnalysisId, const Progress &)> &Analyzer::signal_progress() {
    return impl_->progress;
}
sigc::signal<void(AnalysisId, const core::Result<Report> &)> &Analyzer::signal_done() {
    return impl_->done;
}

class DuplicateFinder::Impl
    : public ScanWorker<DuplicateOptions, DuplicateProgress, DuplicateReport, DuplicateScan> {};

DuplicateFinder::DuplicateFinder() : impl_(std::make_unique<Impl>()) {}
DuplicateFinder::~DuplicateFinder() = default;

core::Result<AnalysisId> DuplicateFinder::start(DuplicateOptions options) {
    return impl_->start(std::move(options));
}
bool DuplicateFinder::cancel(AnalysisId id) { return impl_->cancel(id); }
sigc::signal<void(AnalysisId, const DuplicateProgress &)> &DuplicateFinder::signal_progress() {
    return impl_->progress;
}
sigc::signal<void(AnalysisId, const core::Result<DuplicateReport> &)> &
DuplicateFinder::signal_done() {
    return impl_->done;
}

namespace testing {
void set_walk_hooks(std::map<std::string, dev_t> devices,
                    std::function<int(const std::string &)> after_open) {
    walk_hooks.devices = std::move(devices);
    walk_hooks.after_open = std::move(after_open);
}

void set_hash_hook(std::function<void(const std::string &, DuplicateStage)> after_read) {
    walk_hooks.after_read = std::move(after_read);
}
} // namespace testing

} // namespace filescope::disk
