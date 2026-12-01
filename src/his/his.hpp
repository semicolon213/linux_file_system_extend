#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <glibmm/ustring.h>
#include <sigc++/sigc++.h>

#include "core/error.hpp"
#include "core/event.hpp"
#include "fs/fs.hpp"

namespace filescope::his {

using VersionId = std::int64_t;

enum class Origin : std::uint8_t { BASELINE, AUTO, PRE_RESTORE };

struct Version {
    VersionId id = 0;
    std::string path;
    std::uint32_t number = 0;
    std::int64_t captured_at_us = 0;
    Origin origin = Origin::AUTO;
    std::uint64_t size = 0;
    std::int64_t mtime_ns = 0;
    std::uint32_t mode = 0;
    std::string sha256;
};

struct FileHistory {
    std::string path;
    std::vector<Version> versions;
    std::optional<std::int64_t> deleted_at_us;
    bool gap_after_latest = false;
    std::vector<std::string> previous_paths;
};

using CheckpointId = std::int64_t;

struct Checkpoint {
    CheckpointId id = 0;
    std::string root;
    std::string label;
    std::int64_t created_at_us = 0;
};

enum class TimelineKind : std::uint8_t { EVENT, VERSION, GAP, CHECKPOINT };

struct TimelineId {
    // SQLite row ids are unique within each kind.
    TimelineKind kind = TimelineKind::EVENT;
    std::int64_t row_id = 0;
};

struct TimelineEntry {
    TimelineKind kind = TimelineKind::EVENT;
    std::int64_t at_us = 0;
    std::string path;
    std::string old_path;
    std::optional<core::EventKind> event_kind;
    bool is_dir = false;
    std::optional<std::int64_t> size_delta;
    std::optional<Version> version;
    std::optional<std::int64_t> gap_ended_at_us;
    std::optional<Checkpoint> checkpoint;
    TimelineId id;
};

struct TimelineQuery {
    std::string path;
    bool subtree = false;
    bool follow_renames = true;
    std::optional<std::int64_t> since_us;
    std::optional<std::int64_t> until_us;
    std::uint32_t limit = 500;
    // Use the last entry's time and id together to continue within a timestamp.
    std::optional<TimelineId> until_id;
};

struct Timeline {
    std::vector<TimelineEntry> entries;
    bool truncated = false;
};

struct Limits {
    std::uint32_t max_versions_per_file = 20;
    std::uint64_t max_file_bytes = 8ULL * 1024 * 1024;
    std::uint64_t max_store_bytes = 512ULL * 1024 * 1024;
    std::uint64_t baseline_max_file_bytes = 1ULL * 1024 * 1024;
    std::uint32_t baseline_max_files = 20000;
    std::uint64_t baseline_max_bytes = 128ULL * 1024 * 1024;
    std::uint32_t capture_delay_ms = 300;
    std::uint64_t max_event_rows = 200000;
    std::uint32_t event_retention_days = 30;
    std::uint32_t max_pending_events = 50000;
    std::uint32_t snapshot_max_files = 20000;
    std::uint64_t snapshot_max_bytes = 256ULL * 1024U * 1024U;
    std::uint32_t snapshots_per_root = 20;
};

using DirSnapshotId = std::int64_t;

struct DirSnapshot {
    DirSnapshotId id = 0;
    std::string root;
    std::string label;
    std::int64_t created_at_us = 0;
    std::uint32_t files = 0;
    std::uint32_t dirs = 0;
    std::uint32_t not_stored = 0;
    std::uint64_t total_bytes = 0;
};

// NOLINTNEXTLINE(performance-enum-size): keep the underlying type in the public contract.
enum class DirRestoreAction { RESTORE, CREATE_DIR, TRASH_EXTRA, UNRESTORABLE };

struct DirRestoreItem {
    std::string path;
    DirRestoreAction action = DirRestoreAction::RESTORE;
    core::FileType type = core::FileType::REGULAR;
    std::uint64_t size = 0;
    std::string reason;
};

struct DirRestorePlan {
    DirSnapshotId snapshot = 0;
    std::vector<DirRestoreItem> items;
    std::uint32_t unchanged = 0;
    bool truncated = false;
    std::uint32_t restore_count = 0, create_dir_count = 0, trash_count = 0, unrestorable_count = 0;
};

struct DirRestoreResult {
    std::uint32_t restored = 0, created_dirs = 0, trashed = 0;
    std::vector<std::pair<std::string, core::Error>> failed;
    bool failed_more = false;
    bool interrupted = false;
};

struct Options {
    std::string data_dir;
    Limits limits;
};

enum class State : std::uint8_t { READY, DEGRADED, DISABLED };

using HistorySlot = sigc::slot<void(core::Result<FileHistory>)>;
using DeletedSlot = sigc::slot<void(core::Result<std::vector<FileHistory>>)>;
using ContentSlot = sigc::slot<void(core::Result<std::string>)>;
using RestoreSlot = sigc::slot<void(core::Result<fs::FileStamp>)>;
using TimelineSlot = sigc::slot<void(core::Result<Timeline>)>;
using CheckpointSlot = sigc::slot<void(core::Result<Checkpoint>)>;
using CheckpointListSlot = sigc::slot<void(core::Result<std::vector<Checkpoint>>)>;
using DoneSlot = sigc::slot<void(core::Result<void>)>;
using DirSnapshotSlot = sigc::slot<void(core::Result<DirSnapshot>)>;
using DirSnapshotListSlot = sigc::slot<void(core::Result<std::vector<DirSnapshot>>)>;
using DirRestorePlanSlot = sigc::slot<void(core::Result<DirRestorePlan>)>;
using DirRestoreSlot = sigc::slot<void(core::Result<DirRestoreResult>)>;

class History {
    class Impl;

  public:
    explicit History(std::unique_ptr<Impl> impl);
    static core::Result<std::unique_ptr<History>> open(Options options);
    ~History();
    History(const History &) = delete;
    History &operator=(const History &) = delete;

    void shutdown();
    State state() const;
    void record_events(const std::vector<core::EventPtr> &events);
    void scan_root(const std::string &root, bool recursive);
    void note_pause(bool paused);
    void load_history_async(const std::string &path, HistorySlot done);
    void list_deleted_async(const std::string &dir, DeletedSlot done);
    void read_content_async(VersionId id, ContentSlot done);
    void restore_async(VersionId id, fs::Confirmation confirmation, RestoreSlot done);
    void recover_async(VersionId id, RestoreSlot done);
    void load_timeline_async(TimelineQuery query, TimelineSlot done);
    void create_checkpoint_async(const std::string &root, const Glib::ustring &label,
                                 CheckpointSlot done);
    void list_checkpoints_async(const std::string &root, CheckpointListSlot done);
    void delete_checkpoint_async(CheckpointId id, DoneSlot done);
    void restore_to_async(VersionId id, const std::string &target, fs::Confirmation confirmation,
                          RestoreSlot done);
    void create_dir_snapshot_async(const std::string &root, const Glib::ustring &label,
                                   DirSnapshotSlot done);
    void list_dir_snapshots_async(const std::string &root, DirSnapshotListSlot done);
    void delete_dir_snapshot_async(DirSnapshotId id, DoneSlot done);
    void plan_dir_restore_async(DirSnapshotId id, bool trash_extra, DirRestorePlanSlot done);
    void restore_dir_async(DirSnapshotId id, bool trash_extra, fs::Confirmation confirmation,
                           DirRestoreSlot done);

    sigc::signal<void(const Version &)> &signal_version_added();
    sigc::signal<void(State, const std::optional<core::Error> &)> &signal_state();

  private:
    std::unique_ptr<Impl> impl_;
    friend struct TestAccess;
};

bool is_excluded(const std::string &path, const std::string &data_dir);

} // namespace filescope::his
