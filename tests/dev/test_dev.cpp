#include "dev/dev.hpp"
#include "dev/dev_testing.hpp"
#include "test_support.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>

#include <glibmm.h>

namespace {

namespace dev = filescope::dev;
namespace fs = std::filesystem;

std::string golden(const char *name) {
    std::ifstream stream(fs::path(FILESCOPE_DEV_GOLDEN) / name, std::ios::binary);
    g_assert_true(stream.is_open());
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void status_golden() {
    const auto parsed = dev::parse_status_v2(golden("status-v2.bin"));
    g_assert_true(parsed.ok());
    const auto &status = parsed.value();
    g_assert_cmpstr(status.branch.head.c_str(), ==, "main");
    g_assert_cmpstr(status.branch.upstream.c_str(), ==, "origin/main");
    g_assert_cmpstr(status.branch.oid.c_str(), ==, "0123456789012345678901234567890123456789");
    g_assert_true(status.branch.ahead == 3);
    g_assert_true(status.branch.behind == 1);
    g_assert_false(status.branch.detached);
    g_assert_cmpuint(status.entries.size(), ==, 5);

    g_assert_true(status.entries[0].path == "with space\xff");
    g_assert_true(status.entries[0].index == dev::Change::UNMODIFIED);
    g_assert_true(status.entries[0].worktree == dev::Change::MODIFIED);
    g_assert_true(status.entries[1].path == "new name");
    g_assert_true(status.entries[1].orig_path == "old name");
    g_assert_true(status.entries[1].index == dev::Change::RENAMED);
    g_assert_true(status.entries[2].unmerged);
    g_assert_true(status.entries[2].index == dev::Change::UPDATED_UNMERGED);
    g_assert_true(status.entries[2].worktree == dev::Change::UPDATED_UNMERGED);
    g_assert_true(status.entries[3].untracked);
    g_assert_true(status.entries[4].ignored);

    const auto detached = dev::parse_status_v2(golden("status-detached.bin"));
    g_assert_true(detached.ok());
    g_assert_true(detached.value().branch.detached);
    g_assert_true(detached.value().branch.head.empty());
    g_assert_false(detached.value().branch.ahead.has_value());
    const auto initial = dev::parse_status_v2(golden("status-initial.bin"));
    g_assert_true(initial.ok());
    g_assert_true(initial.value().branch.oid.empty());
    g_assert_true(initial.value().branch.head == "main");
    g_assert_false(initial.value().branch.behind.has_value());
}

void malformed_status() {
    const auto truncated = dev::parse_status_v2(golden("status-truncated.bin"));
    g_assert_false(truncated.ok());
    g_assert_true(truncated.error().code == filescope::core::ErrorCode::FAILED);
    g_assert_true(truncated.error().message.find("byte 5") != std::string::npos);
    g_assert_false(dev::parse_status_v2(std::string_view("x anything\0", 11)).ok());
    g_assert_false(dev::parse_status_v2(std::string_view("1 Z. sub\0", 9)).ok());
    g_assert_false(dev::parse_status_v2(std::string_view("? \0", 3)).ok());
    auto normal = golden("status-v2.bin");
    const auto original = normal.find("old name");
    g_assert_cmpuint(original, !=, std::string::npos);
    normal.resize(original);
    g_assert_false(dev::parse_status_v2(normal).ok());
}

void log_golden() {
    const auto parsed = dev::parse_log(golden("log.bin"));
    g_assert_true(parsed.ok());
    const auto &commits = parsed.value();
    g_assert_cmpuint(commits.size(), ==, 2);
    g_assert_true(commits[0].hash == "0123456789012345678901234567890123456789");
    g_assert_true(commits[0].author == "Some\xff Author");
    g_assert_cmpint(commits[0].time_s, ==, 1700000000);
    g_assert_true(commits[0].subject == "two words\tand a tab");
    g_assert_cmpuint(commits[1].hash.size(), ==, 64);
    g_assert_true(commits[1].subject == "subject\x1f"
                                        "with separator");
    const auto empty = dev::parse_log(golden("log-empty.bin"));
    g_assert_true(empty.ok());
    g_assert_true(empty.value().empty());
    const auto malformed = dev::parse_log(golden("log-truncated.bin"));
    g_assert_false(malformed.ok());
    g_assert_true(malformed.error().code == filescope::core::ErrorCode::FAILED);
    g_assert_true(malformed.error().message.find("byte 0") != std::string::npos);
    g_assert_false(dev::parse_log("0123456789012345678901234567890123456789\x1f"
                                  "name\x1f"
                                  "12s\x1f"
                                  "subject\x1e")
                       .ok());
}

void discovery() {
    const filescope::test::TestEnvironment env;
    const auto plain = env.root() + "/plain";
    const auto repo = plain + "/repo";
    const auto child = repo + "/a/b";
    fs::create_directories(child);
    fs::create_directory(repo + "/.git");
    g_assert_true(dev::find_git_root(child).value() == repo);

    dev::testing::set_devices({{child, 1}, {repo + "/a", 1}, {repo, 2}});
    g_assert_false(dev::find_git_root(child).value().has_value());
    dev::testing::set_devices({});

    fs::remove(repo + "/.git");
    std::ofstream(repo + "/.git") << "gitdir: elsewhere\n";
    g_assert_true(dev::find_git_root(child).value() == repo);
    std::ofstream(repo + "/.git") << "bad marker\n";
    g_assert_false(dev::find_git_root(child).value().has_value());
    fs::remove(repo + "/.git");
    fs::create_directory_symlink(child, repo + "/.git");
    g_assert_false(dev::find_git_root(child).value().has_value());
    g_assert_false(dev::find_git_root(plain).value().has_value());
    const auto relative = dev::find_git_root("relative");
    g_assert_false(relative.ok());
    g_assert_true(relative.error().code == filescope::core::ErrorCode::INVALID_PATH);

    std::ofstream(child + "/Cargo.toml") << '\n';
    g_assert_true(dev::detect_project(repo).value().empty());
    std::ofstream(repo + "/package.json") << "{}";
    std::ofstream(repo + "/CMakeLists.txt") << '\n';
    g_assert_true(dev::detect_project(repo).value() ==
                  (std::vector{dev::ProjectKind::CMAKE, dev::ProjectKind::NODE}));
    std::ofstream(repo + "/Makefile") << '\n';
    std::ofstream(repo + "/GNUmakefile") << '\n';
    g_assert_true(
        dev::detect_project(repo).value() ==
        (std::vector{dev::ProjectKind::CMAKE, dev::ProjectKind::MAKE, dev::ProjectKind::NODE}));
    if (geteuid() != 0) {
        fs::permissions(child, fs::perms::none);
        const auto denied = dev::detect_project(child);
        g_assert_false(denied.ok());
        g_assert_true(denied.error().code == filescope::core::ErrorCode::PERMISSION_DENIED);
        g_assert_false(dev::find_git_root(child).value().has_value());
        fs::permissions(child, fs::perms::owner_all);
    }
}

} // namespace

int main(int argc, char **argv) {
    Glib::init();
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/dev/status-golden", status_golden);
    g_test_add_func("/dev/malformed-status", malformed_status);
    g_test_add_func("/dev/log-golden", log_golden);
    g_test_add_func("/dev/discovery", discovery);
    return g_test_run();
}
