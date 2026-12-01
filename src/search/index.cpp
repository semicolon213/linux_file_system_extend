#include "search/search.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include <variant>

#include <fcntl.h>
#include <glib.h>
#include <glibmm/dispatcher.h>
#include <glibmm/exceptionhandler.h>
#include <glibmm/miscutils.h>
#include <unistd.h>

#include "core/path.hpp"
#include "search/index_store_internal.hpp"
#include "search/search_internal.hpp"

namespace filescope::search {
namespace {

using Clock = std::chrono::steady_clock;
using core::ErrorCode;
using core::EventKind;
using internal::Body;
using internal::IndexStore;
using internal::open_directory;

constexpr std::size_t kBatch = 500;
constexpr std::size_t kPendingLimit = 100000;
constexpr auto kSignalInterval = std::chrono::milliseconds(500);
std::atomic<std::size_t> body_reads{0};

std::string_view basename(std::string_view path) { return path.substr(path.find_last_of('/') + 1); }

bool hidden_path(std::string_view path) {
    return (!path.empty() && path.front() == '.') || path.find("/.") != path.npos;
}

bool excluded(const std::string &path, const std::string &data_dir) {
    static const auto trash =
        core::canonicalize(core::path_join(Glib::get_user_data_dir(), "Trash"));
    if ((!data_dir.empty() && core::is_ancestor(data_dir, path)) ||
        core::is_ancestor(trash, path)) {
        return true;
    }
    // shortcut: DB §8 is duplicated in his, move it to core if a third module needs it.
    constexpr std::array<std::string_view, 12> components{
        ".ssh", ".gnupg", ".password-store", ".pki",        "keyrings", ".git",
        ".hg",  ".svn",   "node_modules",    "__pycache__", ".cache",   ".venv"};
    for (std::string_view rest(path); !rest.empty();) {
        const auto slash = rest.find('/');
        const auto part = rest.substr(0, slash);
        if (std::find(components.begin(), components.end(), part) != components.end()) {
            return true;
        }
        if (slash == rest.npos) {
            break;
        }
        rest.remove_prefix(slash + 1);
    }
    const auto name = basename(path);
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

core::UniqueFd open_below(core::UniqueFd fd, std::string_view relative,
                          std::optional<dev_t> device) {
    while (fd && !relative.empty()) {
        const auto slash = relative.find('/');
        fd = open_directory(fd.get(), std::string(relative.substr(0, slash)).c_str());
        struct stat status {};
        if (fd && device && (fstat(fd.get(), &status) != 0 || status.st_dev != *device)) {
            errno = EXDEV;
            return {};
        }
        if (slash == relative.npos) {
            break;
        }
        relative.remove_prefix(slash + 1);
    }
    return fd;
}

core::UniqueFd open_root(const std::string &path) {
    return open_below(open_directory(AT_FDCWD, "/"), std::string_view(path).substr(1),
                      std::nullopt);
}

std::string_view relative_path(const std::string &root, const std::string &path) {
    return std::string_view(path).substr(root == "/" ? 1 : root.size() + 1);
}

bool stat_at(int parent, const char *name, struct stat &status) {
    int rc = 0;
    do {
        rc = fstatat(parent, name, &status, AT_SYMLINK_NOFOLLOW);
    } while (rc != 0 && errno == EINTR);
    return rc == 0;
}

Body read_body(int parent, const core::Entry &entry, std::string &text,
               const std::atomic<bool> &stop) {
    int opened = -1;
    do {
        opened = openat(parent, entry.name.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    } while (opened < 0 && errno == EINTR);
    const core::UniqueFd fd(opened);
    struct stat info {};
    if (!fd || fstat(fd.get(), &info) != 0 || !S_ISREG(info.st_mode) ||
        static_cast<std::uint64_t>(info.st_ino) != entry.ino ||
        static_cast<std::uint64_t>(info.st_dev) != entry.dev ||
        static_cast<std::uint64_t>(info.st_size) != entry.size ||
        internal::mtime_ns(info.st_mtim) != entry.mtime_ns) {
        return Body::UNREADABLE;
    }
    body_reads.fetch_add(1, std::memory_order_relaxed);
    text.resize(static_cast<std::size_t>(entry.size));
    std::size_t offset = 0;
    while (offset < text.size() && !stop.load(std::memory_order_relaxed)) {
        const auto count = read(fd.get(), text.data() + offset, text.size() - offset);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return Body::UNREADABLE;
        }
        offset += static_cast<std::size_t>(count);
    }
    struct stat after {};
    if (offset != text.size() || fstat(fd.get(), &after) != 0 || after.st_size != info.st_size ||
        after.st_mtim.tv_sec != info.st_mtim.tv_sec ||
        after.st_mtim.tv_nsec != info.st_mtim.tv_nsec) {
        return Body::UNREADABLE;
    }
    return g_utf8_validate_len(text.data(), text.size(), nullptr) ? Body::TEXT : Body::NOT_TEXT;
}

template <typename T, typename Action> core::Result<T> attempt(Action action) {
    try {
        return action();
    } catch (const internal::SqlError &error) {
        return error.error();
    } catch (const core::Error &error) {
        return error;
    } catch (const Glib::Error &error) {
        return core::error_from_glib(error);
    } catch (const std::exception &error) {
        return core::make_error(ErrorCode::IO, error.what());
    }
}

struct Directory {
    std::string path;
    std::shared_ptr<DIR> stream;
};

struct Candidate {
    std::string path;
    core::Entry entry;
    std::shared_ptr<DIR> parent;
};

struct ScanRequest {
    std::string root;
    std::string path;
    bool full;
};

struct Scan {
    explicit Scan(ScanRequest input) : request(std::move(input)) {}

    ScanRequest request;
    dev_t device = 0;
    std::vector<Directory> stack;
    std::optional<Candidate> first;
    std::optional<std::string> verify_after;
    bool pruning = false;
    bool limited = false;
};

struct Pending {
    std::string root;
    Clock::time_point due;
    bool remove;
    bool subtree;
};

// Shared through the delivery lock so a stalled main loop keeps only the latest state.
struct RootUpdate {
    std::optional<IndexedRoot> queued;
    Clock::time_point signal_after{};
};

struct Root {
    std::int64_t id;
    IndexedRoot info;
    bool limited;
    bool stale = true;
    bool overflow = false;
    bool scan_needed = true;
    bool scanning = false;
    std::uint64_t pending = 0;
    bool dirty = true;
    std::shared_ptr<RootUpdate> update = std::make_shared<RootUpdate>();
};

} // namespace

bool is_index_excluded(const std::string &path, const std::string &data_dir) {
    return excluded(core::canonicalize(path), data_dir.empty() ? "" : core::canonicalize(data_dir));
}

namespace testing {

std::size_t index_body_reads() noexcept { return body_reads.load(std::memory_order_relaxed); }

} // namespace testing

class Index::Impl {
    using Work = std::function<void()>;
    using Delivery = std::function<void(Impl &)>;
    using Slot = std::variant<IndexDoneSlot, IndexSlot>;

  public:
    explicit Impl(IndexOptions options)
        : options_(std::move(options)), store_(options_.data_dir),
          dispatcher_(std::make_unique<Glib::Dispatcher>()) {
        connection_ = dispatcher_->connect(sigc::mem_fun(*this, &Impl::dispatch));
    }

    core::Status start() {
        std::promise<core::Result<std::vector<IndexedRoot>>> open;
        auto ready = open.get_future();
        worker_ = std::thread([this, open = std::move(open)]() mutable { run(open); });
        auto result = ready.get();
        if (!result) {
            return result.error();
        }
        for (auto &root : result.value()) {
            auto path = root.path;
            visible_.emplace(std::move(path), std::move(root));
        }
        return {};
    }

    void shutdown() {
        {
            const std::lock_guard<std::mutex> lock(commands_mutex_);
            if (stopping_.exchange(true)) {
                return;
            }
        }
        wake_.notify_one();
        if (worker_.joinable()) {
            worker_.join();
        }
        connection_.disconnect();
        if (!dispatching_) {
            dispatcher_.reset();
        }
        commands_.clear();
        deliveries_.clear();
        slots_.clear();
    }

    std::vector<IndexedRoot> roots() const {
        std::vector<IndexedRoot> result;
        result.reserve(visible_.size());
        for (const auto &[path, info] : visible_) {
            result.push_back(info);
        }
        return result;
    }

    void add(std::string path, IndexDoneSlot done) {
        request<void>(std::move(done), [this, path = std::move(path)]() -> core::Status {
            if (const auto valid = core::validate_absolute(path); !valid) {
                return valid.error();
            }
            const auto normalized = core::canonicalize(path);
            if (roots_.count(normalized) != 0) {
                return {};
            }
            for (const auto &[other, root] : roots_) {
                if (core::is_ancestor(other, normalized) || core::is_ancestor(normalized, other)) {
                    return core::make_error(ErrorCode::EXISTS, "Index roots overlap");
                }
            }
            if (excluded(normalized, options_.data_dir)) {
                return core::make_error(ErrorCode::FAILED, "Index root is excluded");
            }
            if (!open_root(normalized)) {
                return core::error_from_errno(errno, "open index root", normalized);
            }
            std::int64_t id = 0;
            store_.transaction([&] { id = store_.add_root(normalized); });
            auto &root = roots_.emplace(normalized, Root{id, {normalized}, false}).first->second;
            schedule(root);
            return {};
        });
    }

    void remove(std::string path, IndexDoneSlot done) {
        request<void>(std::move(done), [this, path = std::move(path)]() -> core::Status {
            if (const auto valid = core::validate_absolute(path); !valid) {
                return valid.error();
            }
            const auto normalized = core::canonicalize(path);
            auto root = roots_.find(normalized);
            if (root == roots_.end()) {
                return core::make_error(ErrorCode::NOT_FOUND, "Index root does not exist");
            }
            store_.transaction([&] { store_.remove_root(root->second.id); });
            cancel_scans(root->second);
            clear_pending(root->second);
            roots_.erase(root);
            post([normalized](Impl &main) { main.visible_.erase(normalized); });
            return {};
        });
    }

    void watch(std::string path, bool enabled) {
        enqueue([this, path = std::move(path), enabled] {
            if (!core::validate_absolute(path)) {
                return;
            }
            const auto normalized = core::canonicalize(path);
            if (enabled) {
                watched_.insert(normalized);
            } else {
                watched_.erase(normalized);
            }
            for (auto &[index_path, root] : roots_) {
                if (!core::is_ancestor(normalized, index_path)) {
                    continue;
                }
                if (!watched(index_path)) {
                    make_stale(root);
                } else if (enabled && !root.overflow && root.scan_needed && !root.scanning) {
                    schedule(root);
                }
            }
        });
    }

    void events(const std::vector<core::EventPtr> &events) {
        enqueue([this, events] {
            for (const auto &event : events) {
                if (event) {
                    apply(*event);
                }
            }
        });
    }

    void query(IndexQuery query, IndexSlot done) {
        request<IndexResult>(
            std::move(done),
            [this, query = std::move(query)]() mutable -> core::Result<IndexResult> {
                if (!core::validate_absolute(query.root) ||
                    (!query.content.empty() &&
                     (!g_utf8_validate_len(query.content.data(), query.content.bytes(), nullptr) ||
                      query.content.size() < 3))) {
                    return core::make_error(ErrorCode::FAILED, "Invalid index query");
                }
                query.root = core::canonicalize(query.root);
                const auto *root = covering(query.root);
                if (root == nullptr) {
                    return core::make_error(ErrorCode::FAILED, "Query is outside the index");
                }
                struct stat info {};
                const auto fd = open_root(root->info.path);
                const auto device = fd && fstat(fd.get(), &info) == 0 ? info.st_dev : dev_t{0};
                const bool hidden_scope = query.root != root->info.path &&
                                          hidden_path(relative_path(root->info.path, query.root));
                auto result = store_.query(root->id, query, device, hidden_scope, stopping_);
                result.pending = pending_count(*root);
                result.stale = state(*root) != RootIndexState::READY;
                return result;
            });
    }

    sigc::signal<void(const IndexedRoot &)> changed;

  private:
    template <typename T, typename Action>
    void request(sigc::slot<void(core::Result<T>)> done, Action action) {
        if (stopping_) {
            return;
        }
        const auto id = ++request_id_;
        slots_.emplace(id, std::move(done));
        enqueue([this, id, action = std::move(action)]() mutable {
            auto result = attempt<T>(std::move(action));
            post([id, result = std::move(result)](Impl &main) mutable {
                auto slot = main.slots_.extract(id);
                auto &done = std::get<sigc::slot<void(core::Result<T>)>>(slot.mapped());
                if (done) {
                    done(std::move(result));
                }
            });
        });
    }

    void enqueue(Work work) {
        {
            const std::lock_guard<std::mutex> lock(commands_mutex_);
            if (stopping_) {
                return;
            }
            commands_.push_back(std::move(work));
        }
        wake_.notify_one();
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
            try {
                delivery(*this);
            } catch (...) {
                Glib::exception_handlers_invoke();
            }
        }
        dispatching_ = false;
    }

    void run(std::promise<core::Result<std::vector<IndexedRoot>>> &open) {
        auto outcome = attempt<std::vector<IndexedRoot>>([this] {
            store_.open(options_.data_dir);
            std::vector<IndexedRoot> result;
            for (auto &stored : store_.roots()) {
                result.push_back(stored.info);
                auto path = stored.info.path;
                roots_.emplace(std::move(path),
                               Root{stored.id, std::move(stored.info), stored.limited});
            }
            return result;
        });
        const bool opened = outcome.ok();
        open.set_value(std::move(outcome));
        if (opened) {
            work_loop();
        }
        scan_.reset();
        store_.close();
    }

    void work_loop() {
        while (!stopping_) {
            const auto wake_at = publish_roots();
            Work command;
            {
                const std::lock_guard<std::mutex> lock(commands_mutex_);
                if (!commands_.empty()) {
                    command = std::move(commands_.front());
                    commands_.pop_front();
                }
            }
            if (command) {
                command();
            }
            if (stopping_) {
                break;
            }
            if (scan_ || !scans_.empty()) {
                advance_scan();
                continue;
            }
            if (command) {
                continue;
            }
            if (!deadlines_.empty() && deadlines_.begin()->first <= Clock::now()) {
                apply_due();
                continue;
            }
            const auto next =
                deadlines_.empty() ? wake_at : std::min(wake_at, deadlines_.begin()->first);
            std::unique_lock<std::mutex> lock(commands_mutex_);
            wake_.wait_until(lock, next, [this] { return stopping_ || !commands_.empty(); });
        }
        // The database is a cache. An interrupted scan or debounce is repaired on the next watch.
    }

    static RootIndexState state(const Root &root) {
        if (root.overflow || (root.stale && !root.scanning)) {
            return RootIndexState::STALE;
        }
        if (root.scanning) {
            return RootIndexState::SCANNING;
        }
        return root.limited ? RootIndexState::LIMITED : RootIndexState::READY;
    }

    static std::uint64_t pending_count(const Root &root) { return root.pending + root.scanning; }

    Clock::time_point publish_roots() {
        const auto now = Clock::now();
        auto next = Clock::time_point::max();
        for (auto &[path, root] : roots_) {
            if (!root.dirty) {
                continue;
            }
            root.info.state = state(root);
            root.info.pending = pending_count(root);
            const auto &update = root.update;
            {
                const std::lock_guard<std::mutex> lock(delivery_mutex_);
                if (update->queued) {
                    update->queued = root.info;
                    root.dirty = false;
                    continue;
                }
                if (update->signal_after > now) {
                    next = std::min(next, update->signal_after);
                    continue;
                }
                update->queued = root.info;
            }
            root.dirty = false;
            post([update](Impl &main) {
                std::optional<IndexedRoot> info;
                {
                    const std::lock_guard<std::mutex> lock(main.delivery_mutex_);
                    info.swap(update->queued);
                    update->signal_after = Clock::now() + kSignalInterval;
                }
                if (info) {
                    main.visible_.insert_or_assign(info->path, *info);
                    main.changed.emit(*info);
                }
            });
        }
        return next;
    }

    Root *covering(const std::string &path) {
        for (auto &[index_path, root] : roots_) {
            if (core::is_ancestor(index_path, path)) {
                return &root;
            }
        }
        return nullptr;
    }

    bool watched(const std::string &path) const {
        return std::any_of(watched_.begin(), watched_.end(), [&](const auto &watch_path) {
            return core::is_ancestor(watch_path, path);
        });
    }

    void schedule(Root &root) {
        cancel_scans(root);
        root.scanning = true;
        root.scan_needed = false;
        root.dirty = true;
        scans_.push_back({root.info.path, root.info.path, true});
    }

    void cancel_scans(Root &root) {
        if (scan_ && scan_->request.root == root.info.path) {
            root.pending -= !scan_->request.full;
            scan_.reset();
        }
        scans_.erase(std::remove_if(scans_.begin(), scans_.end(),
                                    [&](const auto &request) {
                                        if (request.root != root.info.path) {
                                            return false;
                                        }
                                        root.pending -= !request.full;
                                        return true;
                                    }),
                     scans_.end());
    }

    void make_stale(Root &root) {
        root.stale = true;
        root.scan_needed = true;
        root.scanning = false;
        root.dirty = true;
    }

    void apply(const core::Event &event) {
        if (event.kind == EventKind::OVERFLOW || event.kind == EventKind::RESYNC_DONE) {
            for (auto &[path, root] : roots_) {
                if (!event.path.empty() && !core::is_ancestor(event.path, path)) {
                    continue;
                }
                if (event.kind == EventKind::OVERFLOW) {
                    if (!watched(path)) {
                        continue;
                    }
                    root.overflow = true;
                    make_stale(root);
                    cancel_scans(root);
                    clear_pending(root);
                } else if (root.overflow) {
                    root.overflow = false;
                    if (watched(path)) {
                        schedule(root);
                    }
                }
            }
            return;
        }
        switch (event.kind) {
        case EventKind::RENAME:
        case EventKind::MOVE:
            queue_path(event.old_path, true, event.is_dir);
            queue_path(event.path, false, event.is_dir);
            break;
        case EventKind::DELETE:
        case EventKind::MOVED_OUT:
            queue_path(event.path, true, event.is_dir);
            break;
        case EventKind::CREATE:
        case EventKind::MOVED_IN:
        case EventKind::CLOSE_WRITE:
            queue_path(event.path, false, event.is_dir);
            break;
        case EventKind::ATTRIB:
            if (!event.is_dir) {
                queue_path(event.path, false, false);
            }
            break;
        case EventKind::DELETE_SELF:
        case EventKind::MOVE_SELF:
        case EventKind::UNMOUNT:
            if (auto *root = covering(event.path); root && root->info.path == event.path) {
                make_stale(*root);
            }
            break;
        default:
            break;
        }
    }

    void clear_pending(Root &root) {
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (it->second.root == root.info.path) {
                deadlines_.erase({it->second.due, it->first});
                it = pending_.erase(it);
                --root.pending;
            } else {
                ++it;
            }
        }
        root.dirty = true;
    }

    void queue_path(const std::string &raw_path, bool remove, bool subtree) {
        if (!core::validate_absolute(raw_path)) {
            return;
        }
        auto path = core::canonicalize(raw_path);
        auto *root = covering(path);
        if (root == nullptr || path == root->info.path || excluded(path, options_.data_dir)) {
            return;
        }
        for (auto slash = path.find_last_of('/'); slash > root->info.path.size();
             slash = path.rfind('/', slash - 1)) {
            if (excluded(path.substr(0, slash), options_.data_dir)) {
                return;
            }
        }
        const auto found = pending_.find(path);
        if (found != pending_.end()) {
            deadlines_.erase({found->second.due, path});
            subtree = subtree || found->second.subtree;
        } else {
            if (pending_.size() >= kPendingLimit) {
                make_stale(*root);
                clear_pending(*root);
                if (watched(root->info.path) && !root->overflow) {
                    schedule(*root);
                }
                return;
            }
            ++root->pending;
        }
        const auto due = Clock::now() + std::chrono::milliseconds(options_.limits.sync_delay_ms);
        pending_.insert_or_assign(path, Pending{root->info.path, due, remove, subtree});
        deadlines_.emplace(due, std::move(path));
        root->dirty = true;
    }

    void apply_due() {
        const auto now = Clock::now();
        std::map<std::string, std::vector<std::pair<std::string, Pending>>> batches;
        std::size_t count = 0;
        while (!deadlines_.empty() && deadlines_.begin()->first <= now && count < kBatch) {
            auto deadline = deadlines_.extract(deadlines_.begin());
            auto item = pending_.extract(deadline.value().second);
            auto &batch = batches[item.mapped().root];
            batch.emplace_back(std::move(item.key()), std::move(item.mapped()));
            ++count;
        }
        for (const auto &[path, events] : batches) {
            auto &root = roots_.at(path);
            update_paths(root, events);
            root.pending -= events.size();
            root.dirty = true;
        }
    }

    void update_paths(Root &root, const std::vector<std::pair<std::string, Pending>> &events) {
        std::vector<ScanRequest> subtrees;
        bool limited = root.limited;
        const auto before = store_.docs;
        const auto result = attempt<void>([&]() -> core::Status {
            store_.transaction([&] {
                subtrees.clear();
                limited = root.limited;
                for (const auto &[path, event] : events) {
                    if (event.remove) {
                        store_.erase(root.id, path, event.subtree);
                        continue;
                    }
                    const auto root_fd = open_root(root.info.path);
                    struct stat info {};
                    if (!root_fd || fstat(root_fd.get(), &info) != 0) {
                        throw core::error_from_errno(errno, "open index root", root.info.path);
                    }
                    auto candidate = find_candidate(root, path, info.st_dev);
                    if (!candidate) {
                        store_.erase(root.id, path, event.subtree);
                    } else if (candidate->entry.type == core::FileType::DIRECTORY &&
                               !candidate->entry.is_mount_point) {
                        subtrees.push_back({root.info.path, path, false});
                    } else {
                        if (event.subtree) {
                            store_.erase(root.id, path, true);
                        }
                        limited = !index_candidate(root, *candidate, false) || limited;
                    }
                }
                limited = limited || store_.body_limited(root.id);
                if (limited != root.limited) {
                    store_.update_root(root.id, limited, root.info.last_scan_us);
                }
            });
            return {};
        });
        if (!result) {
            make_stale(root);
            return;
        }
        root.info.docs = root.info.docs + store_.docs - before;
        root.limited = limited;
        for (auto &scan : subtrees) {
            scans_.push_back(std::move(scan));
            ++root.pending;
        }
    }

    static std::optional<Candidate> find_candidate(const Root &root, const std::string &path,
                                                   dev_t device) {
        const auto relative = relative_path(root.info.path, path);
        const auto slash = relative.find_last_of('/');
        auto fd = open_root(root.info.path);
        if (slash != relative.npos) {
            fd = open_below(std::move(fd), relative.substr(0, slash), device);
        }
        const std::string name(basename(relative));
        struct stat info {};
        if (!fd || !stat_at(fd.get(), name.c_str(), info)) {
            return std::nullopt;
        }
        auto directory = internal::read_directory(std::move(fd));
        if (!directory) {
            return std::nullopt;
        }
        return Candidate{path, internal::make_entry(name, info, device), std::move(directory)};
    }

    bool index_candidate(const Root &root, const Candidate &candidate, bool mark) {
        const auto &entry = candidate.entry;
        const auto old = store_.find(candidate.path);
        if (old && old->size == entry.size && old->mtime == entry.mtime_ns &&
            old->type == entry.type && old->body != Body::LIMITED &&
            old->body != Body::UNREADABLE) {
            if (mark) {
                store_.mark_seen(old->id);
            }
            return true;
        }
        if (!old && store_.docs >= options_.limits.max_docs) {
            return false;
        }
        if (old) {
            store_.erase_doc(*old);
        }
        auto state = Body::NOT_FILE;
        std::string text;
        if (entry.type == core::FileType::REGULAR && !entry.is_mount_point) {
            if (entry.size > options_.limits.max_body_bytes_per_file) {
                state = Body::TOO_BIG;
            } else if (entry.size > options_.limits.max_total_body_bytes ||
                       store_.body_bytes > options_.limits.max_total_body_bytes - entry.size) {
                state = Body::LIMITED;
            } else {
                state = read_body(dirfd(candidate.parent.get()), entry, text, stopping_);
            }
        }
        const auto id =
            store_.put(root.id, candidate.path, entry,
                       hidden_path(relative_path(root.info.path, candidate.path)), state, text);
        if (mark) {
            store_.mark_seen(id);
        }
        return true;
    }

    void advance_scan() {
        if (!scan_) {
            auto request = std::move(scans_.front());
            scans_.pop_front();
            auto &root = roots_.at(request.root);
            auto &scan = scan_.emplace(std::move(request));
            const auto started = attempt<void>([&]() -> core::Status {
                begin_scan(root, scan);
                return {};
            });
            if (!started) {
                finish_failed_scan(root, scan);
                return;
            }
        }
        auto &scan = *scan_;
        auto &root = roots_.at(scan.request.root);
        const auto before = store_.docs;
        bool done = false;
        const auto step = attempt<void>([&]() -> core::Status {
            done = scan_step(root, scan);
            return {};
        });
        root.info.docs = root.info.docs + store_.docs - before;
        root.dirty = true;
        if (!step) {
            finish_failed_scan(root, scan);
        } else if (done && !stopping_) {
            const auto finished = attempt<void>([&]() -> core::Status {
                finish_scan(root, scan);
                return {};
            });
            if (!finished) {
                finish_failed_scan(root, scan);
            } else {
                scan_.reset();
            }
        }
    }

    void begin_scan(const Root &root, Scan &scan) {
        auto fd = open_root(root.info.path);
        struct stat info {};
        if (!fd || fstat(fd.get(), &info) != 0) {
            throw core::error_from_errno(errno, "open index root", root.info.path);
        }
        store_.clear_seen();
        scan.device = info.st_dev;
        if (scan.request.full) {
            if (root.info.docs != 0 && store_.docs >= options_.limits.max_docs) {
                // Refresh existing paths before an unindexed entry can stop the walk at the cap.
                scan.verify_after.emplace();
            }
            auto directory = internal::read_directory(std::move(fd));
            if (!directory) {
                throw core::error_from_errno(errno, "read index root", root.info.path);
            }
            scan.stack.push_back({root.info.path, std::move(directory)});
        } else {
            scan.first = find_candidate(root, scan.request.path, scan.device);
        }
    }

    void descend(Scan &scan, const Candidate &candidate) {
        const auto &entry = candidate.entry;
        if (entry.type != core::FileType::DIRECTORY || entry.is_mount_point) {
            return;
        }
        auto fd = open_directory(dirfd(candidate.parent.get()), entry.name.c_str());
        struct stat info {};
        if (fd && fstat(fd.get(), &info) == 0 && info.st_dev == scan.device &&
            static_cast<std::uint64_t>(info.st_ino) == entry.ino) {
            if (auto directory = internal::read_directory(std::move(fd))) {
                scan.stack.push_back({candidate.path, std::move(directory)});
            }
        }
    }

    std::vector<Candidate> next_batch(Scan &scan) {
        std::vector<Candidate> batch;
        if (scan.first) {
            descend(scan, *scan.first);
            batch.push_back(std::move(*scan.first));
            scan.first.reset();
        }
        for (std::size_t visited = 0; visited < kBatch && !scan.stack.empty() && !stopping_;
             ++visited) {
            auto &directory = scan.stack.back();
            errno = 0;
            const auto *item = readdir(directory.stream.get());
            if (item == nullptr) {
                if (errno != EINTR) {
                    scan.stack.pop_back();
                }
                continue;
            }
            const std::string name(item->d_name);
            if (name == "." || name == "..") {
                continue;
            }
            auto path = core::path_join(directory.path, name);
            struct stat info {};
            if (excluded(path, options_.data_dir) ||
                !stat_at(dirfd(directory.stream.get()), name.c_str(), info)) {
                continue;
            }
            Candidate candidate{std::move(path), internal::make_entry(name, info, scan.device),
                                directory.stream};
            descend(scan, candidate);
            batch.push_back(std::move(candidate));
        }
        return batch;
    }

    bool scan_step(Root &root, Scan &scan) {
        if (scan.verify_after) {
            const auto paths = store_.existing_paths(root.id, *scan.verify_after);
            store_.transaction([&] {
                for (const auto &path : paths) {
                    if (stopping_) {
                        break;
                    }
                    if (const auto candidate = find_candidate(root, path, scan.device)) {
                        index_candidate(root, *candidate, false);
                    } else {
                        store_.erase(root.id, path, false);
                    }
                }
            });
            if (paths.size() < kBatch) {
                scan.verify_after.reset();
            } else {
                scan.verify_after = paths.back();
            }
            return false;
        }
        if (scan.pruning) {
            bool done = false;
            store_.transaction([&] {
                done = store_.prune_unseen(root.id, scan.request.path, !scan.request.full);
            });
            return done;
        }
        const auto candidates = next_batch(scan);
        if (stopping_) {
            return false;
        }
        store_.transaction([&] {
            scan.limited = false;
            for (const auto &candidate : candidates) {
                if (stopping_) {
                    break;
                }
                if (!index_candidate(root, candidate, true)) {
                    scan.limited = true;
                    break;
                }
            }
        });
        scan.pruning = !scan.limited && scan.stack.empty() && !scan.first;
        return scan.limited;
    }

    void finish_scan(Root &root, const Scan &scan) {
        const bool limited =
            scan.limited || store_.body_limited(root.id) || (!scan.request.full && root.limited);
        const auto last =
            scan.request.full ? std::optional(g_get_real_time()) : root.info.last_scan_us;
        store_.transaction([&] { store_.update_root(root.id, limited, last); });
        root.info.last_scan_us = last;
        root.limited = limited;
        if (scan.request.full) {
            root.scanning = false;
            root.stale = !watched(root.info.path) || root.overflow;
            root.scan_needed = root.stale;
        } else {
            --root.pending;
        }
        root.dirty = true;
    }

    void finish_failed_scan(Root &root, const Scan &scan) {
        if (!scan.request.full) {
            --root.pending;
        }
        scan_.reset();
        make_stale(root);
    }

    const IndexOptions options_;
    IndexStore store_;
    std::map<std::string, Root> roots_;
    std::set<std::string> watched_;
    std::map<std::string, Pending> pending_;
    std::set<std::pair<Clock::time_point, std::string>> deadlines_;
    std::deque<ScanRequest> scans_;
    std::optional<Scan> scan_;

    std::mutex commands_mutex_;
    std::condition_variable wake_;
    std::deque<Work> commands_;
    std::atomic<bool> stopping_{false};
    std::thread worker_;

    std::mutex delivery_mutex_;
    std::deque<Delivery> deliveries_;
    std::unique_ptr<Glib::Dispatcher> dispatcher_;
    sigc::connection connection_;
    bool dispatching_ = false;
    std::map<std::string, IndexedRoot> visible_;
    std::map<std::uint64_t, Slot> slots_;
    std::uint64_t request_id_ = 0;
};

Index::Index(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Index::~Index() { shutdown(); }

core::Result<std::unique_ptr<Index>> Index::open(IndexOptions options) {
    return attempt<std::unique_ptr<Index>>([&]() -> core::Result<std::unique_ptr<Index>> {
        if (options.data_dir.empty()) {
            options.data_dir = Glib::get_user_data_dir() + "/filescope";
        }
        if (const auto valid = core::validate_absolute(options.data_dir); !valid) {
            return valid.error();
        }
        options.data_dir = core::canonicalize(options.data_dir);
        if (options.data_dir == "/") {
            return core::make_error(ErrorCode::INVALID_PATH, "Invalid index data directory");
        }
        auto index = std::unique_ptr<Index>(new Index(std::make_unique<Impl>(std::move(options))));
        const auto status = index->impl_->start();
        if (!status) {
            return status.error();
        }
        return index;
    });
}

void Index::shutdown() { impl_->shutdown(); }
void Index::add_root(const std::string &path, IndexDoneSlot done) {
    impl_->add(path, std::move(done));
}
void Index::remove_root(const std::string &path, IndexDoneSlot done) {
    impl_->remove(path, std::move(done));
}
std::vector<IndexedRoot> Index::roots() const { return impl_->roots(); }
void Index::set_watched(const std::string &watch_root, bool watched) {
    impl_->watch(watch_root, watched);
}
void Index::apply_events(const std::vector<core::EventPtr> &events) { impl_->events(events); }
void Index::query_async(IndexQuery query, IndexSlot done) {
    impl_->query(std::move(query), std::move(done));
}
sigc::signal<void(const IndexedRoot &)> &Index::signal_root_changed() { return impl_->changed; }

} // namespace filescope::search
