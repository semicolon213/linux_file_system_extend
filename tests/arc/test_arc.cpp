#include "arc/arc.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <random>
#include <utility>

#include <archive.h>
#include <archive_entry.h>
#include <giomm/init.h>
#include <glib.h>
#include <sys/resource.h>
#include <sys/stat.h>

#include "test_support.hpp"

namespace {

using namespace filescope::arc;
using filescope::core::ErrorCode;
using filescope::core::FileType;
using filescope::test::TestEnvironment;
using Writer = std::unique_ptr<archive, decltype(&archive_write_free)>;
using RawEntry = std::unique_ptr<archive_entry, decltype(&archive_entry_free)>;
constexpr std::size_t mib = std::size_t{1024} * 1024;

template <typename T> void expect_error(const filescope::core::Result<T> &result, ErrorCode code) {
    g_assert_false(result.ok());
    if (result.error().code != code) {
        g_error("expected error %d, got %d: %s", static_cast<int>(code),
                static_cast<int>(result.error().code), result.error().message.c_str());
    }
}

void check_archive(int status, archive *writer) {
    if (status != ARCHIVE_OK) {
        g_error("archive fixture: %s", archive_error_string(writer));
    }
}

Writer make_writer(int filter = ARCHIVE_FILTER_NONE) {
    Writer writer(archive_write_new(), archive_write_free);
    g_assert_nonnull(writer.get());
    if (filter == ARCHIVE_FILTER_NONE) {
        check_archive(archive_write_set_format_zip(writer.get()), writer.get());
    } else {
        check_archive(archive_write_set_format_pax_restricted(writer.get()), writer.get());
        check_archive(archive_write_add_filter(writer.get(), filter), writer.get());
    }
    check_archive(archive_write_set_bytes_per_block(writer.get(), 0), writer.get());
    return writer;
}

RawEntry header(const std::string &name, std::size_t size) {
    RawEntry entry(archive_entry_new(), archive_entry_free);
    g_assert_nonnull(entry.get());
    archive_entry_set_pathname(entry.get(), name.c_str());
    archive_entry_set_filetype(entry.get(), AE_IFREG);
    archive_entry_set_perm(entry.get(), 0644);
    archive_entry_set_size(entry.get(), static_cast<la_int64_t>(size));
    archive_entry_set_mtime(entry.get(), 1700000000, 0);
    return entry;
}

void add(archive *writer, const std::string &name, std::string_view bytes = {},
         unsigned int type = AE_IFREG) {
    auto entry = header(name, bytes.size());
    archive_entry_set_filetype(entry.get(), type);
    check_archive(archive_write_header(writer, entry.get()), writer);
    if (!bytes.empty()) {
        g_assert_cmpint(archive_write_data(writer, bytes.data(), bytes.size()), ==, bytes.size());
    }
}

std::string zip(std::initializer_list<std::pair<const char *, std::string_view>> entries) {
    auto writer = make_writer();
    std::string bytes(mib, '\0');
    std::size_t used = 0;
    check_archive(archive_write_open_memory(writer.get(), bytes.data(), bytes.size(), &used),
                  writer.get());
    for (const auto &[name, body] : entries) {
        add(writer.get(), name, body);
    }
    check_archive(archive_write_close(writer.get()), writer.get());
    bytes.resize(used);
    return bytes;
}

void write(const std::string &path, std::string_view bytes) {
    g_assert_true(g_file_set_contents(path.c_str(), bytes.data(), static_cast<gssize>(bytes.size()),
                                      nullptr));
}

void names() {
    std::string reason;
    for (std::string_view name : {"a/b.txt", "dir/", "a\\b", "./a//b/", "a/..."}) {
        g_assert_true(is_safe_entry_name(name, &reason));
        g_assert_true(reason.empty());
    }
    for (std::string_view name : {"", "/etc/x", "../x", "a/../../x", "a/..", ".", "./.", "\\..\\x",
                                  "a\\..\\b", "C:\\x", "\\\\host\\x"}) {
        g_assert_false(is_safe_entry_name(name, &reason));
        g_assert_false(reason.empty());
    }
    g_assert_false(is_safe_entry_name(std::string_view("x\0y", 3), &reason));
    g_assert_false(reason.empty());

    const TestEnvironment env;
    const std::filesystem::path root(env.root());
    std::mt19937 random(721);
    constexpr std::string_view alphabet = "/\\....abc: XYZ";
    for (int i = 0; i < 10000; ++i) {
        std::string name(random() % 40, '\0');
        for (char &character : name) {
            character = alphabet[random() % alphabet.size()];
        }
        if (is_safe_entry_name(name)) {
            std::replace(name.begin(), name.end(), '\\', '/');
            const auto normalized = (root / name).lexically_normal();
            const auto relative = normalized.lexically_relative(root);
            g_assert_false(relative.empty());
            g_assert_false(relative == "." || *relative.begin() == "..");
        }
    }
}

void listing_and_reading() {
    const TestEnvironment env;
    const auto path = env.root() + "/archive";
    const std::array<std::string, 4> expected{"one", "dir/", "dir/two", "three"};
    for (const int filter : {ARCHIVE_FILTER_NONE, ARCHIVE_FILTER_GZIP, ARCHIVE_FILTER_XZ}) {
        auto writer = make_writer(filter);
        check_archive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
        add(writer.get(), "one", "hello");
        add(writer.get(), "dir/", {}, AE_IFDIR);
        add(writer.get(), "dir/two", "ok");
        add(writer.get(), "three", "!");
        check_archive(archive_write_close(writer.get()), writer.get());
        const auto listing = list(path);
        g_assert_true(listing.ok());
        const auto &entries = listing.value().entries;
        g_assert_cmpuint(entries.size(), ==, expected.size());
        g_assert_false(listing.value().format.empty());
        g_assert_false(listing.value().truncated);
        const std::array<std::uint64_t, 4> sizes{5, 0, 2, 1};
        for (std::size_t i = 0; i < entries.size(); ++i) {
            g_assert_true(entries[i].name == expected[i]);
            g_assert_cmpuint(entries[i].size, ==, sizes[i]);
            g_assert_true(entries[i].type == (i == 1 ? FileType::DIRECTORY : FileType::REGULAR));
            g_assert_false(entries[i].unsafe);
            g_assert_false(entries[i].encrypted);
            g_assert_true(entries[i].mtime_ns == 1700000000000000000LL);
        }
        g_assert_true(read_entry(path, "one").value() == "hello");
        expect_error(read_entry(path, "dir/"), ErrorCode::NOT_SUPPORTED);
        expect_error(read_entry(path, "missing"), ErrorCode::NOT_FOUND);
        expect_error(read_entry(path, "one", Limits{1}), ErrorCode::TOO_LARGE);
        Limits limits;
        limits.max_entry_bytes = 5;
        g_assert_true(read_entry(path, "one", limits).value() == "hello");
        limits.max_entry_bytes = 4;
        expect_error(read_entry(path, "one", limits), ErrorCode::TOO_LARGE);
        limits.max_entries = 4;
        g_assert_false(list(path, limits).value().truncated);
    }

    write(path, zip({{"one", "first"}, {"one", "second"}, {"empty", ""}}));
    g_assert_true(read_entry(path, "one").value() == "first");
    Limits zero;
    zero.max_entry_bytes = 0;
    g_assert_true(read_entry(path, "empty", zero).value().empty());

    auto cancellable = Gio::Cancellable::create();
    cancellable->cancel();
    expect_error(list(path, {}, cancellable), ErrorCode::CANCELLED);
    expect_error(read_entry(path, "one", {}, cancellable), ErrorCode::CANCELLED);
    expect_error(list("relative"), ErrorCode::INVALID_PATH);
    expect_error(list(env.root()), ErrorCode::NOT_SUPPORTED);
    expect_error(list(path + ".missing"), ErrorCode::NOT_FOUND);
    expect_error(list(path, Limits{1}), ErrorCode::TOO_LARGE);
    write(path, "plain text\n");
    expect_error(list(path), ErrorCode::NOT_SUPPORTED);
    write(path, "");
    expect_error(list(path), ErrorCode::NOT_SUPPORTED);
    write(path, zip({}));
    const auto empty = list(path);
    g_assert_true(empty.ok());
    g_assert_false(empty.value().format.empty());
    g_assert_true(empty.value().entries.empty());
    auto broken = zip({{"one", "hello"}, {"two", "second"}});
    broken.resize(broken.size() - 22);
    write(path, broken);
    expect_error(list(path), ErrorCode::FAILED);
}

void unsafe_entries() {
    const TestEnvironment env;
    const auto path = env.root() + "/unsafe.tar.gz";
    auto writer = make_writer(ARCHIVE_FILTER_GZIP);
    check_archive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
    for (const char *name : {"/etc/x", "../x", "a/../../x", "\\..\\x"}) {
        add(writer.get(), name, "data");
    }
    auto symlink = header("symlink", 0);
    archive_entry_set_filetype(symlink.get(), AE_IFLNK);
    archive_entry_set_symlink(symlink.get(), "../x");
    check_archive(archive_write_header(writer.get(), symlink.get()), writer.get());
    auto hardlink = header("hardlink", 0);
    archive_entry_set_hardlink(hardlink.get(), "../x");
    check_archive(archive_write_header(writer.get(), hardlink.get()), writer.get());
    add(writer.get(), "device", {}, AE_IFCHR);
    add(writer.get(), "fifo", {}, AE_IFIFO);
    check_archive(archive_write_close(writer.get()), writer.get());

    const auto before = std::distance(std::filesystem::directory_iterator(env.root()),
                                      std::filesystem::directory_iterator{});
    const auto listing = list(path);
    g_assert_true(listing.ok());
    const auto &entries = listing.value().entries;
    g_assert_cmpuint(entries.size(), ==, 8);
    g_assert_true(entries[4].type == FileType::SYMLINK);
    g_assert_true(entries[5].type == FileType::SYMLINK);
    g_assert_true(entries[6].type == FileType::OTHER);
    g_assert_true(entries[7].type == FileType::OTHER);
    for (const auto &entry : entries) {
        g_assert_true(entry.unsafe);
        g_assert_false(entry.unsafe_reason.empty());
        expect_error(read_entry(path, entry.name), ErrorCode::NOT_SUPPORTED);
    }
    g_assert_cmpint(std::distance(std::filesystem::directory_iterator(env.root()),
                                  std::filesystem::directory_iterator{}),
                    ==, before);
}

void listing_limit() {
    const TestEnvironment env;
    const auto path = env.root() + "/many.zip";
    auto writer = make_writer();
    check_archive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
    for (int i = 0; i < 10001; ++i) {
        add(writer.get(), std::to_string(i));
    }
    check_archive(archive_write_close(writer.get()), writer.get());
    const auto result = list(path);
    g_assert_true(result.ok());
    g_assert_true(result.value().truncated);
    g_assert_cmpuint(result.value().entries.size(), ==, 10000);
    g_assert_true(result.value().entries.back().name == "9999");
}

long peak_rss() {
    struct rusage usage {};
    g_assert_cmpint(getrusage(RUSAGE_SELF, &usage), ==, 0);
    return usage.ru_maxrss;
}

void uncompressed_limit() {
    const TestEnvironment env;
    const auto path = env.root() + "/large.zip";
    auto writer = make_writer();
    check_archive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
    auto entry = header("large", 100 * mib);
    check_archive(archive_write_header(writer.get(), entry.get()), writer.get());
    const std::array<char, std::size_t{64} * 1024> block{};
    for (std::size_t bytes = 0; bytes < 100 * mib; bytes += block.size()) {
        g_assert_cmpint(archive_write_data(writer.get(), block.data(), block.size()), ==,
                        block.size());
    }
    check_archive(archive_write_close(writer.get()), writer.get());
    writer.reset();
    g_assert_cmpuint(std::filesystem::file_size(path), <, mib);
    const auto before = peak_rss();
    expect_error(read_entry(path, "large"), ErrorCode::TOO_LARGE);
    const auto growth = peak_rss() - before;
    g_test_message("100 MiB entry peak RSS increase: %ld KiB", growth);
    g_assert_cmpint(growth, <, 64L * 1024);
}

void encrypted() {
    const TestEnvironment env;
    const auto path = env.root() + "/encrypted.zip";
    auto writer = make_writer();
    check_archive(archive_write_set_passphrase(writer.get(), "fixture password"), writer.get());
    if (archive_write_set_format_option(writer.get(), "zip", "encryption", "zipcrypt") !=
        ARCHIVE_OK) {
        g_test_skip("NOT_RUN: installed libarchive cannot write encrypted ZIP");
        return;
    }
    check_archive(archive_write_open_filename(writer.get(), path.c_str()), writer.get());
    add(writer.get(), "secret", "payload");
    check_archive(archive_write_close(writer.get()), writer.get());
    const auto listing = list(path);
    g_assert_true(listing.value().entries.at(0).encrypted);
    const auto result = read_entry(path, "secret");
    expect_error(result, ErrorCode::NOT_SUPPORTED);
    g_assert_cmpstr(result.error().message.c_str(), ==, "encrypted");
}

void documents() {
    const auto docx = zip({{"word/document.xml", R"(<w:document><w:body>
      <w:p><w:r><w:t>Hello</w:t><w:tab/><w:t>world</w:t><w:br/><w:t>again</w:t></w:r></w:p>
      <w:p/><w:p><w:r><w:t>한글 &amp; text</w:t></w:r></w:p>
      </w:body></w:document>)"}});
    const std::vector<std::string> word_expected{"Hello\tworld\nagain", "", "한글 & text"};
    g_assert_true(document_paragraphs(docx).value() == word_expected);
    const auto odt = zip({{"content.xml", R"(<office:document-content><office:body><office:text>
      <text:h>Title</text:h><text:p>A<text:s text:c="3"/>B<text:span>old</text:span></text:p>
      <text:p>One<text:tab/>two<text:line-break/>three</text:p>
      </office:text></office:body></office:document-content>)"}});
    const std::vector<std::string> odt_expected{"Title", "A   Bold", "One\ttwo\nthree"};
    g_assert_true(document_paragraphs(odt).value() == odt_expected);
    expect_error(document_paragraphs(zip({{"other", "abc"}})), ErrorCode::NOT_SUPPORTED);
    expect_error(document_paragraphs(zip({{"content.xml", "<text:p>broken"}})), ErrorCode::FAILED);
    expect_error(document_paragraphs(zip({})), ErrorCode::NOT_SUPPORTED);
    expect_error(document_paragraphs(docx, Limits{1}), ErrorCode::TOO_LARGE);
    Limits limits;
    limits.max_document_xml_bytes = 10;
    expect_error(document_paragraphs(docx, limits), ErrorCode::TOO_LARGE);
    limits.max_entry_bytes = 0;
    limits.max_document_xml_bytes = 16 * mib;
    g_assert_true(document_paragraphs(docx, limits).value() == word_expected);

    const TestEnvironment env;
    const auto canary = env.root() + "/external";
    g_assert_cmpint(mkfifo(canary.c_str(), 0600), ==, 0);
    const auto external =
        "<!DOCTYPE text:p [<!ENTITY ext SYSTEM \"file://" + canary + "\">]><text:p>&ext;</text:p>";
    expect_error(document_paragraphs(zip({{"content.xml", external}})), ErrorCode::FAILED);
}

void paragraph_limits() {
    const std::size_t limit = std::size_t{64} * 1024;
    const std::string prefix(limit - 1, 'x');
    const auto xml = "<root><text:p>" + prefix + "한<text:span>y</text:span></text:p>" +
                     "<text:p><text:s text:c=\"99999999999999999999999999\"/></text:p>";
    auto many = xml;
    for (int i = 0; i < 50000; ++i) {
        many += "<text:p/>";
    }
    many += "</root>";
    const auto paragraphs = document_paragraphs(zip({{"content.xml", many}}));
    g_assert_cmpuint(paragraphs.value().size(), ==, 50000);
    g_assert_true(paragraphs.value()[0] == prefix);
    g_assert_true(paragraphs.value()[1] == std::string(limit, ' '));
}

void random_inputs() {
    const TestEnvironment env;
    const auto path = env.root() + "/random";
    std::mt19937 random(894);
    for (int i = 0; i < 10000; ++i) {
        std::string bytes(random() % 1024, '\0');
        for (char &byte : bytes) {
            byte = static_cast<char>(random() & 0xff);
        }
        write(path, bytes);
        static_cast<void>(list(path));
        static_cast<void>(document_paragraphs(bytes));
    }
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Gio::init();
    g_test_add_func("/arc/names", names);
    g_test_add_func("/arc/list-and-read", listing_and_reading);
    g_test_add_func("/arc/unsafe-entries", unsafe_entries);
    g_test_add_func("/arc/listing-limit", listing_limit);
    g_test_add_func("/arc/uncompressed-limit", uncompressed_limit);
    g_test_add_func("/arc/encrypted", encrypted);
    g_test_add_func("/arc/documents", documents);
    g_test_add_func("/arc/paragraph-limits", paragraph_limits);
    g_test_add_func("/arc/random-inputs", random_inputs);
    return g_test_run();
}
