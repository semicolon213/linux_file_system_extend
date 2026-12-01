#include "search/search.hpp"

#include <array>
#include <chrono>
#include <filesystem>

#include <giomm/init.h>
#include <glib.h>

#include "test_support.hpp"

namespace {

namespace disk = std::filesystem;
using namespace filescope;
using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void measure(std::size_t count) {
    const test::TestEnvironment environment;
    const auto root = environment.root() + "/tree";
    const auto data = environment.root() + "/index";
    g_assert_true(disk::create_directory(root));
    constexpr auto group_size = 1000;
    std::string folder;
    for (std::size_t i = 0; i < count; ++i) {
        if (i % group_size == 0) {
            folder = root + '/' + std::to_string(i / group_size);
            g_assert_true(disk::create_directory(folder));
        }
        const auto name = i % group_size == 0 ? "/needle-" : "/document-";
        const auto path = folder + name + std::to_string(i) + ".txt";
        const auto *body = i % group_size == 0 ? "색인 검색 needle\n" : "색인 검색 sample\n";
        g_assert_true(g_file_set_contents(path.c_str(), body, -1, nullptr));
    }

    auto result = search::Index::open({data, {}});
    g_assert_true(result.ok());
    auto index = std::move(result).value();
    index->set_watched(root, true);
    bool ready = false;
    index->signal_root_changed().connect([&](const auto &info) {
        if (info.state == search::RootIndexState::READY) {
            g_assert_cmpuint(info.docs, ==, count + count / group_size);
            ready = true;
        }
    });
    const auto began = Clock::now();
    index->add_root(root, [](auto status) { g_assert_true(status.ok()); });
    g_assert_true(test::wait_until([&] { return ready; }, 60'000));
    const auto scan_ms = milliseconds(began);

    std::array<double, 2> elapsed{};
    for (std::size_t i = 0; i < elapsed.size(); ++i) {
        search::IndexQuery query;
        query.root = root;
        if (i == 0) {
            query.text = "needle";
        } else {
            query.content = "needle";
        }
        bool done = false;
        const auto start = Clock::now();
        index->query_async(std::move(query), [&](auto hits) {
            elapsed.at(i) = milliseconds(start);
            g_assert_true(hits.ok());
            g_assert_false(hits.value().truncated);
            g_assert_cmpuint(hits.value().hits.size(), ==, count / group_size);
            done = true;
        });
        g_assert_true(test::wait_until([&] { return done; }, 5000));
    }
    index->shutdown();
    const auto bytes = disk::file_size(data + "/index.db");
    g_test_message("%zu files: first scan %.2f ms, index.db %ju bytes, name %.2f ms, body %.2f ms",
                   count, scan_ms, bytes, elapsed[0], elapsed[1]);
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/search/index/benchmark/10000", [] { measure(10'000); });
    g_test_add_func("/search/index/benchmark/100000", [] { measure(100'000); });
    return g_test_run();
}
