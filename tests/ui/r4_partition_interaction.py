"""Exercise partition discovery, deferred remote usage and mount navigation."""
import os
from pathlib import Path
import sys

from history_interaction import focused
from interaction import click, close, find, focus_window, key, named, run, wait
from r3_disk_interaction import size
from gi.repository import Atspi


def exercise(app, remote):
    focus_window(find(app, "FileScope", Atspi.Role.FRAME))
    click(find(app, "디스크 사용량", Atspi.Role.PUSH_BUTTON))
    click(find(app, "모든 파티션 보기"))
    table = find(app, "파티션 목록")
    root = find(table, "/", Atspi.Role.LIST_ITEM)
    info = os.statvfs("/")
    total = info.f_blocks * info.f_frsize
    used = (info.f_blocks - info.f_bfree) * info.f_frsize
    find(root, f"{size(used)} / {size(total)}")

    remote_row = find(table, str(remote))
    find(remote_row, "원격 · 읽지 않음")
    click(find(remote_row, "크기 읽기"))
    stats = os.statvfs(remote)
    total = stats.f_blocks * stats.f_frsize
    used = (stats.f_blocks - stats.f_bfree) * stats.f_frsize
    find(remote_row, f"{size(used)} / {size(total)}")
    assert not named(remote_row, "크기 읽기")

    systems = find(app, "시스템 파일 시스템 포함")
    assert not systems.get_state_set().contains(Atspi.StateType.CHECKED)
    assert systems.get_component_iface().grab_focus()
    wait("virtual toggle receives focus", lambda: focused(systems))
    key("space")
    wait("virtual file systems checked",
         lambda: systems.get_state_set().contains(Atspi.StateType.CHECKED))

    def paths():
        table.clear_cache()
        return [node.get_name() for i in range(table.get_child_count())
                if (node := table.get_child_at_index(i))]

    try:
        wait("virtual file systems include /proc", lambda: "/proc" in paths())
    except AssertionError as error:
        raise AssertionError(paths()) from error
    key("space")
    wait("virtual file systems unchecked",
         lambda: not systems.get_state_set().contains(Atspi.StateType.CHECKED))
    find(table, str(remote))
    assert "/proc" not in paths()

    root = find(table, "/")
    click(root)
    key("Return")
    find(app, "디스크: /")
    find(find(app, "현재 경로"), "/", Atspi.Role.PUSH_BUTTON)
    close(app)


if __name__ == "__main__":
    remote = Path(sys.argv[2]) / "remote"
    remote.mkdir()
    os.environ["FILESCOPE_TEST_REMOTE_PARTITION"] = str(remote)
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, remote))
    print("PASS R4 partitions, deferred remote usage, virtual toggle and Enter navigation")
