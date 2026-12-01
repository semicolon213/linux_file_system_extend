#include "trash/trash.hpp"
#include "trash/trash_testing.hpp"

#include <array>
#include <cstdlib>
#include <fcntl.h>
#include <future>
#include <limits>
#include <map>
#include <optional>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <utility>

#include <giomm/init.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <glibmm/main.h>

#include "core/fd.hpp"
#include "core/path.hpp"
#include "test_support.hpp"

namespace {

using namespace filescope;
using core::ErrorCode;
using fs::Confirmation;
using fs::ConflictPolicy;
using job::JobState;
using test::wait_until;

std::string root;

std::string entry(const std::string &id) { return trash::trash_dir() + "/files/" + id; }
std::string info(const std::string &id) {
    return trash::trash_dir() + "/info/" + id + ".trashinfo";
}

bool exists(const std::string &path) {
    struct stat status {};
    return lstat(path.c_str(), &status) == 0;
}

void write_file(const std::string &path, const char *contents) {
    g_assert_true(g_file_set_contents(path.c_str(), contents, -1, nullptr));
}

void create_dir(const std::string &path) { g_assert_cmpint(g_mkdir(path.c_str(), 0700), ==, 0); }

void reset_trash() {
    g_assert_true(trash::trash_dir() == root + "/data/Trash");
    if (exists(trash::trash_dir())) {
        g_assert_true(fs::remove_tree(trash::trash_dir(), Confirmation::CONFIRMED).ok());
    }
}

void make_trash() {
    reset_trash();
    create_dir(trash::trash_dir());
    create_dir(trash::trash_dir() + "/files");
    create_dir(trash::trash_dir() + "/info");
}

using Listing = core::Result<std::vector<trash::Item>>;

Listing list(const Glib::RefPtr<Gio::Cancellable> &token = {}) {
    std::optional<Listing> result;
    const auto caller = std::this_thread::get_id();
    trash::list_async(token, [&](Listing items) {
        g_assert_true(std::this_thread::get_id() == caller);
        g_assert_false(result.has_value());
        result.emplace(std::move(items));
    });
    g_assert_false(result.has_value());
    g_assert_true(wait_until([&] { return result.has_value(); }, 5000));
    if (!result) {
        g_error("Trash listing callback did not run");
    }
    return std::move(result.value());
}

struct Terminal {
    JobState state;
    std::optional<core::Error> error;
    std::vector<job::ItemResult> items;
};

template <typename Submit> Terminal run_job(job::JobQueue &queue, Submit submit) {
    std::optional<Terminal> terminal;
    job::JobId submitted = 0;
    sigc::connection connection =
        queue.signal_state().connect([&](auto id, auto state, const auto &error) {
            if (id == submitted && (state == JobState::DONE || state == JobState::FAILED ||
                                    state == JobState::CANCELLED)) {
                g_assert_false(terminal.has_value());
                terminal.emplace(Terminal{state, error, queue.results(id)});
            }
        });
    const auto result = submit();
    g_assert_true(result.ok());
    submitted = result.value();
    g_assert_true(wait_until([&] { return terminal.has_value(); }, 5000));
    connection.disconnect();
    if (!terminal) {
        g_error("Trash job did not reach a terminal state");
    }
    return std::move(terminal.value());
}

void assert_item_error(const Terminal &terminal, ErrorCode code) {
    g_assert_true(terminal.state == JobState::FAILED);
    g_assert_true(terminal.error.has_value());
    g_assert_true(terminal.error.value_or(core::Error{}).code == ErrorCode::PARTIAL);
    g_assert_cmpuint(terminal.items.size(), ==, 1);
    g_assert_true(terminal.items.front().error.has_value());
    g_assert_true(terminal.items.front().error.value_or(core::Error{}).code == code);
}

void test_list() {
    reset_trash();
    const auto missing = list();
    g_assert_true(missing.ok());
    g_assert_true(missing.value().empty());

    const auto raw = std::string("raw #%") + static_cast<char>(0xff);
    write_file(root + "/a.txt", "alpha");
    create_dir(root + "/d");
    write_file(root + "/d/one", "1");
    write_file(root + "/d/two", "2");
    write_file(root + "/" + raw, "xy");
    const auto before = g_get_real_time();
    for (const auto &name : {std::string("a.txt"), std::string("d"), raw}) {
        g_assert_true(fs::trash(core::path_join(root, name)).ok());
        g_assert_true(exists(entry(name)));
        g_assert_true(exists(info(name)));
    }
    const auto after = g_get_real_time();
    const auto listed = list();
    g_assert_true(listed.ok());
    g_assert_cmpuint(listed.value().size(), ==, 3);
    for (const auto &item : listed.value()) {
        g_assert_true(item.original_path == root + "/" + item.id);
        g_assert_false(item.info_missing);
        g_assert_true(item.deleted_at_us.has_value());
        constexpr std::int64_t tolerance = 2LL * G_USEC_PER_SEC;
        g_assert_cmpint(item.deleted_at_us.value_or(0), >=, before - tolerance);
        g_assert_cmpint(item.deleted_at_us.value_or(0), <=, after + tolerance);
        if (item.id == "d") {
            g_assert_true(item.type == core::FileType::DIRECTORY);
            g_assert_cmpuint(item.size, ==, 0);
        } else {
            g_assert_true(item.id == "a.txt" || item.id == raw);
            g_assert_true(item.type == core::FileType::REGULAR);
            g_assert_cmpuint(item.size, ==, item.id == raw ? 2 : 5);
        }
    }
    g_assert_cmpint(g_unlink(info("a.txt").c_str()), ==, 0);
    write_file(info("orphan"), "[Trash Info]\nPath=/tmp/unused\n");
    const auto metadata = "[Trash Info]\r\n" + std::string(20000, '#') +
                          "\r\nPath=relative%20name\r\nPath=/wrong\r\n"
                          "DeletionDate=broken\r\nDeletionDate=2026-11-25T10:00:00\r\n";
    write_file(info(raw), metadata.c_str());
    write_file(info("d"), "[Trash Info]\nPath=folder/%2e%2e/escape\n");
    const auto unpaired = list();
    g_assert_true(unpaired.ok());
    g_assert_cmpuint(unpaired.value().size(), ==, 3);
    std::map<std::string, trash::Item> items;
    for (const auto &item : unpaired.value()) {
        items.emplace(item.id, item);
    }
    g_assert_true(items.at("a.txt").info_missing);
    g_assert_true(items.at("d").info_missing);
    g_assert_false(items.at(raw).info_missing);
    g_assert_true(items.at(raw).original_path == root + "/data/relative name");
    g_assert_false(items.at(raw).deleted_at_us.has_value());

    const auto token = Gio::Cancellable::create();
    token->cancel();
    const auto cancelled = list(token);
    g_assert_false(cancelled.ok());
    g_assert_true(cancelled.error().code == ErrorCode::CANCELLED);
}

void test_restore() {
    make_trash();
    job::JobQueue queue;
    const auto restored = root + "/restore-file";
    const auto conflict = root + "/collision";
    const auto another = root + "/restore-dir";
    write_file(restored, "restored bytes");
    g_assert_cmpint(g_chmod(restored.c_str(), 0640), ==, 0);
    write_file(conflict, "old");
    create_dir(another);
    write_file(another + "/child", "child");
    for (const auto &path : {restored, conflict, another}) {
        g_assert_true(fs::trash(path).ok());
    }
    write_file(conflict, "new");

    const auto partial = run_job(
        queue, [&] { return trash::restore(queue, {"restore-file", "collision", "restore-dir"}); });
    g_assert_true(partial.state == JobState::FAILED);
    g_assert_true(partial.error.has_value());
    g_assert_true(partial.error.value_or(core::Error{}).code == ErrorCode::PARTIAL);
    g_assert_cmpuint(partial.items.size(), ==, 3);
    g_assert_false(partial.items[0].error.has_value());
    g_assert_true(partial.items[1].error.has_value());
    g_assert_true(partial.items[1].error.value_or(core::Error{}).code == ErrorCode::EXISTS);
    g_assert_false(partial.items[2].error.has_value());
    const auto text = fs::read_text(restored);
    g_assert_true(text.ok());
    g_assert_true(text.value().contents == "restored bytes");
    struct stat status {};
    g_assert_cmpint(lstat(restored.c_str(), &status), ==, 0);
    g_assert_cmpuint(status.st_mode & 0777, ==, 0640);
    g_assert_true(exists(another + "/child"));
    for (const auto *id : {"restore-file", "restore-dir"}) {
        g_assert_false(exists(entry(id)));
        g_assert_false(exists(info(id)));
    }
    const auto existing = fs::read_text(conflict);
    const auto trashed = fs::read_text(entry("collision"));
    g_assert_true(existing.ok());
    g_assert_true(trashed.ok());
    g_assert_true(existing.value().contents == "new");
    g_assert_true(trashed.value().contents == "old");
    g_assert_true(exists(info("collision")));

    write_file(entry("parent"), "keep");
    write_file(info("parent"), ("[Trash Info]\nPath=" + root + "/missing/parent\n").c_str());
    assert_item_error(run_job(queue, [&] { return trash::restore(queue, {"parent"}); }),
                      ErrorCode::NOT_FOUND);
    g_assert_true(exists(entry("parent")));
    g_assert_true(exists(info("parent")));

    write_file(entry("protected"), "keep");
    write_file(info("protected"), "[Trash Info]\nPath=/usr/bin/x\n");
    assert_item_error(run_job(queue, [&] { return trash::restore(queue, {"protected"}); }),
                      ErrorCode::PROTECTED_PATH);
    g_assert_true(exists(entry("protected")));
    g_assert_true(exists(info("protected")));

    write_file(entry("no-info"), "keep");
    assert_item_error(run_job(queue, [&] { return trash::restore(queue, {"no-info"}); }),
                      ErrorCode::NOT_FOUND);
    g_assert_true(exists(entry("no-info")));
}

void assert_contents(const std::string &path, const char *expected) {
    const auto read = fs::read_text(path);
    g_assert_true(read.ok());
    g_assert_cmpstr(read.value().contents.c_str(), ==, expected);
}

void test_restore_to() {
    make_trash();
    const auto destination = root + "/restore-here";
    create_dir(destination);
    const auto original = root + "/a.txt";
    write_file(original, "older");
    g_assert_true(fs::trash(original).ok());
    write_file(original, "restore these bytes");
    g_assert_cmpint(g_chmod(original.c_str(), 0640), ==, 0);
    g_assert_true(fs::trash(original).ok());
    const auto items = list();
    g_assert_true(items.ok());
    g_assert_cmpuint(items.value().size(), ==, 2);
    std::string id;
    for (const auto &item : items.value()) {
        if (item.id != "a.txt") {
            id = item.id;
        }
    }
    g_assert_false(id.empty());
    write_file(entry("missing-info"), "fallback");

    job::JobQueue queue;
    const auto submit = [&](const std::vector<trash::RestoreRequest> &requests) {
        return trash::restore_to(queue, requests, ConflictPolicy::FAIL, Confirmation::NONE);
    };
    for (const auto &[dir, error] : {std::pair{std::string("relative"), ErrorCode::INVALID_PATH},
                                     std::pair{destination + "/absent", ErrorCode::NOT_FOUND},
                                     std::pair{entry(id), ErrorCode::NOT_DIRECTORY}}) {
        const auto invalid = submit({{id, destination}, {id, dir}});
        g_assert_false(invalid.ok());
        g_assert_true(invalid.error().code == error);
    }
    assert_item_error(run_job(queue, [&] { return submit({{id, "/usr"}}); }),
                      ErrorCode::PROTECTED_PATH);
    const auto protected_alias = destination + "/protected-link";
    g_assert_cmpint(symlink("/usr", protected_alias.c_str()), ==, 0);
    assert_item_error(run_job(queue, [&] { return submit({{id, protected_alias}}); }),
                      ErrorCode::PROTECTED_PATH);

    const auto partial = run_job(queue, [&] {
        return submit(
            {{id, destination}, {"missing-info", std::nullopt}, {"missing-info", destination}});
    });
    g_assert_true(partial.state == JobState::FAILED);
    g_assert_true(partial.error.value_or(core::Error{}).code == ErrorCode::PARTIAL);
    g_assert_cmpuint(partial.items.size(), ==, 3);
    g_assert_false(partial.items[0].error.has_value());
    g_assert_true(partial.items[1].error.value_or(core::Error{}).code == ErrorCode::NOT_FOUND);
    g_assert_false(partial.items[2].error.has_value());
    g_assert_false(exists(original));
    const auto restored = destination + "/a.txt";
    assert_contents(restored, "restore these bytes");
    assert_contents(destination + "/missing-info", "fallback");
    struct stat status {};
    g_assert_cmpint(lstat(restored.c_str(), &status), ==, 0);
    g_assert_cmpuint(status.st_mode & 0777, ==, 0640);
    g_assert_false(exists(entry(id)));
    g_assert_false(exists(info(id)));
    g_assert_false(exists(entry("missing-info")));
    assert_contents(entry("a.txt"), "older");
}

void test_restore_conflicts() {
    make_trash();
    const auto path = root + "/conflict.txt";
    write_file(path, "trashed contents");
    g_assert_true(fs::trash(path).ok());
    write_file(path, "existing contents");

    const std::vector<trash::RestoreRequest> requests{{"conflict.txt", std::nullopt}};
    const auto conflicts = trash::find_conflicts(requests);
    g_assert_true(conflicts.ok());
    g_assert_true(conflicts.value() == std::vector<std::string>{"conflict.txt"});
    const auto alternate = trash::find_conflicts({{"conflict.txt", root + "/data"}});
    g_assert_true(alternate.ok());
    g_assert_true(alternate.value().empty());
    const auto invalid = trash::find_conflicts({{"../invalid", std::nullopt}});
    g_assert_false(invalid.ok());
    g_assert_true(invalid.error().code == ErrorCode::INVALID_PATH);
    write_file(entry("no-metadata"), "metadata unavailable");
    write_file(root + "/no-metadata", "same name");
    const auto missing = trash::find_conflicts({{"no-metadata", std::nullopt}});
    g_assert_false(missing.ok());
    g_assert_true(missing.error().code == ErrorCode::NOT_FOUND);
    const auto fallback = trash::find_conflicts({{"no-metadata", root}});
    g_assert_true(fallback.ok());
    g_assert_true(fallback.value() == std::vector<std::string>{"no-metadata"});

    job::JobQueue queue;
    const auto restore = [&](ConflictPolicy policy,
                             Confirmation confirmation = Confirmation::NONE) {
        return run_job(queue,
                       [&] { return trash::restore_to(queue, requests, policy, confirmation); });
    };
    assert_item_error(restore(ConflictPolicy::FAIL), ErrorCode::EXISTS);
    const auto skipped = restore(ConflictPolicy::SKIP);
    g_assert_true(skipped.state == JobState::DONE);
    g_assert_cmpuint(skipped.items.size(), ==, 1);
    g_assert_true(skipped.items.front().skipped);
    g_assert_false(skipped.items.front().error.has_value());
    const auto unconfirmed =
        trash::restore_to(queue, requests, ConflictPolicy::OVERWRITE, Confirmation::NONE);
    g_assert_false(unconfirmed.ok());
    g_assert_true(unconfirmed.error().code == ErrorCode::NOT_CONFIRMED);
    assert_contents(path, "existing contents");
    assert_contents(entry("conflict.txt"), "trashed contents");
    g_assert_true(exists(info("conflict.txt")));

    const auto kept = restore(ConflictPolicy::KEEP_BOTH);
    g_assert_true(kept.state == JobState::DONE);
    g_assert_cmpuint(kept.items.size(), ==, 1);
    const auto renamed = root + "/conflict (1).txt";
    g_assert_true(kept.items.front().path == renamed);
    assert_contents(renamed, "trashed contents");
    assert_contents(path, "existing contents");
    g_assert_false(exists(info("conflict.txt")));

    g_assert_true(fs::trash(path).ok());
    write_file(path, "displaced contents");
    g_assert_true(restore(ConflictPolicy::OVERWRITE, Confirmation::CONFIRMED).state ==
                  JobState::DONE);
    assert_contents(path, "existing contents");
    g_assert_false(exists(entry("conflict.txt")));
    g_assert_false(exists(info("conflict.txt")));
    const auto listed = list();
    g_assert_true(listed.ok());
    g_assert_cmpuint(listed.value().size(), ==, 2);
    for (const auto &item : listed.value()) {
        if (item.id != "no-metadata") {
            g_assert_true(item.original_path == path);
            assert_contents(entry(item.id), "displaced contents");
            g_assert_true(exists(info(item.id)));
        }
    }

    g_assert_true(fs::trash(path).ok());
    create_dir(path);
    assert_item_error(restore(ConflictPolicy::OVERWRITE, Confirmation::CONFIRMED),
                      ErrorCode::IS_DIRECTORY);
    g_assert_true(g_file_test(path.c_str(), G_FILE_TEST_IS_DIR));
    assert_contents(entry("conflict.txt"), "existing contents");
    g_assert_true(exists(info("conflict.txt")));

    const auto directory = root + "/directory";
    create_dir(directory);
    write_file(directory + "/child", "in directory");
    g_assert_true(fs::trash(directory).ok());
    write_file(directory, "file with same name");
    assert_item_error(run_job(queue,
                              [&] {
                                  return trash::restore_to(queue, {{"directory", std::nullopt}},
                                                           ConflictPolicy::OVERWRITE,
                                                           Confirmation::CONFIRMED);
                              }),
                      ErrorCode::NOT_DIRECTORY);
    assert_contents(directory, "file with same name");
    assert_contents(entry("directory") + "/child", "in directory");
    g_assert_true(exists(info("directory")));
}

void test_filter() {
    const std::vector<trash::Item> items{
        {"a", "/tmp/report.pdf", 10},
        {"b", "/tmp/old-report.txt", 20},
        {"c", "/tmp/REPORTS/photo", 15},
        {"d", "/tmp/report/" + std::string(1, static_cast<char>(0xff)), std::nullopt},
        {"e", "/tmp/memo.txt", 15},
        {"f", "", std::nullopt}};
    const auto ids = [&](const trash::ItemFilter &filter) {
        std::vector<std::string> selected;
        for (const auto &item : trash::filter_items(items, filter)) {
            selected.push_back(item.id);
        }
        return selected;
    };
    const std::vector<std::string> all{"a", "b", "c", "d", "e", "f"};
    const std::vector<std::string> with_extension{"a", "b", "e"};
    const std::vector<std::string> matches{"a", "b", "c", "d"};
    const std::vector<std::string> ranged{"a", "c"};
    const std::vector<std::string> after{"b", "c", "e"};
    const std::vector<std::string> before{"a", "c", "e"};
    g_assert_true(ids({}) == all);
    g_assert_true(ids({".", {}, {}}) == with_extension);
    g_assert_true(ids({"REPORT", {}, {}}) == matches);
    g_assert_true(ids({"REPORT", 10, 20}) == ranged);
    g_assert_true(ids({"", 15, {}}) == after);
    g_assert_true(ids({"", {}, 20}) == before);
}

void test_delete() {
    make_trash();
    for (const auto *id : {"choose", "remain"}) {
        write_file(entry(id), "contents");
        write_file(info(id), "[Trash Info]\nPath=/tmp/unused\n");
    }
    write_file(info("orphan"), "[Trash Info]\nPath=/tmp/unused\n");
    const auto outside = root + "/outside";
    write_file(outside, "untouched");
    g_assert_cmpint(symlink(outside.c_str(), entry("link").c_str()), ==, 0);

    job::JobQueue queue;
    unsigned submissions = 0;
    sigc::connection connection = queue.signal_state().connect([&](auto, auto state, const auto &) {
        if (state == JobState::QUEUED) {
            ++submissions;
        }
    });
    const auto refused = trash::delete_items(queue, {"choose"}, Confirmation::NONE);
    const auto not_empty = trash::empty(queue, Confirmation::NONE);
    g_assert_false(refused.ok());
    g_assert_false(not_empty.ok());
    g_assert_true(refused.error().code == ErrorCode::NOT_CONFIRMED);
    g_assert_true(not_empty.error().code == ErrorCode::NOT_CONFIRMED);
    const std::vector<std::string> invalid_ids{"../x", "a/b", "",
                                               ".",    "..",  std::string("x\0y", 3)};
    for (const auto &id : invalid_ids) {
        const auto bad_restore = trash::restore(queue, {"choose", id});
        const auto bad_delete = trash::delete_items(queue, {"choose", id}, Confirmation::CONFIRMED);
        g_assert_false(bad_restore.ok());
        g_assert_false(bad_delete.ok());
        g_assert_true(bad_restore.error().code == ErrorCode::INVALID_PATH);
        g_assert_true(bad_delete.error().code == ErrorCode::INVALID_PATH);
    }
    g_assert_cmpuint(submissions, ==, 0);
    connection.disconnect();
    g_assert_true(exists(entry("choose")));
    g_assert_true(exists(info("choose")));

    const auto selected = run_job(queue, [&] {
        return trash::delete_items(queue, {"choose", "link"}, Confirmation::CONFIRMED);
    });
    g_assert_true(selected.state == JobState::DONE);
    g_assert_false(exists(entry("choose")));
    g_assert_false(exists(info("choose")));
    g_assert_false(exists(entry("link")));
    g_assert_true(exists(outside));
    g_assert_true(exists(entry("remain")));
    g_assert_true(exists(info("remain")));
    g_assert_true(exists(info("orphan")));

    std::promise<void> unblock;
    const auto blocker = queue.submit("Hold queue", [ready = unblock.get_future().share()](auto &) {
        ready.wait();
        return core::Result<void>{};
    });
    g_assert_true(blocker.ok());
    const auto emptied = run_job(queue, [&] {
        const auto submitted = trash::empty(queue, Confirmation::CONFIRMED);
        write_file(entry("arrived-while-queued"), "late");
        write_file(info("arrived-while-queued"), "[Trash Info]\nPath=/tmp/unused\n");
        unblock.set_value();
        return submitted;
    });
    g_assert_true(emptied.state == JobState::DONE);
    g_assert_true(exists(trash::trash_dir() + "/files"));
    g_assert_true(exists(trash::trash_dir() + "/info"));
    g_assert_false(exists(entry("remain")));
    g_assert_false(exists(info("remain")));
    g_assert_false(exists(info("orphan")));
    g_assert_false(exists(entry("arrived-while-queued")));
    g_assert_false(exists(info("arrived-while-queued")));
    const auto all = list();
    g_assert_true(all.ok());
    g_assert_true(all.value().empty());
}

void test_cancel_empty() {
    make_trash();
    const auto tree = entry("tree");
    create_dir(tree);
    write_file(info("tree"), "[Trash Info]\nPath=/tmp/unused\n");
    write_file(entry("unrelated"), "other");
    write_file(info("unrelated"), "[Trash Info]\nPath=/tmp/other\n");
    constexpr int count = 12000;
    for (int i = 0; i < count; ++i) {
        const std::string path = tree + "/" + std::to_string(i);
        const core::UniqueFd fd(open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
        g_assert_true(static_cast<bool>(fd));
    }
    const core::UniqueFd watcher(inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    g_assert_true(static_cast<bool>(watcher));
    g_assert_cmpint(inotify_add_watch(watcher.get(), tree.c_str(), IN_DELETE), >=, 0);

    job::JobQueue queue;
    job::JobId submitted = 0;
    auto timeout = Glib::signal_timeout().connect(
        [&] {
            alignas(inotify_event) std::array<char, 4096> events{};
            if (read(watcher.get(), events.data(), events.size()) <= 0) {
                return true;
            }
            g_assert_true(queue.cancel(submitted));
            return false;
        },
        1);
    const auto cancelled = run_job(queue, [&] {
        const auto result = trash::empty(queue, Confirmation::CONFIRMED);
        g_assert_true(result.ok());
        submitted = result.value();
        return result;
    });
    timeout.disconnect();
    g_assert_true(cancelled.state == JobState::CANCELLED);
    g_assert_true(cancelled.error.has_value());
    g_assert_true(cancelled.error.value_or(core::Error{}).code == ErrorCode::CANCELLED);
    g_assert_true(exists(tree));
    g_assert_true(exists(info("tree")));
    g_assert_true(exists(entry("unrelated")) == exists(info("unrelated")));
}

void dated_info(const std::string &id, const char *date) {
    write_file(
        info(id),
        (std::string("[Trash Info]\nPath=/tmp/unused\nDeletionDate=") + date + "\n").c_str());
}

void test_plan_cleanup() {
    constexpr std::int64_t day = 86400LL * G_USEC_PER_SEC;
    constexpr std::uint64_t gib = 1ULL << 30;
    constexpr auto now = 100 * day;
    std::vector<trash::SizedItem> items{{{"middle", {}, now - 20 * day}, 2 * gib},
                                        {{"old", {}, now - 40 * day}, 3 * gib},
                                        {{"young", {}, now - 10 * day}, gib}};
    trash::Policy policy;
    g_assert_true(trash::plan_cleanup(items, policy, now).empty());
    policy.auto_cleanup = true;
    g_assert_true(trash::plan_cleanup(items, policy, now) == std::vector<std::string>{"old"});
    items[1].item.deleted_at_us = now - 30 * day;
    g_assert_true(trash::plan_cleanup(items, policy, now).empty());
    items[1].item.deleted_at_us = now - 40 * day;
    policy.auto_cleanup = false;
    policy.size_limit = true;
    policy.max_total_bytes = 4 * gib;
    g_assert_true(trash::plan_cleanup(items, policy, now) == std::vector<std::string>{"old"});
    policy.auto_cleanup = true;
    g_assert_true(trash::plan_cleanup(items, policy, now) == std::vector<std::string>{"old"});
    items[1].item.is_protected = true;
    g_assert_true(trash::plan_cleanup(items, policy, now) == std::vector<std::string>{"middle"});
    items[2].item.deleted_at_us.reset();
    policy.size_limit = false;
    g_assert_true(trash::plan_cleanup(items, policy, now).empty());
    policy.size_limit = true;
    const std::vector<std::string> oldest_first{"young", "middle"};
    g_assert_true(trash::plan_cleanup(items, policy, now) == oldest_first);
    policy.max_total_bytes = std::numeric_limits<std::uint64_t>::max();
    items[1].tree_bytes = policy.max_total_bytes;
    g_assert_true(trash::plan_cleanup(items, policy, now) == oldest_first);
}

void test_policy_settings() {
    const auto path = trash::settings_path();
    g_assert_true(path == root + "/config/filescope/trash.ini");
    const auto defaults = trash::load_settings();
    g_assert_false(defaults.warning.has_value());
    g_assert_false(defaults.settings.policy.auto_cleanup);
    g_assert_false(defaults.settings.policy.size_limit);
    g_assert_cmpuint(defaults.settings.policy.max_age_days, ==, 30);
    g_assert_cmpuint(defaults.settings.policy.max_total_bytes, ==, 5ULL << 30);
    g_assert_true(trash::save_settings(defaults.settings).ok());
    struct stat status {};
    g_assert_cmpint(lstat(path.c_str(), &status), ==, 0);
    g_assert_cmpuint(status.st_mode & 0777, ==, 0600);

    constexpr auto corrupt = "[policy]\nauto_cleanup=true\nmax_age_days=-3\n"
                             "size_limit=false\nmax_total_bytes=abc\n";
    write_file(path, corrupt);
    const auto loaded = trash::load_settings();
    g_assert_true(loaded.warning.has_value());
    g_assert_true(loaded.settings.policy.auto_cleanup);
    g_assert_false(loaded.settings.policy.size_limit);
    g_assert_cmpuint(loaded.settings.policy.max_age_days, ==, 30);
    g_assert_cmpuint(loaded.settings.policy.max_total_bytes, ==, 5ULL << 30);
    auto invalid = loaded.settings;
    invalid.policy.max_age_days = 3651;
    const auto refused = trash::save_settings(invalid);
    g_assert_false(refused.ok());
    g_assert_true(refused.error().code == ErrorCode::FAILED);
    assert_contents(path, corrupt);
    const auto rename_failed = trash::testing::save_with_failed_rename(defaults.settings);
    g_assert_false(rename_failed.ok());
    g_assert_true(rename_failed.error().code == ErrorCode::IO);
    assert_contents(path, corrupt);

    write_file(path, "[policy]\nauto_cleanup=invalid\nmax_age_days=3651\n"
                     "size_limit=true\nmax_total_bytes=17592186044417\n");
    const auto outside = trash::load_settings();
    g_assert_true(outside.warning.has_value());
    g_assert_false(outside.settings.policy.auto_cleanup);
    g_assert_true(outside.settings.policy.size_limit);
    g_assert_cmpuint(outside.settings.policy.max_age_days, ==, 30);
    g_assert_cmpuint(outside.settings.policy.max_total_bytes, ==, 5ULL << 30);
    g_assert_cmpint(g_unlink(path.c_str()), ==, 0);
}

void test_trash_protection() {
    make_trash();
    const auto id = std::string(" [keep]%") + static_cast<char>(0xff);
    write_file(entry(id), "protected");
    dated_info(id, "2000-01-01T00:00:00");
    write_file(entry("other"), "remove");
    const auto missing = trash::set_protected("absent", true);
    g_assert_false(missing.ok());
    g_assert_true(missing.error().code == ErrorCode::NOT_FOUND);
    g_assert_true(trash::set_protected(id, true).ok());
    auto loaded = trash::load_settings();
    g_assert_false(loaded.warning.has_value());
    g_assert_cmpuint(loaded.settings.protected_items.size(), ==, 1);
    g_assert_true(loaded.settings.protected_items[0].id == id);
    g_assert_true(loaded.settings.protected_items[0].deletion_date == "2000-01-01T00:00:00");

    job::JobQueue queue;
    const auto emptied =
        run_job(queue, [&] { return trash::empty(queue, Confirmation::CONFIRMED); });
    g_assert_true(emptied.state == JobState::DONE);
    g_assert_cmpuint(emptied.items.size(), ==, 2);
    for (const auto &result : emptied.items) {
        g_assert_false(result.error.has_value());
        g_assert_true(result.skipped == (result.path == entry(id)));
    }
    g_assert_false(exists(entry("other")));
    g_assert_true(exists(entry(id)));
    g_assert_true(exists(info(id)));
    const auto listed = list();
    g_assert_true(listed.ok());
    g_assert_cmpuint(listed.value().size(), ==, 1);
    g_assert_true(listed.value()[0].is_protected);

    const auto deleted =
        run_job(queue, [&] { return trash::delete_items(queue, {id}, Confirmation::CONFIRMED); });
    g_assert_true(deleted.state == JobState::DONE);
    g_assert_false(exists(entry(id)));
    g_assert_false(exists(info(id)));
    write_file(entry(id), "replacement");
    dated_info(id, "2000-01-02T00:00:00");
    const auto replaced = list();
    g_assert_true(replaced.ok());
    g_assert_cmpuint(replaced.value().size(), ==, 1);
    g_assert_false(replaced.value()[0].is_protected);
    g_assert_true(trash::save_settings(loaded.settings).ok());
    g_assert_true(trash::load_settings().settings.protected_items.empty());
    g_assert_true(trash::set_protected(id, true).ok());
    g_assert_true(trash::set_protected(id, false).ok());
    g_assert_true(trash::load_settings().settings.protected_items.empty());

    write_file(entry("no-date"), "protected without metadata");
    g_assert_true(trash::set_protected("no-date", true).ok());
    g_assert_true(trash::load_settings().settings.protected_items[0].deletion_date.empty());
    const auto without_date =
        run_job(queue, [&] { return trash::empty(queue, Confirmation::CONFIRMED); });
    g_assert_true(without_date.state == JobState::DONE);
    g_assert_true(exists(entry("no-date")));
    g_assert_cmpint(g_unlink(trash::settings_path().c_str()), ==, 0);
}

void sparse_file(const std::string &path, off_t bytes) {
    const core::UniqueFd fd(open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
    g_assert_true(static_cast<bool>(fd));
    g_assert_cmpint(ftruncate(fd.get(), bytes), ==, 0);
}

void test_cleanup() {
    make_trash();
    constexpr off_t kib = 1024;
    create_dir(entry("tree"));
    sparse_file(entry("tree") + "/a", 384 * kib);
    create_dir(entry("tree") + "/child");
    sparse_file(entry("tree") + "/child/b", 128 * kib);
    dated_info("tree", "2000-01-01T00:00:00");
    sparse_file(entry("keep"), 512 * kib);
    dated_info("keep", "2000-01-02T00:00:00");
    create_dir(entry("recent"));
    sparse_file(entry("recent") + "/c", 256 * kib);
    const auto outside = root + "/large-outside-trash";
    sparse_file(outside, 2048 * kib);
    g_assert_cmpint(symlink(outside.c_str(), (entry("recent") + "/link").c_str()), ==, 0);
    dated_info("recent", "2099-01-01T00:00:00");
    job::JobQueue queue;
    trash::Policy policy;
    const auto not_confirmed = trash::cleanup(queue, policy, Confirmation::NONE);
    g_assert_false(not_confirmed.ok());
    g_assert_true(not_confirmed.error().code == ErrorCode::NOT_CONFIRMED);
    const auto disabled = trash::cleanup(queue, policy, Confirmation::CONFIRMED);
    g_assert_false(disabled.ok());
    g_assert_true(disabled.error().code == ErrorCode::FAILED);
    policy.size_limit = true;
    policy.max_total_bytes = 1024 * kib;
    std::promise<void> unblock;
    const auto blocker = queue.submit("Hold queue", [ready = unblock.get_future().share()](auto &) {
        ready.wait();
        return core::Result<void>{};
    });
    g_assert_true(blocker.ok());
    const auto sized = run_job(queue, [&] {
        const auto submitted = trash::cleanup(queue, policy, Confirmation::CONFIRMED);
        g_assert_true(trash::set_protected("keep", true).ok());
        unblock.set_value();
        return submitted;
    });
    g_assert_true(sized.state == JobState::DONE);
    g_assert_cmpuint(sized.items.size(), ==, 1);
    g_assert_false(sized.items[0].error.has_value());
    g_assert_false(sized.items[0].skipped);
    g_assert_true(sized.items[0].path == entry("tree"));
    g_assert_false(exists(entry("tree")));
    g_assert_false(exists(info("tree")));

    write_file(entry("old"), "remove");
    dated_info("old", "2000-01-03T00:00:00");
    write_file(entry("unknown"), "keep");
    policy.size_limit = false;
    policy.auto_cleanup = true;
    const auto aged =
        run_job(queue, [&] { return trash::cleanup(queue, policy, Confirmation::CONFIRMED); });
    g_assert_true(aged.state == JobState::DONE);
    g_assert_cmpuint(aged.items.size(), ==, 1);
    g_assert_false(aged.items[0].error.has_value());
    g_assert_true(aged.items[0].path == entry("old"));
    g_assert_false(exists(entry("old")));
    g_assert_false(exists(info("old")));
    for (const auto *id : {"keep", "recent"}) {
        g_assert_true(exists(entry(id)));
        g_assert_true(exists(info(id)));
    }
    g_assert_true(exists(entry("unknown")));
    g_assert_true(exists(outside));
    g_assert_cmpint(g_unlink(trash::settings_path().c_str()), ==, 0);
}

void test_cancel_cleanup() {
    make_trash();
    write_file(entry("first"), "remove first");
    dated_info("first", "2000-01-01T00:00:00");
    const auto tree = entry("tree");
    create_dir(tree);
    dated_info("tree", "2000-01-02T00:00:00");
    write_file(entry("last"), "remains after cancellation");
    dated_info("last", "2000-01-03T00:00:00");
    for (int i = 0; i < 12000; ++i) {
        sparse_file(tree + "/" + std::to_string(i), 0);
    }
    const core::UniqueFd watcher(inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    g_assert_true(static_cast<bool>(watcher));
    g_assert_cmpint(inotify_add_watch(watcher.get(), tree.c_str(), IN_DELETE), >=, 0);

    job::JobQueue queue;
    job::JobId submitted = 0;
    auto timeout = Glib::signal_timeout().connect(
        [&] {
            std::array<char, 4096> events{};
            if (read(watcher.get(), events.data(), events.size()) <= 0) {
                return true;
            }
            g_assert_true(queue.cancel(submitted));
            return false;
        },
        1);
    trash::Policy policy;
    policy.auto_cleanup = true;
    const auto terminal = run_job(queue, [&] {
        const auto result = trash::cleanup(queue, policy, Confirmation::CONFIRMED);
        g_assert_true(result.ok());
        submitted = result.value();
        return result;
    });
    timeout.disconnect();
    g_assert_true(terminal.state == JobState::CANCELLED);
    g_assert_true(terminal.error.value_or(core::Error{}).code == ErrorCode::CANCELLED);
    g_assert_false(exists(entry("first")));
    g_assert_false(exists(info("first")));
    g_assert_true(exists(tree));
    g_assert_true(exists(info("tree")));
    g_assert_true(exists(entry("last")));
    g_assert_true(exists(info("last")));
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    g_assert_cmpint(setenv("TZ", "UTC", 1), ==, 0);
    const test::TestEnvironment environment;
    root = environment.root();
    Gio::init();
    g_test_add_func("/trash/home/list", test_list);
    g_test_add_func("/trash/home/restore", test_restore);
    g_test_add_func("/trash/home/restore-to", test_restore_to);
    g_test_add_func("/trash/home/restore-conflicts", test_restore_conflicts);
    g_test_add_func("/trash/home/filter", test_filter);
    g_test_add_func("/trash/home/delete", test_delete);
    g_test_add_func("/trash/home/cancel-empty", test_cancel_empty);
    g_test_add_func("/trash/home/plan-cleanup", test_plan_cleanup);
    g_test_add_func("/trash/home/policy-settings", test_policy_settings);
    g_test_add_func("/trash/home/protection", test_trash_protection);
    g_test_add_func("/trash/home/cleanup", test_cleanup);
    g_test_add_func("/trash/home/cancel-cleanup", test_cancel_cleanup);
    return g_test_run();
}
