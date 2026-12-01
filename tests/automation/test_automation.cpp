#include "automation/automation.hpp"

#include <string>
#include <utility>
#include <vector>

#include <glib.h>
#include <glib/gstdio.h>

#include "test_support.hpp"

namespace {

using namespace filescope;

automation::Candidate candidate(std::string path, core::FileType type = core::FileType::REGULAR) {
    core::Entry entry;
    entry.type = type;
    return {std::move(path), entry};
}

void test_default_plan() {
    const test::TestEnvironment environment;
    const auto &root = environment.root();
    auto rules = automation::default_rules(root);
    g_assert_cmpuint(rules.size(), ==, 4);
    rules[1].extensions.push_back("PNG");
    g_assert_cmpint(g_mkdir(rules[1].target_dir.c_str(), 0700), ==, 0);

    const std::vector<automation::Candidate> candidates = {
        candidate(root + "/a.PNG"),
        candidate(root + "/b.jpg"),
        candidate(root + "/c.pdf"),
        candidate(root + "/d"),
        candidate(root + "/.hidden.png"),
        candidate(root + "/sub", core::FileType::DIRECTORY),
        candidate(root + "/link.png", core::FileType::SYMLINK),
        candidate(root + "/Images/x.png"),
        candidate(root + "/a.TAR.GZ"),
        candidate(root + "/file."),
        candidate(root + "/file.abcdefghijklmnopq"),
        candidate(root + "/pipe.png", core::FileType::OTHER),
    };
    const auto planned = automation::plan(candidates, rules);
    g_assert_true(planned.ok());
    const auto &plan = planned.value();
    g_assert_cmpuint(plan.moves.size(), ==, 4);
    const std::vector<std::size_t> indexes = {0, 0, 1, 2};
    const std::vector<std::size_t> selected = {0, 1, 2, 8};
    for (std::size_t index = 0; index < indexes.size(); ++index) {
        g_assert_cmpuint(plan.moves[index].rule_index, ==, indexes[index]);
        g_assert_true(plan.moves[index].source == candidates[selected[index]].path);
        g_assert_true(plan.moves[index].target_dir == rules[indexes[index]].target_dir);
    }
    const std::vector<std::string> missing = {root + "/Images", root + "/Archives"};
    g_assert_true(plan.create_dirs == missing);
    g_assert_cmpuint(plan.skipped_hidden, ==, 1);
    g_assert_cmpuint(plan.skipped_in_target, ==, 1);
    g_assert_cmpuint(plan.skipped_not_regular, ==, 3);
    g_assert_cmpuint(plan.unmatched, ==, 3);
    g_assert_false(plan.truncated);
}

void test_hidden_and_limit() {
    const test::TestEnvironment environment;
    const auto &root = environment.root();
    const std::vector<automation::Rule> rules = {
        {"", {"BASHRC", "PnG"}, root + "/Images/"},
    };
    const std::vector<automation::Candidate> candidates = {
        candidate(root + "/.bashrc"),     candidate(root + "/Images/already.png"),
        candidate(root + "/.hidden.png"), candidate(root + "/b.jpg.png"),
        candidate(root + "/c.png"),
    };
    const auto limited = automation::plan(candidates, rules, {true, 2});
    g_assert_true(limited.ok());
    g_assert_cmpuint(limited.value().moves.size(), ==, 2);
    g_assert_true(limited.value().moves.front().source == candidates[2].path);
    g_assert_cmpuint(limited.value().unmatched, ==, 1);
    g_assert_cmpuint(limited.value().skipped_in_target, ==, 1);
    g_assert_true(limited.value().truncated);

    const auto exact = automation::plan(candidates, rules, {true, 3});
    g_assert_true(exact.ok());
    g_assert_cmpuint(exact.value().moves.size(), ==, 3);
    g_assert_false(exact.value().truncated);
}

void test_invalid_rules_and_limit() {
    const auto assert_failed = [](const auto &result) {
        g_assert_false(result.ok());
        g_assert_true(result.error().code == core::ErrorCode::FAILED);
    };
    assert_failed(automation::plan({}, {}));
    assert_failed(automation::plan({}, {{"", {}, "/Images"}}));
    assert_failed(automation::plan({}, {{"", {"png"}, "Images"}}));
    for (const auto *ext : {"", ".png", "a.b", "a/b", "abcdefghijklmnopq"}) {
        assert_failed(automation::plan({}, {{"", {ext}, "/Images"}}));
    }
    for (const auto max_moves : {std::size_t{0}, std::size_t{5001}}) {
        assert_failed(automation::plan({}, {{"", {"png"}, "/Images"}}, {false, max_moves}));
    }
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/automation/plan/defaults", test_default_plan);
    g_test_add_func("/automation/plan/hidden-and-limit", test_hidden_and_limit);
    g_test_add_func("/automation/plan/validation", test_invalid_rules_and_limit);
    return g_test_run();
}
