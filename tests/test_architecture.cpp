#include "test_support.hpp"

#include <fstream>
#include <string>
#include <vector>

#include <glib.h>
#include <glib/gstdio.h>
#include <glibmm.h>

namespace {

bool run_architecture_check(const std::string &root) {
    int status = 0;
    const std::vector<std::string> arguments = {"bash", "scripts/check-architecture.sh"};
    Glib::spawn_sync(root, arguments, Glib::SPAWN_SEARCH_PATH, sigc::slot<void()>(), nullptr,
                     nullptr, &status);
    return g_spawn_check_wait_status(status, nullptr);
}

void write_source(const std::string &directory, const char *contents) {
    g_assert_cmpint(g_mkdir_with_parents(directory.c_str(), 0700), ==, 0);
    std::ofstream source(Glib::build_filename(directory, "sample.cpp"));
    g_assert_true(source.good());
    source << contents << '\n';
    source.close();
    g_assert_true(source.good());
}

void write_include(const std::string &directory, const char *include) {
    const std::string contents = "#include \"" + std::string(include) + "\"";
    write_source(directory, contents.c_str());
}

void copy_architecture_script(const std::string &root) {
    const std::string source_path =
        Glib::build_filename(FILESCOPE_SOURCE_DIR, "scripts", "check-architecture.sh");
    const std::string scripts = Glib::build_filename(root, "scripts");
    g_assert_cmpint(g_mkdir_with_parents(scripts.c_str(), 0700), ==, 0);
    const std::string target_path = Glib::build_filename(scripts, "check-architecture.sh");
    std::ifstream source(source_path, std::ios::binary);
    std::ofstream target(target_path, std::ios::binary);
    g_assert_true(source.good());
    g_assert_true(target.good());
    target << source.rdbuf();
    target.close();
    g_assert_true(target.good());
}

void test_architecture_rejects_core_dependencies() {
    filescope::test::TestEnvironment environment;
    copy_architecture_script(environment.root());
    const std::string core = Glib::build_filename(environment.root(), "src", "core");

    write_include(core, "mon/mon.hpp");
    g_assert_false(run_architecture_check(environment.root()));
    write_include(core, "gtkmm.h");
    g_assert_false(run_architecture_check(environment.root()));
    write_include(core, "core/error.hpp");
    g_assert_true(run_architecture_check(environment.root()));
}

struct DependencyCase {
    const char *path;
    const char *module;
    const char *include;
    bool allowed;
};

constexpr DependencyCase dependencies[] = {
    {"/architecture/diff/gtk", "diff", "gtkmm.h", false},
    {"/architecture/diff/pixbuf", "diff", "gdk-pixbuf/gdk-pixbuf.h", false},
    {"/architecture/search/history", "search", "his/his.hpp", false},
    {"/architecture/search/sqlite", "search", "sqlite3.h", true},
    {"/architecture/trash/watcher", "trash", "mon/mon.hpp", false},
    {"/architecture/trash/sqlite", "trash", "sqlite3.h", false},
    {"/architecture/fs/sqlite", "fs", "sqlite3.h", false},
    {"/architecture/his/ayatana", "his", "libayatana-appindicator/app-indicator.h", false},
    {"/architecture/his/sqlite", "his", "sqlite3.h", true},
    {"/architecture/ui/ayatana", "ui", "libayatana-appindicator/app-indicator.h", true},
    {"/architecture/disk/gtk", "disk", "gtkmm.h", false},
    {"/architecture/disk/fs", "disk", "fs/fs.hpp", false},
    {"/architecture/disk/sigc", "disk", "sigc++/signal.h", true},
    {"/architecture/disk/sqlite", "disk", "sqlite3.h", false},
    {"/architecture/pre/pixbuf", "pre", "gdk-pixbuf/gdk-pixbuf.h", false},
    {"/architecture/pre/diff", "pre", "diff/diff.hpp", false},
    {"/architecture/pre/sigc", "pre", "sigc++/signal.h", false},
    {"/architecture/dev/git2", "dev", "git2.h", false},
    {"/architecture/dev/job", "dev", "job/job.hpp", false},
    {"/architecture/his/disk", "his", "disk/disk.hpp", false},
    {"/architecture/his/automation", "his", "automation/automation.hpp", false},
    {"/architecture/his/arc", "his", "arc/arc.hpp", false},
    {"/architecture/search/pre", "search", "pre/pre.hpp", false},
    {"/architecture/search/automation", "search", "automation/automation.hpp", false},
    {"/architecture/search/arc", "search", "arc/arc.hpp", false},
    {"/architecture/dash/dev", "dash", "dev/dev.hpp", false},
    {"/architecture/automation/sqlite", "automation", "sqlite3.h", false},
    {"/architecture/automation/gtk", "automation", "gtkmm.h", false},
    {"/architecture/automation/sigc", "automation", "sigc++/signal.h", false},
    {"/architecture/automation/search", "automation", "search/search.hpp", false},
    {"/architecture/automation/his", "automation", "his/his.hpp", false},
    {"/architecture/automation/mon", "automation", "mon/mon.hpp", false},
    {"/architecture/automation/arc", "automation", "arc/arc.hpp", false},
    {"/architecture/automation/fs", "automation", "fs/fs.hpp", true},
    {"/architecture/automation/job", "automation", "job/job.hpp", true},
    {"/architecture/ui/disk", "ui", "disk/disk.hpp", true},
    {"/architecture/ui/pre", "ui", "pre/pre.hpp", true},
    {"/architecture/ui/dev", "ui", "dev/dev.hpp", true},
    {"/architecture/ui/automation", "ui", "automation/automation.hpp", true},
    {"/architecture/ui/arc", "ui", "arc/arc.hpp", true},
    {"/architecture/ui/git2", "ui", "git2.h", false},
};

void test_architecture_dependency(gconstpointer data) {
    const auto &test_case = *static_cast<const DependencyCase *>(data);
    filescope::test::TestEnvironment environment;
    copy_architecture_script(environment.root());
    write_include(Glib::build_filename(environment.root(), "src", test_case.module),
                  test_case.include);
    g_assert_cmpint(run_architecture_check(environment.root()), ==, test_case.allowed);
}

void test_architecture_rejects_shell_execution() {
    filescope::test::TestEnvironment environment;
    copy_architecture_script(environment.root());
    const std::string dev = Glib::build_filename(environment.root(), "src", "dev");
    for (const char *contents :
         {"popen(", "system(", "g_spawn_command_line_sync", "Glib::spawn_command_line_async",
          "\"/bin/sh\"", "{\"sh\", \"-c\""}) {
        write_source(dev, contents);
        g_assert_false(run_architecture_check(environment.root()));
    }
    write_source(dev, "// file system\nconst char *label = \"file system\";");
    g_assert_true(run_architecture_check(environment.root()));

    write_source(Glib::build_filename(environment.root(), "src", "ui"), "std::system (");
    g_assert_false(run_architecture_check(environment.root()));
}

void test_architecture_optional_dependencies() {
    filescope::test::TestEnvironment environment;
    copy_architecture_script(environment.root());
    const DependencyCase cases[] = {
        {"archive owner", "his", "#if FILESCOPE_HAVE_LIBARCHIVE\n#include <archive.h>\n#endif",
         false},
        {"archive GTK", "arc", "#include <gtkmm.h>", false},
        {"archive filesystem", "arc", "#include \"fs/fs.hpp\"", false},
        {"archive guard", "arc", "#include <archive_entry.h>", false},
        {"archive enabled", "arc",
         "#if FILESCOPE_HAVE_LIBARCHIVE\n#include <archive.h>\n#include <archive_entry.h>\n#endif",
         true},
        {"poppler owner", "disk", "#if FILESCOPE_HAVE_POPPLER\n#include <poppler.h>\n#endif",
         false},
        {"poppler enabled", "ui", "#if FILESCOPE_HAVE_POPPLER\n#include <glib/poppler.h>\n#endif",
         true},
        {"GtkSourceView guard", "ui", "#include <gtksourceview/gtksource.h>", false},
        {"GtkSourceView enabled", "ui",
         "#if FILESCOPE_HAVE_GTKSOURCEVIEW\n#include <gtksourceview/gtksource.h>\n#endif", true},
        {"VTE guard", "ui", "#include <vte/vte.h>", false},
        {"VTE wrong guard", "ui", "#if FILESCOPE_HAVE_POPPLER\n#include <vte/vte.h>\n#endif",
         false},
        {"VTE else", "ui", "#if FILESCOPE_HAVE_VTE\n#else\n#include <vte/vte.h>\n#endif", false},
        {"VTE elif", "ui", "#if FILESCOPE_HAVE_VTE\n#elif OTHER\n#include <vte/vte.h>\n#endif",
         false},
        {"VTE enabled", "ui",
         "#if FILESCOPE_HAVE_VTE // VTE enabled\n#ifdef OTHER\n#else\n# include <vte/vte.h>\n"
         "#endif\n#endif",
         true},
    };
    for (const auto &[name, module, contents, allowed] : cases) {
        g_test_message("%s", name);
        const auto directory = Glib::build_filename(environment.root(), "src", module);
        write_source(directory, contents);
        g_assert_cmpint(run_architecture_check(environment.root()), ==, allowed);
        g_assert_cmpint(g_remove(Glib::build_filename(directory, "sample.cpp").c_str()), ==, 0);
    }
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/architecture/core/dependency-check",
                    test_architecture_rejects_core_dependencies);
    for (const auto &test_case : dependencies) {
        g_test_add_data_func(test_case.path, &test_case, test_architecture_dependency);
    }
    g_test_add_func("/architecture/src/shell-execution", test_architecture_rejects_shell_execution);
    g_test_add_func("/architecture/src/optional-dependencies",
                    test_architecture_optional_dependencies);
    return g_test_run();
}
