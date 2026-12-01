#!/usr/bin/env bash
set -euo pipefail

fixture=$(mktemp -d)
trap 'rm -rf -- "$fixture"' EXIT
export GDK_BACKEND=x11 G_DEBUG=fatal-criticals NO_AT_BRIDGE=0 LC_ALL=C.UTF-8

run_suite() {
    local script=$1 app=$2 directory="$fixture/$1"
    mkdir -m 700 "$directory"
    export HOME="$directory/home" XDG_CONFIG_HOME="$directory/config" XDG_DATA_HOME="$directory/data"
    export XDG_CACHE_HOME="$directory/cache" XDG_STATE_HOME="$directory/state"
    export XDG_RUNTIME_DIR="$directory/runtime"
    mkdir -m 700 "$HOME" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME" \
        "$XDG_STATE_HOME" "$XDG_RUNTIME_DIR"
    dbus-run-session -- xvfb-run -a -s '-screen 0 1600x1050x24' \
        python3 -B "$(dirname "$0")/$script.py" "$app" "$directory"
    rm -rf -- "$directory"
}

case "${2:-}" in
    tray) run_suite tray_interaction "$1" ;;
    history) run_suite history_interaction "$1" ;;
    r2) run_suite r2_interaction "$1" ;;
    f04) run_suite r2_f04_interaction "$1" ;;
    r3-search) run_suite r3_search_interaction "$1" ;;
    r3-trash) run_suite r3_trash_interaction "$1" ;;
    r3-history) run_suite r3_history_interaction "$1" ;;
    r3-disk) run_suite r3_disk_interaction "$1" ;;
    r3-preview) run_suite r3_preview_interaction "$1" ;;
    r3-git) run_suite r3_git_interaction "$1" ;;
    r4-index) run_suite r4_index_interaction "$1" ;;
    r4-snapshot) run_suite r4_snapshot_interaction "$1" ;;
    r4-trash) run_suite r4_trash_policy_interaction "$1" ;;
    r4-partition) run_suite r4_partition_interaction "$1" ;;
    r4-duplicate) run_suite r4_duplicate_interaction "$1" ;;
    r4-organize) run_suite r4_organize_interaction "$1" ;;
    r4-preview) run_suite r4_preview_interaction "$1" ;;
    r4-terminal) run_suite r4_terminal_interaction "$1" ;;
    *)
        run_suite interaction "$1"
        run_suite history_interaction "$1"
        run_suite tray_interaction "$1"
        run_suite r2_interaction "$1"
        run_suite r2_f04_interaction "$1"
        run_suite r3_search_interaction "$1"
        run_suite r3_trash_interaction "$1"
        run_suite r3_history_interaction "$1"
        run_suite r3_disk_interaction "$1"
        run_suite r3_preview_interaction "$1"
        run_suite r3_git_interaction "$1"
        run_suite r4_index_interaction "$1"
        run_suite r4_snapshot_interaction "$1"
        run_suite r4_trash_policy_interaction "$1"
        run_suite r4_partition_interaction "$1"
        run_suite r4_duplicate_interaction "$1"
        run_suite r4_organize_interaction "$1"
        run_suite r4_preview_interaction "$1"
        run_suite r4_terminal_interaction "$1"
        ;;
esac
