#include "automation/automation.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <giomm/init.h>
#include <glib.h>

#include "test_support.hpp"

namespace {

using namespace filescope;
namespace filesystem = std::filesystem;

// Relative paths and contents let the dry-run check catch writes as well as tree changes.
std::map<std::string, std::string> tree(const std::string &root) {
    std::map<std::string, std::string> entries;
    for (const auto &entry : filesystem::recursive_directory_iterator(root)) {
        auto relative = entry.path().lexically_relative(root).string();
        if (entry.is_directory()) {
            entries.emplace(relative + '/', "");
        } else {
            const auto read = fs::read_text(entry.path().string());
            g_assert_true(read.ok());
            entries.emplace(relative, read.value().contents);
        }
    }
    return entries;
}

void test_apply(fs::ConflictPolicy policy) {
    const test::TestEnvironment environment;
    const auto &root = environment.root();
    auto rules = automation::default_rules(root);
    rules.push_back({"", {"bin"}, root + "/missing/Other"});

    const auto write = [&](const std::string &relative, const char *contents) {
        g_assert_true(g_file_set_contents((root + '/' + relative).c_str(), contents, -1, nullptr));
    };
    write("a.png", "source");
    write("b.jpg", "image");
    write("c.pdf", "document");
    write("d.bin", "missing parent");
    const auto before = tree(root);
    core::Entry regular;
    regular.type = core::FileType::REGULAR;
    const auto planned = automation::plan({{root + "/d.bin", regular},
                                           {root + "/a.png", regular},
                                           {root + "/c.pdf", regular},
                                           {root + "/b.jpg", regular}},
                                          rules);
    g_assert_true(planned.ok());
    g_assert_true(tree(root) == before);

    job::JobQueue queue;
    const auto rejected = automation::apply(queue, planned.value(), fs::ConflictPolicy::OVERWRITE);
    g_assert_false(rejected.ok());
    g_assert_true(rejected.error().code == core::ErrorCode::FAILED);
    g_assert_true(tree(root) == before);

    if (policy != fs::ConflictPolicy::FAIL) {
        // A directory and a collision have appeared since the preview.
        g_assert_true(fs::create_dir(root, "Images").ok());
        write("Images/a.png", "existing");
    }
    const auto file_count = [&]() {
        const auto entries = tree(root);
        return std::count_if(entries.begin(), entries.end(),
                             [](const auto &entry) { return entry.first.back() != '/'; });
    };
    const auto count_before = file_count();
    const auto submitted = automation::apply(queue, planned.value(), policy);
    g_assert_true(submitted.ok());
    const auto &ids = submitted.value();
    g_assert_cmpuint(ids.size(), ==, 2);
    g_assert_true(test::wait_until(
        [&] {
            return std::all_of(ids.begin(), ids.end(), [&](job::JobId id) {
                return queue.state(id) == job::JobState::DONE;
            });
        },
        5000));
    const auto results = queue.results(ids[0]);
    g_assert_cmpuint(results.size(), ==, 2);
    g_assert_true(results[0].path == root + "/a.png");
    g_assert_true(results[1].path == root + "/b.jpg");
    g_assert_false(results[1].error.has_value());
    g_assert_cmpuint(queue.results(ids[1]).size(), ==, 1);
    const auto after = tree(root);
    g_assert_true(after.at("Images/b.jpg") == "image");
    g_assert_true(after.at("Documents/c.pdf") == "document");
    g_assert_true(after.at("d.bin") == "missing parent");
    g_assert_cmpuint(after.count("missing/"), ==, 0);
    g_assert_false(results[0].error.has_value());
    if (policy == fs::ConflictPolicy::SKIP) {
        g_assert_true(results[0].skipped);
        g_assert_true(after.at("a.png") == "source");
    } else {
        g_assert_cmpuint(after.count("a.png"), ==, 0);
    }
    const char *original = policy == fs::ConflictPolicy::FAIL ? "source" : "existing";
    g_assert_true(after.at("Images/a.png") == original);
    if (policy == fs::ConflictPolicy::KEEP_BOTH) {
        g_assert_true(after.at("Images/a (1).png") == "source");
    }
    g_assert_cmpint(file_count(), ==, count_before);
}

void test_submission_failure() {
    const test::TestEnvironment environment;
    const auto &root = environment.root();
    const auto image = root + "/a.png";
    g_assert_true(g_file_set_contents(image.c_str(), "source", -1, nullptr));
    core::Entry regular;
    regular.type = core::FileType::REGULAR;
    const auto planned = automation::plan(
        {{image, regular}, {root + "/missing.pdf", regular}, {root + "/later.zip", regular}},
        automation::default_rules(root));
    g_assert_true(planned.ok());

    std::vector<job::JobId> queued;
    job::JobQueue queue;
    queue.signal_state().connect([&](job::JobId id, job::JobState state, const auto &) {
        if (state == job::JobState::QUEUED) {
            queued.push_back(id);
        }
    });
    const auto submitted = automation::apply(queue, planned.value(), fs::ConflictPolicy::FAIL);
    g_assert_false(submitted.ok());
    g_assert_true(submitted.error().code == core::ErrorCode::NOT_FOUND);
    g_assert_cmpuint(queued.size(), ==, 1);
    g_assert_true(
        test::wait_until([&] { return queue.state(queued[0]) == job::JobState::DONE; }, 5000));
    const auto after = tree(root);
    g_assert_true(after.at("Images/a.png") == "source");
    g_assert_cmpuint(after.count("Archives/"), ==, 0);
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/automation/apply/new-directories",
                    [] { test_apply(fs::ConflictPolicy::FAIL); });
    g_test_add_func("/automation/apply/skip", [] { test_apply(fs::ConflictPolicy::SKIP); });
    g_test_add_func("/automation/apply/keep-both",
                    [] { test_apply(fs::ConflictPolicy::KEEP_BOTH); });
    g_test_add_func("/automation/apply/partial-submission", test_submission_failure);
    return g_test_run();
}
