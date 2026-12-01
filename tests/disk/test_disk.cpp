#include "disk/disk.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sys/statvfs.h>
#include <unistd.h>

#include <glibmm.h>

#include "test_support.hpp"

namespace {

namespace disk = filescope::disk;
using filescope::core::ErrorCode;

void test_usage() {
    const filescope::test::TestEnvironment env;
    struct statvfs before {};
    struct statvfs after {};
    g_assert_cmpint(statvfs(env.root().c_str(), &before), ==, 0);
    const auto result = disk::usage(env.root());
    g_assert_true(result.ok());
    g_assert_cmpint(statvfs(env.root().c_str(), &after), ==, 0);
    const auto &usage = result.value();
    const auto within = [](std::uint64_t value, std::uint64_t first, std::uint64_t second) {
        const auto low = std::min(first, second);
        const auto high = std::max(first, second);
        return value >= low && value <= high;
    };
    g_assert_true(within(usage.total_bytes, before.f_blocks * before.f_frsize,
                         after.f_blocks * after.f_frsize));
    g_assert_true(
        within(usage.free_bytes, before.f_bfree * before.f_frsize, after.f_bfree * after.f_frsize));
    g_assert_true(within(usage.available_bytes, before.f_bavail * before.f_frsize,
                         after.f_bavail * after.f_frsize));
    g_assert_true(within(usage.total_inodes, before.f_files, after.f_files));
    g_assert_true(within(usage.free_inodes, before.f_favail, after.f_favail));
    g_assert_cmpint(usage.read_only, ==, (after.f_flag & ST_RDONLY) != 0);
    g_assert_cmpuint(usage.available_bytes, <=, usage.free_bytes);
    g_assert_cmpuint(usage.free_bytes, <=, usage.total_bytes);
    g_assert_true(disk::usage("relative").error().code == ErrorCode::INVALID_PATH);
    g_assert_true(disk::usage(env.root() + "/missing").error().code == ErrorCode::NOT_FOUND);
}

void test_start_validation() {
    const filescope::test::TestEnvironment env;
    const auto file = env.root() + "/file";
    const auto link = env.root() + "/link";
    std::ofstream{file}.put('x');
    g_assert_cmpint(symlink("config", link.c_str()), ==, 0);
    disk::Analyzer analyzer;
    g_assert_true(analyzer.start({"relative"}).error().code == ErrorCode::INVALID_PATH);
    g_assert_true(analyzer.start({env.root() + "/missing"}).error().code == ErrorCode::NOT_FOUND);
    g_assert_true(analyzer.start({file}).error().code == ErrorCode::NOT_DIRECTORY);
    g_assert_true(analyzer.start({link + "/"}).error().code == ErrorCode::NOT_DIRECTORY);
    g_assert_false(analyzer.start({env.root(), disk::Metric::LOGICAL, true, 0}).ok());
    g_assert_false(analyzer.start({env.root(), disk::Metric::LOGICAL, true, 1001}).ok());
    g_assert_false(analyzer.cancel(0));
}

void test_empty_hardlink_once() {
    const filescope::test::TestEnvironment env;
    const auto first = env.root() + "/empty-a";
    const auto second = env.root() + "/empty-b";
    std::ofstream empty(first);
    empty.close();
    g_assert_true(static_cast<bool>(empty));
    g_assert_cmpint(link(first.c_str(), second.c_str()), ==, 0);
    disk::Analyzer analyzer;
    std::optional<disk::Report> report;
    analyzer.signal_done().connect([&](auto, const auto &result) {
        g_assert_true(result.ok());
        report = result.value();
    });
    g_assert_true(analyzer.start({env.root()}).ok());
    g_assert_true(filescope::test::wait_until([&] { return report.has_value(); }, 1000));
    if (!report) {
        g_assert_not_reached();
    }
    g_assert_cmpuint(report->empty_files_count, ==, 1);
    g_assert_cmpuint(report->empty_files.size(), ==, 1);
    g_assert_true(report->empty_files[0] == first || report->empty_files[0] == second);
    g_assert_cmpuint(report->hardlinks_deduplicated, ==, 1);
}

double area(const disk::TreemapRect &rect) { return rect.width * rect.height; }

double aspect(double width, double height) { return std::max(width / height, height / width); }

void test_treemap() {
    disk::Report report;
    report.metric = disk::Metric::LOGICAL;
    report.nodes = {{"/", {100, 0}, 7, {1, 2, 3, 4, 5, 6}},
                    {"/a", {25, 0}, 2, {7}},
                    {"/b", {20, 0}, 1, {}},
                    {"/c", {15, 0}, 1, {}},
                    {"/d", {10, 0}, 1, {}},
                    {"/e", {5, 0}, 1, {}},
                    {"/zero", {0, 0}, 1, {}},
                    {"/a/sub", {12, 0}, 1, {}}};
    constexpr double x = 7, y = 11, width = 100, height = 80, epsilon = 1e-9;
    const auto rects = disk::layout_treemap(report, 0, x, y, width, height);
    g_assert_cmpuint(rects.size(), ==, 5);
    double aspect_sum = 0;
    double slice_aspect_sum = 0;
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const auto &rect = rects[i];
        g_assert_cmpuint(rect.depth, ==, 1);
        const auto ratio = static_cast<double>(report.nodes.at(rect.node).size.logical) / 100.0;
        g_assert_cmpfloat(std::abs(area(rect) / (width * height) - ratio), <, ratio * 0.01);
        g_assert_cmpfloat(rect.x, >=, x - epsilon);
        g_assert_cmpfloat(rect.y, >=, y - epsilon);
        g_assert_cmpfloat(rect.x + rect.width, <=, x + width + epsilon);
        g_assert_cmpfloat(rect.y + rect.height, <=, y + height + epsilon);
        aspect_sum += aspect(rect.width, rect.height);
        slice_aspect_sum += aspect(width * ratio, height);
        for (std::size_t j = 0; j < i; ++j) {
            const auto &other = rects[j];
            g_assert_true(rect.x + rect.width <= other.x + epsilon ||
                          other.x + other.width <= rect.x + epsilon ||
                          rect.y + rect.height <= other.y + epsilon ||
                          other.y + other.height <= rect.y + epsilon);
        }
    }
    g_assert_cmpfloat(aspect_sum, <=, slice_aspect_sum);
    const auto deep = disk::layout_treemap(report, 0, x, y, width, height, 2);
    g_assert_cmpuint(deep.size(), ==, 6);
    const auto a =
        std::find_if(deep.begin(), deep.end(), [](const auto &r) { return r.node == 1; });
    const auto sub =
        std::find_if(deep.begin(), deep.end(), [](const auto &r) { return r.node == 7; });
    g_assert_true(a != deep.end() && sub != deep.end());
    g_assert_cmpuint(sub->depth, ==, 2);
    g_assert_cmpfloat(std::abs(area(*sub) / area(*a) - 12.0 / 25), <, 0.001);
    g_assert_cmpuint(disk::layout_treemap(report, 0, x, y, width, height, 1, 401).size(), ==, 4);
    g_assert_true(disk::layout_treemap(report, 8, x, y, width, height).empty());
    g_assert_true(disk::layout_treemap(report, 0, x, y, 0, height).empty());
    report.metric = disk::Metric::ALLOCATED;
    g_assert_true(disk::layout_treemap(report, 0, x, y, width, height).empty());
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/usage", test_usage);
    g_test_add_func("/disk/start_validation", test_start_validation);
    g_test_add_func("/disk/empty_hardlink_once", test_empty_hardlink_once);
    g_test_add_func("/disk/treemap", test_treemap);
    return g_test_run();
}
