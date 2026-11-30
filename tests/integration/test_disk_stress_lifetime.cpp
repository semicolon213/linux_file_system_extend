#include "disk/disk.hpp"
#include "disk/disk_testing.hpp"

#include <atomic>
#include <chrono>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <thread>

#include <glibmm.h>

#include "core/fd.hpp"
#include "test_support.hpp"

namespace {

namespace disk = filescope::disk;
using filescope::core::ErrorCode;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

void test_lifetime() {
    const filescope::test::TestEnvironment env;
    const auto root = env.root() + "/large";
    const auto small = env.root() + "/small";
    g_assert_cmpint(mkdir(root.c_str(), 0700), ==, 0);
    g_assert_cmpint(mkdir(small.c_str(), 0700), ==, 0);
    for (unsigned i = 0; i < 100; ++i) {
        const auto dir = root + "/" + std::to_string(i);
        g_assert_cmpint(mkdir(dir.c_str(), 0700), ==, 0);
        for (unsigned j = 0; j < 1000; ++j) {
            const auto path = dir + "/" + std::to_string(j);
            const filescope::core::UniqueFd fd(
                open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
            g_assert_true(static_cast<bool>(fd));
        }
    }

    std::atomic<unsigned> descendants_opened{0};
    disk::testing::set_walk_hooks({}, [&](const std::string &path) {
        if (path.size() > root.size() && path.compare(0, root.size(), root) == 0) {
            ++descendants_opened;
            std::this_thread::sleep_for(6ms);
        }
        return 0;
    });
    std::vector<disk::AnalysisId> completed;
    std::vector<std::optional<ErrorCode>> errors;
    {
        disk::Analyzer analyzer;
        auto last_progress = Clock::time_point{};
        bool reentrant_start = false;
        disk::AnalysisId replacement = 0;
        unsigned progress_count = 0;
        analyzer.signal_progress().connect([&](auto id, const auto &progress) {
            const auto now = Clock::now();
            g_assert_true(now - last_progress >= 100ms);
            last_progress = now;
            ++progress_count;
            g_assert_cmpuint(id, !=, 0);
            g_assert_cmpuint(progress.dirs, >, 0);
            g_assert_false(progress.current_dir.empty());
            if (reentrant_start) {
                reentrant_start = false;
                const auto next = analyzer.start({small});
                g_assert_true(next.ok());
                replacement = next.value();
            }
        });
        analyzer.signal_done().connect([&](auto id, const auto &result) {
            g_assert_false(analyzer.cancel(id));
            completed.push_back(id);
            errors.push_back(result ? std::nullopt : std::optional{result.error().code});
        });

        const auto paced = analyzer.start({root});
        g_assert_true(paced.ok());
        std::this_thread::sleep_for(350ms);
        g_assert_true(filescope::test::wait_until([&] { return completed.size() == 1; }, 5000));
        g_assert_cmpuint(completed.at(0), ==, paced.value());
        g_assert_false(errors.at(0).has_value());
        g_assert_cmpuint(progress_count, >=, 2);

        const auto first = analyzer.start({root});
        g_assert_true(first.ok());
        const auto already_opened = descendants_opened.load();
        g_assert_true(filescope::test::wait_until(
            [&] { return descendants_opened.load() > already_opened; }, 1000));
        const auto cancelled_at = Clock::now();
        g_assert_true(analyzer.cancel(first.value()));
        g_assert_false(analyzer.cancel(first.value()));
        g_assert_true(filescope::test::wait_until([&] { return completed.size() == 2; }, 1000));
        g_assert_true(Clock::now() - cancelled_at < 1s);
        g_assert_cmpuint(completed.at(1), ==, first.value());
        g_assert_true(errors.at(1) == ErrorCode::CANCELLED);

        reentrant_start = true;
        const auto replaced = analyzer.start({root});
        g_assert_true(replaced.ok());
        g_assert_true(filescope::test::wait_until([&] { return completed.size() == 4; }, 3000));
        g_assert_cmpuint(completed.at(2), ==, replaced.value());
        g_assert_cmpuint(completed.at(3), ==, replacement);
        g_assert_true(errors.at(2) == ErrorCode::CANCELLED);
        g_assert_false(errors.at(3).has_value());

        const auto pending = analyzer.start({root});
        g_assert_true(pending.ok());
        const auto before_destructor = descendants_opened.load();
        g_assert_true(filescope::test::wait_until(
            [&] { return descendants_opened.load() > before_destructor; }, 1000));
    }
    disk::testing::set_walk_hooks();
    while (Glib::MainContext::get_default()->iteration(false)) {
    }
    g_assert_cmpuint(completed.size(), ==, 4);
}

} // namespace

int main(int argc, char **argv) {
    g_assert_true(g_setenv("TMPDIR", "/tmp", TRUE));
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/stress/lifetime", test_lifetime);
    return g_test_run();
}
