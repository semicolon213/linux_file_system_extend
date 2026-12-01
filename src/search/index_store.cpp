#include "search/index_store_internal.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <limits>

#include <fcntl.h>
#include <glib.h>
#include <glibmm/convert.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/path.hpp"
#include "search/search_internal.hpp"

namespace filescope::search {
namespace {

std::atomic<bool> fail_fts{false};

} // namespace

namespace testing {

void fail_index_fts(bool fail) noexcept { fail_fts.store(fail, std::memory_order_relaxed); }

} // namespace testing

namespace internal {
namespace {

using core::ErrorCode;

constexpr auto kSchema = R"sql(
CREATE TABLE roots(
  id INTEGER PRIMARY KEY, path BLOB NOT NULL UNIQUE, added_at_us INTEGER NOT NULL,
  last_scan_us INTEGER, limited INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE docs(
  id INTEGER PRIMARY KEY, root_id INTEGER NOT NULL REFERENCES roots(id),
  path BLOB NOT NULL UNIQUE, name_fold TEXT NOT NULL, ext TEXT NOT NULL,
  type INTEGER NOT NULL, size INTEGER NOT NULL, mtime_ns INTEGER NOT NULL, hidden INTEGER NOT NULL,
  body_state INTEGER NOT NULL
);
CREATE INDEX docs_root ON docs(root_id);
PRAGMA user_version=1;
)sql";
constexpr auto kFts = "CREATE VIRTUAL TABLE docs_fts USING fts5(body, tokenize="
                      "'trigram case_sensitive 0')";
constexpr auto kScope = "root_id=?1 AND (path=?2 OR (path>=?3 AND path<?4))";

void check(sqlite3 *db, int code) {
    if (code != SQLITE_OK) {
        throw SqlError{code & 0xff, db ? sqlite3_errmsg(db) : sqlite3_errstr(code)};
    }
}

[[noreturn]] void file_error(const char *action, const std::string &path) {
    throw core::error_from_errno(errno, action, path);
}

bool secure_file(const std::string &path) {
    struct stat info {};
    if (lstat(path.c_str(), &info) != 0) {
        if (errno == ENOENT) {
            return false;
        }
        file_error("lstat", path);
    }
    if (!S_ISREG(info.st_mode) || info.st_uid != geteuid() || info.st_nlink != 1) {
        throw core::make_error(ErrorCode::PERMISSION_DENIED, "Unsafe index database file");
    }
    if ((info.st_mode & 07777) != 0600) {
        const core::UniqueFd fd(
            ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
        if (!fd || fchmod(fd.get(), 0600) != 0) {
            file_error("chmod index database", path);
        }
    }
    return true;
}

std::int64_t sql_size(std::uint64_t size) {
    return static_cast<std::int64_t>(
        std::min<std::uint64_t>(size, std::numeric_limits<std::int64_t>::max()));
}

std::string phrase(const Glib::ustring &content) {
    std::string quoted = "\"";
    for (const char byte : content.raw()) {
        quoted += byte;
        if (byte == '"') {
            quoted += byte;
        }
    }
    return quoted + '"';
}

std::string extension_filter(const std::vector<Glib::ustring> &extensions) {
    std::string result(1, '\0');
    for (const auto &ext : extensions) {
        if (ext.raw().find('\0') == std::string::npos) {
            result += ext.casefold().raw();
            result += '\0';
        }
    }
    return result;
}

} // namespace

core::Error SqlError::error() const {
    switch (code) {
    case SQLITE_ERROR:
    case SQLITE_CONSTRAINT:
        return core::make_error(ErrorCode::FAILED, message);
    default:
        return core::make_error(ErrorCode::IO, message);
    }
}

class IndexStore::Statement {
  public:
    explicit Statement(sqlite3_stmt *stmt) : stmt_(stmt) {}
    Statement(const Statement &) = delete;
    Statement &operator=(const Statement &) = delete;
    ~Statement() {
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
    }

    void integer(int index, std::int64_t value) { verify(sqlite3_bind_int64(stmt_, index, value)); }
    void optional(int index, std::optional<std::int64_t> value) {
        if (value) {
            integer(index, *value);
        } else {
            verify(sqlite3_bind_null(stmt_, index));
        }
    }
    void blob(int index, const std::string &value) {
        verify(sqlite3_bind_blob64(stmt_, index, value.data(), value.size(), SQLITE_TRANSIENT));
    }
    void text(int index, const std::string &value) {
        verify(sqlite3_bind_text64(stmt_, index, value.data(), value.size(), SQLITE_TRANSIENT,
                                   SQLITE_UTF8));
    }
    void scope(std::int64_t root, const std::string &path, bool include_path, bool subtree = true) {
        integer(1, root);
        if (include_path) {
            blob(2, path);
        }
        if (subtree) {
            blob(3, core::path_join(path, ""));
            blob(4, path == "/" ? "0" : path + '0');
        }
    }
    bool row() {
        const auto result = sqlite3_step(stmt_);
        if (result == SQLITE_ROW) {
            return true;
        }
        if (result != SQLITE_DONE) {
            verify(result);
        }
        return false;
    }
    std::int64_t number(int column) const { return sqlite3_column_int64(stmt_, column); }
    std::optional<std::int64_t> optional_number(int column) const {
        return sqlite3_column_type(stmt_, column) == SQLITE_NULL ? std::nullopt
                                                                 : std::optional(number(column));
    }
    std::string bytes(int column) const {
        const auto *value = static_cast<const char *>(sqlite3_column_blob(stmt_, column));
        return value ? std::string(value, sqlite3_column_bytes(stmt_, column)) : std::string();
    }
    Doc doc() const {
        return {number(0), static_cast<std::uint64_t>(number(1)), number(2),
                static_cast<core::FileType>(number(3)), static_cast<Body>(number(4))};
    }

  private:
    void verify(int code) const { check(sqlite3_db_handle(stmt_), code); }
    sqlite3_stmt *stmt_;
};

IndexStore::~IndexStore() { close(); }

void IndexStore::close() noexcept {
    for (const auto &[sql, statement] : statements_) {
        sqlite3_finalize(statement);
    }
    statements_.clear();
    if (db_ != nullptr) {
        sqlite3_wal_checkpoint_v2(db_, nullptr, SQLITE_CHECKPOINT_TRUNCATE, nullptr, nullptr);
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void IndexStore::execute(const char *sql) {
    check(db_, sqlite3_exec(db_, sql, nullptr, nullptr, nullptr));
}

IndexStore::Statement IndexStore::prepare(const std::string &sql) {
    auto found = statements_.find(sql);
    if (found == statements_.end()) {
        auto &stmt = statements_[sql];
        const auto rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr);
        if (rc != SQLITE_OK) {
            statements_.erase(sql);
            check(db_, rc);
        }
        return Statement(stmt);
    }
    return Statement(found->second);
}

void IndexStore::reset_files() {
    close();
    for (const auto *suffix : {"-wal", "-shm", ""}) {
        const auto path = path_ + suffix;
        if (unlink(path.c_str()) != 0 && errno != ENOENT) {
            file_error("remove index cache", path);
        }
    }
}

void IndexStore::connect(bool create) {
    if (create) {
        const core::UniqueFd file(
            ::open(path_.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
        if (!file || fchmod(file.get(), 0600) != 0) {
            file_error("create index database", path_);
        }
    }
    check(db_, sqlite3_open_v2(path_.c_str(), &db_,
                               SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX | SQLITE_OPEN_NOFOLLOW,
                               nullptr));
    check(db_, sqlite3_busy_timeout(db_, 2000));
    try {
        execute("CREATE VIRTUAL TABLE temp.fts_probe USING fts5(body, tokenize="
                "'trigram case_sensitive 0'); DROP TABLE temp.fts_probe");
        if (fail_fts.load(std::memory_order_relaxed)) {
            throw SqlError{SQLITE_ERROR, "Injected FTS5 failure"};
        }
    } catch (const SqlError &error) {
        if (error.code == SQLITE_ERROR) {
            throw core::make_error(ErrorCode::NOT_SUPPORTED, error.message);
        }
        throw;
    }
    if (!create) {
        auto version = prepare("PRAGMA user_version");
        auto integrity = prepare("PRAGMA quick_check");
        if (!version.row() || version.number(0) != 1 || !integrity.row() ||
            integrity.bytes(0) != "ok") {
            throw SqlError{SQLITE_CORRUPT, "Invalid index version or integrity check"};
        }
    }
    execute("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=ON;"
            "PRAGMA temp_store=MEMORY");
    if (create) {
        transaction([&] {
            execute(kSchema);
            execute(kFts);
        });
    }
    execute("CREATE TEMP TABLE scan_seen(id INTEGER PRIMARY KEY)");
    auto totals =
        prepare("SELECT count(*), coalesce(sum(CASE WHEN body_state=0 THEN size END),0) FROM docs");
    if (totals.row()) {
        docs = static_cast<std::uint64_t>(totals.number(0));
        body_bytes = static_cast<std::uint64_t>(totals.number(1));
    }
}

void IndexStore::open(const std::string &data_dir) {
    if (g_mkdir_with_parents(data_dir.c_str(), 0700) != 0) {
        file_error("mkdir", data_dir);
    }
    const auto directory = open_directory(AT_FDCWD, data_dir.c_str());
    struct stat info {};
    if (!directory || fstat(directory.get(), &info) != 0) {
        file_error("open index directory", data_dir);
    }
    if (info.st_uid != geteuid()) {
        throw core::make_error(ErrorCode::PERMISSION_DENIED, "Index directory owner differs");
    }
    if ((info.st_mode & 07777) != 0700 && fchmod(directory.get(), 0700) != 0) {
        file_error("chmod", data_dir);
    }
    const bool exists = secure_file(path_);
    secure_file(path_ + "-wal");
    secure_file(path_ + "-shm");
    try {
        if (exists) {
            try {
                connect(false);
                return;
            } catch (const SqlError &error) {
                if (error.code != SQLITE_CORRUPT && error.code != SQLITE_NOTADB) {
                    throw;
                }
            }
        }
        reset_files();
        connect(true);
    } catch (const core::Error &error) {
        if (error.code == ErrorCode::NOT_SUPPORTED) {
            reset_files();
        }
        throw;
    }
}

std::vector<StoredRoot> IndexStore::roots() {
    auto query =
        prepare("SELECT id,path,last_scan_us,limited,"
                "(SELECT count(*) FROM docs WHERE root_id=roots.id) FROM roots ORDER BY path");
    std::vector<StoredRoot> result;
    while (query.row()) {
        result.push_back(
            {query.number(0),
             {query.bytes(1), RootIndexState::STALE, static_cast<std::uint64_t>(query.number(4)), 0,
              query.optional_number(2)},
             query.number(3) != 0});
    }
    return result;
}

std::int64_t IndexStore::add_root(const std::string &path) {
    auto insert = prepare("INSERT INTO roots(path,added_at_us) VALUES(?1,?2)");
    insert.blob(1, path);
    insert.integer(2, g_get_real_time());
    insert.row();
    return sqlite3_last_insert_rowid(db_);
}

void IndexStore::remove_root(std::int64_t root) {
    erase(root, "/", true);
    auto remove = prepare("DELETE FROM roots WHERE id=?1");
    remove.integer(1, root);
    remove.row();
}

void IndexStore::update_root(std::int64_t root, bool limited, std::optional<std::int64_t> scan_us) {
    auto update = prepare("UPDATE roots SET limited=?2,last_scan_us=?3 WHERE id=?1");
    update.integer(1, root);
    update.integer(2, limited);
    update.optional(3, scan_us);
    update.row();
}

bool IndexStore::body_limited(std::int64_t root) {
    auto query = prepare("SELECT 1 FROM docs WHERE root_id=?1 AND body_state=3 LIMIT 1");
    query.integer(1, root);
    return query.row();
}

std::optional<Doc> IndexStore::find(const std::string &path) {
    auto query = prepare("SELECT id,size,mtime_ns,type,body_state FROM docs WHERE path=?1");
    query.blob(1, path);
    return query.row() ? std::optional(query.doc()) : std::nullopt;
}

std::vector<std::string> IndexStore::existing_paths(std::int64_t root, const std::string &path,
                                                    const std::string &after) {
    auto query =
        prepare("SELECT path FROM docs WHERE root_id=?1 AND path>?2 AND path>=?3 AND path<?4 "
                "ORDER BY path LIMIT 500");
    query.scope(root, path, false);
    query.blob(2, after);
    std::vector<std::string> result;
    while (query.row()) {
        result.push_back(query.bytes(0));
    }
    return result;
}

std::int64_t IndexStore::put(std::int64_t root, const std::string &path, const core::Entry &entry,
                             bool hidden, Body state, const std::string &body) {
    auto insert =
        prepare("INSERT INTO docs(root_id,path,name_fold,ext,type,size,mtime_ns,hidden,body_state)"
                " VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)");
    const auto folded = Glib::filename_display_name(entry.name).casefold();
    insert.integer(1, root);
    insert.blob(2, path);
    insert.text(3, folded.raw());
    insert.text(4, extension(folded));
    insert.integer(5, static_cast<std::int64_t>(entry.type));
    insert.integer(6, sql_size(entry.size));
    insert.integer(7, entry.mtime_ns);
    insert.integer(8, hidden);
    insert.integer(9, static_cast<std::int64_t>(state));
    insert.row();
    const auto id = sqlite3_last_insert_rowid(db_);
    if (state == Body::TEXT) {
        auto fts = prepare("INSERT INTO docs_fts(rowid,body) VALUES(?1,?2)");
        fts.integer(1, id);
        fts.text(2, body);
        fts.row();
        body_bytes += entry.size;
    }
    ++docs;
    return id;
}

void IndexStore::erase_doc(const Doc &doc) {
    if (doc.body == Body::TEXT) {
        auto erase_fts = prepare("DELETE FROM docs_fts WHERE rowid=?1");
        erase_fts.integer(1, doc.id);
        erase_fts.row();
        body_bytes -= doc.size;
    }
    auto erase = prepare("DELETE FROM docs WHERE id=?1");
    erase.integer(1, doc.id);
    erase.row();
    --docs;
}

void IndexStore::erase(std::int64_t root, const std::string &path, bool subtree) {
    if (!subtree) {
        if (const auto doc = find(path)) {
            erase_doc(*doc);
        }
        return;
    }
    const auto condition = std::string(" WHERE ") + kScope;
    auto totals = prepare("SELECT count(*),coalesce(sum(CASE WHEN body_state=0 THEN size END),0) "
                          "FROM docs" +
                          condition);
    totals.scope(root, path, true);
    if (!totals.row()) {
        return;
    }
    docs -= static_cast<std::uint64_t>(totals.number(0));
    body_bytes -= static_cast<std::uint64_t>(totals.number(1));
    totals.row();
    auto fts = prepare("DELETE FROM docs_fts WHERE rowid IN (SELECT id FROM docs" + condition +
                       " AND body_state=0)");
    fts.scope(root, path, true);
    fts.row();
    auto remove = prepare("DELETE FROM docs" + condition);
    remove.scope(root, path, true);
    remove.row();
}

void IndexStore::clear_seen() { execute("DELETE FROM scan_seen"); }

void IndexStore::mark_seen(std::int64_t id) {
    auto insert = prepare("INSERT OR IGNORE INTO scan_seen VALUES(?1)");
    insert.integer(1, id);
    insert.row();
}

bool IndexStore::prune_unseen(std::int64_t root, const std::string &path, bool include_path) {
    constexpr std::size_t kBatch = 500;
    auto query = prepare(std::string("SELECT id,size,mtime_ns,type,body_state FROM docs WHERE ") +
                         kScope + " AND id NOT IN (SELECT id FROM scan_seen) LIMIT 500");
    query.scope(root, path, include_path);
    std::vector<Doc> removed;
    while (query.row()) {
        removed.push_back(query.doc());
    }
    for (const auto &doc : removed) {
        erase_doc(doc);
    }
    return removed.size() < kBatch;
}

IndexResult IndexStore::query(std::int64_t root, const IndexQuery &query, dev_t device,
                              bool hidden_scope, const std::atomic<bool> &stopping) {
    const auto source =
        query.content.empty() ? "docs" : "docs JOIN docs_fts ON docs.id=docs_fts.rowid";
    auto stmt = prepare(
        std::string("SELECT path FROM ") + source + " WHERE root_id=?1 AND path>=?3 AND path<?4" +
        (query.content.empty() ? "" : " AND docs_fts MATCH ?12") +
        " AND (?5 OR hidden=0 OR (?13 AND instr(substr(path,length(?3)),X'2F2E')=0))"
        " AND instr(name_fold,?6)>0"
        " AND (?7 IS NULL OR (ext<>'' AND instr(?7,CAST(char(0)||ext||char(0) AS BLOB))>0))"
        " AND ((?8 IS NULL AND ?9 IS NULL) OR type=0)"
        " AND (?8 IS NULL OR size>=?8) AND (?9 IS NULL OR size<=?9)"
        " AND (?10 IS NULL OR mtime_ns>=?10) AND (?11 IS NULL OR mtime_ns<?11)"
        " ORDER BY path");
    stmt.scope(root, query.root, false);
    stmt.integer(5, query.show_hidden);
    stmt.integer(13, hidden_scope);
    stmt.text(6, query.text.casefold().raw());
    if (!query.extensions.empty()) {
        stmt.blob(7, extension_filter(query.extensions));
    }
    stmt.optional(8, query.min_size ? std::optional(sql_size(*query.min_size)) : std::nullopt);
    stmt.optional(9, query.max_size ? std::optional(sql_size(*query.max_size)) : std::nullopt);
    stmt.optional(10, query.modified_after_ns);
    stmt.optional(11, query.modified_before_ns);
    if (!query.content.empty()) {
        stmt.text(12, phrase(query.content));
    }
    IndexResult result;
    if (query.min_size && *query.min_size > std::numeric_limits<std::int64_t>::max()) {
        return result;
    }
    const auto max = std::min<std::size_t>(query.max_results, 5000);
    while (!stopping.load(std::memory_order_relaxed) && stmt.row()) {
        auto path = stmt.bytes(0);
        struct stat info {};
        if (lstat(path.c_str(), &info) != 0) {
            continue;
        }
        if (result.hits.size() == max) {
            result.truncated = true;
            break;
        }
        auto entry = make_entry(path.substr(path.find_last_of('/') + 1), info, device);
        result.hits.push_back({std::move(path), std::move(entry)});
    }
    return result;
}

} // namespace internal
} // namespace filescope::search
