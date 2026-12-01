#include "disk/disk_testing.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <unistd.h>

#include <glibmm.h>

namespace {

namespace disk = filescope::disk;

std::string golden() {
    std::ifstream file(DISK_GOLDEN_DIR "/mountinfo_mixed.txt", std::ios::binary);
    g_assert_true(file.is_open());
    return {std::istreambuf_iterator<char>(file), {}};
}

void test_mountinfo() {
    const std::vector<disk::MountEntry> expected = {
        {27, "/", "/", "ext4", "/dev/sda2", false, 8, 2},
        {29, "/mnt/team files", "/team files", "ext4", "/dev/sda2", true, 8, 2},
        {30, "/mnt/bind", "/team files", "ext4", "/dev/sda2", false, 8, 2},
        {31, "/r4t04/ssh", "/", "fuse.sshfs", "user@host:/team files", false, 0, 31},
        {32, "/r4t04/nfs", "/", "nfs4", "host:/share", false, 0, 32},
        {33, "/r4t04/ntfs", "/", "fuseblk", "/dev/sda9", false, 8, 9},
        {34, "/tmp", "/", "tmpfs", "tmpfs", false, 0, 34},
        {35, "/dev/shm", "/", "tmpfs", "tmpfs", false, 0, 35},
        {36, "/r4t04/other-tmp", "/", "tmpfs", "tmpfs", true, 0, 36},
        {37, "/proc", "/", "proc", "proc", false, 0, 37},
        {38, "/sys", "/", "sysfs", "sysfs", false, 0, 38},
        {39, "/r4t04/esc\\apes\nline", "/a\tb", "fuse.example name", "host:/a\tb", false, 0, 39},
    };
    const auto table = disk::parse_mountinfo(golden());
    g_assert_cmpuint(table.skipped_lines, ==, 7);
    g_assert_cmpuint(table.entries.size(), ==, expected.size());
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &entry = table.entries[index];
        const auto &want = expected[index];
        g_assert_cmpuint(entry.mount_id, ==, want.mount_id);
        g_assert_cmpstr(entry.mount_point.c_str(), ==, want.mount_point.c_str());
        g_assert_cmpstr(entry.root.c_str(), ==, want.root.c_str());
        g_assert_cmpstr(entry.fs_type.c_str(), ==, want.fs_type.c_str());
        g_assert_cmpstr(entry.source.c_str(), ==, want.source.c_str());
        g_assert_cmpint(entry.read_only, ==, want.read_only);
        g_assert_cmpuint(entry.major, ==, want.major);
        g_assert_cmpuint(entry.minor, ==, want.minor);
    }
}

const disk::Partition *find(const std::vector<disk::Partition> &partitions, std::string_view path) {
    const auto found = std::find_if(partitions.begin(), partitions.end(),
                                    [path](const auto &p) { return p.mount.mount_point == path; });
    return found == partitions.end() ? nullptr : &*found;
}

void test_partition_options() {
    const auto runtime = "/run/user/" + std::to_string(getuid());
    const auto fixture = golden() + "50 27 0:50 / " + runtime + " rw - tmpfs tmpfs rw\n";
    const auto parts = disk::testing::partitions_from_mountinfo(fixture);
    g_assert_true(std::is_sorted(parts.begin(), parts.end(), [](const auto &a, const auto &b) {
        return a.mount.mount_point < b.mount.mount_point;
    }));
    g_assert_nonnull(find(parts, "/mnt/team files"));
    g_assert_null(find(parts, "/mnt/bind"));
    g_assert_null(find(parts, "/proc"));
    g_assert_null(find(parts, "/sys"));
    g_assert_null(find(parts, "/r4t04/other-tmp"));
    for (const auto *path : {"/tmp", "/dev/shm", runtime.c_str()}) {
        const auto *part = find(parts, path);
        g_assert_nonnull(part);
        g_assert_true(part->kind == disk::PartitionKind::VIRTUAL);
    }
    const auto *ntfs = find(parts, "/r4t04/ntfs");
    g_assert_nonnull(ntfs);
    g_assert_true(ntfs->kind == disk::PartitionKind::DEVICE);
    g_assert_true(ntfs->usage.has_value() || ntfs->usage_error.has_value());
    const auto all = disk::testing::partitions_from_mountinfo(fixture, {true, true});
    g_assert_nonnull(find(all, "/proc"));
    g_assert_nonnull(find(all, "/sys"));
    g_assert_nonnull(find(all, "/r4t04/other-tmp"));
    for (const auto *path : {"/r4t04/ssh", "/r4t04/nfs"}) {
        const auto *part = find(parts, path);
        g_assert_nonnull(part);
        g_assert_true(part->kind == disk::PartitionKind::REMOTE);
        g_assert_false(part->usage.has_value());
        g_assert_false(part->usage_error.has_value());
        const auto *queried = find(all, path);
        g_assert_nonnull(queried);
        g_assert_true(queried->usage.has_value() || queried->usage_error.has_value());
    }
}

void test_live_partitions() {
    const auto parts = disk::list_partitions();
    g_assert_true(parts.ok());
    const auto *root = find(parts.value(), "/");
    g_assert_nonnull(root);
    if (!root->usage) {
        g_assert_not_reached();
    }
    g_assert_false(root->usage_error.has_value());
    const auto actual = disk::usage("/");
    g_assert_true(actual.ok());
    // Free space and inodes can change between the two live queries.
    g_assert_cmpuint(root->usage->total_bytes, ==, actual.value().total_bytes);
    g_assert_cmpuint(root->usage->total_inodes, ==, actual.value().total_inodes);
    g_assert_cmpint(root->usage->read_only, ==, actual.value().read_only);
    g_assert_cmpuint(root->usage->available_bytes, <=, root->usage->free_bytes);
    g_assert_null(find(parts.value(), "/proc"));
    g_assert_null(find(parts.value(), "/sys"));
}

} // namespace

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, nullptr);
    Glib::init();
    g_test_add_func("/disk/mountinfo/golden", test_mountinfo);
    g_test_add_func("/disk/mountinfo/options", test_partition_options);
    g_test_add_func("/disk/mountinfo/live", test_live_partitions);
    return g_test_run();
}
