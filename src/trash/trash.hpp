#pragma once

#include "core/types.hpp"
#include "fs/fs.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <glibmm/ustring.h>

namespace filescope::trash {

struct Item {
    std::string id;
    std::string original_path;
    std::optional<std::int64_t> deleted_at_us;
    core::FileType type = core::FileType::OTHER;
    std::uint64_t size = 0;
    bool info_missing = false;
    bool is_protected = false;
};

struct Policy {
    bool auto_cleanup = false;
    std::uint32_t max_age_days = 30;
    bool size_limit = false;
    std::uint64_t max_total_bytes = 5ULL * 1024 * 1024 * 1024;
};

struct ProtectedKey {
    std::string id;
    std::string deletion_date;
};

struct Settings {
    Policy policy;
    std::vector<ProtectedKey> protected_items;
};

struct LoadedSettings {
    Settings settings;
    std::optional<core::Error> warning;
};

struct SizedItem {
    Item item;
    std::uint64_t tree_bytes = 0;
};

struct RestoreRequest {
    std::string id;
    std::optional<std::string> target_dir;
};

struct ItemFilter {
    Glib::ustring text;
    std::optional<std::int64_t> deleted_after_us;
    std::optional<std::int64_t> deleted_before_us;
};

using ListSlot = sigc::slot<void(core::Result<std::vector<Item>>)>;

std::string trash_dir();
std::string settings_path();
LoadedSettings load_settings();
core::Result<void> save_settings(const Settings &settings);
core::Result<void> set_protected(const std::string &id, bool is_protected);
std::vector<std::string> plan_cleanup(const std::vector<SizedItem> &items, const Policy &policy,
                                      std::int64_t now_us);
// [main] Delivers the listing once on the caller's main context.
void list_async(const Glib::RefPtr<Gio::Cancellable> &cancellable, ListSlot done);
// [main] Submits a no-overwrite restore for each id.
core::Result<job::JobId> restore(job::JobQueue &queue, const std::vector<std::string> &ids);
// [any] Returns the ids whose restore paths are occupied.
core::Result<std::vector<std::string>> find_conflicts(const std::vector<RestoreRequest> &requests);
// [main] Submits restores after validating explicit destination directories.
core::Result<job::JobId> restore_to(job::JobQueue &queue,
                                    const std::vector<RestoreRequest> &requests,
                                    fs::ConflictPolicy policy, fs::Confirmation confirmation);
// [any] Matches the display path and deletion time in input order.
std::vector<Item> filter_items(const std::vector<Item> &items, const ItemFilter &filter);
// [main] Submits permanent deletion for the confirmed selection.
core::Result<job::JobId> delete_items(job::JobQueue &queue, const std::vector<std::string> &ids,
                                      fs::Confirmation confirmation);
// [main] Enumerates the trash when the confirmed job runs.
core::Result<job::JobId> empty(job::JobQueue &queue, fs::Confirmation confirmation);
// [main] Sizes and deletes eligible items on the job worker after confirmation.
core::Result<job::JobId> cleanup(job::JobQueue &queue, const Policy &policy,
                                 fs::Confirmation confirmation);

} // namespace filescope::trash
