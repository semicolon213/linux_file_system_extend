#include "pre/pre.hpp"

#include <array>
#include <limits>
#include <memory>
#include <random>
#include <string>

#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test_support.hpp"

namespace {

using namespace filescope::pre;
using filescope::core::ErrorCode;
using filescope::test::TestEnvironment;
using GString = std::unique_ptr<gchar, decltype(&g_free)>;

std::string fixture_path(const char *name, const char *suffix) {
    return std::string(FILESCOPE_PRE_GOLDEN_DIR) + '/' + name + suffix;
}

std::string fixture(const std::string &path) {
    gchar *data = nullptr;
    gsize size = 0;
    g_assert_true(g_file_get_contents(path.c_str(), &data, &size, nullptr));
    const GString bytes(data, g_free);
    return {bytes.get(), size};
}

std::string describe_csv(const filescope::core::Result<CsvTable> &result) {
    if (!result) {
        g_assert_true(result.error().code == ErrorCode::NOT_SUPPORTED);
        return "NOT_SUPPORTED\n";
    }
    const auto &table = result.value();
    std::string out = "columns=" + std::to_string(table.columns);
    out += table.truncated ? " truncated=yes" : " truncated=no";
    out += " error=" + std::to_string(table.error_record.value_or(0)) + '\n';
    for (const auto &row : table.rows) {
        for (const auto &field : row) {
            const GString escaped(g_strescape(field.c_str(), nullptr), g_free);
            out += '[';
            out += escaped.get();
            out += ']';
        }
        out += '\n';
    }
    return out;
}

void test_csv_golden() {
    struct Case {
        const char *name;
        CsvOptions options = {};
    };
    for (const auto &test :
         {Case{"mixed"}, Case{"empty"}, Case{"bad-quote"}, Case{"unclosed"}, Case{"invalid-utf8"},
          Case{"tsv", {'\t'}}, Case{"rows", {',', 2}}, Case{"columns", {',', 10000, 2}},
          Case{"field", {',', 10000, 256, 3}}}) {
        g_test_message("CSV %s", test.name);
        const auto input = fixture(fixture_path(test.name, ".csv"));
        const auto expected = fixture(fixture_path(test.name, ".expected"));
        const auto actual = describe_csv(parse_csv(input, test.options));
        g_assert_cmpstr(actual.c_str(), ==, expected.c_str());
    }
}

void test_csv_limits() {
    std::string row_input;
    for (int i = 0; i < 10001; ++i) {
        row_input += "x\n";
    }
    const auto rows = parse_csv(row_input);
    g_assert_true(rows.value().truncated);
    g_assert_cmpuint(rows.value().rows.size(), ==, 10000);
    g_assert_false(parse_csv(std::string_view(row_input).substr(2)).value().truncated);

    const auto columns = parse_csv(std::string(299, ','));
    g_assert_true(columns.value().truncated);
    g_assert_cmpuint(columns.value().columns, ==, 256);
    g_assert_cmpuint(columns.value().rows.front().size(), ==, 256);

    const std::string prefix(std::size_t{64} * 1024 - 1, 'x');
    const auto field = parse_csv(prefix + "\xc3\xa9" + std::string(std::size_t{6} * 1024, 'x'));
    g_assert_true(field.value().truncated);
    g_assert_true(field.value().rows.front().front() == prefix);

    for (const char delimiter : {'"', '\r', '\n', '\0'}) {
        g_assert_true(parse_csv("a", {delimiter}).error().code == ErrorCode::FAILED);
    }
    const auto unicode = parse_csv("\xc3\xa9", {'\xa9'});
    g_assert_cmpuint(unicode.value().columns, ==, 1);
    g_assert_cmpstr(unicode.value().rows.front().front().c_str(), ==, "\xc3\xa9");
}

constexpr std::array kDefaultHexCases{"zero",    "one",       "five", "fifteen",
                                      "sixteen", "seventeen", "all"};

void check_hex(const char *name, std::uint64_t base, const HexOptions &options) {
    g_test_message("HEX %s", name);
    const auto input = fixture(fixture_path(name, ".bin"));
    const auto expected = fixture(fixture_path(name, ".hex"));
    const auto actual = format_hex(input, base, options);
    g_assert_cmpstr(actual.value().c_str(), ==, expected.c_str());
}

void test_hex_golden() {
    for (const auto *name : kDefaultHexCases) {
        check_hex(name, 0, {});
    }
    check_hex("wide-offset", 0xfffffff0, {});
    check_hex("group-one", 0, {16, 1});
    check_hex("group-four", 0, {16, 4});
    check_hex("group-sixteen", 0, {16, 16});
    check_hex("uneven", 0, {5, 3});

    for (const auto options : {HexOptions{0, 1}, {65, 1}, {16, 0}, {4, 5}}) {
        g_assert_true(format_hex("a", 0, options).error().code == ErrorCode::FAILED);
    }
    const auto carry = format_hex("ab", std::numeric_limits<std::uint64_t>::max(), {1, 1});
    g_assert_cmpstr(carry.value().c_str(), ==,
                    "ffffffffffffffff: 61  a\n10000000000000000: 62  b\n");
}

void test_xxd() {
    const GString xxd(g_find_program_in_path("xxd"), g_free);
    if (!xxd) {
        g_test_skip("NOT_RUN: xxd is unavailable");
        return;
    }
    for (const auto *name : kDefaultHexCases) {
        auto path = fixture_path(name, ".bin");
        std::array<gchar *, 3> argv{xxd.get(), path.data(), nullptr};
        gchar *output = nullptr;
        gint status = 0;
        g_assert_true(g_spawn_sync(nullptr, argv.data(), nullptr, G_SPAWN_DEFAULT, nullptr, nullptr,
                                   &output, nullptr, &status, nullptr));
        const GString expected(output, g_free);
        g_assert_true(g_spawn_check_wait_status(status, nullptr));
        const auto actual = format_hex(fixture(path));
        g_assert_cmpstr(actual.value().c_str(), ==, expected.get());
    }
}

void test_window() {
    const TestEnvironment environment;
    const auto path = environment.root() + "/bytes";
    std::string contents;
    for (std::size_t i = 0; i < std::size_t{1024} * 1024; ++i) {
        contents += static_cast<char>(i % 251);
    }
    g_assert_true(g_file_set_contents(path.c_str(), contents.data(), contents.size(), nullptr));
    const auto window = read_window(path, 1000, 4096);
    g_assert_cmpuint(window.value().offset, ==, 1000);
    g_assert_cmpuint(window.value().file_size, ==, contents.size());
    g_assert_true(window.value().bytes == contents.substr(1000, 4096));
    const auto tail = read_window(path, contents.size() - 5, 4096);
    g_assert_true(tail.value().bytes == contents.substr(contents.size() - 5));
    for (const std::uint64_t offset :
         {contents.size(), std::numeric_limits<std::uint64_t>::max()}) {
        const auto end = read_window(path, offset, 4096);
        g_assert_true(end.value().bytes.empty());
        g_assert_cmpuint(end.value().offset, ==, offset);
        g_assert_cmpuint(end.value().file_size, ==, contents.size());
    }
    g_assert_true(read_window(path, 0, std::size_t{4} * 1024 * 1024 + 1).error().code ==
                  ErrorCode::TOO_LARGE);
    g_assert_true(read_window("relative", 0, 1).error().code == ErrorCode::INVALID_PATH);

    const auto fifo = environment.root() + "/fifo";
    const auto link = environment.root() + "/link";
    g_assert_cmpint(mkfifo(fifo.c_str(), 0600), ==, 0);
    g_assert_cmpint(symlink(path.c_str(), link.c_str()), ==, 0);
    for (const auto &unsupported : {environment.root(), fifo, link}) {
        g_assert_true(read_window(unsupported, 0, 1).error().code == ErrorCode::NOT_SUPPORTED);
    }
}

void test_permission() {
    if (geteuid() == 0) {
        g_test_skip("NOT_RUN: root bypasses mode 000");
        return;
    }
    const TestEnvironment environment;
    const auto path = environment.root() + "/unreadable";
    g_assert_true(g_file_set_contents(path.c_str(), "x", 1, nullptr));
    g_assert_cmpint(chmod(path.c_str(), 0000), ==, 0);
    g_assert_true(read_window(path, 0, 1).error().code == ErrorCode::PERMISSION_DENIED);
}

void test_random_bytes() {
    std::mt19937 random(723);
    std::uniform_int_distribution<std::size_t> size(0, 128);
    std::uniform_int_distribution<int> byte(0, 255);
    for (int i = 0; i < 10000; ++i) {
        std::string input(size(random), '\0');
        for (auto &ch : input) {
            ch = static_cast<char>(byte(random));
        }
        const auto csv = parse_csv(input);
        g_assert_true(csv.ok() || csv.error().code == ErrorCode::NOT_SUPPORTED);
        g_assert_true(format_hex(input).ok());
    }
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/pre/csv/golden", test_csv_golden);
    g_test_add_func("/pre/csv/limits", test_csv_limits);
    g_test_add_func("/pre/hex/golden", test_hex_golden);
    g_test_add_func("/pre/hex/xxd", test_xxd);
    g_test_add_func("/pre/window/read", test_window);
    g_test_add_func("/pre/window/permission", test_permission);
    g_test_add_func("/pre/random-bytes", test_random_bytes);
    return g_test_run();
}
