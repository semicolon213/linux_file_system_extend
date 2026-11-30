#pragma once

#include <cerrno>
#include <memory>
#include <spawn.h>
#include <sys/wait.h>

#include <gio/gio.h>

namespace filescope::dev::detail {

template <typename T> using GObjectPtr = std::unique_ptr<T, decltype(&g_object_unref)>;

class SpawnActions {
  public:
    SpawnActions() noexcept : error(posix_spawn_file_actions_init(&actions)) {}
    ~SpawnActions() {
        if (error == 0) {
            posix_spawn_file_actions_destroy(&actions);
        }
    }
    SpawnActions(const SpawnActions &) = delete;
    SpawnActions &operator=(const SpawnActions &) = delete;

    posix_spawn_file_actions_t actions{};
    const int error;
};

inline pid_t wait_child(pid_t child, int &status, int options) noexcept {
    pid_t result;
    do {
        result = waitpid(child, &status, options);
    } while (result < 0 && errno == EINTR);
    return result;
}

} // namespace filescope::dev::detail
