#include "search/search.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <thread>

#include <giomm/init.h>
#include <glib.h>
#include <glibmm/miscutils.h>
#include <sqlite3.h>
#include <sys/stat.h>

#include "mon/mon.hpp"
#include "mon/mon_testing.hpp"
#include "search/search_testing.hpp"
#include "test_support.hpp"

namespace {

namespace disk = std::filesystem;
using namespace filescope;
using namespace std::chrono_literals;
using core::ErrorCode;
using search::Index;
using search::IndexQuery;
using search::IndexResult;
using search::RootIndexState;
using test::wait_until;
using Clock = std::chrono::steady_clock;

struct Fixture {
    test::TestEnvironment environment;
    const std::string root = environment.root() + "/root";
    const std::string data = root + "/cache";

    Fixture() { g_assert_true(disk::create_directory(root)); }
};

void write(const std::string &path, std::string_view content) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    stream.close();
    g_assert_true(stream.good());
}

std::unique_ptr<Index> open(const Fixture &fixture, search::IndexLimits limits = {}) {
    auto result = Index::open({fixture.data, limits});
    if (!result) {
        g_error("Cannot open index: %s", result.error().message.c_str());
    }
    return std::move(result).value();
}

template <typename Action> core::Status complete(Action action) {
    std::optional<core::Status> result;
    action([&](auto value) { result = std::move(value); });
    if (!wait_until([&] { return result.has_value(); }, 5000) || !result) {
        g_error("Index completion timed out");
    }
    return *result;
}

void add(Index &index, const std::string &root) {
    g_assert_true(complete([&](auto done) { index.add_root(root, done); }).ok());
}

bool has_state(Index &index, RootIndexState state) {
    const auto roots = index.roots();
    return roots.size() == 1 && roots.front().state == state;
}

void ready(Index &index, const Fixture &fixture, RootIndexState state = RootIndexState::READY) {
    index.set_watched(fixture.root, true);
    add(index, fixture.root);
    g_assert_true(wait_until([&] { return has_state(index, state); }, 5000));
}

core::Result<IndexResult> request(Index &index, IndexQuery query) {
    std::optional<core::Result<IndexResult>> result;
    const auto main = std::this_thread::get_id();
    index.query_async(std::move(query), [&](auto value) {
        g_assert_true(std::this_thread::get_id() == main);
        g_assert_false(result.has_value());
        result = std::move(value);
    });
    if (!wait_until([&] { return result.has_value(); }, 5000) || !result) {
        g_error("Index query timed out");
    }
    return std::move(*result);
}

IndexResult query(Index &index, const IndexQuery &input) {
    auto result = request(index, input);
    if (!result) {
        g_error("Query failed: %s", result.error().message.c_str());
    }
    return std::move(result).value();
}

std::set<std::string> paths(const IndexResult &result) {
    std::set<std::string> output;
    for (const auto &hit : result.hits) {
        output.insert(hit.path);
    }
    return output;
}

std::string sql(const Fixture &fixture, const char *statement) {
    sqlite3 *raw = nullptr;
    const auto path = fixture.data + "/index.db";
    g_assert_cmpint(sqlite3_open_v2(path.c_str(), &raw, SQLITE_OPEN_READWRITE, nullptr), ==,
                    SQLITE_OK);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
    std::string result;
    g_assert_cmpint(sqlite3_exec(
                        db.get(), statement,
                        [](void *output, int columns, char **values, char **) {
                            if (columns > 0 && values[0] != nullptr) {
                                *static_cast<std::string *>(output) = values[0];
                            }
                            return 0;
                        },
                        &result, nullptr),
                    ==, SQLITE_OK);
    return result;
}

void check_mode(const std::string &path, mode_t mode) {
    struct stat info {};
    g_assert_cmpint(stat(path.c_str(), &info), ==, 0);
    g_assert_cmpuint(info.st_mode & 0777, ==, mode);
}

void test_open() {
    const Fixture fixture;
    const auto path = fixture.data + "/index.db";
    auto index = open(fixture);
    check_mode(fixture.data, 0700);
    for (const auto *suffix : {"", "-wal", "-shm"}) {
        check_mode(path + suffix, 0600);
    }
    g_assert_true(sql(fixture, "PRAGMA user_version") == "1");
    g_assert_true(sql(fixture, "SELECT count(*) FROM sqlite_master WHERE type='table' AND "
                               "name IN ('roots','docs','docs_fts')") == "3");
    write(fixture.root + "/document.txt", "persistent needle");
    ready(*index, fixture);
    index.reset();
    index = open(fixture);
    g_assert_true(has_state(*index, RootIndexState::STALE));
    IndexQuery input;
    input.root = fixture.root;
    input.content = "needle";
    g_assert_true(query(*index, input).stale);
    g_assert_cmpuint(query(*index, input).hits.size(), ==, 1);
    index.reset();

    sql(fixture, "PRAGMA user_version=2");
    index = open(fixture);
    g_assert_true(index->roots().empty());
    ready(*index, fixture);
    index.reset();
    {
        std::fstream db(path, std::ios::in | std::ios::out | std::ios::binary);
        const std::string damaged(100, '!');
        db.write(damaged.data(), static_cast<std::streamsize>(damaged.size()));
        g_assert_true(db.good());
    }
    index = open(fixture);
    g_assert_true(index->roots().empty());
    index.reset();
    g_assert_true(disk::remove(path));
    search::testing::fail_index_fts(true);
    const auto missing_fts = Index::open({fixture.data, {}});
    search::testing::fail_index_fts(false);
    g_assert_false(missing_fts.ok());
    g_assert_true(missing_fts.error().code == ErrorCode::NOT_SUPPORTED);
    for (const auto *suffix : {"", "-wal", "-shm"}) {
        g_assert_false(disk::exists(path + suffix));
    }
}

void test_search() {
    const Fixture fixture;
    for (unsigned i = 0; i < 1000; ++i) {
        const auto name =
            (i % 2 == 0 ? "report-" : "메모-") + std::to_string(i) + (i % 2 == 0 ? ".md" : ".txt");
        write(fixture.root + '/' + name, "metadata sample");
    }
    g_assert_true(disk::create_directory(fixture.root + "/.hidden"));
    write(fixture.root + "/.hidden/report-1000.MD", "hidden");
    const auto text_file = fixture.root + "/body.txt";
    write(text_file, "파일시스템 확장 과제 say HELLO a\"* OR b NEAR(example");
    write(fixture.root + "/nul", std::string_view("시스템\0junk", sizeof("시스템\0junk") - 1));
    write(fixture.root + "/invalid", "시스템\xff");
    write(fixture.root + "/oversized", std::string(1024 * 1024 + 1, 'x') + "시스템");
    auto index = open(fixture);
    for (const auto *name : {".git", "node_modules"}) {
        const auto dir = fixture.root + '/' + name;
        g_assert_true(disk::create_directory(dir));
        write(dir + "/excluded.txt", "sensitive needle");
    }
    write(fixture.root + "/.env", "sensitive needle");
    write(fixture.root + "/id_rsa", "sensitive needle");
    write(fixture.data + "/self.txt", "sensitive needle");

    ready(*index, fixture);
    IndexQuery input;
    input.root = fixture.root;
    input.text = "REPORT-1";
    const auto report = query(*index, input);
    g_assert_cmpuint(report.hits.size(), >, 10);
    for (const auto &hit : report.hits) {
        g_assert_true(hit.entry.name.find("report-1") == 0);
        g_assert_true(hit.path.find("/.hidden/") == std::string::npos);
    }
    g_assert_true(std::is_sorted(report.hits.begin(), report.hits.end(),
                                 [](const auto &a, const auto &b) { return a.path < b.path; }));
    input.max_results = 10;
    const auto short_result = query(*index, input);
    g_assert_cmpuint(short_result.hits.size(), ==, 10);
    g_assert_true(short_result.truncated);

    input.max_results = 5000;
    input.extensions = {"MD", "TXT"};
    input.min_size = 10;
    input.max_size = 20;
    const auto cutoff = report.hits.back().entry.mtime_ns;
    input.modified_after_ns = cutoff - 1'000'000'000;
    input.modified_before_ns = cutoff + 1;
    const auto indexed = paths(query(*index, input));
    g_assert_false(indexed.empty());
    search::Searcher walker;
    search::Query walk;
    walk.root = input.root;
    walk.text = input.text;
    walk.extensions = input.extensions;
    walk.min_size = input.min_size;
    walk.max_size = input.max_size;
    walk.modified_after_ns = input.modified_after_ns;
    walk.modified_before_ns = input.modified_before_ns;
    std::set<std::string> walked;
    bool done = false;
    walker.signal_hits().connect([&](auto, const auto &batch) {
        for (const auto &hit : batch) {
            walked.insert(hit.path);
        }
    });
    walker.signal_done().connect([&](auto, const auto &result) {
        g_assert_true(result.ok());
        done = true;
    });
    g_assert_true(walker.start(walk).ok());
    g_assert_true(wait_until([&] { return done; }, 5000));
    g_assert_true(indexed == walked);

    input = {};
    input.root = fixture.root;
    for (const auto *literal : {"시스템", "Hello", "a\"* OR b", "\"* OR", "NEAR("}) {
        input.content = literal;
        const auto result = query(*index, input);
        g_assert_true(paths(result) == std::set<std::string>{text_file});
    }
    input.content = "ab";
    const auto invalid = request(*index, input);
    g_assert_false(invalid.ok());
    g_assert_true(invalid.error().code == ErrorCode::FAILED);
    input.content.clear();
    input.show_hidden = true;
    const auto all = paths(query(*index, input));
    for (const auto *hidden :
         {"/.git", "/.git/excluded.txt", "/node_modules", "/node_modules/excluded.txt", "/.env",
          "/id_rsa", "/cache/self.txt"}) {
        g_assert_cmpuint(all.count(fixture.root + hidden), ==, 0);
    }
    g_assert_cmpuint(all.count(fixture.root + "/.hidden/report-1000.MD"), ==, 1);
    input.root = fixture.root + "/.hidden";
    input.show_hidden = false;
    g_assert_true(paths(query(*index, input)) ==
                  std::set<std::string>{fixture.root + "/.hidden/report-1000.MD"});
    const auto overlap =
        complete([&](auto slot) { index->add_root(fixture.root + "/.hidden", slot); });
    g_assert_false(overlap.ok());
    g_assert_true(overlap.error().code == ErrorCode::EXISTS);
    g_assert_true(complete([&](auto slot) { index->remove_root(fixture.root, slot); }).ok());
    g_assert_true(index->roots().empty());
    g_assert_true(sql(fixture, "SELECT count(*) FROM docs") == "0");
    g_assert_true(sql(fixture, "SELECT count(*) FROM docs_fts") == "0");
    const auto removed = request(*index, input);
    g_assert_false(removed.ok());
    g_assert_true(removed.error().code == ErrorCode::FAILED);
}

void test_exclusions() {
    const Fixture fixture;
    const std::string data = "/a/history";
    const auto trash = Glib::get_user_data_dir() + "/Trash";
    const std::vector<std::pair<std::string, std::string>> cases{
        {data + "/db", data + "-other/db"},
        {trash + "/files/document", trash + "can/files/document"},
        {"/a/.ssh/config", "/a/.ssh-old/config"},
        {"/a/.gnupg/config", "/a/.gnupg-old/config"},
        {"/a/.password-store/file", "/a/.password-store-old/file"},
        {"/a/.pki/file", "/a/.pki-old/file"},
        {"/a/keyrings/file", "/a/keyrings-old/file"},
        {"/a/.git/config", "/a/.gitignore"},
        {"/a/.hg/config", "/a/.hgrc"},
        {"/a/.svn/file", "/a/.svn-old/file"},
        {"/a/node_modules/file", "/a/node_modules-old/file"},
        {"/a/__pycache__/file", "/a/__pycache__-old/file"},
        {"/a/.cache/file", "/a/.cache-old/file"},
        {"/a/.venv/file", "/a/.venv-old/file"},
        {"/a/.env", "/a/.envrc"},
        {"/a/.env.local", "/a/.env-local"},
        {"/a/.netrc", "/a/.netrc.txt"},
        {"/a/.pgpass", "/a/.pgpass.txt"},
        {"/a/id_rsa", "/a/my_id_rsa"},
        {"/a/id_ed25519.pub", "/a/my_id_ed25519"},
        {"/a/id_ecdsa.pub", "/a/my_id_ecdsa"},
        {"/a/x.pem", "/a/x.pem.txt"},
        {"/a/x.key", "/a/keys.txt"},
        {"/a/x.p12", "/a/x.p12.txt"},
        {"/a/x.pfx", "/a/x.pfx.txt"},
        {"/a/x.kdbx", "/a/x.kdbx.txt"},
        {"/a/.filescope-1", "/a/.filescope"},
        {"/a/x.swp", "/a/x.swp.txt"},
        {"/a/x.swx", "/a/x.swx.txt"},
        {"/a/x~", "/a/x~.txt"},
        {"/a/.#lock", "/a/#lock"},
        {"/a/.goutputstream-x", "/a/.goutputstream"},
        {"/a/4913", "/a/49130"},
        {"/a/history/../history/file", "/a/history/../file"},
        {"/a/x\xff.pem", "/a/x\xff.PEM"},
    };
    for (const auto &[excluded, included] : cases) {
        g_assert_true(search::is_index_excluded(excluded, data));
        g_assert_false(search::is_index_excluded(included, data));
    }
}

void test_limits() {
    const Fixture fixture;
    for (unsigned i = 0; i < 101; ++i) {
        write(fixture.root + "/file-" + std::to_string(i), "needle");
    }
    search::IndexLimits limits;
    limits.max_docs = 100;
    limits.max_total_body_bytes = 6;
    auto index = open(fixture, limits);
    ready(*index, fixture, RootIndexState::LIMITED);
    IndexQuery input;
    input.root = fixture.root;
    input.text = "file-";
    const auto names = query(*index, input);
    g_assert_cmpuint(names.hits.size(), ==, 100);
    g_assert_true(names.stale);
    input.content = "needle";
    g_assert_cmpuint(query(*index, input).hits.size(), ==, 1);

    index->set_watched(fixture.root, false);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::STALE); }, 3000));
    const auto removed = names.hits.front().path;
    g_assert_true(disk::remove(removed));
    index->set_watched(fixture.root, true);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::LIMITED); }, 3000));
    input.content.clear();
    const auto rescanned = query(*index, input);
    g_assert_cmpuint(rescanned.hits.size(), ==, 100);
    g_assert_cmpuint(paths(rescanned).count(removed), ==, 0);

    std::size_t updates = 0;
    index->signal_root_changed().connect([&](const auto &) { ++updates; });
    index->set_watched(fixture.root, false);
    std::this_thread::sleep_for(650ms);
    index->set_watched(fixture.root, true);
    std::this_thread::sleep_for(650ms);
    g_assert_false(query(*index, input).hits.empty());
    g_assert_cmpuint(updates, ==, 1);
    g_assert_true(has_state(*index, RootIndexState::LIMITED));
}

bool becomes(Index &index, const IndexQuery &input, const std::set<std::string> &expected) {
    const auto stop = Clock::now() + 2s;
    while (Clock::now() < stop) {
        if (paths(query(index, input)) == expected) {
            return Clock::now() <= stop;
        }
        std::this_thread::sleep_for(20ms);
    }
    return false;
}

void test_watcher() {
    const Fixture fixture;
    auto index = open(fixture);
    auto created = mon::Watcher::create();
    g_assert_true(created.ok());
    auto watcher = std::move(created).value();
    const auto file = fixture.root + "/created.txt";
    const auto moved = fixture.root + "/renamed.txt";
    const auto stable = fixture.root + "/unchanged.txt";
    const auto dir = fixture.root + "/folder";
    const auto moved_dir = fixture.root + "/moved";
    const auto child = dir + "/child.txt";
    write(stable, "stable content");
    g_assert_true(disk::create_directory(dir));
    write(child, "nested content");

    bool active = false;
    bool overflow_was_stale = false;
    bool pending = false;
    std::optional<Clock::time_point> last_signal;
    index->signal_root_changed().connect([&](const auto &) {
        const auto now = Clock::now();
        if (last_signal) {
            g_assert_true(now - *last_signal >= 495ms);
        }
        last_signal = now;
    });
    watcher->signal_state().connect([&](const auto &info, const auto &) {
        if (info.state == mon::WatchState::ACTIVE || (info.state == mon::WatchState::DEGRADED &&
                                                      info.reason != mon::WatchReason::OVERFLOW)) {
            active = true;
            index->set_watched(info.path, true);
        }
    });
    watcher->signal_events().connect([&](const auto &events) {
        index->apply_events(events);
        for (const auto &event : events) {
            if (event->kind == core::EventKind::OVERFLOW ||
                (event->kind == core::EventKind::CREATE && event->path == file)) {
                IndexQuery input;
                input.root = fixture.root;
                index->query_async(std::move(input), [&, kind = event->kind](auto result) {
                    g_assert_true(result.ok());
                    if (kind == core::EventKind::OVERFLOW) {
                        overflow_was_stale = result.value().stale;
                    } else {
                        pending = result.value().pending > 0;
                        g_assert_false(result.value().stale);
                    }
                });
            }
        }
    });
    g_assert_true(watcher->add_root(fixture.root, mon::WatchMode::RECURSIVE).ok());
    g_assert_true(wait_until([&] { return active; }, 3000));
    add(*index, fixture.root);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::READY); }, 5000));

    IndexQuery input;
    input.root = fixture.root;
    input.content = "first content";
    write(file, "first content");
    g_assert_true(becomes(*index, input, {file}));
    g_assert_true(pending);
    write(file, "changed content");
    input.content = "changed content";
    g_assert_true(becomes(*index, input, {file}));
    disk::rename(file, moved);
    g_assert_true(becomes(*index, input, {moved}));
    g_assert_true(disk::remove(moved));
    g_assert_true(becomes(*index, input, {}));
    disk::rename(dir, moved_dir);
    input.content = "nested content";
    g_assert_true(becomes(*index, input, {moved_dir + "/child.txt"}));

    write(stable, "overflow recovery");
    mon::testing::inject_overflow(*watcher);
    g_assert_true(wait_until([&] { return overflow_was_stale; }, 3000));
    input.content = "overflow recovery";
    g_assert_true(becomes(*index, input, {stable}));
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::READY); }, 3000));

    watcher.reset();
    index->set_watched(fixture.root, false);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::STALE); }, 3000));
    const auto reads = search::testing::index_body_reads();
    write(stable, "while watching was stopped");
    index->set_watched(fixture.root, true);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::READY); }, 3000));
    input.content = "watching was stopped";
    g_assert_true(paths(query(*index, input)) == std::set<std::string>{stable});
    g_assert_cmpuint(search::testing::index_body_reads() - reads, ==, 1);
}

void test_shutdown() {
    const Fixture fixture;
    for (unsigned i = 0; i < 10'000; ++i) {
        write(fixture.root + "/file-" + std::to_string(i), "needle");
    }
    auto index = open(fixture);
    index->set_watched(fixture.root, true);
    add(*index, fixture.root);
    g_assert_true(wait_until([&] { return has_state(*index, RootIndexState::SCANNING); }, 5000));
    IndexQuery input;
    input.root = fixture.root;
    input.content = "needle";
    g_assert_true(query(*index, input).stale);
    bool after = false;
    index->signal_root_changed().connect([&](const auto &) { after = true; });
    for (unsigned i = 0; i < 20; ++i) {
        core::Event event;
        event.kind = core::EventKind::CLOSE_WRITE;
        event.path = fixture.root + "/file-" + std::to_string(i);
        index->apply_events({core::make_event(std::move(event))});
        index->query_async(input, [&](auto) { after = true; });
    }
    index->remove_root(fixture.root, [&](auto) { after = true; });
    index->shutdown();
    index.reset();
    g_assert_false(wait_until([&] { return after; }, 50));
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/search/index/open", test_open);
    g_test_add_func("/search/index/search", test_search);
    g_test_add_func("/search/index/exclusions", test_exclusions);
    g_test_add_func("/search/index/limits", test_limits);
    g_test_add_func("/search/index/watcher", test_watcher);
    g_test_add_func("/search/index/shutdown", test_shutdown);
    return g_test_run();
}
