#include "dev.hpp"

#include "core/path.hpp"
#include "dev_internal.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>

namespace filescope::dev {
namespace {

using core::ErrorCode;
using core::make_error;
using detail::GObjectPtr;
using SourcePtr = std::unique_ptr<GSource, decltype(&g_source_unref)>;

struct GitLimits {
    std::chrono::milliseconds timeout{10000};
    std::size_t stdout_bytes = std::size_t{16} * 1024U * 1024U;
};

thread_local GitLimits git_limits;
constexpr std::size_t read_size = 8192;
constexpr std::size_t error_limit = 200;

template <typename T> class GitRequest {
  public:
    using Slot = sigc::slot<void(core::Result<T>)>;
    using Parser = core::Result<T> (*)(std::string_view);

    explicit GitRequest(Parser parser) : parser_(parser) {}

    static void start(std::vector<std::string> args, GCancellable *cancellable, Slot done,
                      Parser parser, std::optional<core::Error> error) {
        const GObjectPtr<GTask> task(g_task_new(nullptr, cancellable, on_done,
                                                std::make_unique<Slot>(std::move(done)).release()),
                                     g_object_unref);

        if (g_task_return_error_if_cancelled(task.get())) {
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
        std::vector<const char *> argv;
        argv.reserve(args.size() + 1);
        for (const auto &arg : args) {
            argv.push_back(arg.c_str());
        }
        argv.push_back(nullptr);

        auto state = std::make_unique<GitRequest>(parser);
        auto *request = state.get();
        g_task_set_task_data(task.get(), state.release(), [](gpointer data) {
            const std::unique_ptr<GitRequest> owned(static_cast<GitRequest *>(data));
        });
        request->launch(task.get(), argv.data(), cancellable);
    }

  private:
    void launch(GTask *task, const char *const *argv, GCancellable *cancellable) {
        constexpr auto pipes = G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE;
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- GLib allows bit flags.
        const auto flags = static_cast<GSubprocessFlags>(pipes);
        const GObjectPtr<GSubprocessLauncher> launcher(g_subprocess_launcher_new(flags),
                                                       g_object_unref);
        g_subprocess_launcher_setenv(launcher.get(), "LC_ALL", "C", TRUE);
        g_subprocess_launcher_setenv(launcher.get(), "GIT_TERMINAL_PROMPT", "0", TRUE);
        g_subprocess_launcher_setenv(launcher.get(), "GIT_OPTIONAL_LOCKS", "0", TRUE);
        for (const auto *name :
             {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_CEILING_DIRECTORIES"}) {
            g_subprocess_launcher_unsetenv(launcher.get(), name);
        }

        GError *error = nullptr;
        process_.reset(g_subprocess_launcher_spawnv(launcher.get(), argv, &error));
        if (!process_) {
            return_result(task, detail::consume_error(error));
            return;
        }

        timeout_.reset(g_timeout_source_new(static_cast<guint>(limits_.timeout.count())));
        g_source_set_callback(timeout_.get(), on_timeout, task, nullptr);
        g_source_attach(timeout_.get(), g_task_get_context(task));
        if (cancellable) {
            cancellation_.reset(g_cancellable_source_new(cancellable));
            g_source_set_callback(cancellation_.get(), G_SOURCE_FUNC(on_cancel), task, nullptr);
            g_source_attach(cancellation_.get(), g_task_get_context(task));
        }

        read_pipe(task, g_subprocess_get_stdout_pipe(process_.get()));
        read_pipe(task, g_subprocess_get_stderr_pipe(process_.get()));
        g_subprocess_wait_async(process_.get(), nullptr, on_wait, g_object_ref(task));
    }

    static GitRequest &request(GTask *task) {
        return *static_cast<GitRequest *>(g_task_get_task_data(task));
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
        const std::unique_ptr<Slot> done(static_cast<Slot *>(data));
        auto *task = G_TASK(result);
        auto *self = static_cast<GitRequest *>(g_task_get_task_data(task));
        if (self) {
            g_assert_true(self->returned_.load(std::memory_order_acquire));
        }
        GError *error = nullptr;
        const std::unique_ptr<core::Result<T>> completion(
            static_cast<core::Result<T> *>(g_task_propagate_pointer(task, &error)));
        if (error) {
            (*done)(detail::consume_error(error));
        } else {
            (*done)(std::move(*completion));
        }
    }

    void stop(core::Error error) {
        if (!error_) {
            error_ = std::move(error);
            g_subprocess_force_exit(process_.get());
            g_cancellable_cancel(read_cancel_.get());
        }
    }

    static gboolean on_timeout(gpointer data) {
        request(G_TASK(data)).stop(make_error(ErrorCode::FAILED, "timeout"));
        return G_SOURCE_REMOVE;
    }

    static gboolean on_cancel(GCancellable *, gpointer data) {
        request(G_TASK(data)).stop(make_error(ErrorCode::CANCELLED, "cancelled"));
        return G_SOURCE_REMOVE;
    }

    void read_pipe(GTask *task, GInputStream *pipe) {
        auto *context = g_task_get_context(task);
        g_main_context_push_thread_default(context);
        g_input_stream_read_bytes_async(pipe, read_size, G_PRIORITY_DEFAULT, read_cancel_.get(),
                                        on_read, g_object_ref(task));
        g_main_context_pop_thread_default(context);
    }

    static void on_read(GObject *source, GAsyncResult *result, gpointer data) {
        const GObjectPtr<GTask> task(G_TASK(data), g_object_unref);
        auto &self = request(task.get());
        auto *pipe = G_INPUT_STREAM(source);
        GError *error = nullptr;
        const std::unique_ptr<GBytes, decltype(&g_bytes_unref)> bytes(
            g_input_stream_read_bytes_finish(pipe, result, &error), g_bytes_unref);
        if (!bytes) {
            self.stop(detail::consume_error(error));
        } else if (!self.error_ && g_bytes_get_size(bytes.get()) != 0) {
            gsize size = 0;
            const auto *chunk = static_cast<const char *>(g_bytes_get_data(bytes.get(), &size));
            if (pipe == g_subprocess_get_stdout_pipe(self.process_.get())) {
                if (size > self.limits_.stdout_bytes - self.output_.size()) {
                    self.stop(make_error(ErrorCode::TOO_LARGE, "git stdout exceeds limit"));
                } else {
                    self.output_.append(chunk, size);
                }
            } else if (!self.stderr_complete_) {
                const auto line_end = std::string_view(chunk, size).find('\n');
                self.stderr_.append(chunk,
                                    std::min({size, line_end, error_limit - self.stderr_.size()}));
                self.stderr_complete_ =
                    line_end != std::string_view::npos || self.stderr_.size() == error_limit;
            }
            if (!self.error_) {
                self.read_pipe(task.get(), pipe);
                return;
            }
        }
        self.finished(task.get());
    }

    static void on_wait(GObject *source, GAsyncResult *result, gpointer data) {
        const GObjectPtr<GTask> task(G_TASK(data), g_object_unref);
        auto &self = request(task.get());
        GError *error = nullptr;
        if (!g_subprocess_wait_finish(G_SUBPROCESS(source), result, &error)) {
            self.stop(detail::consume_error(error));
        }
        self.finished(task.get());
    }

    void finished(GTask *task) {
        if (--pending_ != 0) {
            return;
        }
        g_source_destroy(timeout_.get());
        if (cancellation_) {
            g_source_destroy(cancellation_.get());
        }

        if (error_) {
            return_result(task, std::move(*error_));
        } else if (!g_subprocess_get_successful(process_.get())) {
            return_result(task, make_error(ErrorCode::FAILED, std::move(stderr_)));
        } else {
            submitted_.store(true, std::memory_order_release);
            g_task_run_in_thread(task, parse_output);
        }
    }

    static void parse_output(GTask *task, gpointer, gpointer data, GCancellable *cancellable) {
        const auto &self = *static_cast<GitRequest *>(data);
        g_assert_true(self.submitted_.load(std::memory_order_acquire));
        if (cancellable && g_cancellable_is_cancelled(cancellable)) {
            return_result(task, make_error(ErrorCode::CANCELLED, "cancelled"));
        } else {
            return_result(task, self.parser_(self.output_));
        }
    }

    Parser parser_;
    const GitLimits limits_ = git_limits;
    GObjectPtr<GSubprocess> process_{nullptr, g_object_unref};
    GObjectPtr<GCancellable> read_cancel_{g_cancellable_new(), g_object_unref};
    SourcePtr timeout_{nullptr, g_source_unref};
    SourcePtr cancellation_{nullptr, g_source_unref};
    std::optional<core::Error> error_;
    std::string output_;
    std::string stderr_;
    bool stderr_complete_ = false;
    unsigned pending_ = 3;
    std::atomic<bool> submitted_{false};
    std::atomic<bool> returned_{false};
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

void set_git_limits(std::chrono::milliseconds timeout, std::size_t stdout_bytes) {
    git_limits = {timeout, stdout_bytes};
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
