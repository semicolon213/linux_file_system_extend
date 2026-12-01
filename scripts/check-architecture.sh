#!/usr/bin/env bash
set -euo pipefail

failed=0

report_matches() {
    local description=$1
    local directory=$2
    local pattern=$3

    [[ -d "$directory" ]] || return 0
    if grep -RInE --include='*.cpp' --include='*.hpp' "$pattern" "$directory"; then
        echo "architecture: $description" >&2
        failed=1
    fi
}

report_matches "core may depend only on GLib" src/core \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|sigc\+\+/|job/|fs/|mon/|nav/|dash/|diff/|his/|search/|trash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "dash may depend only on core and GLib" src/dash \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|job/|fs/|mon/|nav/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "forbidden dependency in job" src/job \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|fs/|mon/|nav/|dash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "forbidden dependency in fs" src/fs \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|mon/|nav/|dash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "forbidden dependency in mon" src/mon \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|fs/|job/|nav/|dash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "forbidden dependency in nav" src/nav \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|fs/|job/|mon/|dash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "diff may depend only on core and GLib" src/diff \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|gdk-pixbuf/|job/|fs/|mon/|nav/|dash/|his/|search/|trash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "his may depend only on core, fs, GLib, and SQLite" src/his \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|job/|mon/|nav/|dash/|diff/|search/|trash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "search may depend only on core, GLib, and SQLite" src/search \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|job/|fs/|mon/|nav/|dash/|his/|diff/|trash/|disk/|pre/|dev/|automation/|arc/|ui/)'
report_matches "trash may depend only on core, job, fs, and GLib" src/trash \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|mon/|nav/|dash/|his/|diff/|search/|disk/|pre/|dev/|automation/|arc/|ui/)'

report_matches "disk may depend only on core and GLib" src/disk \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|(job|fs|mon|nav|dash|his|diff|search|trash|pre|dev|automation|arc|ui)/)'
report_matches "pre may depend only on core and GLib without sigc++ signals" src/pre \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|(gdk-pixbuf|sigc\+\+|job|fs|mon|nav|dash|his|diff|search|trash|disk|dev|automation|arc|ui)/)'
report_matches "dev may depend only on core and GLib" src/dev \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|(job|fs|mon|nav|dash|his|diff|search|trash|disk|pre|automation|arc|ui)/)'

report_matches "automation may depend only on core, job, fs, and GLib without sigc++ signals" src/automation \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|(sigc\+\+|mon|nav|dash|his|diff|search|trash|disk|pre|dev|arc|ui)/)'

report_matches "shell execution is forbidden" src \
    '(^|[^[:alnum:]_])((system|popen)[[:space:]]*\(|(g_)?spawn_command_line_)|"/bin/sh"|"sh"[[:space:]]*,[[:space:]]*"-c"'
report_matches "libgit2 includes are forbidden" src \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]git2\.h[>"]'

while IFS= read -r file; do
    [[ "$file" == src/his/* || "$file" == src/search/* ]] && continue
    echo "$file: architecture: only src/his and src/search may include sqlite3.h" >&2
    failed=1
done < <(grep -RlE --include='*.cpp' --include='*.hpp' \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]sqlite3\.h[>"]' src 2>/dev/null)

while IFS= read -r file; do
    while IFS= read -r include; do
        [[ -n "$include" ]] || continue
        if [[ "$include" == libayatana-appindicator/* && "$file" != src/ui/* ]]; then
            echo "$file: architecture: only src/ui may include libayatana-appindicator headers" >&2
            failed=1
        fi
        if [[ "$include" =~ ^([^/]+)/.*_internal\.hpp$ ]]; then
            owner=${BASH_REMATCH[1]}
            caller=${file#*/}
            caller=${caller%%/*}
            if [[ "$caller" != "$owner" ]]; then
                echo "$file: architecture: internal header belongs to $owner" >&2
                failed=1
            fi
        fi
        if [[ "$include" =~ _testing\.hpp$ && "$file" != tests/* ]]; then
            echo "$file: architecture: testing headers are tests-only" >&2
            failed=1
        fi
    done < <(sed -nE 's/^[[:space:]]*#include[[:space:]]*[<"]([^>"]+)[>"].*/\1/p' "$file")
done < <(find src tests -type f \( -name '*.cpp' -o -name '*.hpp' \) -print 2>/dev/null)

report_matches "arc may depend only on core, GLib, and libarchive" src/arc \
    '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]((gtk|gdk)(mm)?([/.]|[>"])|(gdk-pixbuf|sigc\+\+|job|fs|mon|nav|dash|his|diff|search|trash|disk|pre|dev|automation|ui)/)'

if ! find src -type f \( -name '*.cpp' -o -name '*.hpp' \) -exec awk '
    FNR == 1 { depth = 0 }
    /^[[:space:]]*#[[:space:]]*/ {
        directive = $0
        sub(/^[[:space:]]*#[[:space:]]*/, "", directive)
        gsub(/\/\*([^*]|\*+[^*/])*\*+\//, " ", directive)
        sub(/\/\/.*$/, "", directive)
        if (directive ~ /^(if|ifdef|ifndef)([[:space:]]|$)/) {
            condition = directive
            sub(/[[:space:]]+$/, "", condition)
            sub(/^if[[:space:]]+/, "", condition)
            guards[++depth] = condition
        } else if (directive ~ /^(elif|else)([[:space:]]|$)/ && depth > 0) {
            guards[depth] = ""
        } else if (directive ~ /^endif([[:space:]]|$)/ && depth > 0) {
            --depth
        } else if (directive ~ /^include[[:space:]]*[<"]/) {
            header = directive
            sub(/^include[[:space:]]*[<"]/, "", header)
            sub(/[>"].*$/, "", header)

            owner = "ui"
            if (header ~ /^archive(_entry)?\.h$/) {
                owner = "arc"
                feature = "LIBARCHIVE"
            } else if (header ~ /^gtksourceview\//) {
                feature = "GTKSOURCEVIEW"
            } else if (header ~ /^(glib\/)?poppler\.h$/) {
                feature = "POPPLER"
            } else if (header ~ /^vte\//) {
                feature = "VTE"
            } else {
                next
            }

            guard = "FILESCOPE_HAVE_" feature
            level = depth
            while (level > 0 && guards[level] != guard) --level
            if (index(FILENAME, "src/" owner "/") != 1 || level == 0) {
                printf "%s:%d: architecture: %s requires src/%s and #if %s\n", \
                       FILENAME, FNR, header, owner, guard
                failed = 1
            }
        }
    }
    END { exit failed }
' {} + >&2; then
    failed=1
fi

if ((failed)); then
    exit 1
fi
echo "architecture: PASS"
