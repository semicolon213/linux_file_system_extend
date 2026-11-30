#include "search/search.hpp"

#include <chrono>

#include <giomm/init.h>
#include <glib.h>

#include "test_support.hpp"

namespace {

using filescope::core::ErrorCode;
using filescope::search::Query;
using filescope::search::Searcher;
using filescope::search::SearchId;
using filescope::test::wait_until;
using Clock = std::chrono::steady_clock;

void test_content_at_scale() {
    const filescope::test::TestEnvironment environment;
    const auto &root = environment.root();
    constexpr std::size_t file_count = 10'000;
    for (std::size_t i = 0; i < file_count; ++i) {
        const auto path = root + "/item-" + std::to_string(i);
        g_assert_true(g_file_set_contents(path.c_str(), "needle\n", -1, nullptr));
    }
    const auto replacement_path = root + "/replacement";
    g_assert_true(g_file_set_contents(replacement_path.c_str(), "needle\n", -1, nullptr));

    Query query;
    query.root = root;
    query.text = "item-";
    query.content = "needle";
    query.max_results = file_count + 1;
    auto searcher = std::make_unique<Searcher>();
    const auto start = [&](const Query &input) {
        const auto result = searcher->start(input);
        g_assert_true(result.ok());
        return result.value();
    };

    SearchId cancelled = 0;
    SearchId superseded = 0;
    SearchId replacement = 0;
    SearchId measured = 0;
    SearchId destroyed = 0;
    bool cancelled_done = false;
    bool superseded_done = false;
    bool replacement_done = false;
    bool measured_done = false;
    bool destroyed_hit = false;
    std::size_t measured_hits = 0;
    std::size_t replacement_hits = 0;
    Clock::time_point cancel_at{};
    searcher->signal_hits().connect([&](SearchId id, const auto &batch) {
        if (id == cancelled) {
            g_assert_true(cancel_at == Clock::time_point{});
            cancel_at = Clock::now();
            g_assert_true(searcher->cancel(id));
        } else if (id == superseded) {
            g_assert_cmpuint(replacement, ==, 0);
            auto next = query;
            next.text = "replacement";
            replacement = start(next);
        } else if (id == replacement) {
            g_assert_true(superseded_done);
            g_assert_cmpuint(batch.size(), ==, 1);
            g_assert_true(batch.front().path == replacement_path);
            replacement_hits += batch.size();
        } else if (id == measured) {
            measured_hits += batch.size();
        } else {
            g_assert_cmpuint(id, ==, destroyed);
            destroyed_hit = true;
        }
    });
    searcher->signal_done().connect([&](SearchId id, const auto &result) {
        if (id == cancelled || id == superseded) {
            g_assert_false(result.ok());
            g_assert_true(result.error().code == ErrorCode::CANCELLED);
            if (id == cancelled) {
                g_assert_false(cancelled_done);
                g_assert_true(Clock::now() - cancel_at <= std::chrono::seconds(1));
                cancelled_done = true;
            } else {
                g_assert_false(superseded_done);
                superseded_done = true;
            }
        } else {
            g_assert_true(result.ok());
            g_assert_false(result.value().truncated);
            g_assert_cmpuint(result.value().content_skipped, ==, 0);
            if (id == replacement) {
                g_assert_false(replacement_done);
                g_assert_true(superseded_done);
                g_assert_cmpuint(result.value().hits, ==, 1);
                replacement_done = true;
            } else {
                g_assert_cmpuint(id, ==, measured);
                g_assert_false(measured_done);
                g_assert_cmpuint(result.value().hits, ==, file_count);
                measured_done = true;
            }
        }
    });

    cancelled = start(query);
    g_assert_true(wait_until([&] { return cancelled_done; }, 5000));
    superseded = start(query);
    g_assert_true(wait_until([&] { return replacement_done; }, 5000));
    g_assert_cmpuint(replacement_hits, ==, 1);

    const auto began = Clock::now();
    measured = start(query);
    g_assert_true(wait_until([&] { return measured_done; }, 10'000));
    const auto elapsed = std::chrono::duration<double>(Clock::now() - began).count();
    g_assert_cmpuint(measured_hits, ==, file_count);
    g_test_message("Content search across %zu files in %.3f s", file_count, elapsed);

    destroyed = start(query);
    g_assert_true(wait_until([&] { return destroyed_hit; }, 5000));
    searcher.reset();
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/search/content/at-scale", test_content_at_scale);
    return g_test_run();
}
