#include "trash/trash.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <dirent.h>
#include <exception>
#include <fcntl.h>
#include <limits.h>
#include <limits>
#include <memory>
#include <mutex>
#include <string_view>
#include <sys/stat.h>
#include <type_traits>
#include <unistd.h>
#include <unordered_map>
#include <utility>

#include <gio/gio.h>
#include <glibmm/convert.h>
#include <glibmm/fileutils.h>
#include <glibmm/keyfile.h>
#include <glibmm/miscutils.h>

#include "core/fd.hpp"
#include "core/path.hpp"

namespace filescope::trash {
namespace {

using core::ErrorCode;
using core::Result;
using fs::ConflictPolicy;
using ListResult = Result<std::vector<Item>>;
constexpr std::string_view kInfoSuffix = ".trashinfo";
constexpr std::uint64_t kMinBytes = 1ULL << 20;
constexpr std::uint64_t kMaxBytes = 16ULL << 40;
constexpr std::uint32_t kMaxDays = 3650;
constexpr std::uint64_t kDayUs = 86400ULL * G_USEC_PER_SEC;
std::mutex settings_mutex;

bool valid_age(std::uint64_t days) { return days >= 1 && days <= kMaxDays; }
bool valid_size(std::uint64_t bytes) { return bytes >= kMinBytes && bytes <= kMaxBytes; }
bool valid_policy(const Policy &policy) {
    return valid_age(policy.max_age_days) && valid_size(policy.max_total_bytes);
}

LoadedSettings read_settings(std::optional<core::Error> *protection_error = nullptr) {
    LoadedSettings loaded;
    Glib::KeyFile file;
    const auto warn_protection = [&](const core::Error &error) {
        loaded.warning = error;
        if (protection_error != nullptr) {
            *protection_error = error;
        }
    };
    try {
        file.load_from_file(settings_path());
    } catch (const Glib::Error &error) {
        if (!error.matches(G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
            warn_protection(core::error_from_glib(error));
        }
        return loaded;
    }

    const auto read_policy = [&](const char *key, const auto &read) {
        try {
            if (file.has_group("policy") && file.has_key("policy", key)) {
                read();
            }
        } catch (const Glib::Error &) {
            loaded.warning =
                core::make_error(ErrorCode::FAILED, std::string("Invalid trash policy: ") + key);
        }
    };
    const auto read_limit = [&](const char *key, auto &target, auto valid) {
        read_policy(key, [&] {
            const auto value = file.get_value("policy", key);
            const auto *end = value.data() + value.size();
            std::uint64_t number = 0;
            const auto parsed = std::from_chars(value.data(), end, number);
            if (parsed.ec == std::errc{} && parsed.ptr == end && valid(number)) {
                target = static_cast<std::decay_t<decltype(target)>>(number);
            } else {
                loaded.warning = core::make_error(ErrorCode::FAILED,
                                                  std::string("Invalid trash policy: ") + key);
            }
        });
    };
    auto &policy = loaded.settings.policy;
    read_policy("auto_cleanup",
                [&] { policy.auto_cleanup = file.get_boolean("policy", "auto_cleanup"); });
    read_policy("size_limit",
                [&] { policy.size_limit = file.get_boolean("policy", "size_limit"); });
    read_limit("max_age_days", policy.max_age_days, valid_age);
    read_limit("max_total_bytes", policy.max_total_bytes, valid_size);

    if (file.has_group("protected")) {
        for (const auto &key : file.get_keys("protected")) {
            const std::unique_ptr<char, decltype(&g_free)> id(
                g_uri_unescape_string(key.c_str(), nullptr), g_free);
            if (!id || !core::validate_name(id.get())) {
                warn_protection(
                    core::make_error(ErrorCode::FAILED, "Invalid trash protection key"));
                continue;
            }
            try {
                loaded.settings.protected_items.push_back(
                    {id.get(), file.get_string("protected", key)});
            } catch (const Glib::Error &error) {
                warn_protection(core::error_from_glib(error));
            }
        }
    }
    return loaded;
}

using Protection = std::unordered_map<std::string, std::string>;

struct Metadata {
    std::string date;
    Result<void> status;
};

Protection protection_keys(Settings settings) {
    Protection keys;
    for (auto &key : settings.protected_items) {
        keys.insert_or_assign(std::move(key.id), std::move(key.deletion_date));
    }
    return keys;
}

bool is_protected(const Protection &keys, const std::string &id, const Metadata &metadata) {
    const auto key = keys.find(id);
    return key != keys.end() && (!metadata.status || key->second == metadata.date);
}

struct DirectoryCloser {
    void operator()(DIR *dir) const noexcept { closedir(dir); }
};

struct TrashDirectories {
    std::string path;
    core::UniqueFd root;
    core::UniqueFd files;
    core::UniqueFd info;
};

core::Error cancelled_error() {
    return core::make_error(ErrorCode::CANCELLED, "operation cancelled");
}

bool cancelled(GCancellable *token) {
    return token != nullptr && g_cancellable_is_cancelled(token);
}

Result<void> open_trash(TrashDirectories &dirs) {
    constexpr int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    dirs.root.reset(open(dirs.path.c_str(), flags));
    if (!dirs.root) {
        if (errno == ENOENT) {
            return {};
        }
        return core::error_from_errno(errno, "open", dirs.path);
    }
    dirs.files.reset(openat(dirs.root.get(), "files", flags));
    if (!dirs.files && errno != ENOENT) {
        return core::error_from_errno(errno, "open", dirs.path + "/files");
    }
    dirs.info.reset(openat(dirs.root.get(), "info", flags));
    if (!dirs.info && errno != ENOENT) {
        return core::error_from_errno(errno, "open", dirs.path + "/info");
    }
    return {};
}

Result<void> read_names(const core::UniqueFd &fd, GCancellable *token,
                        std::vector<std::string> &names) {
    if (!fd) {
        return {};
    }
    // Open a separate directory stream so reading it does not consume the caller's offset.
    core::UniqueFd scan(openat(fd.get(), ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!scan) {
        return core::error_from_errno(errno, "open", "trash directory");
    }
    const std::unique_ptr<DIR, DirectoryCloser> stream(fdopendir(scan.get()));
    if (!stream) {
        return core::error_from_errno(errno, "fdopendir", "trash directory");
    }
    static_cast<void>(scan.release());
    while (!cancelled(token)) {
        errno = 0;
        const dirent *entry = readdir(stream.get());
        if (entry == nullptr) {
            if (errno != 0) {
                return core::error_from_errno(errno, "readdir", "trash directory");
            }
            return {};
        }
        const std::string_view name(entry->d_name);
        if (name != "." && name != "..") {
            names.emplace_back(name);
        }
    }
    return cancelled_error();
}

std::string info_name(const std::string &id) { return id + std::string(kInfoSuffix); }

std::string decode_path(const std::string &encoded) {
    if (encoded.find('\0') != std::string::npos) {
        return {};
    }
    const std::unique_ptr<char, decltype(&g_free)> decoded(
        g_uri_unescape_string(encoded.c_str(), nullptr), g_free);
    if (!decoded || *decoded == '\0') {
        return {};
    }
    std::string path(decoded.get());
    if (path.front() != '/') {
        const std::string components = '/' + path + '/';
        if (components.find("/../") != std::string::npos) {
            return {};
        }
        path = core::path_join(Glib::get_user_data_dir(), path);
    }
    const auto slash = path.find_last_of('/');
    if (!core::validate_absolute(path) || !core::validate_name(path.substr(slash + 1))) {
        return {};
    }
    return path;
}

std::optional<std::int64_t> deletion_time(const std::string &value) {
    if (value.size() != 19 || value[4] != '-' || value[7] != '-' || value[10] != 'T' ||
        value[13] != ':' || value[16] != ':') {
        return std::nullopt;
    }
    const std::unique_ptr<GTimeZone, decltype(&g_time_zone_unref)> zone(g_time_zone_new_local(),
                                                                        g_time_zone_unref);
    const std::unique_ptr<GDateTime, decltype(&g_date_time_unref)> date(
        g_date_time_new_from_iso8601(value.c_str(), zone.get()), g_date_time_unref);
    if (!date) {
        return std::nullopt;
    }
    return g_date_time_to_unix(date.get()) * G_USEC_PER_SEC;
}

constexpr std::size_t kMaxInfoLine = std::size_t{3} * PATH_MAX + sizeof("Path=");

bool read_info_line(std::FILE *stream, std::string &line, GCancellable *token) {
    line.clear();
    std::size_t bytes = 0;
    for (int ch = getc_unlocked(stream); ch != EOF; ch = getc_unlocked(stream)) {
        if (bytes++ % 4096U == 0 && cancelled(token)) {
            return false;
        }
        if (ch == '\n') {
            if (!line.empty() && line.back() == '\r' && line.size() < kMaxInfoLine) {
                line.pop_back();
            }
            return true;
        }
        if (line.size() < kMaxInfoLine) {
            line.push_back(static_cast<char>(ch));
        }
    }
    return std::ferror(stream) == 0 && !line.empty();
}

Metadata read_info(int directory, Item &item, GCancellable *token) {
    item.info_missing = true;
    if (directory < 0) {
        return {};
    }
    core::UniqueFd fd(openat(directory, info_name(item.id).c_str(),
                             O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
    if (!fd) {
        if (errno == ENOENT) {
            return {};
        }
        return {{}, core::error_from_errno(errno, "open trash metadata", item.id)};
    }
    struct stat status {};
    if (fstat(fd.get(), &status) != 0) {
        return {{}, core::error_from_errno(errno, "stat trash metadata", item.id)};
    }
    if (!S_ISREG(status.st_mode)) {
        return {};
    }
    const std::unique_ptr<std::FILE, int (*)(std::FILE *)> stream(fdopen(fd.get(), "r"),
                                                                  std::fclose);
    if (!stream) {
        return {{}, core::error_from_errno(errno, "read trash metadata", item.id)};
    }
    static_cast<void>(fd.release());
    std::string line;
    if (!read_info_line(stream.get(), line, token) || line != "[Trash Info]") {
        if (std::ferror(stream.get()) != 0) {
            return {{}, core::error_from_errno(errno, "read trash metadata", item.id)};
        }
        return {};
    }
    bool found_path = false;
    bool found_date = false;
    std::string date;
    while (!(found_path && found_date) && read_info_line(stream.get(), line, token)) {
        if (!found_path && line.compare(0, 5, "Path=") == 0) {
            found_path = true;
            if (line.size() < kMaxInfoLine) {
                item.original_path = decode_path(line.substr(5));
                item.info_missing = item.original_path.empty();
            }
        } else if (!found_date && line.compare(0, 13, "DeletionDate=") == 0) {
            found_date = true;
            date = line.substr(13);
            item.deleted_at_us = deletion_time(date);
        }
    }
    if (std::ferror(stream.get()) != 0) {
        return {{}, core::error_from_errno(errno, "read trash metadata", item.id)};
    }
    return {std::move(date), {}};
}

ListResult list(GCancellable *token) {
    if (cancelled(token)) {
        return cancelled_error();
    }
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    const auto opened = open_trash(dirs);
    if (!opened) {
        return opened.error();
    }
    const auto protection = protection_keys(load_settings().settings);
    std::vector<std::string> entries;
    if (const auto read = read_names(dirs.files, token, entries); !read) {
        return read.error();
    }
    std::vector<Item> items;
    for (const auto &id : entries) {
        if (cancelled(token)) {
            return cancelled_error();
        }
        struct stat status {};
        if (fstatat(dirs.files.get(), id.c_str(), &status, AT_SYMLINK_NOFOLLOW) != 0) {
            if (errno == ENOENT) {
                continue;
            }
            return core::error_from_errno(errno, "stat trash item", id);
        }
        Item item;
        item.id = id;
        if (S_ISREG(status.st_mode)) {
            item.type = core::FileType::REGULAR;
            item.size = static_cast<std::uint64_t>(status.st_size);
        } else if (S_ISDIR(status.st_mode)) {
            item.type = core::FileType::DIRECTORY;
        } else if (S_ISLNK(status.st_mode)) {
            item.type = core::FileType::SYMLINK;
        }
        const auto metadata = read_info(dirs.info.get(), item, token);
        item.is_protected = is_protected(protection, id, metadata);
        items.push_back(std::move(item));
    }
    if (cancelled(token)) {
        return cancelled_error();
    }
    return items;
}

struct ListResultState {
    Glib::RefPtr<Gio::Cancellable> cancellable;
    GCancellable *token = nullptr;
    ListResult result{std::vector<Item>{}};
    std::atomic<bool> ready{false};
};

struct ListTask {
    std::shared_ptr<ListResultState> state;
    GSource *source = nullptr;
    std::atomic<bool> queued{false};
};

struct ListDelivery {
    std::shared_ptr<ListResultState> state;
    ListSlot done;
};

void run_list(void *payload, void *) {
    const std::unique_ptr<ListTask> task(static_cast<ListTask *>(payload));
    g_assert_true(task->queued.load(std::memory_order_acquire));
    auto &state = *task->state;
    try {
        state.result = list(state.token);
    } catch (const std::exception &error) {
        state.result = core::make_error(ErrorCode::FAILED, error.what());
    }
    state.ready.store(true, std::memory_order_release);
    g_source_set_ready_time(task->source, 0);
    g_source_unref(task->source);
}

GThreadPool *list_pool() {
    static const std::unique_ptr<GThreadPool, void (*)(GThreadPool *)> pool(
        g_thread_pool_new(run_list, nullptr, 10, false, nullptr),
        [](GThreadPool *value) { g_thread_pool_free(value, false, false); });
    return pool.get();
}

gboolean deliver_list(void *payload) {
    auto &delivery = *static_cast<ListDelivery *>(payload);
    auto &state = *delivery.state;
    g_assert_true(state.ready.load(std::memory_order_acquire));
    if (delivery.done) {
        if (cancelled(state.token)) {
            delivery.done(cancelled_error());
        } else {
            delivery.done(state.result);
        }
    }
    return G_SOURCE_REMOVE;
}

gboolean dispatch_list(GSource *, GSourceFunc callback, void *data) { return callback(data); }

Result<void> unlink_info(const TrashDirectories &dirs, const std::string &name) {
    if (dirs.info && unlinkat(dirs.info.get(), name.c_str(), 0) != 0 && errno != ENOENT) {
        return core::error_from_errno(errno, "unlink trash metadata", name);
    }
    return {};
}

Result<void> validate_id(const std::string &id) {
    if (!core::validate_name(id)) {
        return core::make_error(ErrorCode::INVALID_PATH, "Invalid trash item id");
    }
    return {};
}

Metadata current_date(const TrashDirectories &dirs, const std::string &id) {
    struct stat status {};
    if (!dirs.files) {
        return {{}, core::make_error(ErrorCode::NOT_FOUND, "Trash files directory is missing")};
    }
    if (fstatat(dirs.files.get(), id.c_str(), &status, AT_SYMLINK_NOFOLLOW) != 0) {
        return {{}, core::error_from_errno(errno, "stat trash item", id)};
    }
    Item item;
    item.id = id;
    return read_info(dirs.info.get(), item, nullptr);
}

using RenameSettings = int (*)(const char *, const char *);

Result<void> write_settings(const Settings &settings, const TrashDirectories &dirs,
                            RenameSettings replace) {
    const auto &policy = settings.policy;
    Glib::KeyFile file;
    file.set_boolean("policy", "auto_cleanup", policy.auto_cleanup);
    file.set_integer("policy", "max_age_days", static_cast<int>(policy.max_age_days));
    file.set_boolean("policy", "size_limit", policy.size_limit);
    file.set_uint64("policy", "max_total_bytes", policy.max_total_bytes);
    for (const auto &[id, date] : settings.protected_items) {
        if (const auto valid = validate_id(id); !valid) {
            return valid.error();
        }
        const auto current = current_date(dirs, id);
        if (!current.status && current.status.error().code != ErrorCode::NOT_FOUND) {
            return current.status;
        }
        if (current.status && current.date == date) {
            const std::unique_ptr<char, decltype(&g_free)> key(
                g_uri_escape_string(id.c_str(), nullptr, FALSE), g_free);
            file.set_string("protected", key.get(), date);
        }
    }

    const auto path = settings_path();
    const auto directory = Glib::path_get_dirname(path);
    if (g_mkdir_with_parents(directory.c_str(), 0700) != 0) {
        return core::error_from_errno(errno, "create trash settings directory", directory);
    }
    const auto data = file.to_data();
    auto temporary = path + ".XXXXXX";
    core::UniqueFd fd(g_mkstemp_full(temporary.data(), O_RDWR | O_CLOEXEC, 0600));
    if (!fd) {
        return core::error_from_errno(errno, "create temporary trash settings", path);
    }
    std::string_view remaining(data.data(), data.bytes());
    while (!remaining.empty()) {
        const auto written = write(fd.get(), remaining.data(), remaining.size());
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            const auto error =
                core::error_from_errno(written == 0 ? EIO : errno, "write trash settings", path);
            unlink(temporary.c_str());
            return error;
        }
        remaining.remove_prefix(static_cast<std::size_t>(written));
    }
    if (fchmod(fd.get(), 0600) != 0 || fsync(fd.get()) != 0 || close(fd.release()) != 0 ||
        replace(temporary.c_str(), path.c_str()) != 0) {
        const auto error = core::error_from_errno(errno, "install trash settings", path);
        unlink(temporary.c_str());
        return error;
    }
    return {};
}

Result<void> save(const Settings &settings, RenameSettings replace) {
    if (!valid_policy(settings.policy)) {
        return core::make_error(ErrorCode::FAILED, "Trash policy is out of range");
    }
    const std::lock_guard<std::mutex> lock(settings_mutex);
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    if (!settings.protected_items.empty()) {
        if (const auto opened = open_trash(dirs); !opened) {
            return opened.error();
        }
    }
    return write_settings(settings, dirs, replace);
}

Result<void> read_restore_path(const TrashDirectories &dirs, const RestoreRequest &request,
                               std::string &path, GCancellable *token = nullptr) {
    Item item;
    item.id = request.id;
    static_cast<void>(read_info(dirs.info.get(), item, token));
    if (cancelled(token)) {
        return cancelled_error();
    }
    if (!dirs.files || (item.info_missing && !request.target_dir)) {
        return core::make_error(ErrorCode::NOT_FOUND, "Trash item or its metadata is missing");
    }
    if (!request.target_dir) {
        path = std::move(item.original_path);
    } else {
        const auto name = item.info_missing
                              ? request.id
                              : item.original_path.substr(item.original_path.find_last_of('/') + 1);
        path = core::path_join(*request.target_dir, name);
    }
    return {};
}

bool same_directory(int fd, const std::string &path) {
    struct stat opened {};
    struct stat current {};
    return fstat(fd, &opened) == 0 && lstat(path.c_str(), &current) == 0 &&
           opened.st_dev == current.st_dev && opened.st_ino == current.st_ino;
}

std::string descriptor_path(int fd) { return "/proc/self/fd/" + std::to_string(fd); }

std::string opened_path(int fd) {
    const std::unique_ptr<char, decltype(&g_free)> resolved(
        g_file_read_link(descriptor_path(fd).c_str(), nullptr), g_free);
    return resolved ? resolved.get() : "";
}

Result<void> trash_conflict(const TrashDirectories &dirs, const std::string &id, int target,
                            const std::string &parent, const std::string &name,
                            const job::Job &job) {
    const auto path = core::path_join(parent, name);
    struct stat source {};
    if (fstatat(dirs.files.get(), id.c_str(), &source, AT_SYMLINK_NOFOLLOW) != 0) {
        return core::error_from_errno(errno, "stat trash item", id);
    }
    struct stat existing {};
    if (fstatat(target, name.c_str(), &existing, AT_SYMLINK_NOFOLLOW) != 0) {
        if (errno == ENOENT) {
            return {};
        }
        return core::error_from_errno(errno, "stat restore destination", path);
    }
    if (S_ISDIR(source.st_mode) != S_ISDIR(existing.st_mode)) {
        return core::make_error(S_ISDIR(existing.st_mode) ? ErrorCode::IS_DIRECTORY
                                                          : ErrorCode::NOT_DIRECTORY,
                                "Cannot overwrite a directory with a non-directory or vice versa");
    }
    const auto trash_root = opened_path(dirs.root.get());
    if (trash_root.empty() || !same_directory(target, parent) ||
        core::is_ancestor(trash_root, path) || core::is_ancestor(path, trash_root)) {
        return core::make_error(ErrorCode::CONFLICT, "Cannot trash the restore destination");
    }
    return fs::trash(path, job.cancellable());
}

Result<void> restore_file(const TrashDirectories &dirs, const RestoreRequest &request,
                          ConflictPolicy policy, job::ItemResult &item, const job::Job &job) {
    auto &path = item.path;
    if (const auto read = read_restore_path(dirs, request, path, job.cancellable()->gobj());
        !read) {
        return read.error();
    }
    if (const auto safe = core::check_protected(path, core::PathOp::WRITE); !safe) {
        return safe.error();
    }
    const auto slash = path.find_last_of('/');
    const auto parent = path.substr(0, slash == 0 ? 1 : slash);
    const auto name = path.substr(slash + 1);
    const core::UniqueFd target(open(parent.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
    if (!target) {
        return core::error_from_errno(errno, "open restore directory", parent);
    }
    const auto resolved = opened_path(target.get());
    if (resolved.empty()) {
        return core::make_error(ErrorCode::IO, "Cannot resolve restore directory");
    }
    if (const auto safe =
            core::check_protected(core::path_join(resolved, name), core::PathOp::WRITE);
        !safe) {
        return safe.error();
    }
    if (job.is_cancelled()) {
        return cancelled_error();
    }
    const auto move = [&](const std::string &basename) {
        if (renameat2(dirs.files.get(), request.id.c_str(), target.get(), basename.c_str(),
                      RENAME_NOREPLACE) == 0) {
            return 0;
        }
        return errno == ENOTEMPTY ? EEXIST : errno;
    };
    int error = move(name);
    if (error == EEXIST) {
        switch (policy) {
        case ConflictPolicy::FAIL:
            break;
        case ConflictPolicy::SKIP:
            item.skipped = true;
            return {};
        case ConflictPolicy::KEEP_BOTH: {
            constexpr int max_retries = 100;
            const auto directory = descriptor_path(target.get());
            for (int attempt = 0; attempt < max_retries && error == EEXIST; ++attempt) {
                if (job.is_cancelled()) {
                    return cancelled_error();
                }
                const auto candidate = fs::keep_both_name(directory, name);
                if (!candidate) {
                    return candidate.error();
                }
                if (job.is_cancelled()) {
                    return cancelled_error();
                }
                path = core::path_join(parent, candidate.value());
                error = move(candidate.value());
            }
            break;
        }
        case ConflictPolicy::OVERWRITE:
            if (const auto trashed =
                    trash_conflict(dirs, request.id, target.get(), resolved, name, job);
                !trashed) {
                return trashed.error();
            }
            error = move(name);
            break;
        }
    }
    if (error != 0) {
        return core::error_from_errno(error, "restore trash item", path);
    }
    return unlink_info(dirs, info_name(request.id));
}

Result<void> run_restore(const std::vector<RestoreRequest> &requests, ConflictPolicy policy,
                         job::Job &job) {
    if (job.is_cancelled()) {
        return cancelled_error();
    }
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    if (const auto opened = open_trash(dirs); !opened) {
        return opened.error();
    }
    job.report_total(-1, static_cast<std::int32_t>(requests.size()));
    std::uint32_t progress = 0;
    bool failed = false;
    for (const auto &request : requests) {
        if (job.is_cancelled()) {
            return cancelled_error();
        }
        job::ItemResult item{core::path_join(dirs.path + "/files", request.id), {}, false};
        const auto result = restore_file(dirs, request, policy, item, job);
        if (!result) {
            item.error = result.error();
            failed = true;
        }
        job.report_progress(0, ++progress, item.path);
        job.add_item_result(std::move(item));
        if (!result && result.error().code == ErrorCode::CANCELLED) {
            return result.error();
        }
    }
    if (failed) {
        return core::make_error(ErrorCode::PARTIAL, "One or more trash items failed");
    }
    return {};
}

Result<void> delete_file(const TrashDirectories &dirs, const std::string &id, const job::Job &job,
                         const std::string &path) {
    if (!dirs.files) {
        return core::make_error(ErrorCode::NOT_FOUND, "Trash files directory is missing");
    }
    if (!same_directory(dirs.root.get(), dirs.path) ||
        !same_directory(dirs.files.get(), dirs.path + "/files")) {
        return core::make_error(ErrorCode::CONFLICT, "Trash directory changed");
    }
    const auto removed = fs::remove_tree(path, fs::Confirmation::CONFIRMED, job.cancellable());
    if (!removed) {
        return removed.error();
    }
    // Once the payload is gone, finish removing its metadata even if cancellation arrived.
    return unlink_info(dirs, info_name(id));
}

Result<std::uint64_t> tree_size(int parent, const std::string &name, const struct stat &status,
                                GCancellable *token, unsigned depth) {
    if (cancelled(token)) {
        return cancelled_error();
    }
    if (!S_ISDIR(status.st_mode)) {
        return S_ISREG(status.st_mode) ? static_cast<std::uint64_t>(status.st_size) : 0;
    }
    if (depth >= 256) {
        return core::make_error(ErrorCode::TOO_LARGE, "Trash directory depth exceeds limit");
    }
    const core::UniqueFd dir(
        openat(parent, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (!dir) {
        return core::error_from_errno(errno, "open trash item", name);
    }
    struct stat opened {};
    if (fstat(dir.get(), &opened) != 0) {
        return core::error_from_errno(errno, "stat trash directory", name);
    }
    if (opened.st_dev != status.st_dev || opened.st_ino != status.st_ino) {
        return core::make_error(ErrorCode::CONFLICT, "Trash directory changed");
    }
    std::vector<std::string> names;
    if (const auto read = read_names(dir, token, names); !read) {
        return read.error();
    }
    std::uint64_t bytes = 0;
    for (const auto &child : names) {
        if (cancelled(token)) {
            return cancelled_error();
        }
        struct stat child_status {};
        if (fstatat(dir.get(), child.c_str(), &child_status, AT_SYMLINK_NOFOLLOW) != 0) {
            return core::error_from_errno(errno, "stat trash item", child);
        }
        const auto size = tree_size(dir.get(), child, child_status, token, depth + 1);
        if (!size) {
            return size.error();
        }
        if (size.value() > std::numeric_limits<std::uint64_t>::max() - bytes) {
            return core::make_error(ErrorCode::TOO_LARGE, "Trash item size exceeds uint64");
        }
        bytes += size.value();
    }
    return bytes;
}

struct CleanupSnapshot {
    dev_t device;
    ino_t inode;
    std::string date;
};

Result<void> check_snapshot(const TrashDirectories &dirs, const std::string &id,
                            const CleanupSnapshot &snapshot, GCancellable *token) {
    struct stat status {};
    if (fstatat(dirs.files.get(), id.c_str(), &status, AT_SYMLINK_NOFOLLOW) != 0) {
        return core::error_from_errno(errno, "stat trash item", id);
    }
    Item item;
    item.id = id;
    const auto metadata = read_info(dirs.info.get(), item, token);
    if (status.st_dev != snapshot.device || status.st_ino != snapshot.inode || !metadata.status ||
        metadata.date != snapshot.date) {
        return core::make_error(ErrorCode::CONFLICT, "Trash item changed since cleanup planning");
    }
    return {};
}

enum class Action : std::uint8_t { DELETE, EMPTY, CLEANUP };

Result<void> run_job(Action action, const std::vector<std::string> &selected, job::Job &job,
                     const Policy &policy = {}) {
    if (job.is_cancelled()) {
        return cancelled_error();
    }
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    const auto opened = open_trash(dirs);
    if (!opened) {
        return opened.error();
    }
    auto *token = job.cancellable()->gobj();
    std::vector<std::string> info;
    std::vector<std::string> files;
    Protection protection;
    if (action != Action::DELETE) {
        std::optional<core::Error> error;
        auto loaded = read_settings(&error);
        if (error) {
            return *error;
        }
        protection = protection_keys(std::move(loaded.settings));
    }
    if (action == Action::EMPTY) {
        // Snapshot info first to avoid sweeping metadata newly created after the files snapshot.
        if (const auto read = read_names(dirs.info, token, info); !read) {
            return read.error();
        }
    }
    if (action != Action::DELETE) {
        if (const auto read = read_names(dirs.files, token, files); !read) {
            return read.error();
        }
    }
    std::unordered_map<std::string, CleanupSnapshot> snapshots;
    if (action == Action::CLEANUP) {
        std::vector<SizedItem> items;
        items.reserve(files.size());
        for (const auto &id : files) {
            if (job.is_cancelled()) {
                return cancelled_error();
            }
            struct stat status {};
            if (fstatat(dirs.files.get(), id.c_str(), &status, AT_SYMLINK_NOFOLLOW) != 0) {
                if (errno == ENOENT) {
                    continue;
                }
                return core::error_from_errno(errno, "stat trash item", id);
            }
            Item item;
            item.id = id;
            auto metadata = read_info(dirs.info.get(), item, token);
            if (!metadata.status) {
                return metadata.status;
            }
            item.is_protected = is_protected(protection, id, metadata);
            const auto bytes = tree_size(dirs.files.get(), id, status, token, 0);
            if (!bytes) {
                return bytes.error();
            }
            snapshots.emplace(
                id, CleanupSnapshot{status.st_dev, status.st_ino, std::move(metadata.date)});
            items.push_back({std::move(item), bytes.value()});
        }
        files = plan_cleanup(items, policy, g_get_real_time());
    }
    const auto &entries = action == Action::DELETE ? selected : files;
    job.report_total(-1, static_cast<std::int32_t>(entries.size()));
    bool failed = false;
    std::uint32_t progress = 0;
    for (const auto &id : entries) {
        if (job.is_cancelled()) {
            return cancelled_error();
        }
        const auto path = core::path_join(dirs.path + "/files", id);
        if (action == Action::EMPTY && protection.find(id) != protection.end()) {
            Item item;
            item.id = id;
            const auto metadata = read_info(dirs.info.get(), item, token);
            if (is_protected(protection, id, metadata)) {
                job.add_item_result({path, std::nullopt, true});
                job.report_progress(0, ++progress, path);
                continue;
            }
        }
        auto result = action == Action::CLEANUP ? check_snapshot(dirs, id, snapshots.at(id), token)
                                                : Result<void>{};
        if (result) {
            result = delete_file(dirs, id, job, path);
        }
        job.add_item_result({path, result ? std::nullopt : std::optional(result.error()), false});
        job.report_progress(0, ++progress, path);
        if (!result && result.error().code == ErrorCode::CANCELLED) {
            return result.error();
        }
        failed = failed || !result;
    }

    for (const auto &name : info) {
        if (job.is_cancelled()) {
            return cancelled_error();
        }
        if (name.size() > kInfoSuffix.size() &&
            name.compare(name.size() - kInfoSuffix.size(), kInfoSuffix.size(), kInfoSuffix) == 0) {
            const auto id = name.substr(0, name.size() - kInfoSuffix.size());
            struct stat status {};
            if (dirs.files &&
                fstatat(dirs.files.get(), id.c_str(), &status, AT_SYMLINK_NOFOLLOW) == 0) {
                continue;
            }
            if (dirs.files && errno != ENOENT) {
                job.add_item_result({dirs.path + "/info/" + name,
                                     core::error_from_errno(errno, "stat trash item", id), false});
                failed = true;
                continue;
            }
        }
        if (const auto removed = unlink_info(dirs, name); !removed) {
            job.add_item_result({dirs.path + "/info/" + name, removed.error(), false});
            failed = true;
        }
    }
    if (job.is_cancelled()) {
        return cancelled_error();
    }
    if (failed) {
        return core::make_error(ErrorCode::PARTIAL, "One or more trash items failed");
    }
    return {};
}

Result<job::JobId> submit(job::JobQueue &queue, const std::vector<std::string> &ids, Action action,
                          const char *title) {
    for (const auto &id : ids) {
        if (const auto valid = validate_id(id); !valid) {
            return valid.error();
        }
    }
    return queue.submit(title, [ids, action](job::Job &job) { return run_job(action, ids, job); });
}

Result<void> confirm(fs::Confirmation confirmation) {
    if (confirmation != fs::Confirmation::CONFIRMED) {
        return core::make_error(ErrorCode::NOT_CONFIRMED,
                                "Permanent deletion requires confirmation");
    }
    return {};
}

} // namespace

std::string trash_dir() { return core::path_join(Glib::get_user_data_dir(), "Trash"); }

std::string settings_path() {
    return core::path_join(Glib::get_user_config_dir(), "filescope/trash.ini");
}

LoadedSettings load_settings() { return read_settings(); }

Result<void> save_settings(const Settings &settings) { return save(settings, rename); }

Result<void> set_protected(const std::string &id, bool protect) {
    if (const auto valid = validate_id(id); !valid) {
        return valid.error();
    }
    const std::lock_guard<std::mutex> lock(settings_mutex);
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    if (const auto opened = open_trash(dirs); !opened) {
        return opened.error();
    }
    auto current = current_date(dirs, id);
    if (!current.status) {
        return current.status;
    }
    std::optional<core::Error> error;
    auto loaded = read_settings(&error);
    if (error) {
        return *error;
    }
    auto &keys = loaded.settings.protected_items;
    keys.erase(
        std::remove_if(keys.begin(), keys.end(), [&](const auto &key) { return key.id == id; }),
        keys.end());
    if (protect) {
        keys.push_back({id, std::move(current.date)});
    }
    return write_settings(loaded.settings, dirs, rename);
}

std::vector<std::string> plan_cleanup(const std::vector<SizedItem> &items, const Policy &policy,
                                      std::int64_t now_us) {
    if (!policy.auto_cleanup && !policy.size_limit) {
        return {};
    }
    const auto expired = [&](const SizedItem &item) {
        const auto time = item.item.deleted_at_us;
        return policy.auto_cleanup && time &&
               *time<now_us &&static_cast<std::uint64_t>(now_us) -
                     static_cast<std::uint64_t>(*time)>
                       policy.max_age_days *
                   kDayUs;
    };
    std::uint64_t budget = policy.max_total_bytes;
    bool protected_over_limit = false;
    std::vector<const SizedItem *> candidates;
    for (const auto &item : items) {
        if (!item.item.is_protected) {
            candidates.push_back(&item);
        } else if (policy.size_limit) {
            if (item.tree_bytes > budget) {
                protected_over_limit = true;
                budget = 0;
            } else {
                budget -= item.tree_bytes;
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto *left, const auto *right) {
        if (left->item.deleted_at_us != right->item.deleted_at_us) {
            return left->item.deleted_at_us < right->item.deleted_at_us;
        }
        return left->item.id < right->item.id;
    });
    std::size_t cutoff = 0;
    if (policy.size_limit) {
        // Retain the newest suffix that fits, without overflowing a running total.
        cutoff = candidates.size();
        while (!protected_over_limit && cutoff > 0) {
            const auto &item = *candidates[cutoff - 1];
            if (!expired(item)) {
                if (item.tree_bytes > budget) {
                    break;
                }
                budget -= item.tree_bytes;
            }
            --cutoff;
        }
    }
    std::vector<std::string> selected;
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        const auto &item = *candidates[index];
        if (index < cutoff || expired(item)) {
            selected.push_back(item.item.id);
        }
    }
    return selected;
}

void list_async(const Glib::RefPtr<Gio::Cancellable> &cancellable, ListSlot done) {
    auto state = std::make_shared<ListResultState>();
    state->cancellable = cancellable;
    state->token = cancellable ? cancellable->gobj() : nullptr;
    auto delivery = std::make_unique<ListDelivery>(ListDelivery{state, std::move(done)});
    auto task = std::make_unique<ListTask>();
    task->state = std::move(state);
    // Like nav, attach the main-context source before dispatching to the GLib pool.
    static GSourceFuncs functions = {nullptr, nullptr, dispatch_list, nullptr, nullptr, nullptr};
    task->source = g_source_new(&functions, sizeof(GSource));
    g_source_set_callback(task->source, deliver_list, delivery.release(), [](void *data) {
        const std::unique_ptr<ListDelivery> owned(static_cast<ListDelivery *>(data));
    });
    g_source_attach(task->source, g_main_context_get_thread_default());
    task->queued.store(true, std::memory_order_release);
    g_thread_pool_push(list_pool(), task.release(), nullptr);
}

Result<job::JobId> restore(job::JobQueue &queue, const std::vector<std::string> &ids) {
    std::vector<RestoreRequest> requests;
    requests.reserve(ids.size());
    for (const auto &id : ids) {
        requests.push_back({id, std::nullopt});
    }
    return restore_to(queue, requests, ConflictPolicy::FAIL, fs::Confirmation::NONE);
}

Result<std::vector<std::string>> find_conflicts(const std::vector<RestoreRequest> &requests) {
    for (const auto &request : requests) {
        if (const auto valid = validate_id(request.id); !valid) {
            return valid.error();
        }
        if (request.target_dir) {
            if (const auto valid = core::validate_absolute(*request.target_dir); !valid) {
                return valid.error();
            }
        }
    }
    TrashDirectories dirs{trash_dir(), {}, {}, {}};
    if (const auto opened = open_trash(dirs); !opened) {
        return opened.error();
    }
    std::vector<std::string> conflicts;
    for (const auto &request : requests) {
        std::string path;
        if (const auto read = read_restore_path(dirs, request, path); !read) {
            return read.error();
        }
        struct stat status {};
        if (lstat(path.c_str(), &status) == 0) {
            conflicts.push_back(request.id);
        } else if (errno != ENOENT) {
            return core::error_from_errno(errno, "lstat restore destination", path);
        }
    }
    return conflicts;
}

Result<job::JobId> restore_to(job::JobQueue &queue, const std::vector<RestoreRequest> &requests,
                              ConflictPolicy policy, fs::Confirmation confirmation) {
    if (policy == ConflictPolicy::OVERWRITE && confirmation != fs::Confirmation::CONFIRMED) {
        return core::make_error(ErrorCode::NOT_CONFIRMED, "Overwrite requires confirmation");
    }
    for (const auto &request : requests) {
        if (const auto valid = validate_id(request.id); !valid) {
            return valid.error();
        }
        if (!request.target_dir) {
            continue;
        }
        const auto &directory = *request.target_dir;
        if (const auto valid = core::validate_absolute(directory); !valid) {
            return valid.error();
        }
        struct stat status {};
        if (stat(directory.c_str(), &status) != 0) {
            return core::error_from_errno(errno, "stat restore directory", directory);
        }
        if (!S_ISDIR(status.st_mode)) {
            return core::make_error(ErrorCode::NOT_DIRECTORY,
                                    "Restore destination is not a directory");
        }
    }
    return queue.submit("Restore from trash", [requests, policy](job::Job &job) {
        return run_restore(requests, policy, job);
    });
}

std::vector<Item> filter_items(const std::vector<Item> &items, const ItemFilter &filter) {
    const auto text = filter.text.casefold();
    std::vector<Item> matched;
    for (const auto &item : items) {
        if (filter.deleted_after_us &&
            (!item.deleted_at_us || *item.deleted_at_us < *filter.deleted_after_us)) {
            continue;
        }
        if (filter.deleted_before_us &&
            (!item.deleted_at_us || *item.deleted_at_us >= *filter.deleted_before_us)) {
            continue;
        }
        if (!text.empty() &&
            (item.original_path.empty() ||
             (Glib::filename_display_name(item.original_path).casefold().find(text) ==
                  Glib::ustring::npos &&
              Glib::filename_display_basename(item.original_path).casefold().find(text) ==
                  Glib::ustring::npos))) {
            continue;
        }
        matched.push_back(item);
    }
    return matched;
}

Result<job::JobId> delete_items(job::JobQueue &queue, const std::vector<std::string> &ids,
                                fs::Confirmation confirmation) {
    if (const auto confirmed = confirm(confirmation); !confirmed) {
        return confirmed.error();
    }
    return submit(queue, ids, Action::DELETE, "Delete trash items permanently");
}

Result<job::JobId> empty(job::JobQueue &queue, fs::Confirmation confirmation) {
    if (const auto confirmed = confirm(confirmation); !confirmed) {
        return confirmed.error();
    }
    return submit(queue, {}, Action::EMPTY, "Empty trash");
}

Result<job::JobId> cleanup(job::JobQueue &queue, const Policy &policy,
                           fs::Confirmation confirmation) {
    if (const auto confirmed = confirm(confirmation); !confirmed) {
        return confirmed.error();
    }
    if ((!policy.auto_cleanup && !policy.size_limit) || !valid_policy(policy)) {
        return core::make_error(ErrorCode::FAILED,
                                "Trash cleanup policy is disabled or out of range");
    }
    return queue.submit("Clean up trash", [policy](job::Job &job) {
        return run_job(Action::CLEANUP, {}, job, policy);
    });
}

namespace testing {

Result<void> save_with_failed_rename(const Settings &settings) {
    return save(settings, [](const char *, const char *) {
        errno = EIO;
        return -1;
    });
}

} // namespace testing

} // namespace filescope::trash
