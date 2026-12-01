#pragma once

#include <atomic>
#include <chrono>
#include <map>
#include <sys/types.h>
#include <thread>

#include <sqlite3.h>

#include "search/search.hpp"

namespace filescope::search::internal {

struct SqlError {
    int code;
    std::string message;
    core::Error error() const;
};

enum class Body : std::uint8_t { TEXT, NOT_TEXT, TOO_BIG, LIMITED, UNREADABLE, NOT_FILE };

struct Doc {
    std::int64_t id;
    std::uint64_t size;
    std::int64_t mtime;
    core::FileType type;
    Body body;
};

struct StoredRoot {
    std::int64_t id;
    IndexedRoot info;
    bool limited;
};

class IndexStore {
  public:
    explicit IndexStore(std::string data_dir) : path_(std::move(data_dir) + "/index.db") {}
    ~IndexStore();
    IndexStore(const IndexStore &) = delete;
    IndexStore &operator=(const IndexStore &) = delete;

    void open(const std::string &data_dir);
    void close() noexcept;
    template <typename Work> void transaction(Work work);
    std::vector<StoredRoot> roots();
    std::int64_t add_root(const std::string &path);
    void remove_root(std::int64_t root);
    void update_root(std::int64_t root, bool limited, std::optional<std::int64_t> scan_us);
    bool body_limited(std::int64_t root);

    std::optional<Doc> find(const std::string &path);
    std::vector<std::string> existing_paths(std::int64_t root, const std::string &path,
                                            const std::string &after);
    std::int64_t put(std::int64_t root, const std::string &path, const core::Entry &entry,
                     bool hidden, Body state, const std::string &body);
    void erase(std::int64_t root, const std::string &path, bool subtree);
    void erase_doc(const Doc &doc);
    void clear_seen();
    void mark_seen(std::int64_t id);
    bool prune_unseen(std::int64_t root, const std::string &path, bool include_path);
    IndexResult query(std::int64_t root, const IndexQuery &query, dev_t device, bool hidden_scope,
                      const std::atomic<bool> &stopping);

    std::uint64_t docs = 0;
    std::uint64_t body_bytes = 0;

  private:
    class Statement;
    Statement prepare(const std::string &sql);
    void connect(bool create);
    void reset_files();
    void execute(const char *sql);
    sqlite3 *db_ = nullptr;
    std::string path_;
    std::map<std::string, sqlite3_stmt *> statements_;
};

template <typename Work> void IndexStore::transaction(Work work) {
    const auto old_docs = docs;
    const auto old_bytes = body_bytes;
    for (const auto delay : {0, 100, 200, 400}) {
        if (delay != 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        }
        try {
            execute("BEGIN IMMEDIATE");
            work();
            execute("COMMIT");
            return;
        } catch (const SqlError &error) {
            if (sqlite3_get_autocommit(db_) == 0) {
                execute("ROLLBACK");
            }
            docs = old_docs;
            body_bytes = old_bytes;
            if ((error.code != SQLITE_BUSY && error.code != SQLITE_LOCKED) || delay == 400) {
                throw;
            }
        } catch (...) {
            execute("ROLLBACK");
            docs = old_docs;
            body_bytes = old_bytes;
            throw;
        }
    }
}

} // namespace filescope::search::internal
