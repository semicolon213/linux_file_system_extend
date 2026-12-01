#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glibmm/ustring.h>
#include <sigc++/sigc++.h>

#include "core/error.hpp"
#include "core/event.hpp"
#include "core/types.hpp"

namespace filescope::search {

using SearchId = std::uint64_t;

// NOLINTNEXTLINE(performance-enum-size) -- Keep the documented enum declaration.
enum class NameMode { SUBSTRING, GLOB, REGEX };

struct Query {
    std::string root;
    Glib::ustring text;
    std::vector<Glib::ustring> extensions;
    bool recursive = true;
    bool show_hidden = false;
    std::size_t max_results = 5000;
    NameMode name_mode = NameMode::SUBSTRING;
    std::optional<std::uint64_t> min_size = std::nullopt;
    std::optional<std::uint64_t> max_size = std::nullopt;
    std::optional<std::int64_t> modified_after_ns = std::nullopt;
    std::optional<std::int64_t> modified_before_ns = std::nullopt;
    Glib::ustring content{};
    std::uint64_t content_max_file_bytes = std::uint64_t{4} * 1024 * 1024;
};

struct Hit {
    std::string path;
    core::Entry entry;
};

struct Summary {
    std::size_t hits = 0;
    std::size_t dirs_scanned = 0;
    std::vector<std::string> denied;
    bool denied_more = false;
    bool truncated = false;
    std::size_t content_skipped = 0;
};

// Main-thread API. Signals run on the default main context.
class Searcher {
  public:
    Searcher();
    ~Searcher();
    Searcher(const Searcher &) = delete;
    Searcher &operator=(const Searcher &) = delete;

    core::Result<SearchId> start(Query query);
    bool cancel(SearchId id);

    sigc::signal<void(SearchId, const std::vector<Hit> &)> &signal_hits();
    sigc::signal<void(SearchId, const core::Result<Summary> &)> &signal_done();

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

struct IndexLimits {
    std::uint64_t max_body_bytes_per_file = std::uint64_t{1} * 1024 * 1024;
    std::uint64_t max_total_body_bytes = std::uint64_t{512} * 1024 * 1024;
    std::uint32_t max_docs = 500000;
    std::uint32_t sync_delay_ms = 1000;
};

struct IndexOptions {
    std::string data_dir;
    IndexLimits limits;
};

// NOLINTNEXTLINE(performance-enum-size) -- Keep the documented enum declaration.
enum class RootIndexState { SCANNING, READY, STALE, LIMITED };

struct IndexedRoot {
    std::string path;
    RootIndexState state = RootIndexState::SCANNING;
    std::uint64_t docs = 0;
    std::uint64_t pending = 0;
    std::optional<std::int64_t> last_scan_us = std::nullopt;
};

struct IndexQuery {
    std::string root;
    Glib::ustring text;
    Glib::ustring content;
    std::vector<Glib::ustring> extensions;
    bool show_hidden = false;
    std::optional<std::uint64_t> min_size, max_size;
    std::optional<std::int64_t> modified_after_ns, modified_before_ns;
    std::size_t max_results = 5000;
};

struct IndexResult {
    std::vector<Hit> hits;
    bool truncated = false;
    bool stale = false;
    std::uint64_t pending = 0;
};

using IndexSlot = sigc::slot<void(core::Result<IndexResult>)>;
using IndexDoneSlot = sigc::slot<void(core::Result<void>)>;

// Main-thread API. Slots and signals run on the default main context.
class Index {
  public:
    static core::Result<std::unique_ptr<Index>> open(IndexOptions options);
    ~Index();
    Index(const Index &) = delete;
    Index &operator=(const Index &) = delete;
    void shutdown();
    void add_root(const std::string &path, IndexDoneSlot done);
    void remove_root(const std::string &path, IndexDoneSlot done);
    std::vector<IndexedRoot> roots() const;
    void set_watched(const std::string &watch_root, bool watched);
    void apply_events(const std::vector<core::EventPtr> &events);
    void query_async(IndexQuery query, IndexSlot done);
    sigc::signal<void(const IndexedRoot &)> &signal_root_changed();

  private:
    class Impl;
    explicit Index(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

bool is_index_excluded(const std::string &path, const std::string &data_dir);

} // namespace filescope::search
