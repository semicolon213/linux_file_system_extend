#include "dev.hpp"

#include "core/fd.hpp"
#include "core/path.hpp"
#include "dev_internal.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <system_error>
#include <thread>
#include <unistd.h>

#include <glibmm/miscutils.h>

namespace filescope::dev {
namespace {

thread_local std::map<std::string, std::uint64_t> test_devices;

std::optional<bool> marker_error() {
    return errno == EACCES || errno == EPERM ? std::nullopt : std::optional<bool>(false);
}

std::optional<bool> has_git_marker(int dir) {
    struct stat info {};
    if (fstatat(dir, ".git", &info, AT_SYMLINK_NOFOLLOW) != 0) {
        return marker_error();
    }
    if (S_ISDIR(info.st_mode)) {
        return true;
    }
    if (!S_ISREG(info.st_mode)) {
        return false;
    }

    const core::UniqueFd file(openat(dir, ".git", O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
    if (!file || fstat(file.get(), &info) != 0) {
        return marker_error();
    }
    if (!S_ISREG(info.st_mode)) {
        return false;
    }

    constexpr std::string_view prefix = "gitdir: ";
    std::array<char, prefix.size()> bytes{};
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto count = read(file.get(), bytes.data() + offset, bytes.size() - offset);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            return marker_error();
        }
        if (count == 0) {
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }
    return std::string_view(bytes.data(), bytes.size()) == prefix;
}

} // namespace

namespace testing {

void set_devices(std::map<std::string, std::uint64_t> devices) {
    test_devices = std::move(devices);
}

} // namespace testing

core::Result<std::optional<std::string>> find_git_root(const std::string &dir) {
    if (const auto valid = core::validate_absolute(dir); !valid) {
        return valid.error();
    }

    std::optional<std::uint64_t> device;
    for (auto path = core::canonicalize(dir);;) {
        const core::UniqueFd current(
            open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
        struct stat info {};
        if (!current || fstatat(current.get(), ".", &info, AT_SYMLINK_NOFOLLOW) != 0) {
            return std::optional<std::string>{};
        }
        const auto override = test_devices.find(path);
        const auto current_device = override == test_devices.end()
                                        ? static_cast<std::uint64_t>(info.st_dev)
                                        : override->second;
        if (device && *device != current_device) {
            return std::optional<std::string>{};
        }
        device = current_device;

        const auto marker = has_git_marker(current.get());
        if (marker.value_or(false)) {
            return std::optional<std::string>(std::move(path));
        }
        if (!marker || path == "/") {
            return std::optional<std::string>{};
        }
        path.resize(std::max<std::size_t>(1, path.find_last_of('/')));
    }
}

std::optional<std::string> find_git() {
    auto program = Glib::find_program_in_path("git");
    return program.empty() ? std::nullopt : std::optional<std::string>(std::move(program));
}

core::Result<std::vector<ProjectKind>> detect_project(const std::string &dir) {
    if (const auto valid = core::validate_absolute(dir); !valid) {
        return valid.error();
    }
    const core::UniqueFd directory(open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!directory) {
        return core::error_from_errno(errno, "open", dir);
    }

    using Kind = ProjectKind;
    const std::pair<Kind, const char *> markers[] = {
        {Kind::CMAKE, "CMakeLists.txt"},
        {Kind::MAKE, "Makefile"},
        {Kind::MAKE, "makefile"},
        {Kind::MAKE, "GNUmakefile"},
        {Kind::MESON, "meson.build"},
        {Kind::NODE, "package.json"},
        {Kind::PYTHON, "pyproject.toml"},
        {Kind::PYTHON, "setup.py"},
        {Kind::PYTHON, "requirements.txt"},
        {Kind::RUST, "Cargo.toml"},
        {Kind::GO, "go.mod"},
        {Kind::JAVA_MAVEN, "pom.xml"},
        {Kind::JAVA_GRADLE, "build.gradle"},
        {Kind::JAVA_GRADLE, "build.gradle.kts"},
        {Kind::JAVA_GRADLE, "settings.gradle"},
    };

    std::vector<Kind> result;
    for (const auto &[kind, marker] : markers) {
        if (!result.empty() && result.back() == kind) {
            continue;
        }
        struct stat info {};
        if (fstatat(directory.get(), marker, &info, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISREG(info.st_mode)) {
                result.push_back(kind);
            }
        } else if (errno != ENOENT) {
            return core::error_from_errno(errno, "fstatat", core::path_join(dir, marker));
        }
    }
    return result;
}

std::vector<Editor> find_editors() {
    const std::pair<const char *, const char *> editors[] = {
        {"code", "Visual Studio Code"},     {"codium", "VSCodium"},
        {"subl", "Sublime Text"},           {"idea", "IntelliJ IDEA"},
        {"gnome-builder", "GNOME Builder"},
    };
    std::vector<Editor> result;
    for (const auto &[id, name] : editors) {
        auto program = Glib::find_program_in_path(id);
        if (!program.empty()) {
            result.push_back({id, name, std::move(program)});
        }
    }
    return result;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters) -- public API takes an ID, then a path.
core::Result<void> open_in_editor(const std::string &editor_id, const std::string &path) {
    if (const auto valid = core::validate_absolute(path); !valid) {
        return valid.error();
    }
    const auto editors = find_editors();
    const auto editor = std::find_if(editors.begin(), editors.end(),
                                     [&](const Editor &item) { return item.id == editor_id; });
    if (editor == editors.end()) {
        return core::make_error(core::ErrorCode::NOT_FOUND, "editor not found");
    }

    detail::SpawnActions setup;
    int error = setup.error;
    for (const int fd : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO}) {
        if (error == 0) {
            const int mode = fd == STDIN_FILENO ? O_RDONLY : O_WRONLY;
            error = posix_spawn_file_actions_addopen(&setup.actions, fd, "/dev/null", mode, 0);
        }
    }
    if (error == 0) {
        error = posix_spawn_file_actions_addclosefrom_np(&setup.actions, STDERR_FILENO + 1);
    }
    auto program = editor->program;
    auto argument = path;
    char *argv[] = {program.data(), argument.data(), nullptr};
    pid_t child = -1;
    if (error == 0) {
        error = posix_spawnp(&child, argv[0], &setup.actions, nullptr, argv, environ);
    }
    if (error != 0) {
        return core::error_from_errno(error, "posix_spawnp", program);
    }

    try {
        std::thread([child] {
            int status = 0;
            detail::wait_child(child, status, 0);
        }).detach();
    } catch (const std::system_error &failure) {
        kill(child, SIGKILL);
        int status = 0;
        detail::wait_child(child, status, 0);
        return core::make_error(core::ErrorCode::FAILED, failure.what());
    }
    return {};
}

} // namespace filescope::dev
