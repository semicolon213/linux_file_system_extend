#include "dev.hpp"

#include "core/fd.hpp"
#include "core/path.hpp"
#include "dev_internal.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <functional>
#include <poll.h>
#include <unistd.h>

namespace filescope::dev {
namespace {

using core::ErrorCode;
using core::make_error;
using core::UniqueFd;
using detail::GObjectPtr;
using Environment = std::unique_ptr<char *, decltype(&g_strfreev)>;
using Clock = std::chrono::steady_clock;

struct GitLimits {
    std::chrono::milliseconds timeout{10000};
    std::size_t output_bytes = std::size_t{16} * 1024U * 1024U;
};

thread_local GitLimits git_limits;
constexpr std::chrono::milliseconds poll_interval{25};
constexpr std::size_t error_limit = 200;

Environment git_environment() {
    auto *env = g_get_environ();
    env = g_environ_setenv(env, "LC_ALL", "C", TRUE);
    env = g_environ_setenv(env, "GIT_TERMINAL_PROMPT", "0", TRUE);
    env = g_environ_setenv(env, "GIT_OPTIONAL_LOCKS", "0", TRUE);
    for (const auto *name :
         {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_CEILING_DIRECTORIES"}) {
        env = g_environ_unsetenv(env, name);
    }
    return Environment(env, g_strfreev);
}

int open_pipe(std::array<UniqueFd, 2> &pipe) {
    int descriptors[2];
    if (pipe2(descriptors, O_CLOEXEC) != 0) {
        return errno;
    }
    pipe[0].reset(descriptors[0]);
    pipe[1].reset(descriptors[1]);
    for (auto &fd : pipe) {
        if (fd.get() <= STDERR_FILENO) {
            const int replacement = fcntl(fd.get(), F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
            if (replacement < 0) {
                return errno;
            }
            fd.reset(replacement);
        }
    }
    return 0;
}

class GitChild {
  public:
    GitChild() = default;
    ~GitChild() {
        if (pid > 0) {
            int status = 0;
            if (detail::wait_child(pid, status, WNOHANG) == 0) {
                kill(pid, SIGKILL);
                detail::wait_child(pid, status, 0);
            }
        }
    }
    GitChild(const GitChild &) = delete;
    GitChild &operator=(const GitChild &) = delete;

    pid_t pid = -1;
};

int spawn_git(pid_t &pid, std::vector<std::string> &args, char *const *env, int stdout_fd,
              int stderr_fd) {
    std::vector<char *> argv;
    argv.reserve(args.size() + 1);
    for (auto &arg : args) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    detail::SpawnActions setup;
    int error = setup.error;
    if (error == 0) {
        error = posix_spawn_file_actions_addopen(&setup.actions, STDIN_FILENO, "/dev/null",
                                                 O_RDONLY, 0);
    }
    if (error == 0) {
        error = posix_spawn_file_actions_adddup2(&setup.actions, stdout_fd, STDOUT_FILENO);
    }
    if (error == 0) {
        error = posix_spawn_file_actions_adddup2(&setup.actions, stderr_fd, STDERR_FILENO);
    }
    if (error == 0) {
        error = posix_spawn_file_actions_addclosefrom_np(&setup.actions, STDERR_FILENO + 1);
    }
    if (error == 0) {
        error = posix_spawnp(&pid, argv.front(), &setup.actions, nullptr, argv.data(), env);
    }
    return error;
}

bool cancelled(GCancellable *cancellable) {
    return cancellable && g_cancellable_is_cancelled(cancellable);
}

template <typename T>
core::Result<T> run_git(std::vector<std::string> &args, char *const *env, const GitLimits &limits,
                        GCancellable *cancellable, core::Result<T> (*parse)(std::string_view)) {
    if (cancelled(cancellable)) {
        return make_error(ErrorCode::CANCELLED, "cancelled");
    }
    const auto &program = args.front();
    std::array<UniqueFd, 2> out;
    if (const int error = open_pipe(out); error != 0) {
        return core::error_from_errno(error, "open stdout pipe", program);
    }
    std::array<UniqueFd, 2> err;
    if (const int error = open_pipe(err); error != 0) {
        return core::error_from_errno(error, "open stderr pipe", program);
    }

    GitChild child;
    if (const int error = spawn_git(child.pid, args, env, out[1].get(), err[1].get()); error != 0) {
        return core::error_from_errno(error, "posix_spawnp", program);
    }
    out[1].reset();
    err[1].reset();

    std::array<pollfd, 2> descriptors{pollfd{out[0].get(), POLLIN, 0},
                                      pollfd{err[0].get(), POLLIN, 0}};
    const auto deadline = Clock::now() + limits.timeout;
    std::array<char, 8192> buffer{};
    std::string output;
    std::string first_error_line;
    bool stderr_complete = false;
    std::size_t remaining = limits.output_bytes;

    for (;;) {
        if (cancelled(cancellable)) {
            return make_error(ErrorCode::CANCELLED, "cancelled");
        }
        const auto time_left =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
        if (time_left.count() <= 0) {
            return make_error(ErrorCode::FAILED, "timeout");
        }

        if (descriptors[0].fd < 0 && descriptors[1].fd < 0) {
            // Closed pipes do not imply the process has exited.
            int status = 0;
            const auto waited = detail::wait_child(child.pid, status, WNOHANG);
            if (waited < 0) {
                const int error = errno;
                if (error == ECHILD) {
                    child.pid = -1;
                }
                return core::error_from_errno(error, "waitpid", program);
            }
            if (waited > 0) {
                child.pid = -1;
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                    return parse(output);
                }
                return make_error(ErrorCode::FAILED, std::move(first_error_line));
            }
        }

        const auto interval = std::min(poll_interval, time_left);
        if (poll(descriptors.data(), descriptors.size(), static_cast<int>(interval.count())) < 0) {
            if (errno == EINTR) {
                continue;
            }
            return core::error_from_errno(errno, "poll", program);
        }

        for (auto &fd : descriptors) {
            if (fd.revents == 0) {
                continue;
            }
            // Probe one byte past the budget so exact-limit output can still reach EOF.
            const auto count =
                read(fd.fd, buffer.data(), std::min(remaining, buffer.size() - 1) + 1);
            if (count < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return core::error_from_errno(errno, "read", program);
            }
            if (count == 0) {
                fd.fd = -1;
                continue;
            }

            const auto size = static_cast<std::size_t>(count);
            if (size > remaining) {
                return make_error(ErrorCode::TOO_LARGE, "git output exceeds limit");
            }
            remaining -= size;
            if (&fd == &descriptors[0]) {
                output.append(buffer.data(), size);
            } else if (!stderr_complete) {
                const auto line_end = std::string_view(buffer.data(), size).find('\n');
                first_error_line.append(
                    buffer.data(),
                    std::min({size, line_end, error_limit - first_error_line.size()}));
                stderr_complete =
                    line_end != std::string_view::npos || first_error_line.size() == error_limit;
            }
        }
    }
}

struct GitWork {
    std::function<void()> run;
    std::atomic<bool> queued{false};
};

GThreadPool *git_pool() {
    static const std::unique_ptr<GThreadPool, void (*)(GThreadPool *)> pool(
        g_thread_pool_new(
            [](gpointer data, gpointer) {
                const std::unique_ptr<GitWork> work(static_cast<GitWork *>(data));
                g_assert_true(work->queued.load(std::memory_order_acquire));
                work->run();
            },
            nullptr, 10, FALSE, nullptr),
        [](GThreadPool *value) { g_thread_pool_free(value, FALSE, FALSE); });
    return pool.get();
}

gboolean dispatch_git_result(GSource *, GSourceFunc callback, gpointer data) {
    return callback(data);
}

template <typename T>
void start_git(std::vector<std::string> args, GCancellable *cancellable,
               sigc::slot<void(core::Result<T>)> done, core::Result<T> (*parse)(std::string_view),
               std::optional<core::Error> error) {
    struct Completion {
        GObjectPtr<GCancellable> cancellable{nullptr, g_object_unref};
        std::optional<core::Result<T>> result;
        std::atomic<bool> ready{false};
    };
    auto completion = std::make_shared<Completion>();
    completion->cancellable.reset(cancellable ? g_object_ref(cancellable) : nullptr);
    struct Reply {
        std::shared_ptr<Completion> completion;
        sigc::slot<void(core::Result<T>)> done;
    };
    auto reply = std::make_unique<Reply>(Reply{completion, std::move(done)});

    // Allocate GLib's callback data on the context that will free it.
    static GSourceFuncs source_functions = {nullptr, nullptr, dispatch_git_result,
                                            nullptr, nullptr, nullptr};
    const std::shared_ptr<GSource> source(g_source_new(&source_functions, sizeof(GSource)),
                                          g_source_unref);
    g_source_set_callback(
        source.get(),
        [](gpointer data) -> gboolean {
            const auto &reply = *static_cast<Reply *>(data);
            const auto &completion = *reply.completion;
            g_assert_true(completion.ready.load(std::memory_order_acquire));
            if (cancelled(completion.cancellable.get())) {
                reply.done(make_error(ErrorCode::CANCELLED, "cancelled"));
            } else {
                reply.done(std::move(completion.result.value()));
            }
            return G_SOURCE_REMOVE;
        },
        reply.release(),
        [](gpointer data) { const std::unique_ptr<Reply> owned(static_cast<Reply *>(data)); });
    g_source_attach(source.get(), g_main_context_get_thread_default());

    auto complete = [completion, source](core::Result<T> result) {
        completion->result.emplace(std::move(result));
        completion->ready.store(true, std::memory_order_release);
        g_source_set_ready_time(source.get(), 0);
    };
    if (cancelled(cancellable)) {
        complete(make_error(ErrorCode::CANCELLED, "cancelled"));
        return;
    }
    if (error) {
        complete(std::move(*error));
        return;
    }
    const auto git = find_git();
    if (!git) {
        complete(make_error(ErrorCode::NOT_SUPPORTED, "git not found in PATH"));
        return;
    }

    args.front() = *git;
    auto work = std::make_unique<GitWork>();
    const std::shared_ptr<char *> env = git_environment();
    work->run = [args = std::move(args), env, limits = git_limits, completion,
                 complete = std::move(complete), parse]() mutable {
        complete(run_git(args, env.get(), limits, completion->cancellable.get(), parse));
    };
    work->queued.store(true, std::memory_order_release);
    g_thread_pool_push(git_pool(), work.release(), nullptr);
}

std::optional<core::Error> validate_log(const LogQuery &query) {
    if (query.max_count == 0 || query.max_count > 10000) {
        return make_error(ErrorCode::FAILED, "max_count must be between 1 and 10000");
    }
    if (const auto valid = core::validate_absolute(query.repo_root); !valid) {
        return valid.error();
    }
    if (query.path) {
        if (const auto valid = core::validate_absolute(*query.path); !valid) {
            return valid.error();
        }
    }
    return std::nullopt;
}

} // namespace

namespace testing {

void set_git_limits(std::chrono::milliseconds timeout, std::size_t output_bytes) {
    git_limits = {timeout, output_bytes};
}

void reset_git_limits() { git_limits = {}; }

} // namespace testing

void status_async(const std::string &repo_root, const Glib::RefPtr<Gio::Cancellable> &cancellable,
                  StatusSlot done) {
    const auto valid = core::validate_absolute(repo_root);
    start_git<Status>({"", "-C", repo_root, "--no-optional-locks", "-c", "core.fsmonitor=false",
                       "-c", "core.quotepath=false", "-c", "color.ui=false", "status",
                       "--porcelain=v2", "-z", "--branch", "--untracked-files=normal"},
                      cancellable ? cancellable->gobj() : nullptr, std::move(done), parse_status_v2,
                      valid ? std::nullopt : std::optional<core::Error>(valid.error()));
}

void log_async(LogQuery query, const Glib::RefPtr<Gio::Cancellable> &cancellable, LogSlot done) {
    std::vector<std::string> args{
        "",
        "-C",
        query.repo_root,
        "--no-optional-locks",
        "-c",
        "core.fsmonitor=false",
        "-c",
        "log.showSignature=false",
        "-c",
        "color.ui=false",
        "log",
        "--no-color",
        "--max-count=" + std::to_string(query.max_count),
        "--format=%H%x1f%an%x1f%at%x1f%s%x1e",
    };
    if (query.path) {
        args.emplace_back("--");
        args.push_back(*query.path);
    }
    start_git<std::vector<Commit>>(std::move(args), cancellable ? cancellable->gobj() : nullptr,
                                   std::move(done), parse_log, validate_log(query));
}

} // namespace filescope::dev
