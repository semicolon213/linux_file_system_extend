#include "trash/trash.hpp"

#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <utility>

#include <giomm/init.h>
#include <glib.h>
#include <glib/gstdio.h>

#include "test_support.hpp"

namespace {

using namespace filescope;

void test_overwrite_cross_device_home() {
    const test::TestEnvironment environment;
    const auto &root = environment.root();
    struct stat local {};
    struct stat shared_memory {};
    g_assert_cmpint(stat(root.c_str(), &local), ==, 0);
    if (stat("/dev/shm", &shared_memory) != 0 || local.st_dev == shared_memory.st_dev) {
        g_test_skip("A second filesystem is needed for the home trash device check");
        return;
    }
    char home[] = "/dev/shm/filescope-trash-home-XXXXXX";
    g_assert_nonnull(g_mkdtemp(home));
    g_assert_cmpint(setenv("HOME", home, 1), ==, 0);
    Gio::init();

    const auto target = root + "/collision";
    const auto files = trash::trash_dir() + "/files";
    const auto info = trash::trash_dir() + "/info";
    g_assert_true(trash::trash_dir() == root + "/data/Trash");
    for (const auto &dir : {trash::trash_dir(), files, info}) {
        g_assert_cmpint(g_mkdir(dir.c_str(), 0700), ==, 0);
    }
    const auto payload = files + "/collision";
    const auto metadata = info + "/collision.trashinfo";
    const auto original_info = "[Trash Info]\nPath=" + target + "\n";
    g_assert_true(g_file_set_contents(payload.c_str(), "trash", -1, nullptr));
    g_assert_true(g_file_set_contents(metadata.c_str(), original_info.c_str(), -1, nullptr));
    g_assert_true(g_file_set_contents(target.c_str(), "destination", -1, nullptr));

    job::JobQueue queue;
    const auto submitted =
        trash::restore_to(queue, {{"collision", std::nullopt}}, fs::ConflictPolicy::OVERWRITE,
                          fs::Confirmation::CONFIRMED);
    g_assert_true(submitted.ok());
    const auto id = submitted.value();
    g_assert_true(test::wait_until([&] { return !queue.results(id).empty(); }, 5000));
    g_assert_true(queue.state(id) == job::JobState::FAILED);
    const auto results = queue.results(id);
    g_assert_cmpuint(results.size(), ==, 1);
    g_assert_true(results.front().error.has_value());
    g_assert_true(results.front().error.value_or(core::Error{}).code ==
                  core::ErrorCode::NOT_SUPPORTED);
    for (const auto &[path, contents] :
         {std::pair{payload, std::string("trash")}, std::pair{target, std::string("destination")},
          std::pair{metadata, original_info}}) {
        const auto read = fs::read_text(path);
        g_assert_true(read.ok());
        g_assert_true(read.value().contents == contents);
    }
    g_assert_cmpint(g_rmdir(home), ==, 0);
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/trash/overwrite/cross-device-home", test_overwrite_cross_device_home);
    return g_test_run();
}
