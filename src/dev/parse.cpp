#include "dev.hpp"

#include <algorithm>
#include <charconv>

namespace filescope::dev {
namespace {

core::Error invalid_record(std::size_t offset) {
    return core::make_error(core::ErrorCode::FAILED,
                            "invalid git record at byte " + std::to_string(offset));
}

std::string_view take_field(std::string_view &record, char separator) {
    const auto end = record.find(separator);
    if (end == std::string_view::npos) {
        return {};
    }
    const auto field = record.substr(0, end);
    record.remove_prefix(end + 1);
    return field;
}

template <typename T> bool parse_integer(std::string_view value, T &number) {
    if (value.empty()) {
        return false;
    }
    const auto *end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, number);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool parse_branch(std::string_view record, Branch &branch) {
    const auto end = record.find(' ');
    const auto key = record.substr(0, end);
    record.remove_prefix(end == std::string_view::npos ? record.size() : end + 1);
    if (key == "branch.oid") {
        branch.oid = record == "(initial)" ? std::string_view{} : record;
    } else if (key == "branch.head") {
        branch.detached = record == "(detached)";
        branch.head = branch.detached ? std::string_view{} : record;
    } else if (key == "branch.upstream") {
        branch.upstream = record;
    } else if (key == "branch.ab") {
        const auto ahead = take_field(record, ' ');
        std::int32_t added = 0;
        std::int32_t removed = 0;
        if (ahead.size() < 2 || record.size() < 2 || ahead.front() != '+' ||
            record.front() != '-' || !parse_integer(ahead.substr(1), added) ||
            !parse_integer(record.substr(1), removed) || ahead[1] == '-' || record[1] == '-') {
            return false;
        }
        branch.ahead = added;
        branch.behind = removed;
    }
    return !record.empty() ||
           (key != "branch.oid" && key != "branch.head" && key != "branch.upstream");
}

std::optional<Change> parse_change(char code) {
    switch (code) {
    case '.':
        return Change::UNMODIFIED;
    case 'M':
        return Change::MODIFIED;
    case 'T':
        return Change::TYPE_CHANGED;
    case 'A':
        return Change::ADDED;
    case 'D':
        return Change::DELETED;
    case 'R':
        return Change::RENAMED;
    case 'C':
        return Change::COPIED;
    case 'U':
        return Change::UPDATED_UNMERGED;
    default:
        return std::nullopt;
    }
}

bool parse_tracked(char kind, std::string_view &record, StatusEntry &entry) {
    const auto xy = take_field(record, ' ');
    if (xy.size() != 2) {
        return false;
    }
    const auto index = parse_change(xy[0]);
    const auto worktree = parse_change(xy[1]);
    if (!index || !worktree) {
        return false;
    }
    entry.index = *index;
    entry.worktree = *worktree;
    entry.unmerged = kind == 'u';

    const int field_count = kind == 'u' ? 8 : (kind == '2' ? 7 : 6);
    for (int i = 0; i < field_count; ++i) {
        if (take_field(record, ' ').empty()) {
            return false;
        }
    }
    return true;
}

bool valid_hash(std::string_view hash) {
    return (hash.size() == 40 || hash.size() == 64) &&
           std::all_of(hash.begin(), hash.end(),
                       [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

} // namespace

core::Result<Status> parse_status_v2(std::string_view output) {
    Status status;
    const auto total = output.size();
    while (!output.empty()) {
        const auto offset = total - output.size();
        auto record = take_field(output, '\0');
        if (record.size() < 2 || record[1] != ' ') {
            return invalid_record(offset);
        }

        const auto kind = record.front();
        record.remove_prefix(2);
        if (kind == '#') {
            if (!parse_branch(record, status.branch)) {
                return invalid_record(offset);
            }
            continue;
        }

        StatusEntry entry;
        switch (kind) {
        case '?':
            entry.untracked = true;
            break;
        case '!':
            entry.ignored = true;
            break;
        case '1':
        case '2':
        case 'u':
            if (!parse_tracked(kind, record, entry)) {
                return invalid_record(offset);
            }
            break;
        default:
            return invalid_record(offset);
        }

        if (record.empty()) {
            return invalid_record(offset);
        }
        entry.path = record;
        if (kind == '2') {
            const auto original_offset = total - output.size();
            const auto original = take_field(output, '\0');
            if (original.empty()) {
                return invalid_record(original_offset);
            }
            entry.orig_path = original;
        }
        status.entries.push_back(std::move(entry));
    }

    if (status.branch.upstream.empty()) {
        status.branch.ahead.reset();
        status.branch.behind.reset();
    }
    return status;
}

core::Result<std::vector<Commit>> parse_log(std::string_view output) {
    std::vector<Commit> commits;
    const auto total = output.size();
    while (!output.empty()) {
        const auto offset = total - output.size();
        if (output.front() == '\n') {
            output.remove_prefix(1);
            if (output.empty()) {
                break;
            }
        }
        auto record = take_field(output, '\x1e');
        const auto hash = take_field(record, '\x1f');
        const auto author = take_field(record, '\x1f');
        const auto time = take_field(record, '\x1f');

        Commit commit;
        if (!valid_hash(hash) || !parse_integer(time, commit.time_s)) {
            return invalid_record(offset);
        }
        commit.hash = hash;
        commit.author = author;
        commit.subject = record;
        commits.push_back(std::move(commit));
    }
    return commits;
}

} // namespace filescope::dev
