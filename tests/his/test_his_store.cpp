#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string_view>
#include <thread>

#include <giomm/init.h>
#include <glib.h>
#include <glibmm/miscutils.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "his/his_testing.hpp"
#include "test_support.hpp"

namespace {

namespace disk = std::filesystem;
using namespace filescope;
using his::testing::flush;
using his::testing::Rows;

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): test helper takes a path, then contents.
void write_file(const std::string &path, const std::string &bytes) {
    std::ofstream file(path, std::ios::binary);
    file << bytes;
    file.close();
    g_assert_true(file.good());
}

std::string read_file(const std::string &path) {
    std::ifstream input(path, std::ios::binary);
    g_assert_true(input.good());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

mode_t permissions(const std::string &path) {
    struct stat info {};
    g_assert_cmpint(lstat(path.c_str(), &info), ==, 0);
    return info.st_mode & 07777;
}

struct Fixture {
    test::TestEnvironment environment;
    std::string data = environment.root() + "/history";
    std::string database = data + "/history.db";
    his::Limits limits;
    std::unique_ptr<his::History> history;

    void open() {
        auto result = his::History::open({data, limits});
        if (!result) {
            g_error("History open failed: %s", result.error().message.c_str());
        }
        history = std::move(result).value();
        flush(*history);
    }

    Rows sql(const std::string &statement) const {
        auto result = his::testing::query(database, statement);
        if (!result) {
            g_error("Fixture SQL failed: %s", result.error().message.c_str());
        }
        return std::move(result).value();
    }

    std::string path(const std::string &name) const { return environment.root() + "/" + name; }

    void capture(const std::string &file, const std::string &bytes) {
        write_file(file, bytes);
        his::testing::capture(*history, file);
        flush(*history);
    }
};

template <typename T, typename F> core::Result<T> await(F request, unsigned timeout_ms = 3000) {
    std::optional<core::Result<T>> result;
    const auto main = std::this_thread::get_id();
    request([&](core::Result<T> value) {
        g_assert_true(main == std::this_thread::get_id());
        g_assert_false(result.has_value());
        result = std::move(value);
    });
    g_assert_true(test::wait_until([&] { return result.has_value(); }, timeout_ms));
    if (result) {
        return std::move(*result);
    }
    g_error("History callback did not complete");
}

his::FileHistory load(his::History &history, const std::string &path) {
    auto result = await<his::FileHistory>(
        [&](his::HistorySlot done) { history.load_history_async(path, std::move(done)); });
    g_assert_true(result.ok());
    return std::move(result).value();
}

his::DirSnapshot snapshot(his::History &history, const std::string &root,
                          const std::string &label = "snapshot") {
    auto result = await<his::DirSnapshot>(
        [&](his::DirSnapshotSlot done) {
            history.create_dir_snapshot_async(root, label, std::move(done));
        },
        30000);
    g_assert_true(result.ok());
    return std::move(result).value();
}

his::DirRestorePlan restore_plan(his::History &history, his::DirSnapshotId id, bool extras) {
    auto result = await<his::DirRestorePlan>(
        [&](his::DirRestorePlanSlot done) {
            history.plan_dir_restore_async(id, extras, std::move(done));
        },
        30000);
    g_assert_true(result.ok());
    return std::move(result).value();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): event sequence precedes its timestamp.
core::Event event(core::EventKind kind, const std::string &path, std::uint64_t seq,
                  std::int64_t at) {
    core::Event result;
    result.kind = kind;
    result.path = path;
    result.seq = seq;
    result.observed_at_us = at;
    return result;
}

using Action = his::DirRestoreAction;

std::map<std::string, std::string> tree_contents(const std::string &root) {
    std::map<std::string, std::string> contents;
    for (const auto &entry : disk::recursive_directory_iterator(root)) {
        const auto path = entry.path().lexically_relative(root).string();
        if (entry.is_symlink()) {
            contents.emplace(path + "@", disk::read_symlink(entry).string());
        } else if (entry.is_directory()) {
            contents.emplace(path + "/", "");
        } else {
            contents.emplace(path, read_file(entry.path().string()));
        }
    }
    return contents;
}

std::vector<std::string> actions(const his::DirRestorePlan &plan, Action action) {
    std::vector<std::string> paths;
    for (const auto &item : plan.items) {
        if (item.action == action) {
            paths.push_back(item.path);
        }
    }
    return paths;
}

std::vector<his::DirSnapshot> snapshots(const Fixture &fixture, const std::string &root) {
    auto result = await<std::vector<his::DirSnapshot>>([&](his::DirSnapshotListSlot done) {
        fixture.history->list_dir_snapshots_async(root, std::move(done));
    });
    g_assert_true(result.ok());
    return std::move(result).value();
}

core::Result<his::DirRestoreResult> restore(const Fixture &fixture, his::DirSnapshotId id,
                                            bool extras, fs::Confirmation confirmation) {
    return await<his::DirRestoreResult>([&](his::DirRestoreSlot done) {
        fixture.history->restore_dir_async(id, extras, confirmation, std::move(done));
    });
}

void expect_no_restore_changes(const his::DirRestorePlan &plan) {
    g_assert_cmpuint(plan.restore_count, ==, 0);
    g_assert_cmpuint(plan.create_dir_count, ==, 0);
    g_assert_cmpuint(plan.trash_count, ==, 0);
}

void test_snapshot_restore() {
    Fixture fixture;
    g_assert_true(std::string(g_get_user_data_dir()) == fixture.path("data"));
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    for (const auto *dir : {"/d", "/empty", "/.git"}) {
        disk::create_directories(root + dir);
    }
    const auto a = root + "/a.txt";
    const auto b = root + "/d/b.txt";
    write_file(a, "1");
    write_file(b, "2");
    write_file(root + "/.git/config", "excluded");
    write_file(root + "/.env", "secret");
    write_file(root + "/large", "");
    disk::resize_file(root + "/large", 9ULL * 1024U * 1024U);
    disk::create_symlink("a.txt", root + "/link");
    g_assert_cmpint(chmod(a.c_str(), 0640), ==, 0);

    const auto saved = snapshot(*fixture.history, root, "전");
    g_assert_cmpuint(saved.files, ==, 2);
    g_assert_cmpuint(saved.dirs, ==, 2);
    g_assert_cmpuint(saved.not_stored, ==, 4);
    g_assert_cmpuint(saved.total_bytes, ==, 2);
    g_assert_true(fixture.sql("SELECT rel_path FROM dir_snapshot_entries WHERE sha256 IS NOT NULL "
                              "ORDER BY rel_path") == (Rows{{"a.txt"}, {"d/b.txt"}}));
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs") == (Rows{{"1"}, {"1"}}));
    const auto listing = snapshots(fixture, root);
    g_assert_cmpuint(listing.size(), ==, 1);
    g_assert_cmpint(listing.front().id, ==, saved.id);
    g_assert_cmpstr(listing.front().label.c_str(), ==, "전");
    g_assert_true(snapshots(fixture, root + "/d").empty());
    for (const auto &label : {std::string{}, std::string(201, 'a'), std::string(1, '\xff')}) {
        const auto result = await<his::DirSnapshot>([&](his::DirSnapshotSlot done) {
            fixture.history->create_dir_snapshot_async(root, label, std::move(done));
        });
        g_assert_false(result.ok());
        g_assert_true(result.error().code == core::ErrorCode::FAILED);
    }

    write_file(a, "x");
    disk::remove(b);
    disk::remove(root + "/empty");
    disk::remove(root + "/.env");
    write_file(root + "/new.txt", "new");
    disk::create_directory(root + "/extra");
    write_file(root + "/extra/a", "extra a");
    write_file(root + "/extra/b", "extra b");
    const auto before = tree_contents(root);
    for (const bool extras : {false, true}) {
        const auto plan = restore_plan(*fixture.history, saved.id, extras);
        g_assert_true(actions(plan, Action::RESTORE) == (std::vector<std::string>{a, b}));
        g_assert_true(actions(plan, Action::CREATE_DIR) ==
                      std::vector<std::string>{root + "/empty"});
        const auto extras_expected =
            extras ? std::vector{root + "/extra", root + "/new.txt"} : std::vector<std::string>{};
        g_assert_true(actions(plan, Action::TRASH_EXTRA) == extras_expected);
        const auto unavailable = actions(plan, Action::UNRESTORABLE);
        g_assert_true(std::find(unavailable.begin(), unavailable.end(), root + "/.env") !=
                      unavailable.end());
    }
    g_assert_true(tree_contents(root) == before);
    const auto refused = restore(fixture, saved.id, true, fs::Confirmation::NONE);
    g_assert_false(refused.ok());
    g_assert_true(refused.error().code == core::ErrorCode::NOT_CONFIRMED);
    g_assert_true(tree_contents(root) == before);

    const auto restored = restore(fixture, saved.id, true, fs::Confirmation::CONFIRMED);
    g_assert_true(restored.ok());
    g_assert_true(restored.value().failed.empty());
    g_assert_cmpuint(restored.value().restored, ==, 2);
    g_assert_cmpuint(restored.value().created_dirs, ==, 1);
    g_assert_cmpuint(restored.value().trashed, ==, 2);
    g_assert_true(read_file(a) == "1");
    g_assert_true(read_file(b) == "2");
    g_assert_cmpuint(permissions(a), ==, 0640);
    g_assert_true(disk::is_directory(root + "/empty"));
    g_assert_false(disk::exists(root + "/new.txt"));
    g_assert_false(disk::exists(root + "/extra"));
    const auto trash = fixture.path("data/Trash/files");
    g_assert_true(read_file(trash + "/new.txt") == "new");
    g_assert_true(read_file(trash + "/extra/a") == "extra a");
    g_assert_true(read_file(trash + "/extra/b") == "extra b");
    const auto history = load(*fixture.history, a);
    g_assert_cmpuint(history.versions.size(), ==, 1);
    g_assert_true(history.versions.front().origin == his::Origin::PRE_RESTORE);
    const auto content = await<std::string>([&](his::ContentSlot done) {
        fixture.history->read_content_async(history.versions.front().id, std::move(done));
    });
    g_assert_true(content.ok());
    g_assert_true(content.value() == "x");
    expect_no_restore_changes(restore_plan(*fixture.history, saved.id, true));
    g_assert_cmpint(chmod(a.c_str(), 0600), ==, 0);
    g_assert_true(actions(restore_plan(*fixture.history, saved.id, true), Action::RESTORE) ==
                  std::vector<std::string>{a});
    g_assert_cmpint(chmod(a.c_str(), 0640), ==, 0);

    disk::remove(a);
    disk::create_directory(a);
    write_file(a + "/keep", "untouched");
    const auto conflict = restore_plan(*fixture.history, saved.id, true);
    const auto unavailable = actions(conflict, Action::UNRESTORABLE);
    g_assert_true(std::find(unavailable.begin(), unavailable.end(), a) != unavailable.end());
    expect_no_restore_changes(conflict);
    g_assert_true(restore(fixture, saved.id, true, fs::Confirmation::CONFIRMED).ok());
    g_assert_true(read_file(a + "/keep") == "untouched");
}

void test_snapshot_restore_failures() {
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    const auto blocked = root + "/blocked";
    const auto allowed = root + "/restore-me";
    disk::create_directories(blocked);
    write_file(blocked + "/child", "blocked");
    write_file(allowed, "restored");
    const auto saved = snapshot(*fixture.history, root);
    disk::remove(blocked + "/child");
    disk::remove(allowed);
    if (geteuid() != 0) {
        g_assert_cmpint(chmod(blocked.c_str(), 0000), ==, 0);
        const auto result = restore(fixture, saved.id, false, fs::Confirmation::CONFIRMED);
        g_assert_cmpint(chmod(blocked.c_str(), 0700), ==, 0);
        g_assert_true(result.ok());
        g_assert_cmpuint(result.value().failed.size(), ==, 1);
        g_assert_true(result.value().failed.front().first == blocked + "/child");
        g_assert_true(result.value().failed.front().second.code ==
                      core::ErrorCode::PERMISSION_DENIED);
        g_assert_cmpuint(result.value().restored, ==, 1);
        g_assert_true(read_file(allowed) == "restored");
        g_assert_false(disk::exists(blocked + "/child"));
    } else {
        g_test_message("Permission-denied case skipped for root");
    }
}

void test_snapshot_protected_restore() {
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    disk::create_directory(root);
    const auto name = disk::path(fixture.environment.root()).filename().string();
    write_file(root + "/" + name, "protected fixture");
    const auto saved = snapshot(*fixture.history, root);
    fixture.sql("UPDATE dir_snapshots SET root=x'2f757372'"); // Place the fixture at /usr.
    const auto path = "/usr/" + name;
    g_assert_false(disk::exists(path));
    const auto plan = restore_plan(*fixture.history, saved.id, false);
    g_assert_true(actions(plan, Action::RESTORE) == std::vector<std::string>{path});
    const auto result = restore(fixture, saved.id, false, fs::Confirmation::CONFIRMED);
    g_assert_true(result.ok());
    g_assert_cmpuint(result.value().restored, ==, 0);
    g_assert_cmpuint(result.value().failed.size(), ==, 1);
    g_assert_true(result.value().failed.front().first == path);
    g_assert_true(result.value().failed.front().second.code == core::ErrorCode::PROTECTED_PATH);
    g_assert_false(disk::exists(path));
}

void test_snapshot_retention_and_refs() {
    Fixture fixture;
    fixture.limits.max_versions_per_file = 1;
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    disk::create_directory(root);
    const auto file = root + "/file";
    fixture.capture(file, "original");
    const auto first = snapshot(*fixture.history, root);
    const auto blobs = fixture.data + "/blobs";
    const auto original = tree_contents(blobs);
    g_assert_cmpuint(original.size(), ==, 2); // The shard and the blob.
    const auto old_blob = blobs + '/' + original.rbegin()->first;
    fixture.capture(file, "new");
    g_assert_cmpuint(load(*fixture.history, file).versions.size(), ==, 1);
    g_assert_true(read_file(old_blob) == "original");
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs ORDER BY size") == (Rows{{"1"}, {"1"}}));

    his::DirSnapshot last;
    for (unsigned i = 0; i < 20; ++i) {
        last = snapshot(*fixture.history, root);
    }
    const auto list = snapshots(fixture, root);
    g_assert_cmpuint(list.size(), ==, 20);
    g_assert_cmpint(list.front().id, ==, last.id);
    g_assert_cmpint(list.back().id, >, first.id);
    g_assert_false(disk::exists(old_blob));
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs") == Rows{{"21"}});

    fixture.history.reset();
    fixture.sql("UPDATE blobs SET ref_count=123");
    fixture.open();
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs") == Rows{{"21"}});
    const auto remove = [&](his::DirSnapshotId id) {
        return await<void>([&](his::DoneSlot done) {
            fixture.history->delete_dir_snapshot_async(id, std::move(done));
        });
    };
    g_assert_true(remove(last.id).ok());
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs") == Rows{{"20"}});
    const auto missing = remove(last.id);
    g_assert_false(missing.ok());
    g_assert_true(missing.error().code == core::ErrorCode::NOT_FOUND);

    const auto stored = tree_contents(blobs);
    const auto new_blob = std::find_if(stored.begin(), stored.end(),
                                       [](const auto &entry) { return entry.second == "new"; });
    g_assert_true(new_blob != stored.end());
    disk::remove(blobs + '/' + new_blob->first);
    g_assert_true(actions(restore_plan(*fixture.history, list.back().id, true),
                          Action::UNRESTORABLE) == std::vector<std::string>{file});
    fixture.history.reset();
    fixture.open();
    g_assert_true(fixture.sql("SELECT DISTINCT stored,sha256 FROM dir_snapshot_entries") ==
                  (Rows{{"0", std::nullopt}}));
    g_assert_true(fixture.sql("SELECT * FROM blobs").empty());
    g_assert_true(actions(restore_plan(*fixture.history, list.back().id, true),
                          Action::UNRESTORABLE) == std::vector<std::string>{file});

    const auto unshared = snapshot(*fixture.history, root);
    g_assert_true(disk::exists(blobs + '/' + new_blob->first));
    g_assert_true(remove(unshared.id).ok());
    g_assert_false(disk::exists(blobs + '/' + new_blob->first));
}

void test_snapshot_limit(gconstpointer kind) {
    Fixture fixture;
    if (kind) {
        fixture.limits.snapshot_max_bytes = 1;
    } else {
        fixture.limits.snapshot_max_files = 3;
    }
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    disk::create_directory(root);
    fixture.capture(root + "/a", "kept");
    write_file(root + "/b", "b");
    write_file(root + "/c", "c");
    write_file(root + "/d", "d");
    const auto before = tree_contents(fixture.data + "/blobs");
    const auto result = await<his::DirSnapshot>([&](his::DirSnapshotSlot done) {
        fixture.history->create_dir_snapshot_async(root, "over limit", std::move(done));
    });
    g_assert_false(result.ok());
    g_assert_true(result.error().code == core::ErrorCode::TOO_LARGE);
    g_assert_true(snapshots(fixture, root).empty());
    g_assert_true(fixture.sql("SELECT * FROM dir_snapshot_entries").empty());
    const auto after = tree_contents(fixture.data + "/blobs");
    for (const auto &[path, bytes] : after) {
        if (path.back() != '/') {
            g_assert_true(before.count(path) == 1 && before.at(path) == bytes);
        }
    }
    g_assert_true(fixture.sql("SELECT ref_count FROM blobs") == Rows{{"1"}});
}

void test_snapshot_extra_property() {
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("snapshot-root");
    disk::create_directories(root + "/.git");
    disk::create_symlink("absent", root + "/link");
    write_file(root + "/.env", "secret");
    const auto id = snapshot(*fixture.history, root).id;
    const std::vector<std::string> unavailable{root + "/.git", root + "/link", root + "/.env"};
    std::mt19937 random(14014);
    for (unsigned trial = 0; trial < 50; ++trial) {
        for (const auto &path : unavailable) {
            disk::remove_all(path);
            switch (random() % 4) {
            case 0:
                break;
            case 1:
                write_file(path, "file now");
                break;
            case 2:
                disk::create_symlink("absent", path);
                break;
            default:
                disk::create_directories(path + "/child");
                write_file(path + "/child/file", "under unavailable item");
                break;
            }
        }
        write_file(root + "/extra", std::to_string(random()));
        const auto before = tree_contents(root);
        const auto plan = restore_plan(*fixture.history, id, true);
        g_assert_true(actions(plan, Action::TRASH_EXTRA) ==
                      std::vector<std::string>{root + "/extra"});
        g_assert_true(tree_contents(root) == before);
    }
}

void test_snapshot_kill_before_commit() {
    Fixture fixture;
    const auto root = fixture.path("snapshot-root");
    disk::create_directory(root);
    write_file(root + "/a", "new blob");
    for (unsigned attempt = 0; attempt <= 20; ++attempt) {
        const bool kill = attempt < 20;
        std::array<std::string, 5> args{"/proc/self/exe", "--snapshot-crash-child", fixture.data,
                                        root, kill ? "kill" : "exit"};
        std::array<char *, 6> child{};
        std::transform(args.begin(), args.end(), child.begin(),
                       [](auto &arg) { return arg.data(); });
        int status = 0;
        g_assert_true(g_spawn_sync(nullptr, child.data(), nullptr, G_SPAWN_DEFAULT, nullptr,
                                   nullptr, nullptr, nullptr, &status, nullptr));
        if (kill) {
            g_assert_true(WIFSIGNALED(status));
            g_assert_cmpint(WTERMSIG(status), ==, SIGKILL);
        } else {
            g_assert_true(WIFEXITED(status));
            g_assert_cmpint(WEXITSTATUS(status), ==, 77);
        }
        const auto orphan = tree_contents(fixture.data + "/blobs");
        g_assert_cmpuint(orphan.size(), ==, 2);
        g_assert_true(orphan.rbegin()->second == "new blob");
        fixture.open();
        g_assert_true(fixture.sql("PRAGMA integrity_check") == Rows{{"ok"}});
        g_assert_true(fixture.sql("PRAGMA foreign_key_check").empty());
        g_assert_true(fixture.sql("SELECT * FROM dir_snapshots").empty());
        g_assert_true(fixture.sql("SELECT * FROM dir_snapshot_entries").empty());
        g_assert_true(fixture.sql("SELECT * FROM blobs").empty());
        for (const auto &entry : disk::recursive_directory_iterator(fixture.data + "/blobs")) {
            g_assert_true(entry.is_directory());
        }
        fixture.history.reset();
    }
}

constexpr unsigned lifetime_files = 2000;

std::string make_snapshot_tree(const Fixture &fixture, unsigned files) {
    const auto root = fixture.path("snapshot-root");
    disk::create_directory(root);
    for (unsigned i = 0; i < files; ++i) {
        write_file(root + "/file-" + std::to_string(i), "saved");
    }
    return root;
}

void test_snapshot_shutdown() {
    Fixture fixture;
    fixture.open();
    const auto root = make_snapshot_tree(fixture, lifetime_files);
    const auto event_path = root + "/absent";
    bool callback = false;
    fixture.history->create_dir_snapshot_async(root, "interrupted", [&](auto) { callback = true; });
    fixture.history->record_events(
        {core::make_event(event(core::EventKind::DELETE, event_path, 1, g_get_real_time()))});
    g_assert_true(load(*fixture.history, event_path).versions.empty());
    fixture.history->shutdown();
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    g_assert_false(callback);
    g_assert_true(fixture.sql("SELECT * FROM dir_snapshots").empty());
    g_assert_true(fixture.sql("SELECT count(*) FROM events") == Rows{{"1"}});
}

void test_snapshot_restore_shutdown() {
    Fixture fixture;
    fixture.open();
    const auto root = make_snapshot_tree(fixture, lifetime_files);
    const auto id = snapshot(*fixture.history, root).id;
    for (const auto &entry : disk::directory_iterator(root)) {
        write_file(entry.path().string(), "changed");
    }
    bool callback = false;
    unsigned captured = 0;
    fixture.history->signal_version_added().connect([&](const his::Version &version) {
        g_assert_true(version.origin == his::Origin::PRE_RESTORE);
        ++captured;
    });
    fixture.history->restore_dir_async(id, false, fs::Confirmation::CONFIRMED,
                                       [&](auto) { callback = true; });
    const auto event_path = root + "/absent";
    fixture.history->record_events(
        {core::make_event(event(core::EventKind::DELETE, event_path, 1, g_get_real_time()))});
    g_assert_true(load(*fixture.history, event_path).versions.empty());
    g_assert_true(test::wait_until([&] { return captured > 0; }, 3000));
    fixture.history->shutdown();
    const auto delivered = captured;
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
    g_assert_false(callback);
    g_assert_cmpuint(captured, ==, delivered);
    unsigned restored = 0;
    for (const auto &entry : disk::directory_iterator(root)) {
        const auto bytes = read_file(entry.path().string());
        g_assert_true(bytes == "saved" || bytes == "changed");
        restored += bytes == "saved";
    }
    g_assert_cmpuint(restored, >, 0);
    g_assert_cmpuint(restored, <, lifetime_files);
    g_assert_true(fixture.sql("SELECT count(*) FROM events") == Rows{{"1"}});
}

void test_snapshot_benchmark() {
    if (!g_test_perf()) {
        g_test_skip("Run with -m perf to measure directory snapshot and planning");
        return;
    }
    for (const unsigned files : {lifetime_files, 20000U}) {
        Fixture fixture;
        fixture.open();
        const auto root = make_snapshot_tree(fixture, files);
        const auto started = g_get_monotonic_time();
        const auto saved = snapshot(*fixture.history, root);
        const auto captured = g_get_monotonic_time();
        const auto plan = restore_plan(*fixture.history, saved.id, true);
        const auto planned = g_get_monotonic_time();
        g_assert_cmpuint(saved.files, ==, files);
        g_assert_cmpuint(plan.unchanged, ==, files);
        expect_no_restore_changes(plan);
        g_test_message("files=%u create_us=%" G_GINT64_FORMAT " plan_us=%" G_GINT64_FORMAT, files,
                       captured - started, planned - captured);
    }
}

void test_open_migration_permissions() {
    Fixture fixture;
    fixture.open();
    g_assert_cmpuint(permissions(fixture.data), ==, 0700);
    g_assert_cmpuint(permissions(fixture.data + "/tmp"), ==, 0700);
    g_assert_cmpuint(permissions(fixture.data + "/blobs"), ==, 0700);
    for (const auto *suffix : {"", "-wal", "-shm"}) {
        g_assert_cmpuint(permissions(fixture.database + suffix), ==, 0600);
    }
    const Rows version{{"3"}};
    const Rows required{{"blobs"},
                        {"checkpoints"},
                        {"checkpoints_root"},
                        {"dir_snapshot_entries"},
                        {"dir_snapshot_entries_blob"},
                        {"dir_snapshots"},
                        {"dir_snapshots_root"},
                        {"events"},
                        {"events_path"},
                        {"events_time"},
                        {"files"},
                        {"files_deleted"},
                        {"gaps"},
                        {"renames"},
                        {"renames_from"},
                        {"renames_to"},
                        {"sessions"},
                        {"versions"},
                        {"versions_age"},
                        {"versions_path"}};
    g_assert_true(fixture.sql("PRAGMA user_version") == version);
    g_assert_true(fixture.sql("SELECT name FROM sqlite_master WHERE name NOT LIKE 'sqlite_%' "
                              "ORDER BY name") == required);
    fixture.history.reset();
}

void test_existing_v0_and_newer() {
    Fixture fixture;
    g_assert_true(disk::create_directory(fixture.data));
    g_assert_cmpint(chmod(fixture.data.c_str(), 0755), ==, 0);
    g_assert_true(fixture.sql("PRAGMA user_version=0").empty());
    const Rows zero{{"0"}};
    g_assert_true(fixture.sql("PRAGMA user_version") == zero);
    fixture.open();
    const Rows three{{"3"}};
    g_assert_true(fixture.sql("PRAGMA user_version") == three);
    g_assert_cmpuint(permissions(fixture.data), ==, 0700);
    fixture.history.reset();

    g_assert_true(fixture.sql("PRAGMA user_version=4").empty());
    const auto before = read_file(fixture.database);
    const auto result = his::History::open({fixture.data, {}});
    g_assert_false(result.ok());
    g_assert_true(result.error().code == core::ErrorCode::NOT_SUPPORTED);
    g_assert_true(before == read_file(fixture.database));
}

void create_v1_fixture(const Fixture &fixture) {
    const std::string hash(64, '0');
    disk::create_directories(fixture.data + "/blobs/00");
    write_file(fixture.data + "/blobs/00/" + hash, "x");
    fixture.sql(R"sql(
        PRAGMA user_version=1;
        CREATE TABLE sessions(id INTEGER PRIMARY KEY, started_at_us INTEGER NOT NULL, ended_at_us INTEGER);
        CREATE TABLE events(
          id INTEGER PRIMARY KEY, session_id INTEGER NOT NULL REFERENCES sessions(id),
          seq INTEGER NOT NULL, observed_at_us INTEGER NOT NULL, kind INTEGER NOT NULL,
          path BLOB NOT NULL, old_path BLOB, is_dir INTEGER NOT NULL, raw_mask INTEGER NOT NULL,
          merged_count INTEGER NOT NULL, gap_id INTEGER NOT NULL DEFAULT 0, size_delta INTEGER
        );
        CREATE INDEX events_time ON events(observed_at_us);
        CREATE INDEX events_path ON events(path, observed_at_us);
        CREATE TABLE blobs(
          sha256 BLOB PRIMARY KEY, size INTEGER NOT NULL, ref_count INTEGER NOT NULL CHECK(ref_count >= 0),
          created_at_us INTEGER NOT NULL
        ) WITHOUT ROWID;
        CREATE TABLE files(
          path BLOB PRIMARY KEY, last_number INTEGER NOT NULL, deleted_at_us INTEGER
        ) WITHOUT ROWID;
        CREATE INDEX files_deleted ON files(deleted_at_us) WHERE deleted_at_us IS NOT NULL;
        CREATE TABLE versions(
          id INTEGER PRIMARY KEY, path BLOB NOT NULL REFERENCES files(path), number INTEGER NOT NULL,
          captured_at_us INTEGER NOT NULL, origin INTEGER NOT NULL, size INTEGER NOT NULL,
          mtime_ns INTEGER NOT NULL, mode INTEGER NOT NULL, sha256 BLOB NOT NULL REFERENCES blobs(sha256),
          UNIQUE(path, number)
        );
        CREATE INDEX versions_path ON versions(path, number DESC);
        CREATE INDEX versions_age ON versions(captured_at_us);
        CREATE TABLE gaps(
          id INTEGER PRIMARY KEY, kind INTEGER NOT NULL, started_at_us INTEGER NOT NULL, ended_at_us INTEGER,
          root BLOB
        );
        INSERT INTO sessions VALUES(1,10,20);
        INSERT INTO blobs VALUES(zeroblob(32),1,1,11);
        INSERT INTO files VALUES(CAST('/watch/a' AS BLOB),1,15);
        INSERT INTO versions VALUES(1,CAST('/watch/a' AS BLOB),1,11,0,1,0,384,zeroblob(32));
        INSERT INTO events VALUES
          (1,1,1,15,7,CAST('/watch/b' AS BLOB),CAST('/watch/a' AS BLOB),0,0,1,0,NULL),
          (2,1,2,16,8,CAST('/other/d' AS BLOB),CAST('/watch/d' AS BLOB),1,0,1,0,NULL),
          (3,1,3,17,7,CAST('/watch/b' AS BLOB),CAST('/watch/.goutputstream-x' AS BLOB),0,0,1,0,NULL),
          (4,1,4,18,8,CAST('/watch/b' AS BLOB),CAST('/watch/.ssh/a' AS BLOB),0,0,1,0,NULL),
          (5,1,5,19,8,CAST('/watch/c' AS BLOB),NULL,0,0,1,0,NULL);
    )sql");
}

void test_v1_migration_rollback() {
    Fixture fixture;
    create_v1_fixture(fixture);
    const auto versions = fixture.sql("SELECT * FROM versions");
    const auto blobs = fixture.sql("SELECT * FROM blobs");
    const auto child = fork();
    g_assert_cmpint(child, >=, 0);
    if (child == 0) {
        using his::testing::FaultPoint;
        static_cast<void>(his::testing::open_with_fault({fixture.data, {}},
                                                        FaultPoint::AFTER_MIGRATION_BACKFILL));
        _exit(1);
    }
    int status = 0;
    g_assert_cmpint(waitpid(child, &status, 0), ==, child);
    g_assert_true(WIFEXITED(status));
    g_assert_cmpint(WEXITSTATUS(status), ==, 77);
    g_assert_true(fixture.sql("PRAGMA user_version") == Rows{{"1"}});
    g_assert_true(fixture.sql("SELECT name FROM sqlite_master WHERE name='renames'").empty());
    fixture.open();
    g_assert_true(fixture.sql("PRAGMA user_version") == Rows{{"3"}});
    const Rows renames{{"15", "/watch/a", "/watch/b", "0"}, {"16", "/watch/d", "/other/d", "1"}};
    g_assert_true(fixture.sql("SELECT at_us,from_path,to_path,is_dir FROM renames ORDER BY id") ==
                  renames);
    g_assert_true(fixture.sql("SELECT moved_to FROM files") == Rows{{std::nullopt}});
    g_assert_true(fixture.sql("SELECT * FROM versions") == versions);
    g_assert_true(fixture.sql("SELECT * FROM blobs") == blobs);
    g_assert_true(fixture.sql("PRAGMA integrity_check") == Rows{{"ok"}});
}

void test_v2_migration_rollback() {
    Fixture fixture;
    create_v1_fixture(fixture);
    fixture.sql(R"sql(
        CREATE TABLE renames(
          id INTEGER PRIMARY KEY, at_us INTEGER NOT NULL, from_path BLOB NOT NULL,
          to_path BLOB NOT NULL, is_dir INTEGER NOT NULL
        );
        CREATE INDEX renames_to ON renames(to_path,at_us);
        CREATE INDEX renames_from ON renames(from_path,at_us);
        ALTER TABLE files ADD COLUMN moved_to BLOB;
        CREATE TABLE checkpoints(
          id INTEGER PRIMARY KEY, created_at_us INTEGER NOT NULL, root BLOB NOT NULL,
          label BLOB NOT NULL
        );
        CREATE INDEX checkpoints_root ON checkpoints(root,created_at_us);
        INSERT INTO renames VALUES(1,15,x'2f77617463682f61',x'2f77617463682f62',0);
        INSERT INTO checkpoints VALUES(1,11,x'2f7761746368',x'6265666f7265');
        PRAGMA user_version=2;
    )sql");
    const auto versions = fixture.sql("SELECT * FROM versions");
    const auto renames = fixture.sql("SELECT * FROM renames");
    const auto checkpoints = fixture.sql("SELECT * FROM checkpoints");
    const auto blobs = fixture.sql("SELECT * FROM blobs");
    const auto child = fork();
    g_assert_cmpint(child, >=, 0);
    if (child == 0) {
        using his::testing::FaultPoint;
        static_cast<void>(his::testing::open_with_fault({fixture.data, {}},
                                                        FaultPoint::AFTER_SNAPSHOT_MIGRATION));
        _exit(1);
    }
    int status = 0;
    g_assert_cmpint(waitpid(child, &status, 0), ==, child);
    g_assert_true(WIFEXITED(status));
    g_assert_cmpint(WEXITSTATUS(status), ==, 77);
    g_assert_true(fixture.sql("PRAGMA user_version") == Rows{{"2"}});
    g_assert_true(
        fixture.sql("SELECT name FROM sqlite_master WHERE name LIKE 'dir_snapshot%'").empty());
    fixture.open();
    g_assert_true(fixture.sql("PRAGMA user_version") == Rows{{"3"}});
    g_assert_true(fixture.sql("SELECT * FROM versions") == versions);
    g_assert_true(fixture.sql("SELECT * FROM renames") == renames);
    g_assert_true(fixture.sql("SELECT * FROM checkpoints") == checkpoints);
    g_assert_true(fixture.sql("SELECT * FROM blobs") == blobs);
    g_assert_true(fixture.sql("SELECT * FROM dir_snapshots").empty());
    g_assert_true(fixture.sql("SELECT * FROM dir_snapshot_entries").empty());
    g_assert_true(fixture.sql("PRAGMA integrity_check") == Rows{{"ok"}});
}

void test_corrupt_reset() {
    Fixture fixture;
    g_assert_true(disk::create_directory(fixture.data));
    const std::string corrupt(200, '\xff');
    write_file(fixture.database, corrupt);
    fixture.open();
    unsigned resets = 0;
    fixture.history->signal_state().connect([&](his::State state, const auto &error) {
        g_assert_true(state == his::State::READY);
        g_assert_true(error.has_value());
        g_assert_true(error->code == core::ErrorCode::IO);
        g_assert_cmpstr(error->message.c_str(), ==, "history reset");
        ++resets;
    });
    g_assert_true(test::wait_until([&] { return resets == 1; }, 3000));
    while (g_main_context_iteration(nullptr, false)) {
    }
    g_assert_cmpuint(resets, ==, 1);
    unsigned backups = 0;
    for (const auto &entry : disk::directory_iterator(fixture.data)) {
        if (entry.path().filename().string().find("history.db.corrupt-") == 0) {
            g_assert_true(read_file(entry.path()) == corrupt);
            ++backups;
        }
    }
    g_assert_cmpuint(backups, ==, 1);
    const Rows ok{{"ok"}};
    g_assert_true(fixture.sql("PRAGMA integrity_check") == ok);
}

void test_events_and_retention() {
    Fixture fixture;
    fixture.limits.max_event_rows = 5;
    fixture.open();
    const auto path = fixture.path("raw-\xff");
    const auto now = g_get_real_time();
    auto create = event(core::EventKind::CREATE, path, 1, now);
    create.raw_mask = 256;
    create.size_delta = 4;
    auto modify = event(core::EventKind::MODIFY, path, 2, now + 1);
    modify.merged_count = 3;
    auto rename = event(core::EventKind::RENAME, fixture.path("moved"), 3, now + 2);
    rename.old_path = path;
    rename.is_dir = true;
    auto overflow = event(core::EventKind::OVERFLOW, "", 4, now + 3);
    auto resync = event(core::EventKind::RESYNC_DONE, fixture.path("root"), 5, now + 4);
    overflow.gap_id = 23;
    resync.gap_id = 23;
    auto self = event(core::EventKind::MODIFY, fixture.data + "/history.db", 6, now + 5);

    fixture.history->record_events({core::make_event(create), core::make_event(modify),
                                    core::make_event(rename), core::make_event(overflow),
                                    core::make_event(self)});
    flush(*fixture.history);
    const Rows gap_open{{"0", std::to_string(now + 3), std::nullopt}};
    g_assert_true(fixture.sql("SELECT kind,started_at_us,ended_at_us FROM gaps") == gap_open);
    fixture.history->record_events({core::make_event(resync)});
    flush(*fixture.history);

    const auto fields =
        "SELECT seq,observed_at_us,kind,path,old_path,is_dir,raw_mask,"
        "merged_count,gap_id,size_delta,typeof(path),session_id FROM events ORDER BY id";
    Rows expected;
    for (const auto *entry : {&create, &modify, &rename, &overflow, &resync}) {
        expected.push_back(
            {std::to_string(entry->seq), std::to_string(entry->observed_at_us),
             std::to_string(static_cast<int>(entry->kind)), entry->path,
             entry->old_path.empty() ? std::nullopt : std::make_optional(entry->old_path),
             entry->is_dir ? "1" : "0", std::to_string(entry->raw_mask),
             std::to_string(entry->merged_count), std::to_string(entry->gap_id),
             entry->size_delta ? std::make_optional(std::to_string(*entry->size_delta))
                               : std::nullopt,
             "blob", "1"});
    }
    g_assert_true(fixture.sql(fields) == expected);
    const Rows gap_closed{{"0", std::to_string(now + 3), std::to_string(now + 4)}};
    g_assert_true(fixture.sql("SELECT kind,started_at_us,ended_at_us FROM gaps") == gap_closed);
    fixture.history.reset();
    fixture.open();
    g_assert_true(fixture.sql(fields) == expected);
    self.path = fixture.path("another");
    fixture.history->record_events({core::make_event(self)});
    flush(*fixture.history);
    const Rows sequences{{"2"}, {"3"}, {"4"}, {"5"}, {"6"}};
    g_assert_true(fixture.sql("SELECT seq FROM events ORDER BY id") == sequences);
}

void test_capture_and_content() {
    Fixture fixture;
    fixture.limits.capture_delay_ms = 1;
    fixture.open();
    unsigned added = 0;
    fixture.history->signal_version_added().connect([&](const his::Version &) { ++added; });
    const auto a = fixture.path("A");
    const auto b = fixture.path("B");
    const std::string bytes("2\0\xff", 3);
    fixture.capture(a, "1");
    fixture.capture(a, "1");
    fixture.capture(a, bytes);
    fixture.capture(b, bytes);
    const auto history = load(*fixture.history, a);
    g_assert_cmpuint(added, ==, 3);
    g_assert_cmpuint(history.versions.size(), ==, 2);
    g_assert_cmpuint(history.versions[0].number, ==, 2);
    g_assert_cmpuint(history.versions[1].number, ==, 1);
    g_assert_true(history.versions[0].origin == his::Origin::AUTO);
    g_assert_cmpuint(history.versions[0].size, ==, bytes.size());
    g_assert_cmpuint(history.versions[0].mode & 0777, ==, permissions(a));
    g_assert_false(history.gap_after_latest);
    const Rows refs{{"1", "32", "1"}, {"2", "32", "3"}};
    g_assert_true(
        fixture.sql("SELECT ref_count,length(sha256),size FROM blobs ORDER BY ref_count") == refs);
    const auto hex = history.versions[0].sha256;
    const auto blob = fixture.data + "/blobs/" + hex.substr(0, 2) + "/" + hex;
    g_assert_cmpuint(permissions(blob), ==, 0600);
    g_assert_cmpuint(permissions(disk::path(blob).parent_path()), ==, 0700);
    auto content = await<std::string>([&](his::ContentSlot done) {
        fixture.history->read_content_async(history.versions[0].id, std::move(done));
    });
    g_assert_true(content.ok());
    g_assert_true(content.value() == bytes);
    content = await<std::string>(
        [&](his::ContentSlot done) { fixture.history->read_content_async(0, std::move(done)); });
    g_assert_false(content.ok());
    g_assert_true(content.error().code == core::ErrorCode::NOT_FOUND);
    g_assert_true(disk::remove(blob));
    content = await<std::string>([&](his::ContentSlot done) {
        fixture.history->read_content_async(history.versions[0].id, std::move(done));
    });
    g_assert_false(content.ok());
    g_assert_true(content.error().code == core::ErrorCode::NOT_FOUND);

    const auto changing = fixture.path("changing");
    write_file(changing, "x");
    unsigned attempts = 0;
    his::testing::capture(*fixture.history, changing, his::Origin::AUTO,
                          [&] { write_file(changing, std::string(++attempts + 1, 'y')); });
    flush(*fixture.history);
    g_assert_cmpuint(attempts, ==, 2);
    g_assert_true(load(*fixture.history, changing).versions.empty());
    g_assert_true(disk::is_empty(fixture.data + "/tmp"));

    const auto large = fixture.path("large");
    write_file(large, "");
    disk::resize_file(large, 8ULL * 1024 * 1024 + 1);
    his::testing::capture(*fixture.history, large);
    flush(*fixture.history);
    g_assert_true(load(*fixture.history, large).versions.empty());
}

void test_version_limits() {
    Fixture fixture;
    fixture.limits.max_versions_per_file = 3;
    fixture.open();
    const auto file = fixture.path("file");
    fixture.capture(file, "1");
    const auto first = load(*fixture.history, file).versions.front().sha256;
    for (const auto *bytes : {"2", "3", "4", "5"}) {
        fixture.capture(file, bytes);
    }
    const Rows numbers{{"3"}, {"4"}, {"5"}};
    g_assert_true(fixture.sql("SELECT number FROM versions ORDER BY number") == numbers);
    g_assert_false(disk::exists(fixture.data + "/blobs/" + first.substr(0, 2) + "/" + first));
    const Rows three{{"3"}};
    g_assert_true(fixture.sql("SELECT count(*) FROM blobs") == three);
    fixture.history.reset();

    Fixture budget;
    budget.limits.max_store_bytes = 10;
    budget.open();
    const auto a = budget.path("A");
    const auto b = budget.path("B");
    budget.capture(a, "1111");
    budget.capture(b, "2222");
    budget.capture(a, "3333");
    g_assert_cmpuint(load(*budget.history, a).versions.front().number, ==, 2);
    g_assert_cmpuint(load(*budget.history, a).versions.size(), ==, 1);
    g_assert_cmpuint(load(*budget.history, b).versions.size(), ==, 1);
    unsigned degraded = 0;
    budget.history->signal_state().connect([&](his::State state, const auto &error) {
        g_assert_true(state == his::State::DEGRADED);
        g_assert_true(error.has_value() && error->code == core::ErrorCode::NO_SPACE);
        ++degraded;
    });
    const auto c = budget.path("C");
    budget.capture(c, "4444");
    g_assert_true(test::wait_until([&] { return degraded == 1; }, 3000));
    g_assert_true(budget.history->state() == his::State::DEGRADED);
    g_assert_cmpuint(load(*budget.history, c).versions.size(), ==, 1);
    const auto d = budget.path("D");
    budget.capture(d, "5555");
    g_assert_true(load(*budget.history, d).versions.empty());
}

void test_deleted_and_gaps() {
    Fixture fixture;
    fixture.open();
    const auto dir = fixture.path("a/b");
    const auto direct = dir + "/file";
    const auto nested = dir + "/sub/\xff%_";
    const auto sibling = fixture.path("a/bc/file");
    disk::create_directories(disk::path(nested).parent_path());
    disk::create_directories(disk::path(sibling).parent_path());
    fixture.capture(direct, "first");
    fixture.capture(direct, "second");
    fixture.capture(nested, "nested");
    fixture.capture(sibling, "outside");
    const auto now = g_get_real_time();
    auto remove_file = event(core::EventKind::DELETE, direct, 1, now);
    auto remove_dir = event(core::EventKind::DELETE, dir, 2, now + 1);
    remove_dir.is_dir = true;
    auto overflow = event(core::EventKind::OVERFLOW, dir, 3, now + 2);
    auto done = event(core::EventKind::RESYNC_DONE, dir, 4, now + 3);
    fixture.history->record_events({core::make_event(remove_file)});
    g_assert_true(load(*fixture.history, direct).deleted_at_us == now);
    fixture.history->record_events(
        {core::make_event(remove_dir), core::make_event(overflow), core::make_event(done)});
    auto deleted = await<std::vector<his::FileHistory>>([&](his::DeletedSlot callback) {
        fixture.history->list_deleted_async(dir, std::move(callback));
    });
    g_assert_true(deleted.ok());
    g_assert_cmpuint(deleted.value().size(), ==, 2);
    for (const auto &entry : deleted.value()) {
        g_assert_cmpuint(entry.versions.size(), ==, 1);
        g_assert_true(entry.deleted_at_us == now + 1);
        g_assert_true(entry.gap_after_latest);
    }
    const auto other = load(*fixture.history, sibling);
    g_assert_false(other.deleted_at_us.has_value());
    g_assert_false(other.gap_after_latest);

    auto recreated = event(core::EventKind::CLOSE_WRITE, direct, 5, now + 4);
    fixture.history->record_events({core::make_event(recreated)});
    g_assert_false(load(*fixture.history, direct).deleted_at_us.has_value());
    g_assert_true(load(*fixture.history, nested).deleted_at_us.has_value());
}

his::Timeline timeline(his::History &history, const his::TimelineQuery &query) {
    auto result = await<his::Timeline>(
        [&](auto done) { history.load_timeline_async(query, std::move(done)); });
    g_assert_true(result.ok());
    return std::move(result).value();
}

void test_timeline_paging() {
    Fixture fixture;
    fixture.open();
    const auto path = fixture.path("document");
    fixture.capture(path, "a");
    fixture.capture(path, "b");
    fixture.sql(R"sql(
        UPDATE versions SET captured_at_us=100;
        INSERT INTO events(session_id,seq,observed_at_us,kind,path,is_dir,raw_mask,merged_count,size_delta)
          SELECT (SELECT max(id) FROM sessions),1,100,2,path,0,0,1,24 FROM files
          UNION ALL SELECT (SELECT max(id) FROM sessions),2,100,4,path,0,0,1,NULL FROM files;
        INSERT INTO checkpoints(created_at_us,root,label) SELECT 100,path,X'6d61726b' FROM files;
        INSERT INTO gaps(kind,started_at_us,ended_at_us) VALUES(1,100,110),(1,99,NULL);
    )sql");
    his::TimelineQuery query;
    query.path = path;
    query.limit = 3;
    query.since_us = 100;
    using his::TimelineKind;
    const auto first = timeline(*fixture.history, query);
    g_assert_cmpuint(first.entries.size(), ==, 3);
    g_assert_true(first.truncated);
    g_assert_true(first.entries[0].kind == TimelineKind::VERSION);
    g_assert_true(first.entries[1].kind == TimelineKind::VERSION);
    const auto &version = first.entries[0].version;
    g_assert_true(version && version->number == 2);
    g_assert_true(first.entries[2].event_kind == core::EventKind::ATTRIB);
    g_assert_false(first.entries[2].size_delta.has_value());
    query.until_us = first.entries.back().at_us;
    g_assert_true(timeline(*fixture.history, query).entries.empty());
    query.until_id = first.entries.back().id;
    const auto second = timeline(*fixture.history, query);
    g_assert_cmpuint(second.entries.size(), ==, 3);
    g_assert_false(second.truncated);
    g_assert_true(second.entries[0].event_kind == core::EventKind::MODIFY);
    g_assert_true(second.entries[0].size_delta == 24);
    g_assert_true(second.entries[1].kind == TimelineKind::CHECKPOINT);
    const auto &checkpoint = second.entries[1].checkpoint;
    g_assert_true(checkpoint && checkpoint->label == "mark");
    g_assert_true(second.entries[2].kind == TimelineKind::GAP);
    g_assert_true(second.entries[2].gap_ended_at_us == 110);

    for (auto limit : {0U, 5001U}) {
        query.limit = limit;
        const auto result = await<his::Timeline>(
            [&](auto done) { fixture.history->load_timeline_async(query, std::move(done)); });
        g_assert_false(result.ok());
        g_assert_true(result.error().code == core::ErrorCode::FAILED);
    }
}

void test_timeline_subtree_gaps() {
    Fixture fixture;
    fixture.open();
    fixture.sql(R"sql(
        INSERT INTO gaps(kind,started_at_us,root) VALUES
            (1,10,NULL),(1,11,CAST('/' AS BLOB)),(1,12,CAST('/a' AS BLOB)),
            (1,13,CAST('/a/b' AS BLOB)),(1,14,CAST('/a/b/x' AS BLOB)),
            (1,15,CAST('/a/bc' AS BLOB));
    )sql");
    his::TimelineQuery query;
    query.path = "/a/b";
    g_assert_cmpuint(timeline(*fixture.history, query).entries.size(), ==, 4);
    query.subtree = true;
    const auto tree = timeline(*fixture.history, query);
    g_assert_cmpuint(tree.entries.size(), ==, 5);
    g_assert_cmpint(tree.entries.front().at_us, ==, 14);
    g_assert_true(tree.entries.front().path == "/a/b/x");
}

void test_rename_depth_cycle_and_retention() {
    Fixture fixture;
    fixture.open();
    const auto path = fixture.path("file");
    fixture.capture(path, "a");
    const auto now = g_get_real_time();
    std::vector<core::EventPtr> renames;
    for (unsigned i = 0; i < 33; ++i) {
        auto rename =
            event(core::EventKind::RENAME, fixture.path("n" + std::to_string(i + 1)), i, now + i);
        rename.old_path = fixture.path("n" + std::to_string(i));
        renames.push_back(core::make_event(std::move(rename)));
    }
    auto out = event(core::EventKind::MOVE, fixture.path("b"), 34, now + 34);
    out.old_path = fixture.path("a");
    auto back = event(core::EventKind::MOVE, out.old_path, 35, now + 35);
    back.old_path = out.path;
    renames.push_back(core::make_event(std::move(out)));
    renames.push_back(core::make_event(std::move(back)));
    fixture.history->record_events(renames);
    const auto deep = load(*fixture.history, fixture.path("n33"));
    g_assert_cmpuint(deep.previous_paths.size(), ==, 32);
    g_assert_true(deep.previous_paths.back() == fixture.path("n1"));
    const auto cycle = load(*fixture.history, fixture.path("a"));
    g_assert_true(cycle.previous_paths == std::vector<std::string>{fixture.path("b")});

    fixture.history.reset();
    const auto versions = fixture.sql("SELECT * FROM versions");
    fixture.sql(R"sql(
        WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<50000)
        INSERT INTO renames(at_us,from_path,to_path,is_dir) SELECT i,X'2f61',X'2f62',0 FROM n;
    )sql");
    fixture.open();
    const Rows count_and_first{{"50000", "36"}};
    g_assert_true(fixture.sql("SELECT count(*),min(at_us) FROM renames") == count_and_first);
    g_assert_true(fixture.sql("SELECT * FROM versions") == versions);
}

void test_rename_current_path_bound() {
    Fixture fixture;
    fixture.open();
    const auto second_path = fixture.path("second");
    const auto third_path = fixture.path("third");
    const auto first_path = fixture.path("first");
    fixture.capture(first_path, "first-version");
    fixture.capture(second_path, "second-version");
    const auto rename_at = g_get_real_time();
    auto second_to_third = event(core::EventKind::RENAME, third_path, 36, rename_at + 20);
    second_to_third.old_path = second_path;
    auto first_to_second = event(core::EventKind::RENAME, second_path, 37, rename_at + 10);
    first_to_second.old_path = first_path;
    fixture.history->record_events({core::make_event(std::move(second_to_third)),
                                    core::make_event(std::move(first_to_second))});
    const auto bounded = load(*fixture.history, second_path);
    g_assert_cmpuint(bounded.versions.size(), ==, 1);
    g_assert_cmpstr(bounded.versions.front().path.c_str(), ==, second_path.c_str());
    g_assert_true(bounded.previous_paths.empty());
    auto reuse = event(core::EventKind::RENAME, second_path, 38, rename_at + 30);
    reuse.old_path = first_path;
    fixture.history->record_events({core::make_event(std::move(reuse))});
    g_assert_true(load(*fixture.history, second_path).previous_paths ==
                  std::vector<std::string>{first_path});
}

void test_excluded_paths() {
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
        g_assert_true(his::is_excluded(excluded, data));
        g_assert_false(his::is_excluded(included, data));
    }
}

void test_synthetic_create() {
    Fixture fixture;
    fixture.open();
    const auto path = fixture.path("already-written");
    write_file(path, "content");
    auto create = event(core::EventKind::CREATE, path, 1, g_get_real_time());
    fixture.history->record_events({core::make_event(create)});
    flush(*fixture.history);
    g_assert_true(load(*fixture.history, path).versions.empty());
    create.synthetic = true;
    create.seq = 2;
    fixture.history->record_events({core::make_event(std::move(create))});
    flush(*fixture.history);
    const auto history = load(*fixture.history, path);
    g_assert_cmpuint(history.versions.size(), ==, 1);
    g_assert_true(history.versions.front().origin == his::Origin::AUTO);
}

void scan_and_wait(Fixture &fixture, const std::string &root) {
    const auto probe = fixture.path("scan-probe");
    disk::create_directory(probe);
    write_file(probe + "/done", "done");
    bool finished = false;
    sigc::connection connection = fixture.history->signal_version_added().connect(
        [&](const his::Version &v) { finished |= v.path == probe + "/done"; });
    fixture.history->scan_root(root, true);
    // Scans run in order. The probe also detects completion when the first scan adds no versions.
    fixture.history->scan_root(probe, false);
    g_assert_true(test::wait_until([&] { return finished; }, 3000));
    connection.disconnect();
}

Rows scan_gaps(const Fixture &fixture) {
    return fixture.sql("SELECT root,started_at_us,ended_at_us FROM gaps WHERE kind=4");
}

void expect_scan_gap(const Fixture &fixture, const std::string &root, std::int64_t before) {
    const auto gaps = scan_gaps(fixture);
    g_assert_cmpuint(gaps.size(), ==, 1);
    g_assert_true(gaps.front()[0] == root);
    g_assert_true(gaps.front()[1].has_value() && gaps.front()[2].has_value());
    const auto start = std::stoll(gaps.front()[1].value_or("0"));
    const auto end = std::stoll(gaps.front()[2].value_or("0"));
    g_assert_cmpint(start, >=, before);
    g_assert_cmpint(end, >=, start);
    g_assert_cmpint(end, <=, g_get_real_time());
}

void test_baseline_subdirectory(gconstpointer data) {
    const int error = GPOINTER_TO_INT(data);
    if (error == EACCES && geteuid() == 0) {
        g_test_skip("Requires an unprivileged user");
        return;
    }
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("scan");
    const auto skipped = root + "/b";
    for (const auto *child : {"a", "b", "c"}) {
        const auto dir = root + "/" + child;
        disk::create_directories(dir);
        for (unsigned i = 0; i < 3; ++i) {
            write_file(dir + "/" + std::to_string(i), "baseline");
        }
    }
    disk::create_directory_symlink(".", root + "/loop");
    if (error == EACCES) {
        g_assert_cmpint(chmod(skipped.c_str(), 0000), ==, 0);
    } else if (error == EIO) {
        his::testing::set_scan_hooks(*fixture.history, [skipped](const std::string &path) {
            return path == skipped ? EIO : 0;
        });
    } else {
        his::testing::set_scan_hooks(*fixture.history, {}, [skipped](const std::string &path) {
            if (path == skipped) {
                g_assert_cmpuint(disk::remove_all(path), ==, 4);
            }
        });
    }
    const auto outside = fixture.path("outside");
    fixture.capture(outside, "before scan");
    const auto before = g_get_real_time();
    scan_and_wait(fixture, root);
    if (error == EACCES) {
        g_assert_cmpint(chmod(skipped.c_str(), 0700), ==, 0);
    }
    for (const auto *child : {"a", "c"}) {
        const auto dir = root + "/" + child;
        for (unsigned i = 0; i < 3; ++i) {
            const auto history = load(*fixture.history, dir + "/" + std::to_string(i));
            g_assert_cmpuint(history.versions.size(), ==, 1);
            g_assert_true(history.versions.front().origin == his::Origin::BASELINE);
            g_assert_true(history.gap_after_latest == (error == EIO));
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        g_assert_true(load(*fixture.history, skipped + "/" + std::to_string(i)).versions.empty());
    }
    g_assert_true(load(*fixture.history, root + "/loop/a/0").versions.empty());
    g_assert_false(load(*fixture.history, outside).gap_after_latest);
    if (error == EIO) {
        expect_scan_gap(fixture, root, before);
    } else {
        g_assert_true(scan_gaps(fixture).empty());
    }
}

void test_baseline_missing_root() {
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("scan");
    disk::create_directory(root);
    his::testing::set_scan_hooks(*fixture.history, [root](const std::string &path) {
        if (path == root) {
            g_assert_true(disk::remove(path));
        }
        return 0;
    });
    const auto before = g_get_real_time();
    scan_and_wait(fixture, root);
    expect_scan_gap(fixture, root, before);
}

void test_baseline_file_limit() {
    Fixture fixture;
    fixture.limits.baseline_max_files = 1;
    fixture.open();
    const auto root = fixture.path("scan");
    disk::create_directory(root);
    write_file(root + "/a", "first");
    write_file(root + "/b", "second");
    scan_and_wait(fixture, root);
    const auto a = load(*fixture.history, root + "/a");
    const auto b = load(*fixture.history, root + "/b");
    g_assert_cmpuint(a.versions.size() + b.versions.size(), ==, 1);
    g_assert_true(scan_gaps(fixture).empty());
}

void test_baseline_depth_limit() {
    Fixture fixture;
    fixture.open();
    const auto root = fixture.path("scan");
    auto deepest = root;
    for (unsigned i = 0; i < 256; ++i) {
        deepest += "/d";
    }
    disk::create_directories(deepest + "/too-deep");
    write_file(deepest + "/allowed", "at the limit");
    write_file(deepest + "/too-deep/skipped", "past the limit");
    write_file(root + "/sibling", "still visited");
    const auto before = g_get_real_time();
    scan_and_wait(fixture, root);
    g_assert_cmpuint(load(*fixture.history, deepest + "/allowed").versions.size(), ==, 1);
    g_assert_true(load(*fixture.history, deepest + "/too-deep/skipped").versions.empty());
    g_assert_cmpuint(load(*fixture.history, root + "/sibling").versions.size(), ==, 1);
    expect_scan_gap(fixture, root, before);
}

} // namespace

int main(int argc, char **argv) {
    if (argc == 5 && std::string_view(argv[1]) == "--snapshot-crash-child") {
        Gio::init();
        auto history = his::History::open({argv[2], {}});
        if (!history) {
            return 1;
        }
        using his::testing::FaultPoint;
        his::testing::set_fault(*history.value(), std::string_view(argv[4]) == "kill"
                                                      ? FaultPoint::KILL_BEFORE_SNAPSHOT_COMMIT
                                                      : FaultPoint::BEFORE_SNAPSHOT_COMMIT);
        static_cast<void>(snapshot(*history.value(), argv[3]));
        return 1;
    }
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/his/snapshot/restore", test_snapshot_restore);
    g_test_add_func("/his/snapshot/restore-failures", test_snapshot_restore_failures);
    g_test_add_func("/his/snapshot/protected-restore", test_snapshot_protected_restore);
    g_test_add_func("/his/snapshot/retention-and-refs", test_snapshot_retention_and_refs);
    g_test_add_data_func("/his/snapshot/entry-limit", nullptr, test_snapshot_limit);
    g_test_add_data_func("/his/snapshot/byte-limit", GINT_TO_POINTER(1), test_snapshot_limit);
    g_test_add_func("/his/snapshot/extra-property", test_snapshot_extra_property);
    g_test_add_func("/his/snapshot/kill-before-commit", test_snapshot_kill_before_commit);
    g_test_add_func("/his/snapshot/shutdown", test_snapshot_shutdown);
    g_test_add_func("/his/snapshot/restore-shutdown", test_snapshot_restore_shutdown);
    g_test_add_func("/his/snapshot/benchmark", test_snapshot_benchmark);
    g_test_add_func("/his/open/schema-and-modes", test_open_migration_permissions);
    g_test_add_func("/his/open/v0-and-newer", test_existing_v0_and_newer);
    g_test_add_func("/his/open/v1-migration-rollback", test_v1_migration_rollback);
    g_test_add_func("/his/open/v2-migration-rollback", test_v2_migration_rollback);
    g_test_add_func("/his/open/corrupt-reset", test_corrupt_reset);
    g_test_add_func("/his/events/fields-reopen-retention", test_events_and_retention);
    g_test_add_func("/his/capture/dedup-and-content", test_capture_and_content);
    g_test_add_func("/his/capture/limits", test_version_limits);
    g_test_add_func("/his/query/deleted-and-gaps", test_deleted_and_gaps);
    g_test_add_func("/his/query/timeline-paging", test_timeline_paging);
    g_test_add_func("/his/query/timeline-subtree-gaps", test_timeline_subtree_gaps);
    g_test_add_func("/his/query/rename-depth-cycle-retention",
                    test_rename_depth_cycle_and_retention);
    g_test_add_func("/his/query/rename-current-path-bound", test_rename_current_path_bound);
    g_test_add_func("/his/excluded/rules", test_excluded_paths);
    g_test_add_func("/his/events/synthetic-create", test_synthetic_create);
    g_test_add_data_func("/his/baseline/subdirectory-removed", nullptr, test_baseline_subdirectory);
    g_test_add_data_func("/his/baseline/subdirectory-io-error", GINT_TO_POINTER(EIO),
                         test_baseline_subdirectory);
    g_test_add_data_func("/his/baseline/subdirectory-permission-denied", GINT_TO_POINTER(EACCES),
                         test_baseline_subdirectory);
    g_test_add_func("/his/baseline/missing-root", test_baseline_missing_root);
    g_test_add_func("/his/baseline/file-limit", test_baseline_file_limit);
    g_test_add_func("/his/baseline/depth-limit", test_baseline_depth_limit);
    return g_test_run();
}
