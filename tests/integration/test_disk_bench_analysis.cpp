#include "disk/disk.hpp"

#include <chrono>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

#include <glibmm.h>

#include "core/fd.hpp"
#include "test_support.hpp"

namespace {

using Clock = std::chrono::steady_clock;

std::int64_t rss_kib() {
    std::ifstream statm("/proc/self/statm");
    std::int64_t total_pages = 0, resident_pages = 0;
    statm >> total_pages >> resident_pages;
    g_assert_true(static_cast<bool>(statm));
    return resident_pages * sysconf(_SC_PAGESIZE) / 1024;
}

void benchmark(unsigned files) {
    const filescope::test::TestEnvironment env;
    const auto root = env.root() + "/tree";
    g_assert_cmpint(mkdir(root.c_str(), 0700), ==, 0);
    for (unsigned i = 0; i < files / 1000; ++i) {
        const auto dir = root + "/" + std::to_string(i);
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
        for (unsigned j = 0; j < 1000; ++j) {
            const auto path = dir + "/" + std::to_string(j) + ".bin";
            const filescope::core::UniqueFd fd(
                open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
            g_assert_true(static_cast<bool>(fd));
        }
    }
    filescope::disk::Analyzer analyzer;
    bool done = false;
    const auto rss_before = rss_kib();
    const auto start = Clock::now();
    analyzer.signal_done().connect([&](auto id, const auto &result) {
        const auto elapsed =
            std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        const auto rss_after = rss_kib();
        g_assert_cmpuint(id, !=, 0);
        g_assert_true(result.ok());
        g_assert_cmpuint(result.value().files, ==, files);
        g_assert_cmpuint(result.value().dirs, ==, files / 1000 + 1);
        g_test_message("%u files, 1 run: %.2f ms, RSS %+lld KiB (%lld -> %lld KiB)", files, elapsed,
                       static_cast<long long>(rss_after - rss_before),
                       static_cast<long long>(rss_before), static_cast<long long>(rss_after));
        done = true;
    });
    g_assert_true(analyzer.start({root}).ok());
    g_assert_true(filescope::test::wait_until([&] { return done; }, 15000));
}

void benchmark_10k() { benchmark(10000); }
void benchmark_100k() { benchmark(100000); }

} // namespace

int main(int argc, char **argv) {
    g_assert_true(g_setenv("TMPDIR", "/tmp", TRUE));
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/benchmark/10k", benchmark_10k);
    g_test_add_func("/disk/benchmark/100k", benchmark_100k);
    return g_test_run();
}
