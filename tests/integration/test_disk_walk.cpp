#include "disk/disk.hpp"
#include "disk/disk_testing.hpp"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

#include <glibmm.h>

#include "core/fd.hpp"
#include "test_support.hpp"

namespace {

namespace disk = filescope::disk;
using filescope::test::TestEnvironment;
constexpr std::size_t kMiB = std::size_t{1024} * 1024;

disk::Report analyze(disk::Options options) {
    disk::Report report;
    bool done = false;
    disk::Analyzer analyzer;
    const auto id = analyzer.start(std::move(options));
    g_assert_true(id.ok());
    analyzer.signal_done().connect([&](auto completed, const auto &value) {
        g_assert_cmpuint(completed, ==, id.value());
        g_assert_false(done);
        g_assert_true(value.ok());
        report = value.value();
        done = true;
    });
    g_assert_true(filescope::test::wait_until([&] { return done; }, 3000));
    g_assert_false(analyzer.cancel(id.value()));
    return report;
}

void make_file(const std::string &path, std::size_t bytes, bool sparse = false) {
    if (sparse) {
        const filescope::core::UniqueFd fd(
            open(path.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600));
        g_assert_true(static_cast<bool>(fd));
        g_assert_cmpint(ftruncate(fd.get(), static_cast<off_t>(bytes)), ==, 0);
    } else {
        std::ofstream output(path, std::ios::binary);
        output << std::string(bytes, 'x');
        output.close();
        g_assert_true(output.good());
    }
}

struct stat stat_file(const std::string &path) {
    struct stat status {};
    g_assert_cmpint(lstat(path.c_str(), &status), ==, 0);
    return status;
}

void check_size(disk::Size size, const std::vector<std::string> &paths) {
    std::uint64_t logical = 0;
    std::uint64_t allocated = 0;
    for (const auto &path : paths) {
        const auto status = stat_file(path);
        logical += static_cast<std::uint64_t>(status.st_size);
        allocated += static_cast<std::uint64_t>(status.st_blocks) * 512;
    }
    g_assert_cmpuint(size.logical, ==, logical);
    g_assert_cmpuint(size.allocated, ==, allocated);
}

void test_classification() {
    const TestEnvironment env;
    const auto root = env.root() + "/root";
    const std::string a = root + "/a", b = root + "/b", deep = b + "/deep", mount = root + "/m";
    const auto leaf = deep + "/leaf";
    for (const auto &dir : {root, a, b, deep, leaf, mount, root + "/.hidden"}) {
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
    }
    const auto allocated = a + "/linked", sparse = a + "/sparse.TAR.GZ";
    const auto empty = root + "/.bashrc", long_ext = a + "/a.abcdefghijklmnopq";
    const auto dangling = root + "/dangling", loop = root + "/loop";
    make_file(allocated, kMiB);
    make_file(sparse, 10 * kMiB, true);
    make_file(empty, 0);
    make_file(long_ext, 0);
    make_file(a + "/noext", 4096);
    make_file(mount + "/ignored", 100);
    make_file(root + "/.hidden/ignored", 100);
    g_assert_cmpint(link(allocated.c_str(), (a + "/same").c_str()), ==, 0);
    g_assert_cmpint(link(allocated.c_str(), (b + "/other").c_str()), ==, 0);
    g_assert_cmpint(symlink("missing", dangling.c_str()), ==, 0);
    g_assert_cmpint(symlink("loop", loop.c_str()), ==, 0);
    g_assert_cmpint(symlink("..", (b + "/parent").c_str()), ==, 0);
    g_assert_cmpint(mkfifo((root + "/fifo").c_str(), 0600), ==, 0);

    disk::testing::set_walk_hooks({{mount, stat_file(root).st_dev + 1}});
    disk::Options options{root, disk::Metric::LOGICAL};
    const auto report = analyze(options);
    g_assert_cmpuint(report.files, ==, 6);
    g_assert_cmpuint(report.dirs, ==, 6);
    g_assert_cmpuint(report.hardlinks_deduplicated, ==, 2);
    g_assert_cmpuint(report.errors, ==, 0);
    g_assert_true(report.mount_points == std::vector<std::string>{mount});
    g_assert_cmpuint(report.empty_dirs_count, ==, 1);
    g_assert_true(report.empty_dirs == std::vector<std::string>{leaf});
    g_assert_cmpuint(report.empty_files_count, ==, 2);
    auto empty_files = report.empty_files;
    std::sort(empty_files.begin(), empty_files.end());
    g_assert_true((empty_files == std::vector<std::string>{empty, long_ext}));
    g_assert_cmpuint(report.broken_links_count, ==, 2);
    auto broken_links = report.broken_links;
    std::sort(broken_links.begin(), broken_links.end());
    g_assert_true((broken_links == std::vector<std::string>{dangling, loop}));
    check_size(report.nodes.at(0).size,
               {allocated, sparse, empty, long_ext, a + "/noext", root + "/.hidden/ignored"});
    const auto find_node = [&](const std::string &path) -> const disk::DirNode & {
        const auto node = std::find_if(report.nodes.begin(), report.nodes.end(),
                                       [&](const auto &item) { return item.path == path; });
        g_assert_true(node != report.nodes.end());
        return *node;
    };
    const auto &a_size = find_node(a).size;
    const auto &b_size = find_node(b).size;
    g_assert_cmpuint(a_size.logical + b_size.logical, ==, 11 * kMiB + 4096);
    g_assert_true(b_size.logical == 0 || b_size.logical == kMiB);
    g_assert_cmpuint(report.extensions.size(), ==, 2);
    g_assert_cmpstr(report.extensions.at(0).ext.c_str(), ==, "gz");
    g_assert_cmpstr(report.extensions.at(1).ext.c_str(), ==, "");
    g_assert_cmpuint(report.extensions.at(0).files, ==, 1);
    g_assert_cmpuint(report.extensions.at(1).files, ==, 5);
    const auto &children = report.nodes.at(0).children;
    g_assert_true(std::is_sorted(children.begin(), children.end(), [&](auto lhs, auto rhs) {
        return report.nodes.at(lhs).size.logical > report.nodes.at(rhs).size.logical;
    }));
    g_assert_cmpstr(report.largest_files.at(0).path.c_str(), ==, sparse.c_str());
    const auto status = stat_file(sparse);
    g_assert_cmpuint(report.largest_files.at(0).size.allocated, <, kMiB);
    g_assert_cmpint(report.largest_files.at(0).mtime_ns, ==,
                    status.st_mtim.tv_sec * 1'000'000'000LL + status.st_mtim.tv_nsec);

    options.metric = disk::Metric::ALLOCATED;
    options.max_listed = 1;
    options.tree_depth = 1;
    const auto limited = analyze(options);
    g_assert_cmpuint(limited.nodes.size(), ==, 4);
    g_assert_cmpuint(limited.files, ==, 6);
    g_assert_cmpuint(limited.empty_dirs_count, ==, 1);
    g_assert_cmpuint(limited.empty_files_count, ==, 2);
    g_assert_cmpuint(limited.empty_files.size(), ==, 1);
    g_assert_cmpuint(limited.broken_links_count, ==, 2);
    g_assert_cmpuint(limited.broken_links.size(), ==, 1);
    g_assert_cmpuint(limited.largest_files.at(0).size.logical, ==, kMiB);
    g_assert_cmpuint(limited.largest_files.at(0).size.allocated, >=, kMiB);
    g_assert_cmpstr(limited.extensions.at(0).ext.c_str(), ==, "");
    options.show_hidden = false;
    const auto visible = analyze(options);
    disk::testing::set_walk_hooks();
    g_assert_cmpuint(visible.nodes.size(), ==, 3);
    g_assert_cmpuint(visible.files, ==, 4);
}

void test_top_and_tree_limits() {
    const TestEnvironment env;
    const auto root = env.root() + "/root";
    const auto parent = root + "/parent";
    g_assert_cmpint(mkdir(root.c_str(), 0700), ==, 0);
    g_assert_cmpint(mkdir(parent.c_str(), 0700), ==, 0);
    std::vector<std::string> paths;
    for (std::size_t i = 1; i <= 60; ++i) {
        const auto dir = parent + "/" + std::to_string(i);
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
        paths.push_back(dir + "/file");
        make_file(paths.back(), i);
    }
    disk::Options options{root, disk::Metric::LOGICAL};
    options.max_nodes = 2;
    const auto report = analyze(options);
    g_assert_cmpuint(report.nodes.size(), ==, 2);
    g_assert_cmpuint(report.nodes.at(1).children.size(), ==, 0);
    check_size(report.nodes.at(0).size, paths);
    check_size(report.nodes.at(1).size, paths);
    g_assert_cmpuint(report.largest_files.size(), ==, 50);
    g_assert_cmpuint(report.largest_dirs.size(), ==, 50);
    g_assert_cmpstr(report.largest_dirs.at(0).path.c_str(), ==, parent.c_str());
    for (std::size_t i = 0; i < 50; ++i) {
        g_assert_cmpuint(report.largest_files.at(i).size.logical, ==, 60 - i);
        if (i > 0) {
            g_assert_cmpuint(report.largest_dirs.at(i).size.logical, ==, 61 - i);
        }
    }
    options.max_nodes = 20000;
    options.tree_depth = 1;
    const auto depth_limited = analyze(options);
    g_assert_cmpuint(depth_limited.nodes.size(), ==, 2);
    check_size(depth_limited.nodes.at(1).size, paths);
}

void test_walk_depth() {
    const TestEnvironment env;
    const auto root = env.root() + "/root";
    g_assert_cmpint(mkdir(root.c_str(), 0700), ==, 0);
    auto path = root;
    for (unsigned i = 0; i < 257; ++i) {
        path += "/d";
        g_assert_cmpint(mkdir(path.c_str(), 0700), ==, 0);
    }
    make_file(path + "/beyond_limit", 10);
    const auto report = analyze({root});
    g_assert_cmpuint(report.dirs, ==, 257);
    g_assert_cmpuint(report.errors, ==, 1);
    g_assert_cmpuint(report.files, ==, 0);
    g_assert_cmpuint(report.empty_dirs_count, ==, 0);
}

void test_walk_errors() {
    const TestEnvironment env;
    const auto root = env.root() + "/root";
    const auto removed = root + "/gone", other = root + "/other", ok = root + "/ok";
    for (const auto &dir : {root, removed, other, ok}) {
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
    }
    make_file(ok + "/file", 4096);
    disk::testing::set_walk_hooks({}, [&](const std::string &path) {
        if (path == root) {
            g_assert_cmpint(rmdir(removed.c_str()), ==, 0);
        }
        return path == other ? EIO : 0;
    });
    const auto report = analyze({root});
    disk::testing::set_walk_hooks();
    g_assert_cmpuint(report.errors, ==, 1);
    g_assert_cmpuint(report.dirs, ==, 2);
    g_assert_cmpuint(report.files, ==, 1);
    check_size(report.nodes.at(0).size, {ok + "/file"});
}

void test_denied() {
    if (geteuid() == 0) {
        g_test_skip("root can open a mode-000 directory");
        return;
    }
    const TestEnvironment env;
    const auto denied = env.root() + "/denied";
    g_assert_cmpint(mkdir(denied.c_str(), 0000), ==, 0);
    make_file(env.root() + "/file", 1);
    const auto report = analyze({env.root()});
    g_assert_cmpint(chmod(denied.c_str(), 0700), ==, 0);
    g_assert_true(report.denied == std::vector<std::string>{denied});
    g_assert_cmpuint(report.files, ==, 1);
    g_assert_cmpuint(report.errors, ==, 0);
}

} // namespace

int main(int argc, char **argv) {
    g_assert_true(g_setenv("TMPDIR", "/tmp", TRUE));
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/walk/classification", test_classification);
    g_test_add_func("/disk/walk/top_and_tree_limits", test_top_and_tree_limits);
    g_test_add_func("/disk/walk/depth", test_walk_depth);
    g_test_add_func("/disk/walk/errors", test_walk_errors);
    g_test_add_func("/disk/walk/denied", test_denied);
    return g_test_run();
}
