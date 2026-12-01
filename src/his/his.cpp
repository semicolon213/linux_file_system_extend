#include "his/his_internal.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <dirent.h>
#include <fcntl.h>
#include <future>
#include <map>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <variant>

#include <glib.h>
#include <glibmm/dispatcher.h>
#include <glibmm/miscutils.h>
#include <sys/stat.h>

#include "core/fd.hpp"
#include "core/path.hpp"

namespace filescope::his {

namespace {

using core::ErrorCode;
using internal::Backlog;
using internal::Store;
using Clock = std::chrono::steady_clock;

struct Batch {
    std::vector<core::EventPtr> events;
    std::optional<Backlog> drop;
};

constexpr std::size_t max_scan_depth = 256;

struct DirectoryCloser {
    void operator()(DIR *directory) const noexcept { closedir(directory); }
};

struct ScanDirectory {
    std::string path;
    std::unique_ptr<DIR, DirectoryCloser> stream;
};

struct Scan {
    std::string root;
    bool recursive;
    std::uint32_t files_left;
    std::uint64_t bytes_left;
    std::vector<ScanDirectory> stack;
    std::int64_t started_at_us = 0;
    bool incomplete = false;
};

bool scan_error(int error) {
    return error != 0 && error != EACCES && error != EPERM && error != ENOENT && error != ENOTDIR;
}

template <typename Callback, typename... Args> void deliver(Callback &callback, Args &&...args) {
    try {
        callback(std::forward<Args>(args)...);
    } catch (const std::exception &error) {
        g_warning("History callback threw: %s", error.what());
    } catch (...) {
        g_warning("History callback threw");
    }
}

} // namespace

bool internal::excluded_tree(const std::string &path, const std::string &data_dir) {
    static const auto trash =
        core::canonicalize(core::path_join(Glib::get_user_data_dir(), "Trash"));
    if ((!data_dir.empty() && core::is_ancestor(data_dir, path)) ||
        core::is_ancestor(trash, path)) {
        return true;
    }
    constexpr std::array<std::string_view, 12> excluded{
        ".ssh", ".gnupg", ".password-store", ".pki",        "keyrings", ".git",
        ".hg",  ".svn",   "node_modules",    "__pycache__", ".cache",   ".venv"};
    std::string_view rest(path);
    while (!rest.empty()) {
        const auto slash = rest.find('/');
        const auto component = rest.substr(0, slash);
        if (std::find(excluded.begin(), excluded.end(), component) != excluded.end()) {
            return true;
        }
        if (slash == rest.npos) {
            break;
        }
        rest.remove_prefix(slash + 1);
    }
    return false;
}

bool is_excluded(const std::string &path, const std::string &data_dir) {
    const auto normalized = core::canonicalize(path);
    if (internal::excluded_tree(normalized,
                                data_dir.empty() ? data_dir : core::canonicalize(data_dir))) {
        return true;
    }
    const auto name = std::string_view(normalized).substr(normalized.find_last_of('/') + 1);
    constexpr std::array<std::string_view, 4> names{".env", ".netrc", ".pgpass", "4913"};
    constexpr std::array<std::string_view, 7> prefixes{
        ".env.", "id_rsa", "id_ed25519", "id_ecdsa", ".filescope-", ".#", ".goutputstream-"};
    constexpr std::array<std::string_view, 8> suffixes{".pem",  ".key", ".p12", ".pfx",
                                                       ".kdbx", ".swp", ".swx", "~"};
    return std::find(names.begin(), names.end(), name) != names.end() ||
           std::any_of(prefixes.begin(), prefixes.end(),
                       [name](auto prefix) { return name.substr(0, prefix.size()) == prefix; }) ||
           std::any_of(suffixes.begin(), suffixes.end(), [name](auto suffix) {
               return name.size() >= suffix.size() &&
                      name.substr(name.size() - suffix.size()) == suffix;
           });
}

bool internal::valid_history_label(const std::string &label) {
    return !label.empty() && label.size() <= 200 &&
           g_utf8_validate(label.data(), static_cast<gssize>(label.size()), nullptr);
}

class History::Impl {
    using Work = std::function<void(Store &)>;
    struct Read {
        Work work;
    };
    using Command = std::variant<Batch, Work, Read>;
    using Delivery = std::function<void(Impl &)>;
    using Slot = std::variant<HistorySlot, DeletedSlot, ContentSlot, RestoreSlot, TimelineSlot,
                              CheckpointSlot, CheckpointListSlot, DoneSlot, DirSnapshotSlot,
                              DirSnapshotListSlot, DirRestorePlanSlot, DirRestoreSlot>;
    struct CaptureJob {
        std::string path;
        bool retry;
    };
    using Deadlines = std::multimap<Clock::time_point, CaptureJob>;

  public:
    explicit Impl(Options options)
        : capacity_(options.limits.max_pending_events), options_(options),
          store_(std::move(options)), dispatcher_(std::make_unique<Glib::Dispatcher>()) {
        connection_ = dispatcher_->connect(sigc::mem_fun(*this, &Impl::dispatch));
    }

    core::Status start() {
        std::promise<core::Status> started;
        auto status = started.get_future();
        worker_ = std::thread([this, &started] { run(started); });
        return status.get();
    }

    void shutdown() {
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            if (stopping_) {
                return;
            }
            stopping_ = true;
        }
        wake_.notify_one();
        if (worker_.joinable()) {
            worker_.join();
        }
        connection_.disconnect();
        if (!dispatching_) {
            dispatcher_.reset();
        }
        slots_.clear();
        deliveries_.clear();
    }

    void record(const std::vector<core::EventPtr> &events) {
        if (events.empty()) {
            return;
        }
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            if (stopping_) {
                return;
            }
            if (events.size() > capacity_ - pending_) {
                const auto now = g_get_real_time();
                auto *last = commands_.empty() ? nullptr : std::get_if<Batch>(&commands_.back());
                if (last && last->drop) {
                    last->drop->last = now;
                    return;
                }
                commands_.emplace_back(Batch{{}, Backlog{now, now}});
            } else {
                commands_.emplace_back(Batch{events, std::nullopt});
                pending_ += events.size();
            }
        }
        wake_.notify_one();
    }

    template <typename T, typename F>
    void request(sigc::slot<void(core::Result<T>)> done, F action,
                 bool writes = std::is_same_v<T, fs::FileStamp>) {
        if (stopping_) {
            return;
        }
        const auto id = ++request_id_;
        slots_.emplace(id, std::move(done));
        Work work = [this, id, writes, action = std::move(action)](Store &store) {
            auto result = run_request<T>(store, action, writes);
            post([id, result = std::move(result)](Impl &main) mutable {
                auto found = main.slots_.extract(id);
                auto &done = std::get<sigc::slot<void(core::Result<T>)>>(found.mapped());
                deliver(done, std::move(result));
            });
        };
        if (writes) {
            enqueue(std::move(work));
        } else {
            enqueue(Read{std::move(work)});
        }
    }

    void scan_root(const std::string &root, bool recursive) {
        enqueue([this, root, recursive](Store &store) {
            if (!core::validate_absolute(root) || !ensure_recovery()) {
                return;
            }
            auto path = core::canonicalize(root);
            const auto started = store.start_scan();
            if (!started) {
                write_failed(started.error(), std::nullopt);
                return;
            }
            if (internal::excluded_tree(path, options_.data_dir)) {
                return;
            }
            scans_.push_back({std::move(path),
                              recursive,
                              options_.limits.baseline_max_files,
                              options_.limits.baseline_max_bytes,
                              {}});
        });
    }

    void note_pause(bool paused) {
        enqueue([this, paused, at = g_get_real_time()](Store &store) {
            if (!ensure_recovery()) {
                return;
            }
            const auto result = store.note_pause(paused, at);
            if (!result) {
                write_failed(result.error(), std::nullopt);
            } else {
                write_succeeded();
            }
        });
    }

    void restore(VersionId id, fs::Confirmation confirmation, RestoreSlot done,
                 std::optional<std::string> target = std::nullopt) {
        request(std::move(done),
                [this, id, confirmation, target = std::move(target)](Store &store) {
                    auto result = store.restore(
                        id, confirmation,
                        [this](Version version) { emit_version(std::move(version)); }, target);
                    if (result) {
                        write_succeeded();
                    } else if (result.error().code == ErrorCode::NO_SPACE ||
                               result.error().code == ErrorCode::IO) {
                        write_failed(result.error(), std::nullopt);
                    }
                    return result;
                });
    }

    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): matches the public checkpoint API.
    void create_checkpoint(const std::string &root, const Glib::ustring &label,
                           CheckpointSlot done) {
        request(
            std::move(done),
            [this, root, label = label.raw()](Store &store) -> core::Result<Checkpoint> {
                if (const auto valid = core::validate_absolute(root); !valid) {
                    return valid.error();
                }
                if (!internal::valid_history_label(label)) {
                    return core::make_error(ErrorCode::FAILED, "Invalid checkpoint label");
                }
                const auto path = core::canonicalize(root);
                for (auto it = deadlines_.begin(); it != deadlines_.end();) {
                    const auto capture = it++;
                    if (core::is_ancestor(path, capture->second.path)) {
                        const auto status = run_capture(capture, true);
                        if (!status) {
                            return status.error();
                        }
                    }
                }
                return store.create_checkpoint(path, label);
            },
            true);
    }

    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): matches the public snapshot API.
    void create_snapshot(const std::string &root, const Glib::ustring &label,
                         DirSnapshotSlot done) {
        request(
            std::move(done),
            [this, root, label = label.raw()](Store &store) {
                auto result = store.create_snapshot(root, label, snapshot_step());
                if (result) {
                    write_succeeded();
                } else if (result.error().code == ErrorCode::NO_SPACE) {
                    write_failed(result.error(), std::nullopt);
                }
                return result;
            },
            true);
    }

    void delete_snapshot(DirSnapshotId id, DoneSlot done) {
        request(
            std::move(done),
            [this, id](Store &store) {
                auto result = store.delete_snapshot(id);
                if (result) {
                    write_succeeded();
                }
                return result;
            },
            true);
    }

    void plan_snapshot(DirSnapshotId id, bool trash_extra, DirRestorePlanSlot done) {
        request(
            std::move(done),
            [this, id, trash_extra](Store &store) {
                return store.plan_restore(id, trash_extra, snapshot_step());
            },
            true);
    }

    void restore_snapshot(DirSnapshotId id, bool trash_extra, fs::Confirmation confirmation,
                          DirRestoreSlot done) {
        request(
            std::move(done),
            [this, id, trash_extra, confirmation](Store &store) -> core::Result<DirRestoreResult> {
                if (confirmation != fs::Confirmation::CONFIRMED) {
                    return core::make_error(ErrorCode::NOT_CONFIRMED,
                                            "Restore requires confirmation");
                }
                auto result = store.restore_snapshot(
                    id, trash_extra, snapshot_step(),
                    [this](Version version) { emit_version(std::move(version)); });
                if (result && !result.value().interrupted) {
                    write_succeeded();
                }
                return result;
            },
            confirmation == fs::Confirmation::CONFIRMED);
    }

    void capture(const std::string &path, Origin origin, std::function<void()> after_copy) {
        enqueue([this, path, origin, after_copy = std::move(after_copy)](Store &) {
            if (!ensure_recovery()) {
                return;
            }
            finish_capture(store_.capture(path, origin, after_copy));
        });
    }

    void set_fault(testing::FaultPoint point) {
        enqueue([point](Store &store) { store.set_fault(point); });
    }

    void set_scan_hooks(std::function<int(const std::string &)> before_open,
                        std::function<void(const std::string &)> after_open) {
        enqueue([this, before = std::move(before_open),
                 after = std::move(after_open)](Store &) mutable {
            before_scan_open_ = std::move(before);
            after_scan_open_ = std::move(after);
        });
    }

    void flush() {
        const auto finished = std::make_shared<std::promise<void>>();
        auto done = finished->get_future();
        if (enqueue([this, finished](Store &) {
                while (!deadlines_.empty()) {
                    static_cast<void>(run_capture(deadlines_.begin()));
                }
                finished->set_value();
            })) {
            done.get();
        }
    }

    std::size_t pending() {
        const std::lock_guard<std::mutex> lock(command_mutex_);
        return pending_;
    }

    State state() const { return state_; }
    sigc::signal<void(const Version &)> version_signal_;
    sigc::signal<void(State, const std::optional<core::Error> &)> state_signal_;

  private:
    template <typename T, typename F>
    core::Result<T> run_request(Store &store, const F &action, bool writes) {
        if (disabled_) {
            return *disabled_;
        }
        if (writes) {
            const auto recovered = ensure_recovery();
            if (!recovered) {
                return recovered.error();
            }
        }
        auto result = action(store);
        if (store.corrupt()) {
            mark_disabled(core::make_error(ErrorCode::IO, "History database is corrupt"));
        }
        return result;
    }

    bool enqueue(Command command) {
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            if (stopping_) {
                return false;
            }
            commands_.push_back(std::move(command));
        }
        wake_.notify_one();
        return true;
    }

    void run(std::promise<core::Status> &started) {
        bool opened = false;
        try {
            auto result = store_.open();
            if (!result) {
                static_cast<void>(store_.close());
                started.set_value(result.error());
                return;
            }
            if (result.value()) {
                set_state(State::READY, core::make_error(ErrorCode::IO, "history reset"));
            }
            started.set_value(core::Status());
            opened = true;
            static_cast<void>(ensure_recovery());
            run_commands();
        } catch (const std::exception &error) {
            const auto failure = core::make_error(ErrorCode::IO, error.what());
            if (!opened) {
                static_cast<void>(store_.close());
                started.set_value(failure);
                return;
            }
            mark_disabled(failure);
        } catch (...) {
            const auto failure =
                core::make_error(ErrorCode::IO, "Unexpected history worker failure");
            if (!opened) {
                static_cast<void>(store_.close());
                started.set_value(failure);
                return;
            }
            mark_disabled(failure);
        }
        const auto result = store_.close();
        if (!result) {
            g_message("History could not finish closing the database: %s",
                      result.error().message.c_str());
        }
    }

    void run_commands() {
        std::deque<Command> rest;
        for (;;) {
            std::optional<Command> command;
            {
                std::unique_lock<std::mutex> lock(command_mutex_);
                const auto ready = [this] { return stopping_ || !commands_.empty(); };
                if (scans_.empty()) {
                    if (deadlines_.empty()) {
                        wake_.wait(lock, ready);
                    } else {
                        wake_.wait_until(lock, deadlines_.begin()->first, ready);
                    }
                }
                if (stopping_) {
                    rest.swap(commands_);
                    pending_ = 0;
                    lock.unlock();
                    scans_.clear();
                    deadlines_.clear();
                    captures_.clear();
                    finish_batches(rest);
                    return;
                }
                if (!commands_.empty()) {
                    command.emplace(std::move(commands_.front()));
                    commands_.pop_front();
                }
            }
            if (command) {
                if (auto *batch = std::get_if<Batch>(&*command)) {
                    run_batch(*batch);
                    const std::lock_guard<std::mutex> done(command_mutex_);
                    pending_ -= batch->events.size();
                } else if (auto *read = std::get_if<Read>(&*command)) {
                    read->work(store_);
                } else {
                    std::get<Work> (*command)(store_);
                }
            }
            if (disabled_) {
                scans_.clear();
                deadlines_.clear();
                captures_.clear();
            } else if (!deadlines_.empty() && deadlines_.begin()->first <= Clock::now()) {
                static_cast<void>(run_capture(deadlines_.begin()));
            } else if (!scans_.empty()) {
                scan_step();
            }
        }
    }

    void cancel_capture(const std::string &path, bool directory) {
        if (path.empty()) {
            return;
        }
        if (directory) {
            for (auto it = captures_.begin(); it != captures_.end();) {
                if (core::is_ancestor(path, it->first)) {
                    deadlines_.erase(it->second);
                    it = captures_.erase(it);
                } else {
                    ++it;
                }
            }
        } else if (auto found = captures_.find(path); found != captures_.end()) {
            deadlines_.erase(found->second);
            captures_.erase(found);
        }
    }

    void schedule_capture(const std::string &path, bool retry = false) {
        cancel_capture(path, false);
        const auto due = Clock::now() + std::chrono::milliseconds(options_.limits.capture_delay_ms);
        captures_.emplace(path, deadlines_.emplace(due, CaptureJob{path, retry}));
    }

    void schedule_event(const core::Event &event) {
        using core::EventKind;
        switch (event.kind) {
        case EventKind::DELETE:
        case EventKind::MOVED_OUT:
            cancel_capture(event.path, event.is_dir);
            return;
        case EventKind::RENAME:
        case EventKind::MOVE:
            cancel_capture(event.old_path, event.is_dir);
            break;
        case EventKind::CREATE:
            if (!event.synthetic) {
                return;
            }
            break;
        case EventKind::MOVED_IN:
        case EventKind::CLOSE_WRITE:
            break;
        default:
            return;
        }
        if (!event.is_dir && !is_excluded(event.path, options_.data_dir)) {
            schedule_capture(event.path);
        }
    }

    core::Status run_capture(Deadlines::iterator position, bool immediate = false) {
        const auto entry = deadlines_.extract(position);
        const auto &job = entry.mapped();
        captures_.erase(job.path);
        auto result = store_.capture(job.path, Origin::AUTO, {}, !immediate || job.retry);
        if (!immediate && result && result.value().changed && !job.retry) {
            schedule_capture(job.path, true);
        }
        const auto status = result ? core::Status{} : core::Status(result.error());
        finish_capture(std::move(result));
        return status;
    }

    int open_scan_directory(Scan &scan, int parent, const char *name, const std::string &path) {
        if (before_scan_open_) {
            const auto error = before_scan_open_(path);
            if (error != 0) {
                return error;
            }
        }
        core::UniqueFd fd;
        do {
            fd.reset(openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
        } while (!fd && errno == EINTR);
        if (!fd) {
            return errno;
        }
        std::unique_ptr<DIR, DirectoryCloser> stream(fdopendir(fd.get()));
        if (!stream) {
            return errno;
        }
        fd.release();
        if (after_scan_open_) {
            after_scan_open_(path);
        }
        scan.stack.push_back({path, std::move(stream)});
        return 0;
    }

    void finish_scan() {
        const auto &scan = scans_.front();
        if (scan.incomplete) {
            const auto result = store_.note_incomplete_scan(scan.root, scan.started_at_us);
            if (!result) {
                write_failed(result.error(), std::nullopt);
            } else {
                write_succeeded();
            }
        }
        scans_.pop_front();
    }

    void scan_step() {
        auto &scan = scans_.front();
        if (scan.started_at_us == 0) {
            scan.started_at_us = g_get_real_time();
            scan.incomplete =
                open_scan_directory(scan, AT_FDCWD, scan.root.c_str(), scan.root) != 0;
        }
        if (scan.stack.empty() || scan.files_left == 0 || scan.bytes_left == 0) {
            finish_scan();
            return;
        }
        const auto &directory = scan.stack.back();
        errno = 0;
        const auto *entry = readdir(directory.stream.get());
        if (entry == nullptr) {
            scan.incomplete |= scan_error(errno);
            scan.stack.pop_back();
            return;
        }
        const std::string_view name(entry->d_name);
        if (name == "." || name == "..") {
            return;
        }
        const int parent = dirfd(directory.stream.get());
        struct stat info {};
        if (fstatat(parent, entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
            scan.incomplete |= scan_error(errno);
            return;
        }
        if (S_ISDIR(info.st_mode)) {
            const auto path = core::path_join(directory.path, entry->d_name);
            if (scan.recursive && !internal::excluded_tree(path, options_.data_dir)) {
                if (scan.stack.size() > max_scan_depth) {
                    scan.incomplete = true;
                } else {
                    scan.incomplete |=
                        scan_error(open_scan_directory(scan, parent, entry->d_name, path));
                }
            }
            return;
        }
        const auto per_file =
            std::min({options_.limits.baseline_max_file_bytes, options_.limits.max_file_bytes,
                      internal::max_content_bytes});
        if (!S_ISREG(info.st_mode) || static_cast<std::uint64_t>(info.st_size) > per_file) {
            return;
        }
        const auto path = core::path_join(directory.path, entry->d_name);
        if (is_excluded(path, options_.data_dir)) {
            return;
        }
        if (static_cast<std::uint64_t>(info.st_size) > scan.bytes_left) {
            finish_scan();
            return;
        }
        auto result =
            store_.capture(path, Origin::BASELINE, {}, false,
                           internal::CaptureSource{parent, entry->d_name, scan.bytes_left});
        if (result) {
            const auto &stamp = result.value().stamp;
            if (stamp) {
                --scan.files_left;
                scan.bytes_left -= stamp->size;
            }
        }
        finish_capture(std::move(result));
    }

    void finish_capture(core::Result<internal::Capture> result) {
        if (!result) {
            write_failed(result.error(), std::nullopt);
            return;
        }
        auto &version = result.value().version;
        if (version) {
            emit_version(std::move(*version));
        }
        write_succeeded();
    }

    void emit_version(Version version) {
        post(
            [version = std::move(version)](Impl &main) { deliver(main.version_signal_, version); });
    }

    core::Status ensure_recovery() {
        if (disabled_) {
            return *disabled_;
        }
        if (recovered_) {
            return {};
        }
        auto result = store_.recover([this] { service_recovery_query(); });
        recovered_ =
            result.ok() || (store_.over_limit() && result.error().code == ErrorCode::NO_SPACE);
        if (!result) {
            write_failed(result.error(), std::nullopt);
        }
        return recovered_ ? core::Status{} : result;
    }

    void service_recovery_query() {
        Work work;
        {
            const std::lock_guard<std::mutex> lock(command_mutex_);
            auto *read =
                stopping_ || commands_.empty() ? nullptr : std::get_if<Read>(&commands_.front());
            if (!read) {
                return;
            }
            work = std::move(read->work);
            commands_.pop_front();
        }
        work(store_);
    }

    internal::SnapshotStep snapshot_step() {
        return [this](bool service_queue) {
            std::deque<Command> ready;
            if (service_queue) {
                const std::lock_guard<std::mutex> lock(command_mutex_);
                while (!stopping_ && !commands_.empty() &&
                       !std::holds_alternative<Work>(commands_.front())) {
                    ready.push_back(std::move(commands_.front()));
                    commands_.pop_front();
                }
            }
            for (auto &command : ready) {
                if (auto *batch = std::get_if<Batch>(&command)) {
                    run_batch(*batch);
                    const std::lock_guard<std::mutex> lock(command_mutex_);
                    pending_ -= batch->events.size();
                } else if (!stopping_) {
                    std::get<Read>(command).work(store_);
                }
            }
            return !stopping_ && !disabled_;
        };
    }

    void run_batch(const Batch &batch) {
        if (!ensure_recovery()) {
            if (!disabled_) {
                defer_drop(batch.drop ? *batch.drop : lost_now());
            }
            return;
        }
        auto drops = deferred_drops_;
        if (batch.drop) {
            drops.push_back(*batch.drop);
        }
        const auto result = store_.record(batch.events, drops);
        if (!result) {
            write_failed(result.error(), batch.drop ? *batch.drop : lost_now());
            return;
        }
        deferred_drops_.clear();
        for (const auto &event : batch.events) {
            if (event) {
                schedule_event(*event);
            }
        }
        write_succeeded();
    }

    void finish_batches(std::deque<Command> &commands) {
        if (!ensure_recovery()) {
            return;
        }
        std::vector<core::EventPtr> events;
        auto drops = std::move(deferred_drops_);
        for (auto &command : commands) {
            if (auto *batch = std::get_if<Batch>(&command)) {
                if (batch->drop) {
                    drops.push_back(*batch->drop);
                } else {
                    events.insert(events.end(), std::make_move_iterator(batch->events.begin()),
                                  std::make_move_iterator(batch->events.end()));
                }
            }
        }
        if (!events.empty() || !drops.empty()) {
            const auto result = store_.record(events, drops);
            if (!result) {
                g_message("History could not commit pending events: %s",
                          result.error().message.c_str());
            }
        }
    }

    static Backlog lost_now() {
        const auto now = g_get_real_time();
        return {now, now};
    }

    void defer_drop(const Backlog &drop) {
        if (deferred_drops_.empty()) {
            deferred_drops_.push_back(drop);
        } else {
            deferred_drops_.front().first = std::min(deferred_drops_.front().first, drop.first);
            deferred_drops_.front().last = std::max(deferred_drops_.front().last, drop.last);
        }
    }

    void mark_disabled(const core::Error &error) {
        if (!disabled_) {
            disabled_ = error;
            set_state(State::DISABLED, error);
        }
    }

    void write_failed(const core::Error &error, std::optional<Backlog> drop) {
        if (store_.corrupt()) {
            mark_disabled(error);
            return;
        }
        if (drop) {
            defer_drop(*drop);
        }
        set_state(State::DEGRADED, error);
    }

    void write_succeeded() {
        if (store_.over_limit()) {
            if (worker_state_ == State::READY) {
                set_state(State::DEGRADED,
                          core::make_error(ErrorCode::NO_SPACE,
                                           "Latest history versions exceed the store limit"));
            }
        } else if (worker_state_ == State::DEGRADED) {
            set_state(State::READY, std::nullopt);
        }
    }

    void set_state(State state, std::optional<core::Error> error) {
        worker_state_ = state;
        post([state, error = std::move(error)](Impl &main) {
            main.state_ = state;
            deliver(main.state_signal_, state, error);
        });
    }

    void post(Delivery delivery) {
        bool notify = false;
        {
            const std::lock_guard<std::mutex> lock(delivery_mutex_);
            notify = deliveries_.empty();
            deliveries_.push_back(std::move(delivery));
        }
        if (notify) {
            dispatcher_->emit();
        }
    }

    void dispatch() {
        std::deque<Delivery> deliveries;
        {
            const std::lock_guard<std::mutex> lock(delivery_mutex_);
            deliveries.swap(deliveries_);
        }
        dispatching_ = true;
        for (auto &delivery : deliveries) {
            if (stopping_) {
                break;
            }
            delivery(*this);
        }
        dispatching_ = false;
    }

    const std::size_t capacity_;
    const Options options_;
    Store store_;
    std::mutex command_mutex_;
    std::condition_variable wake_;
    std::deque<Command> commands_;
    std::size_t pending_ = 0;
    std::deque<Scan> scans_;
    std::function<int(const std::string &)> before_scan_open_;
    std::function<void(const std::string &)> after_scan_open_;
    Deadlines deadlines_;
    std::unordered_map<std::string, Deadlines::iterator> captures_;

    std::mutex delivery_mutex_;
    std::deque<Delivery> deliveries_;
    std::unique_ptr<Glib::Dispatcher> dispatcher_;
    sigc::connection connection_;
    std::uint64_t request_id_ = 0;
    std::unordered_map<std::uint64_t, Slot> slots_;

    std::optional<core::Error> disabled_;
    std::vector<Backlog> deferred_drops_;
    std::thread worker_;

    State state_ = State::READY;
    State worker_state_ = State::READY;
    std::atomic<bool> stopping_{false};
    bool dispatching_ = false;
    bool recovered_ = false;
};

History::History(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
History::~History() { shutdown(); }

core::Result<std::unique_ptr<History>> History::open(Options options) {
    try {
        if (options.data_dir.empty()) {
            options.data_dir = Glib::get_user_data_dir() + "/filescope";
        }
        const auto valid = core::validate_absolute(options.data_dir);
        if (!valid) {
            return valid.error();
        }
        options.data_dir = core::canonicalize(options.data_dir);
        if (options.data_dir == "/") {
            return core::make_error(ErrorCode::INVALID_PATH, "Invalid history directory");
        }
        auto history = std::make_unique<History>(std::make_unique<Impl>(std::move(options)));
        const auto status = history->impl_->start();
        if (!status) {
            return status.error();
        }
        return history;
    } catch (const Glib::Error &error) {
        return core::error_from_glib(error);
    } catch (const std::exception &error) {
        return core::make_error(ErrorCode::IO, error.what());
    }
}

void History::shutdown() { impl_->shutdown(); }
State History::state() const { return impl_->state(); }
void History::record_events(const std::vector<core::EventPtr> &events) { impl_->record(events); }
void History::scan_root(const std::string &root, bool recursive) {
    impl_->scan_root(root, recursive);
}
void History::note_pause(bool paused) { impl_->note_pause(paused); }

void History::load_history_async(const std::string &path, HistorySlot done) {
    impl_->request(std::move(done), [path](Store &store) { return store.load(path); });
}
void History::list_deleted_async(const std::string &dir, DeletedSlot done) {
    impl_->request(std::move(done), [dir](Store &store) { return store.deleted(dir); });
}
void History::read_content_async(VersionId id, ContentSlot done) {
    impl_->request(std::move(done), [id](Store &store) { return store.content(id); });
}
void History::restore_async(VersionId id, fs::Confirmation confirmation, RestoreSlot done) {
    impl_->restore(id, confirmation, std::move(done));
}
void History::recover_async(VersionId id, RestoreSlot done) {
    impl_->request(std::move(done), [id](Store &store) { return store.recover_file(id); });
}

void History::load_timeline_async(TimelineQuery query, TimelineSlot done) {
    impl_->request(std::move(done),
                   [query = std::move(query)](Store &store) { return store.timeline(query); });
}
void History::create_checkpoint_async(const std::string &root, const Glib::ustring &label,
                                      CheckpointSlot done) {
    impl_->create_checkpoint(root, label, std::move(done));
}
void History::list_checkpoints_async(const std::string &root, CheckpointListSlot done) {
    impl_->request(std::move(done), [root](Store &store) { return store.checkpoints(root); });
}
void History::delete_checkpoint_async(CheckpointId id, DoneSlot done) {
    impl_->request(
        std::move(done), [id](Store &store) { return store.delete_checkpoint(id); }, true);
}
void History::restore_to_async(VersionId id, const std::string &target,
                               fs::Confirmation confirmation, RestoreSlot done) {
    impl_->restore(id, confirmation, std::move(done), target);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): matches the public snapshot API.
void History::create_dir_snapshot_async(const std::string &root, const Glib::ustring &label,
                                        DirSnapshotSlot done) {
    impl_->create_snapshot(root, label, std::move(done));
}

void History::list_dir_snapshots_async(const std::string &root, DirSnapshotListSlot done) {
    impl_->request(std::move(done), [root](Store &store) { return store.snapshots(root); });
}

void History::delete_dir_snapshot_async(DirSnapshotId id, DoneSlot done) {
    impl_->delete_snapshot(id, std::move(done));
}

void History::plan_dir_restore_async(DirSnapshotId id, bool trash_extra, DirRestorePlanSlot done) {
    impl_->plan_snapshot(id, trash_extra, std::move(done));
}

void History::restore_dir_async(DirSnapshotId id, bool trash_extra, fs::Confirmation confirmation,
                                DirRestoreSlot done) {
    impl_->restore_snapshot(id, trash_extra, confirmation, std::move(done));
}

sigc::signal<void(const Version &)> &History::signal_version_added() {
    return impl_->version_signal_;
}
sigc::signal<void(State, const std::optional<core::Error> &)> &History::signal_state() {
    return impl_->state_signal_;
}

struct TestAccess {
    static History::Impl &get(History &history) { return *history.impl_; }
};

namespace testing {

void set_fault(History &history, FaultPoint point) { TestAccess::get(history).set_fault(point); }
void set_scan_hooks(History &history, std::function<int(const std::string &)> before_open,
                    std::function<void(const std::string &)> after_open) {
    TestAccess::get(history).set_scan_hooks(std::move(before_open), std::move(after_open));
}
void flush(History &history) { TestAccess::get(history).flush(); }
void capture(History &history, const std::string &path, Origin origin,
             std::function<void()> after_copy) {
    TestAccess::get(history).capture(path, origin, std::move(after_copy));
}
std::size_t pending_events(History &history) { return TestAccess::get(history).pending(); }

} // namespace testing
} // namespace filescope::his
