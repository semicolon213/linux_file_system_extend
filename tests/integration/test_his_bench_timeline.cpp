#include <algorithm>
#include <array>
#include <chrono>
#include <optional>

#include <glib.h>
#include <glibmm/init.h>

#include "his/his_testing.hpp"
#include "test_support.hpp"

namespace {

using namespace filescope;
using Clock = std::chrono::steady_clock;

void measure_timeline() {
    test::TestEnvironment environment;
    const auto data = environment.root() + "/history";
    auto opened = his::History::open({data, {}});
    g_assert_true(opened.ok());
    auto history = std::move(opened).value();
    his::testing::flush(*history);
    const auto seeded = his::testing::query(data + "/history.db", R"sql(
        WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<200000)
        INSERT INTO events(session_id,seq,observed_at_us,kind,path,is_dir,raw_mask,merged_count)
          SELECT (SELECT max(id) FROM sessions),i,i,2,
                 CAST(printf('/watch/%s/sub/file-%d',CASE WHEN i%2=0 THEN 'tree' ELSE 'tree-next' END,
                             i%1000) AS BLOB),0,0,1 FROM n;
    )sql");
    g_assert_true(seeded.ok());

    his::TimelineQuery query;
    query.path = "/watch/tree";
    query.subtree = true;
    std::array<double, 20> elapsed{};
    for (auto &ms : elapsed) {
        std::optional<core::Result<his::Timeline>> result;
        const auto start = Clock::now();
        history->load_timeline_async(query, [&](auto page) {
            ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            result = std::move(page);
        });
        if (!test::wait_until([&] { return result.has_value(); }, 5000) || !result) {
            g_error("Subtree timeline query timed out");
        }
        g_assert_true(result->ok());
        g_assert_cmpuint(result->value().entries.size(), ==, query.limit);
        g_assert_true(result->value().truncated);
        g_assert_cmpint(result->value().entries.front().at_us, ==, 200000);
        g_assert_cmpint(result->value().entries.back().at_us, ==, 199002);
        g_test_message("G8 subtree timeline sample %.3f ms", ms);
    }
    std::sort(elapsed.begin(), elapsed.end());
    g_test_message("G8 subtree timeline: 200000 events, 100000 in subtree, limit %u, %zu runs, "
                   "P95 %.3f ms",
                   query.limit, elapsed.size(), elapsed[18]);
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/his/g8/subtree-timeline", measure_timeline);
    return g_test_run();
}
