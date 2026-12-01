#pragma once

#include "core/error.hpp"

#include <atomic>
#include <exception>
#include <memory>
#include <optional>
#include <utility>

#include <gio/gio.h>
#include <giomm/cancellable.h>

namespace filescope::ui {

// Cancel on the main context before destroying an object captured by finish.
template <typename Work, typename Finish>
void run_worker_task(const Glib::RefPtr<Gio::Cancellable> &cancel, Work work, Finish finish) {
    using Result = decltype(work(cancel->gobj()));
    struct Request {
        Work work;
        Finish finish;
        std::optional<Result> result;
        std::atomic<bool> submitted{false};
        std::atomic<bool> completed{false};

        Request(Work work, Finish finish) : work(std::move(work)), finish(std::move(finish)) {}
    };
    auto request = std::make_unique<Request>(std::move(work), std::move(finish));
    auto *task = g_task_new(
        nullptr, cancel->gobj(),
        [](GObject *, GAsyncResult *result, gpointer) {
            auto *task = G_TASK(result);
            auto &request = *static_cast<Request *>(g_task_get_task_data(task));
            g_assert_true(request.completed.load(std::memory_order_acquire));
            if (g_task_propagate_boolean(task, nullptr)) {
                request.finish(std::move(*request.result));
            }
        },
        nullptr);
    request->submitted.store(true, std::memory_order_release);
    g_task_set_task_data(task, request.release(), [](gpointer ptr) {
        const std::unique_ptr<Request> owned(static_cast<Request *>(ptr));
    });
    g_task_run_in_thread(task, [](GTask *task, gpointer, gpointer data, GCancellable *cancel) {
        auto &request = *static_cast<Request *>(data);
        g_assert_true(request.submitted.load(std::memory_order_acquire));
        try {
            if (!g_cancellable_is_cancelled(cancel)) {
                request.result.emplace(request.work(cancel));
            }
        } catch (const Glib::Error &error) {
            request.result.emplace(core::error_from_glib(error));
        } catch (const std::exception &error) {
            request.result.emplace(core::make_error(core::ErrorCode::FAILED, error.what()));
        }
        request.completed.store(true, std::memory_order_release);
        g_task_return_boolean(task, true);
    });
    g_object_unref(task);
}

} // namespace filescope::ui
