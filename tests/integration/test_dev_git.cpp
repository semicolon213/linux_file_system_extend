#include "dev/dev.hpp"
#include "dev/dev_testing.hpp"
#include "test_support.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

#include <giomm/init.h>
#include <glib.h>

namespace {

namespace core = filescope::core;
namespace dev = filescope::dev;
namespace fs = std::filesystem;
using filescope::test::wait_until;

template <typename T, typename Start> core::Result<T> await(Start start) {
    std::optional<core::Result<T>> result;
    const auto thread = std::this_thread::get_id();
    start([&](core::Result<T> value) {
        g_assert_true(std::this_thread::get_id() == thread);
        g_assert_false(result.has_value());
        result.emplace(std::move(value));
    });
    g_assert_false(result.has_value());
    if (!wait_until([&] { return result.has_value(); }, 5000) || !result) {
        g_error("dev request did not complete");
    }
    return std::move(*result);
}

core::Result<dev::Status> status(const std::string &repo) {
    return await<dev::Status>(
        [&](dev::StatusSlot done) { dev::status_async(repo, {}, std::move(done)); });
}

core::Result<std::vector<dev::Commit>> log(dev::LogQuery query) {
    return await<std::vector<dev::Commit>>(
        [&](dev::LogSlot done) { dev::log_async(std::move(query), {}, std::move(done)); });
}

template <typename T> void assert_error(const core::Result<T> &result, core::ErrorCode code) {
    g_assert_false(result.ok());
    g_assert_true(result.error().code == code);
}

void write_file(const fs::path &path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    g_assert_true(out.good());
}

std::string read_file(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_script(const std::string &path, const std::string &body) {
    write_file(path, "#!/bin/sh\n" + body);
    fs::permissions(path, fs::perms::owner_all);
}

void git(const std::string &exe, const std::string &repo,
         std::initializer_list<const char *> args) {
    const std::string identity = "user.name=t";
    const std::string email = "user.email=t@t";
    auto argv = std::vector<char *>{const_cast<char *>(exe.c_str()),      const_cast<char *>("-C"),
                                    const_cast<char *>(repo.c_str()),     const_cast<char *>("-c"),
                                    const_cast<char *>(identity.c_str()), const_cast<char *>("-c"),
                                    const_cast<char *>(email.c_str())};
    for (const auto *arg : args) {
        argv.push_back(const_cast<char *>(arg));
    }
    argv.push_back(nullptr);
    int exit_status = -1;
    GError *error = nullptr;
    const auto ran = g_spawn_sync(nullptr, argv.data(), nullptr, G_SPAWN_STDOUT_TO_DEV_NULL,
                                  nullptr, nullptr, nullptr, nullptr, &exit_status, &error);
    g_assert_no_error(error);
    g_assert_true(ran);
    g_assert_true(g_spawn_check_wait_status(exit_status, &error));
    g_assert_no_error(error);
}

void real_git(const std::string &root) {
    const auto git_exe = dev::find_git();
    if (!git_exe) {
        g_print("NOT_RUN: real git fixtures require git in PATH\n");
        return;
    }
    const auto &exe = *git_exe;
    const auto repo = root + "/repo $(touch pwned); ' \"";
    const auto other = root + "/other";
    fs::create_directory(repo);
    fs::create_directory(other);
    git(exe, repo, {"init", "-b", "main"});
    git(exe, other, {"init", "-b", "other"});
    write_file(repo + "/modified", "original\n");
    write_file(repo + "/old name", "rename me\n");
    git(exe, repo, {"add", "."});
    git(exe, repo, {"commit", "-m", "initial commit"});

    write_file(repo + "/modified", "changed\n");
    write_file(repo + "/added", "new\n");
    git(exe, repo, {"add", "added"});
    git(exe, repo, {"mv", "old name", "new name"});
    write_file(repo + "/untracked", "working tree\n");
    const auto fsmonitor = root + "/monitor";
    write_script(fsmonitor, "printf x > \"$HOME/monitor-ran\"\n");
    git(exe, repo, {"config", "core.fsmonitor", fsmonitor.c_str()});
    setenv("GIT_DIR", (other + "/.git").c_str(), 1);
    setenv("GIT_WORK_TREE", other.c_str(), 1);
    setenv("GIT_INDEX_FILE", (other + "/.git/index").c_str(), 1);
    setenv("GIT_CEILING_DIRECTORIES", repo.c_str(), 1);

    const auto changes = status(repo);
    g_assert_true(changes.ok());
    g_assert_true(changes.value().branch.head == "main");
    const auto &entries = changes.value().entries;
    g_assert_cmpuint(entries.size(), ==, 4);
    auto entry = [&](std::string_view path) -> const dev::StatusEntry & {
        for (const auto &item : entries) {
            if (item.path == path) {
                return item;
            }
        }
        g_error("expected status entry missing");
    };
    g_assert_true(entry("modified").worktree == dev::Change::MODIFIED);
    g_assert_true(entry("added").index == dev::Change::ADDED);
    g_assert_true(entry("untracked").untracked);
    g_assert_true(entry("new name").index == dev::Change::RENAMED);
    g_assert_true(entry("new name").orig_path == "old name");
    g_assert_false(fs::exists(root + "/pwned"));
    g_assert_false(fs::exists(repo + "/pwned"));
    g_assert_false(fs::exists(root + "/monitor-ran"));

    const auto first = log({repo, {}, 1});
    g_assert_true(first.ok());
    g_assert_cmpuint(first.value().size(), ==, 1);
    g_assert_true(first.value().front().subject == "initial commit");
    for (const auto *name :
         {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_CEILING_DIRECTORIES"}) {
        unsetenv(name);
    }

    git(exe, repo, {"config", "--unset", "core.fsmonitor"});
    git(exe, repo, {"commit", "-m", "second commit"});
    git(exe, repo, {"add", "modified"});
    git(exe, repo, {"commit", "-m", "third commit"});
    git(exe, repo, {"checkout", "--detach"});

    const auto detached = status(repo);
    g_assert_true(detached.ok());
    g_assert_true(detached.value().branch.detached);
    g_assert_true(detached.value().branch.head.empty());

    const auto commits = log({repo, {}, 3});
    g_assert_true(commits.ok());
    g_assert_cmpuint(commits.value().size(), ==, 3);
    g_assert_true(commits.value()[0].subject == "third commit");
    g_assert_true(commits.value()[1].subject == "second commit");
    g_assert_true(commits.value()[2].subject == "initial commit");
    g_assert_true(commits.value()[0].author == "t");
    const auto two = log({repo, {}, 2});
    g_assert_true(two.ok());
    g_assert_cmpuint(two.value().size(), ==, 2);
    const auto filtered = log({repo, repo + "/modified", 200});
    g_assert_true(filtered.ok());
    g_assert_cmpuint(filtered.value().size(), ==, 2);
    g_assert_true(filtered.value()[0].subject == "third commit");
    g_assert_true(filtered.value()[1].subject == "initial commit");
    const auto without_commits = log({repo, repo + "/untracked", 200});
    g_assert_true(without_commits.ok());
    g_assert_true(without_commits.value().empty());

    const auto not_repo = status(root);
    assert_error(not_repo, core::ErrorCode::FAILED);
    g_assert_true(not_repo.error().message.find("not a git repository") != std::string::npos);
    g_assert_true(not_repo.error().message.find('\n') == std::string::npos);
}

void fake_programs(const std::string &root) {
    const auto bin = root + "/bin";
    const auto fake_git = bin + "/git";
    fs::create_directory(bin);
    setenv("PATH", bin.c_str(), 1);
    assert_error(status(root), core::ErrorCode::NOT_SUPPORTED);
    assert_error(log({root, {}, 1}), core::ErrorCode::NOT_SUPPORTED);
    assert_error(log({root, {}, 0}), core::ErrorCode::FAILED);
    assert_error(log({root, {}, 10001}), core::ErrorCode::FAILED);
    assert_error(status("relative"), core::ErrorCode::INVALID_PATH);
    assert_error(log({root, "relative", 1}), core::ErrorCode::INVALID_PATH);

    fs::create_directory(root + "/.git");
    write_file(root + "/CMakeLists.txt", "");
    g_assert_true(dev::find_git_root(bin).value() == root);
    g_assert_true(dev::detect_project(root).value() == std::vector{dev::ProjectKind::CMAKE});

    write_script(bin + "/code", "printf '%s\\n' \"$#\" \"$1\" > \"$HOME/editor-args\"\n");
    const auto editors = dev::find_editors();
    g_assert_cmpuint(editors.size(), ==, 1);
    g_assert_true(editors.front().id == "code");
    g_assert_true(editors.front().program == bin + "/code");
    const auto path = root + "/file with space";
    g_assert_true(dev::open_in_editor("code", path).ok());
    g_assert_true(
        wait_until([&] { return read_file(root + "/editor-args") == "1\n" + path + "\n"; }, 5000));
    assert_error(dev::open_in_editor("absent", path), core::ErrorCode::NOT_FOUND);
    assert_error(dev::open_in_editor("code", "relative"), core::ErrorCode::INVALID_PATH);

    write_script(fake_git, "exec /usr/bin/head -c 16384 /dev/zero\n");
    dev::testing::set_git_limits(std::chrono::seconds(5), 8192);
    assert_error(status(root), core::ErrorCode::TOO_LARGE);
    write_script(fake_git, "printf '? one\\000'\n");
    dev::testing::set_git_limits(std::chrono::seconds(5), 6);
    g_assert_true(status(root).ok());
    write_script(fake_git, "printf '? one\\000'\nprintf xyz >&2\n");
    dev::testing::set_git_limits(std::chrono::seconds(5), 8);
    assert_error(status(root), core::ErrorCode::TOO_LARGE);

    write_script(fake_git,
                 "printf '%s\\nother line\\n' '" + std::string(240, 'x') + "' >&2\nexit 2\n");
    dev::testing::reset_git_limits();
    const auto failure = status(root);
    assert_error(failure, core::ErrorCode::FAILED);
    g_assert_true(failure.error().message == std::string(200, 'x'));

    write_script(
        fake_git,
        "printf '%s' \"$$\" > \"$HOME/git-pid\"\nexec >/dev/null 2>&1\nexec /bin/sleep 30\n");
    dev::testing::set_git_limits(std::chrono::milliseconds(500), 8192);
    const auto timeout = status(root);
    assert_error(timeout, core::ErrorCode::FAILED);
    g_assert_true(timeout.error().message == "timeout");
    const auto pid_file = root + "/git-pid";
    const auto timeout_pid = read_file(pid_file);
    g_assert_false(timeout_pid.empty());
    g_assert_false(fs::exists("/proc/" + timeout_pid));
    fs::remove(pid_file);
    dev::testing::reset_git_limits();

    const auto cancellable = Gio::Cancellable::create();
    unsigned calls = 0;
    const auto main_thread = std::this_thread::get_id();
    dev::status_async(root, cancellable, [&](const core::Result<dev::Status> &result) {
        g_assert_true(std::this_thread::get_id() == main_thread);
        assert_error(result, core::ErrorCode::CANCELLED);
        ++calls;
    });
    g_assert_true(wait_until([&] { return !read_file(pid_file).empty(); }, 5000));
    const auto cancelled_pid = read_file(pid_file);
    std::thread canceller([&] { cancellable->cancel(); });
    canceller.join();
    g_assert_true(wait_until([&] { return calls != 0; }, 5000));
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    g_assert_cmpuint(calls, ==, 1);
    g_assert_false(fs::exists("/proc/" + cancelled_pid));
    assert_error(await<dev::Status>([&](dev::StatusSlot done) {
                     dev::status_async(root, cancellable, std::move(done));
                 }),
                 core::ErrorCode::CANCELLED);
}

} // namespace

int main() try {
    Gio::init();
    const filescope::test::TestEnvironment env;
    const auto cwd = fs::current_path();
    fs::current_path(env.root());
    setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1);
    setenv("GIT_CONFIG_NOSYSTEM", "1", 1);
    real_git(env.root());
    fake_programs(env.root());
    fs::current_path(cwd);
} catch (const std::exception &error) {
    g_printerr("dev test failed: %s\n", error.what());
    return 1;
}
