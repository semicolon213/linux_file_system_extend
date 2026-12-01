#include "disk/disk.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <set>
#include <tuple>
#include <unistd.h>
#include <utility>

#include "core/fd.hpp"

namespace filescope::disk {
namespace {

std::string_view take(std::string_view &text, char delimiter) {
    const auto end = text.find(delimiter);
    const auto token = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    return token;
}

bool read_id(std::string_view text, std::uint32_t &id) {
    if (text.empty()) {
        return false;
    }
    const auto *end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, id);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool unescape(std::string_view text, std::string &result) {
    if (text.empty()) {
        return false;
    }
    while (!text.empty()) {
        const char ch = text.front();
        text.remove_prefix(1);
        if (ch == '\\') {
            if (text.size() < 3) {
                return false;
            }
            unsigned value = 0;
            for (const char digit : text.substr(0, 3)) {
                if (digit < '0' || digit > '7') {
                    return false;
                }
                value = value * 8 + static_cast<unsigned>(digit - '0');
            }
            if (value == 0 || value > 255) {
                return false;
            }
            result.push_back(static_cast<char>(value));
            text.remove_prefix(3);
        } else if (ch == '\0') {
            return false;
        } else {
            result.push_back(ch);
        }
    }
    return true;
}

bool read_entry(std::string_view line, MountEntry &entry) {
    std::uint32_t parent = 0;
    if (!read_id(take(line, ' '), entry.mount_id) || !read_id(take(line, ' '), parent)) {
        return false;
    }
    auto device = take(line, ' ');
    if (!read_id(take(device, ':'), entry.major) || !read_id(device, entry.minor) ||
        !unescape(take(line, ' '), entry.root) || entry.root.front() != '/' ||
        !unescape(take(line, ' '), entry.mount_point) || entry.mount_point.front() != '/') {
        return false;
    }
    auto options = take(line, ' ');
    if (options.empty()) {
        return false;
    }
    while (!options.empty()) {
        entry.read_only |= take(options, ',') == "ro";
    }
    for (auto field = take(line, ' '); !field.empty(); field = take(line, ' ')) {
        if (field == "-") {
            return unescape(take(line, ' '), entry.fs_type) &&
                   unescape(take(line, ' '), entry.source) && !line.empty() &&
                   line.find(' ') == std::string_view::npos;
        }
    }
    return false;
}

PartitionKind partition_kind(const MountEntry &entry) {
    using namespace std::literals;
    constexpr std::array remote_types{"nfs"sv, "nfs4"sv, "cifs"sv, "smb3"sv,     "smbfs"sv,
                                      "9p"sv,  "afs"sv,  "ceph"sv, "glusterfs"sv};
    if (entry.fs_type.compare(0, 5, "fuse.") == 0 ||
        std::find(remote_types.begin(), remote_types.end(), entry.fs_type) != remote_types.end()) {
        return PartitionKind::REMOTE;
    }
    return entry.source.compare(0, 5, "/dev/") == 0 ? PartitionKind::DEVICE
                                                    : PartitionKind::VIRTUAL;
}

std::vector<Partition> make_partitions(MountTable table, const PartitionOptions &options) {
    const auto user_runtime = "/run/user/" + std::to_string(getuid());
    std::set<std::tuple<std::uint32_t, std::uint32_t, std::string>> seen;
    std::vector<Partition> partitions;
    for (auto &entry : table.entries) {
        if (!seen.emplace(entry.major, entry.minor, entry.root).second) {
            continue;
        }
        const auto kind = partition_kind(entry);
        const bool user_tmpfs = entry.fs_type == "tmpfs" &&
                                (entry.mount_point == "/tmp" || entry.mount_point == "/dev/shm" ||
                                 entry.mount_point == user_runtime);
        if (kind == PartitionKind::VIRTUAL && !options.include_virtual && !user_tmpfs) {
            continue;
        }
        Partition partition{std::move(entry), kind, {}, {}};
        if (kind != PartitionKind::REMOTE || options.query_remote) {
            auto result = usage(partition.mount.mount_point);
            if (result) {
                partition.usage = result.value();
            } else {
                partition.usage_error = result.error();
            }
        }
        partitions.push_back(std::move(partition));
    }
    std::sort(partitions.begin(), partitions.end(), [](const auto &a, const auto &b) {
        return a.mount.mount_point < b.mount.mount_point;
    });
    return partitions;
}

} // namespace

MountTable parse_mountinfo(std::string_view text) {
    MountTable table;
    while (!text.empty()) {
        MountEntry entry;
        if (read_entry(take(text, '\n'), entry)) {
            table.entries.push_back(std::move(entry));
        } else {
            ++table.skipped_lines;
        }
    }
    return table;
}

core::Result<std::vector<Partition>> list_partitions(const PartitionOptions &options) {
    constexpr auto path = "/proc/self/mountinfo";
    constexpr std::size_t limit = std::size_t{4} * 1024 * 1024;
    int fd = -1;
    do {
        fd = open(path, O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    const core::UniqueFd input(fd);
    if (!input) {
        return core::error_from_errno(errno, "open", path);
    }
    std::string text;
    std::array<char, 8192> buffer{};
    for (;;) {
        const auto count = read(input.get(), buffer.data(), buffer.size());
        if (count == 0) {
            return make_partitions(parse_mountinfo(text), options);
        }
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            return core::error_from_errno(errno, "read", path);
        }
        const auto length = static_cast<std::size_t>(count);
        if (length > limit - text.size()) {
            return core::make_error(core::ErrorCode::TOO_LARGE, "mountinfo exceeds 4 MiB");
        }
        text.append(buffer.data(), length);
    }
}

namespace testing {
std::vector<Partition> partitions_from_mountinfo(std::string_view text,
                                                 const PartitionOptions &options) {
    return make_partitions(parse_mountinfo(text), options);
}
} // namespace testing

} // namespace filescope::disk
