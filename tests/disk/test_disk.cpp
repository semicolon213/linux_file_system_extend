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
    struct statvfs expected {};
    g_assert_cmpint(statvfs(env.root().c_str(), &expected), ==, 0);
    const auto result = disk::usage(env.root());
    g_assert_true(result.ok());
    const auto &usage = result.value();
    g_assert_cmpuint(usage.total_bytes, ==, expected.f_blocks * expected.f_frsize);
    g_assert_cmpuint(usage.free_bytes, ==, expected.f_bfree * expected.f_frsize);
    g_assert_cmpuint(usage.available_bytes, ==, expected.f_bavail * expected.f_frsize);
    g_assert_cmpuint(usage.total_inodes, ==, expected.f_files);
    g_assert_cmpuint(usage.free_inodes, ==, expected.f_favail);
    g_assert_cmpint(usage.read_only, ==, (expected.f_flag & ST_RDONLY) != 0);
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
    g_test_add_func("/disk/treemap", test_treemap);
    return g_test_run();
}
