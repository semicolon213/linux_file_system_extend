#pragma once

#include <functional>

#include "his/his.hpp"

namespace filescope::his {

namespace testing {
enum class FaultPoint : std::uint8_t;
}

namespace internal {

inline constexpr std::uint64_t max_content_bytes = 8ULL * 1024 * 1024;

struct Backlog {
    std::int64_t first;
    std::int64_t last;
};

struct Capture {
    std::optional<Version> version;
    std::optional<fs::FileStamp> stamp;
    bool changed = false;
};

struct CaptureSource {
    int parent_fd;
    const char *name;
    std::uint64_t bytes_left;
};

bool excluded_tree(const std::string &path, const std::string &data_dir);
bool valid_history_label(const std::string &label);

// Called between entries and every 256 entries for queued events and reads.
using SnapshotStep = std::function<bool(bool service_queue)>;

class Store {
  public:
    explicit Store(Options options);
    ~Store();

    core::Result<bool> open();
    core::Status recover(const std::function<void()> &between_steps);
    core::Status record(const std::vector<core::EventPtr> &events,
                        const std::vector<Backlog> &drops);
    core::Result<Capture> capture(const std::string &path, Origin origin,
                                  const std::function<void()> &after_copy = {},
                                  bool defer_retry = false,
                                  std::optional<CaptureSource> source = std::nullopt);
    core::Status start_scan();
    core::Status note_incomplete_scan(const std::string &root, std::int64_t started_at_us);
    core::Status note_pause(bool paused, std::int64_t at);
    core::Result<fs::FileStamp> restore(VersionId id, fs::Confirmation confirmation,
                                        const std::function<void(Version)> &added,
                                        const std::optional<std::string> &target);
    core::Result<fs::FileStamp> recover_file(VersionId id);
    core::Result<FileHistory> load(const std::string &path);
    core::Result<std::vector<FileHistory>> deleted(const std::string &dir);
    core::Result<std::string> content(VersionId id);
    core::Result<Timeline> timeline(const TimelineQuery &query);
    core::Result<Checkpoint> create_checkpoint(const std::string &root, const std::string &label);
    core::Result<std::vector<Checkpoint>> checkpoints(const std::string &root);
    core::Status delete_checkpoint(CheckpointId id);
    core::Result<DirSnapshot> create_snapshot(const std::string &root, const std::string &label,
                                              const SnapshotStep &step);
    core::Result<std::vector<DirSnapshot>> snapshots(const std::string &root);
    core::Status delete_snapshot(DirSnapshotId id);
    core::Result<DirRestorePlan> plan_restore(DirSnapshotId id, bool trash_extra,
                                              const SnapshotStep &step);
    core::Result<DirRestoreResult> restore_snapshot(DirSnapshotId id, bool trash_extra,
                                                    const SnapshotStep &step,
                                                    const std::function<void(Version)> &added);
    core::Status close();
    void set_fault(testing::FaultPoint point);

    bool corrupt() const;
    bool over_limit() const;

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace internal
} // namespace filescope::his
