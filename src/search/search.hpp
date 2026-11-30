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

} // namespace filescope::search
