#include "disk/disk_testing.hpp"

#include <cerrno>
#include <fstream>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#include <glibmm.h>

#include "test_support.hpp"

namespace {

namespace disk = filescope::disk;
using filescope::core::ErrorCode;

void write_file(const std::string &path, std::string_view contents) {
    std::ofstream file(path, std::ios::binary);
    file << contents;
    file.close();
    g_assert_true(static_cast<bool>(file));
}

disk::DuplicateReport scan(disk::DuplicateOptions options) {
    disk::DuplicateFinder finder;
    std::optional<disk::DuplicateReport> report;
    const auto started = finder.start(std::move(options));
    g_assert_true(started.ok());
    finder.signal_done().connect([&](auto id, const auto &result) {
        g_assert_cmpuint(id, ==, started.value());
        g_assert_true(result.ok());
        g_assert_false(report.has_value());
        report = result.value();
    });
    g_assert_true(filescope::test::wait_until([&] { return report.has_value(); }, 5000));
    if (report) {
        return std::move(*report);
    }
    g_assert_not_reached();
}

void test_duplicates() {
    const filescope::test::TestEnvironment env;
    const auto root = env.root() + "/fixture";
    g_assert_cmpint(mkdir(root.c_str(), 0700), ==, 0);
    g_assert_cmpint(mkdir((root + "/sub").c_str(), 0700), ==, 0);
    const std::vector<std::string> expected{root + "/a", root + "/b", root + "/sub/c"};
    for (const auto &path : expected) {
        write_file(path, "same text");
    }
    write_file(root + "/short-x", "xxxxx");
    write_file(root + "/short-y", "yyyyy");

    constexpr std::size_t mib = std::size_t{1024} * 1024;
    constexpr std::size_t prefix = std::size_t{64} * 1024;
    std::string large(mib, 'x');
    write_file(root + "/prefix-x", large);
    large.back() = 'y';
    write_file(root + "/prefix-y", large);
    const std::string identical(prefix + 1, 'z');
    write_file(root + "/large-a", identical);
    write_file(root + "/large-b", identical);

    const auto hard = root + "/hard-a";
    write_file(hard, "hard links!");
    g_assert_cmpint(link(hard.c_str(), (root + "/hard-b").c_str()), ==, 0);
    write_file(root + "/zero-a", "");
    write_file(root + "/zero-b", "");

    disk::DuplicateOptions options{root};
    options.min_size = 0;
    const auto report = scan(options);
    g_assert_cmpuint(report.files_scanned, ==, 10);
    g_assert_cmpuint(report.files_hashed, ==, 9);
    g_assert_cmpuint(report.bytes_hashed, ==,
                     3 * 9 + 2 * 5 + 4 * prefix + 2 * mib + 2 * (prefix + 1));
    g_assert_cmpuint(report.groups.size(), ==, 2);
    g_assert_cmpuint(report.group_count, ==, 2);
    g_assert_cmpuint(report.hardlinks_skipped, ==, 1);
    g_assert_cmpuint(report.errors, ==, 0);
    g_assert_cmpuint(report.changed_during_scan, ==, 0);
    g_assert_cmpuint(report.wasted_bytes, ==, prefix + 1 + 18);
    const auto &large_group = report.groups[0];
    g_assert_cmpuint(large_group.size, ==, prefix + 1);
    g_assert_cmpuint(large_group.wasted_bytes, ==, prefix + 1);
    g_assert_true(large_group.paths ==
                  (std::vector<std::string>{root + "/large-a", root + "/large-b"}));
    const auto expected_large =
        Glib::Checksum::compute_checksum(Glib::Checksum::CHECKSUM_SHA256, identical);
    g_assert_cmpstr(large_group.sha256.c_str(), ==, expected_large.c_str());
    const auto &small = report.groups[1];
    g_assert_cmpuint(small.size, ==, 9);
    g_assert_cmpuint(small.wasted_bytes, ==, 18);
    g_assert_true(small.paths == expected);
    const auto expected_small =
        Glib::Checksum::compute_checksum(Glib::Checksum::CHECKSUM_SHA256, "same text");
    g_assert_cmpstr(small.sha256.c_str(), ==, expected_small.c_str());

    options.max_groups = 1;
    const auto capped = scan(options);
    g_assert_cmpuint(capped.groups.size(), ==, 1);
    g_assert_cmpuint(capped.groups[0].size, ==, prefix + 1);
    g_assert_cmpuint(capped.group_count, ==, report.group_count);
    g_assert_cmpuint(capped.wasted_bytes, ==, report.wasted_bytes);

    options.min_size = 4096;
    const auto filtered = scan(options);
    g_assert_cmpuint(filtered.group_count, ==, 1);
    g_assert_cmpuint(filtered.files_scanned, ==, 4);
    g_assert_cmpuint(filtered.groups[0].size, ==, prefix + 1);
}

void test_changed() {
    const filescope::test::TestEnvironment env;
    const auto changed = env.root() + "/changed";
    const std::string contents(std::size_t{128} * 1024, 'x');
    write_file(changed, contents);
    write_file(env.root() + "/stable-a", contents);
    write_file(env.root() + "/stable-b", contents);
    disk::testing::set_hash_hook([&](const auto &path, auto stage) {
        if (path == changed && stage == disk::DuplicateStage::FULL_HASH) {
            std::ofstream file(path, std::ios::app | std::ios::binary);
            file.put('y');
            file.close();
            g_assert_true(static_cast<bool>(file));
        }
    });
    const auto report = scan({env.root()});
    disk::testing::set_hash_hook();
    g_assert_cmpuint(report.changed_during_scan, ==, 1);
    g_assert_cmpuint(report.group_count, ==, 1);
    g_assert_true(report.groups[0].paths ==
                  (std::vector<std::string>{env.root() + "/stable-a", env.root() + "/stable-b"}));
}

void test_walk_rules() {
    const filescope::test::TestEnvironment env;
    const auto root = env.root() + "/fixture";
    const auto denied = root + "/denied";
    const auto mount = root + "/mount";
    const auto broken = root + "/error";
    const auto hidden = root + "/.hidden";
    for (const auto &dir : {root, denied, mount, broken, hidden}) {
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
    }
    for (const auto &file : {denied + "/hidden", mount + "/hidden", broken + "/hidden",
                             hidden + "/hidden", root + "/.file", root + "/a", root + "/b"}) {
        write_file(file, "same");
    }
    g_assert_cmpint(mkfifo((root + "/fifo").c_str(), 0600), ==, 0);
    g_assert_cmpint(symlink(".", (root + "/loop").c_str()), ==, 0);
    g_assert_cmpint(symlink("a", (root + "/link").c_str()), ==, 0);
    g_assert_cmpint(chmod(denied.c_str(), 0000), ==, 0);

    struct stat status {};
    g_assert_cmpint(stat(root.c_str(), &status), ==, 0);
    bool entered_mount = false;
    disk::testing::set_walk_hooks({{mount, status.st_dev + 1}}, [&](const auto &path) {
        entered_mount |= path == mount;
        if (path == denied && geteuid() == 0) {
            return EACCES;
        }
        return path == broken ? EIO : 0;
    });
    const auto report = scan({root, 1, false});
    disk::testing::set_walk_hooks();
    g_assert_cmpint(chmod(denied.c_str(), 0700), ==, 0);
    g_assert_false(entered_mount);
    g_assert_true(report.denied == std::vector<std::string>{denied});
    g_assert_false(report.denied_more);
    g_assert_cmpuint(report.errors, ==, 1);
    g_assert_cmpuint(report.files_scanned, ==, 2);
    g_assert_cmpuint(report.group_count, ==, 1);
    g_assert_true(report.groups[0].paths == (std::vector<std::string>{root + "/a", root + "/b"}));
}

void test_validation() {
    const filescope::test::TestEnvironment env;
    const auto file = env.root() + "/file";
    write_file(file, "x");
    const auto link = env.root() + "/link";
    g_assert_cmpint(symlink("config", link.c_str()), ==, 0);
    disk::DuplicateFinder finder;
    g_assert_true(finder.start({"relative"}).error().code == ErrorCode::INVALID_PATH);
    g_assert_true(finder.start({env.root() + "/missing"}).error().code == ErrorCode::NOT_FOUND);
    g_assert_true(finder.start({file}).error().code == ErrorCode::NOT_DIRECTORY);
    g_assert_true(finder.start({link + "/"}).error().code == ErrorCode::NOT_DIRECTORY);
    g_assert_false(finder.start({env.root(), 1, true, 0}).ok());
    g_assert_false(finder.start({env.root(), 1, true, 10001}).ok());
    g_assert_false(finder.start({env.root(), 1, true, 1, 4095}).ok());
    g_assert_false(finder.start({env.root(), 1, true, 1, 1024U * 1024U + 1}).ok());
    g_assert_false(finder.cancel(0));
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/duplicates/fixture", test_duplicates);
    g_test_add_func("/disk/duplicates/changed", test_changed);
    g_test_add_func("/disk/duplicates/walk", test_walk_rules);
    g_test_add_func("/disk/duplicates/validation", test_validation);
    return g_test_run();
}
