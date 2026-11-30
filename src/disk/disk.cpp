#include "disk/disk.hpp"

#include <algorithm>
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
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

#include <gio/gio.h>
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

struct Request {
    AnalysisId id;
    Options options;
    core::UniqueFd root;
    WalkHooks hooks;
    GCancellable *cancel;
};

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
        root_device_ = device(options_.root, root_status.st_dev);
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
                    record_error(core::error_code_from_errno(error), &frame.total.path);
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
    void record_error(core::ErrorCode code, const std::string *directory = nullptr) {
        switch (code) {
        case core::ErrorCode::PERMISSION_DENIED:
            if (directory != nullptr) {
                if (report_.denied.size() < kBoundaryLimit) {
                    report_.denied.push_back(*directory);
                } else {
                    report_.denied_more = true;
                }
            }
            break;
        case core::ErrorCode::NOT_FOUND:
        case core::ErrorCode::NOT_DIRECTORY:
            break;
        default:
            ++report_.errors;
            break;
        }
    }

    dev_t device(const std::string &path, dev_t actual) const {
        const auto found = hooks_.devices.find(path);
        return found == hooks_.devices.end() ? actual : found->second;
    }

    void visit(Frame &frame, const char *name) {
        const int fd = dirfd(frame.directory.get());
        struct stat status {};
        if (fstatat(fd, name, &status, AT_SYMLINK_NOFOLLOW) != 0) {
            record_error(core::error_code_from_errno(errno));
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
                record_error(core::error_code_from_errno(error));
            }
        }
    }

    void enter(int parent, const char *name, std::string path, dev_t observed_device) {
        if (device(path, observed_device) != root_device_) {
            list_path(report_.mount_points, path, kBoundaryLimit);
            return;
        }
        if (stack_.size() > kMaxDepth) {
            ++report_.errors;
            return;
        }
        auto fd = open_directory(parent, name);
        struct stat status {};
        if (!fd || fstat(fd.get(), &status) != 0) {
            record_error(core::error_code_from_errno(errno), &path);
            return;
        }
        // The name may have changed between fstatat and openat.
        if (device(path, status.st_dev) != root_device_) {
            list_path(report_.mount_points, path, kBoundaryLimit);
            return;
        }
        auto directory = read_directory(std::move(fd), path, hooks_);
        if (!directory.directory) {
            record_error(core::error_code_from_errno(directory.error), &path);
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
        if (status.st_size == 0) {
            ++report_.empty_files_count;
            list_path(report_.empty_files, path, options_.max_listed);
        }
        if (status.st_nlink > 1 && !inodes_.emplace(status.st_dev, status.st_ino).second) {
            ++report_.hardlinks_deduplicated;
            return;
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

struct Message {
    AnalysisId id;
    std::variant<Progress, core::Result<Report>> value;
};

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

class Analyzer::Impl {
  public:
    Impl() {
        connection_ = dispatcher_.connect(sigc::mem_fun(*this, &Impl::dispatch));
        worker_ = std::thread([this] { run(); });
    }

    ~Impl() {
        cancel(active_);
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            stopping_ = true;
        }
        ready_.notify_one();
        worker_.join();
        connection_.disconnect();
    }

    core::Result<AnalysisId> start(Options options) {
        if (const auto valid = core::validate_absolute(options.root); !valid) {
            return valid.error();
        }
        if (options.top_n == 0 || options.top_n > 1000) {
            return core::make_error(core::ErrorCode::FAILED, "top_n must be between 1 and 1000");
        }
        const auto last = options.root.find_last_not_of('/');
        options.root.resize(last == std::string::npos ? 1 : last + 1);
        auto root = open_directory(AT_FDCWD, options.root.c_str());
        if (!root) {
            return core::error_from_errno(errno, "open analysis root", options.root);
        }
        options.max_nodes = std::min(options.max_nodes, std::size_t{20000});
        options.max_listed = std::min(options.max_listed, std::size_t{1000});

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

    sigc::signal<void(AnalysisId, const Progress &)> progress;
    sigc::signal<void(AnalysisId, const core::Result<Report> &)> done;

  private:
    void run() {
        for (;;) {
            std::optional<Request> request;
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

    core::Result<Report> analyze(Request &request) {
        if (g_cancellable_is_cancelled(request.cancel)) {
            return cancelled_error();
        }
        try {
            return Walk(request).run(request, [this, id = request.id](Progress current) {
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
                std::holds_alternative<Progress>(messages_.back().value) &&
                std::holds_alternative<Progress>(message.value)) {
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
        if (const auto *current = std::get_if<Progress>(&message.value)) {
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
            done.emit(id, std::get<core::Result<Report>>(message.value));
        }
    }

    AnalysisId active_ = 0;
    AnalysisId next_id_ = 1;
    std::map<AnalysisId, Cancellable> cancellables_;
    Clock::time_point next_progress_{};

    std::mutex command_mutex_;
    std::condition_variable ready_;
    std::deque<Request> commands_;
    bool stopping_ = false;

    std::mutex delivery_mutex_;
    std::deque<Message> messages_;
    Glib::Dispatcher dispatcher_;
    sigc::connection connection_;
    std::thread worker_;
};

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

namespace testing {
void set_walk_hooks(std::map<std::string, dev_t> devices,
                    std::function<int(const std::string &)> after_open) {
    walk_hooks = {std::move(devices), std::move(after_open)};
}
} // namespace testing

} // namespace filescope::disk
