#include "disk/disk_testing.hpp"

#include <atomic>
#include <chrono>
#include <fstream>
#include <optional>
#include <thread>

#include <glibmm.h>

#include "test_support.hpp"

namespace {

namespace disk = filescope::disk;
using filescope::core::ErrorCode;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

void test_duplicates_at_scale() {
    const filescope::test::TestEnvironment env;
    constexpr unsigned count = 10000;
    constexpr unsigned same_size = 8000;
    constexpr unsigned partial = 4096;
    const std::string contents(partial + 1, 'x');
    for (unsigned i = 0; i < count; ++i) {
        const auto path = env.root() + "/file-" + std::to_string(i);
        std::ofstream file(path, std::ios::binary);
        const auto size = i < same_size ? contents.size() : i - same_size + 1;
        file.write(contents.data(), static_cast<std::streamsize>(size));
        file.close();
        g_assert_true(static_cast<bool>(file));
    }

    disk::DuplicateOptions options{env.root()};
    options.partial_bytes = partial;
    std::vector<disk::AnalysisId> completed;
    std::vector<std::optional<ErrorCode>> errors;
    std::vector<disk::DuplicateStage> stages;
    auto last_progress = Clock::time_point{};
    unsigned progress_count = 0;
    unsigned progress_before_destruction = 0;
    std::atomic<bool> hashing{false};
    {
        disk::DuplicateFinder finder;
        finder.signal_done().connect([&](auto id, const auto &result) {
            completed.push_back(id);
            errors.push_back(result ? std::nullopt : std::optional{result.error().code});
            if (result && completed.size() == 1) {
                const auto &report = result.value();
                g_assert_cmpuint(report.files_scanned, ==, count);
                g_assert_cmpuint(report.files_hashed, ==, same_size);
                g_assert_cmpuint(report.errors, ==, 0);
                g_assert_cmpuint(report.group_count, ==, 1);
                g_assert_cmpuint(report.groups.at(0).paths.size(), ==, same_size);
            }
        });
        const auto start = [&] {
            const auto result = finder.start(options);
            g_assert_true(result.ok());
            return result.value();
        };
        const auto wait_done = [&](std::size_t size, unsigned timeout_ms) {
            g_assert_true(
                filescope::test::wait_until([&] { return completed.size() >= size; }, timeout_ms));
            g_assert_cmpuint(completed.size(), ==, size);
        };

        const auto before = Clock::now();
        const auto measured = start();
        wait_done(1, 10000);
        const std::chrono::duration<double> elapsed = Clock::now() - before;
        g_assert_cmpuint(completed.at(0), ==, measured);
        g_assert_false(errors.at(0).has_value());
        g_test_message("G8 duplicates: %u files, %u in a shared size bucket (%.1f%%), %.3f s",
                       count, same_size, 100.0 * same_size / count, elapsed.count());

        using Stage = disk::DuplicateStage;
        finder.signal_progress().connect([&](auto, const auto &progress) {
            const auto now = Clock::now();
            g_assert_true(now - last_progress >= 100ms);
            last_progress = now;
            ++progress_count;
            if (stages.empty() || stages.back() != progress.stage) {
                stages.push_back(progress.stage);
            }
        });
        disk::testing::set_hash_hook(
            [previous = Stage::COLLECT](const auto &, Stage stage) mutable {
                if (stage != previous) {
                    previous = stage;
                    std::this_thread::sleep_for(250ms);
                }
            });
        std::this_thread::sleep_for(100ms);
        const auto paced = start();
        wait_done(2, 10000);
        g_assert_cmpuint(completed.at(1), ==, paced);
        g_assert_false(errors.at(1).has_value());
        g_assert_true(stages ==
                      (std::vector<Stage>{Stage::COLLECT, Stage::PARTIAL_HASH, Stage::FULL_HASH}));

        const auto slow_hash = [&](const auto &, Stage) {
            hashing = true;
            std::this_thread::sleep_for(1ms);
        };
        disk::testing::set_hash_hook(slow_hash);
        const auto start_hashing = [&] {
            hashing = false;
            const auto id = start();
            g_assert_true(filescope::test::wait_until([&] { return hashing.load(); }, 3000));
            return id;
        };
        const auto cancelled = start_hashing();
        const auto cancel_at = Clock::now();
        g_assert_true(finder.cancel(cancelled));
        wait_done(3, 1000);
        g_assert_true(Clock::now() - cancel_at < 1s);
        g_assert_cmpuint(completed.at(2), ==, cancelled);
        g_assert_true(errors.at(2) == ErrorCode::CANCELLED);

        const auto superseded = start_hashing();
        disk::testing::set_hash_hook();
        const auto replacement = start();
        wait_done(5, 10000);
        g_assert_cmpuint(completed.at(3), ==, superseded);
        g_assert_true(errors.at(3) == ErrorCode::CANCELLED);
        g_assert_cmpuint(completed.at(4), ==, replacement);
        g_assert_false(errors.at(4).has_value());

        disk::testing::set_hash_hook(slow_hash);
        start_hashing();
        progress_before_destruction = progress_count;
    }
    disk::testing::set_hash_hook();
    while (Glib::MainContext::get_default()->iteration(false)) {
    }
    g_assert_cmpuint(completed.size(), ==, 5);
    g_assert_cmpuint(progress_count, ==, progress_before_destruction);
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/stress/duplicates-10k", test_duplicates_at_scale);
    return g_test_run();
}
