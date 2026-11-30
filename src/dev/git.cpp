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

template <typename T> class GitRequest {
  public:
    using Slot = sigc::slot<void(core::Result<T>)>;
    using Parser = core::Result<T> (*)(std::string_view);

    GitRequest(std::vector<std::string> args, Parser parser, GCancellable *cancellable)
        : args_(std::move(args)), parser_(parser), cancellable_(cancellable) {}

    static void start(std::vector<std::string> args, GCancellable *cancellable, Slot done,
                      Parser parser, std::optional<core::Error> error) {
        auto reply = std::make_unique<Reply>(Reply{
            std::move(done), {cancellable ? g_object_ref(cancellable) : nullptr, g_object_unref}});
        // Poll the cancellable directly so GTask never connects a cross-thread signal closure.
        const GObjectPtr<GTask> task(g_task_new(nullptr, nullptr, on_done, reply.release()),
                                     g_object_unref);
        if (cancelled(cancellable)) {
            return_result(task.get(), make_error(ErrorCode::CANCELLED, "cancelled"));
            return;
        }
        if (error) {
            return_result(task.get(), std::move(*error));
            return;
        }
        const auto git = find_git();
        if (!git) {
            return_result(task.get(),
                          make_error(ErrorCode::NOT_SUPPORTED, "git not found in PATH"));
            return;
        }

        args.front() = *git;
        auto state = std::make_unique<GitRequest>(std::move(args), parser, cancellable);
        state->submitted_.store(true, std::memory_order_release);
        g_task_set_task_data(task.get(), state.release(), [](gpointer data) {
            const std::unique_ptr<GitRequest> owned(static_cast<GitRequest *>(data));
            // GLib may drop its last task reference on the worker after main-context delivery.
            g_assert_true(owned->delivered_.load(std::memory_order_acquire));
        });
        g_task_run_in_thread(task.get(), work);
    }

  private:
    struct Reply {
        Slot done;
        GObjectPtr<GCancellable> cancellable;
    };

    static void work(GTask *task, gpointer, gpointer data, GCancellable *) {
        auto &self = *static_cast<GitRequest *>(data);
        g_assert_true(self.submitted_.load(std::memory_order_acquire));
        return_result(task, run_git(self.args_, self.env_.get(), self.limits_, self.cancellable_,
                                    self.parser_));
    }

    static void return_result(GTask *task, core::Result<T> result) {
        auto value = std::make_unique<core::Result<T>>(std::move(result));
        auto *self = static_cast<GitRequest *>(g_task_get_task_data(task));
        if (self) {
            self->returned_.store(true, std::memory_order_release);
        }
        g_task_return_pointer(task, value.release(), [](gpointer data) {
            const std::unique_ptr<core::Result<T>> owned(static_cast<core::Result<T> *>(data));
        });
    }

    static void on_done(GObject *, GAsyncResult *result, gpointer data) {
        const std::unique_ptr<Reply> reply(static_cast<Reply *>(data));
        auto *task = G_TASK(result);
        auto *self = static_cast<GitRequest *>(g_task_get_task_data(task));
        if (self) {
            g_assert_true(self->returned_.load(std::memory_order_acquire));
            self->delivered_.store(true, std::memory_order_release);
        }
        const std::unique_ptr<core::Result<T>> completion(
            static_cast<core::Result<T> *>(g_task_propagate_pointer(task, nullptr)));
        if (cancelled(reply->cancellable.get())) {
            reply->done(make_error(ErrorCode::CANCELLED, "cancelled"));
        } else {
            reply->done(std::move(*completion));
        }
    }

    std::vector<std::string> args_;
    Parser parser_;
    GCancellable *cancellable_;
    Environment env_ = git_environment();
    const GitLimits limits_ = git_limits;
    std::atomic<bool> submitted_{false};
    std::atomic<bool> returned_{false};
    std::atomic<bool> delivered_{false};
};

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
    GitRequest<Status>::start(
        {"", "-C", repo_root, "--no-optional-locks", "-c", "core.fsmonitor=false", "-c",
         "core.quotepath=false", "-c", "color.ui=false", "status", "--porcelain=v2", "-z",
         "--branch", "--untracked-files=normal"},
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
    GitRequest<std::vector<Commit>>::start(std::move(args),
                                           cancellable ? cancellable->gobj() : nullptr,
                                           std::move(done), parse_log, validate_log(query));
}

} // namespace filescope::dev
