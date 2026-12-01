"""Exercise independent scans, duplicate group safety, trash and cancellation."""
import os
from pathlib import Path
import sys

from history_interaction import focused, label, label_has
from interaction import (click, close, descendants, find, focus_window, key, named, replace_text,
                         row, run, showing, wait)
from r2_interaction import navigate
from r3_disk_interaction import selected_file
from gi.repository import Atspi


def open_duplicates(app):
    click(find(app, "디스크 사용량", Atspi.Role.PUSH_BUTTON))
    click(find(app, "중복"))
    label(app, "같은 내용의 파일을 찾습니다")


def start(app):
    click(find(app, "중복 찾기"))


def expand(app):
    label(app, "중복 묶음 1 · 낭비 12 B")
    label(app, "하드 링크 1개는 같은 파일이라 뺐습니다")
    table = find(app, "중복 파일 목록")
    assert table.get_table_iface().get_n_rows() == 1
    group = row(table, "파일 3개 · 각 6 B", 1)
    assert group
    click(group)
    key("Return")
    wait("three expanded duplicate files", lambda: table.get_table_iface().get_n_rows() == 4)
    assert all(row(table, f"{name} 고르기") for name in ("a.bin", "b.bin", "c.bin"))
    return table


def toggle(table, name):
    cell = row(table, name, 1)
    assert cell
    click(cell)
    key("space")


def exercise(app, folder, large):
    focus_window(find(app, "FileScope", Atspi.Role.FRAME))
    navigate(app, folder)
    open_duplicates(app)
    minimum = find(app, "최소 크기", Atspi.Role.TEXT)
    replace_text(minimum, "7")
    start(app)
    label(app, "중복 묶음 0")
    replace_text(minimum, "1")
    start(app)
    table = expand(app)
    click(row(table, "b.bin", 1))
    key("Return")
    selected_file(app, "b.bin")

    open_duplicates(app)
    start(app)
    table = expand(app)
    for name in ("a.bin", "b.bin", "c.bin"):
        toggle(table, name)
    label(app, "묶음마다 하나는 남겨야 합니다")
    trash = find(app, "휴지통으로…")
    assert not trash.get_state_set().contains(Atspi.StateType.SENSITIVE)
    toggle(table, "a.bin")
    label(app, "2개 고름 · 12 B")
    click(trash)
    label(app, "휴지통에서 되살릴 수 있습니다")
    cancel = find(app, "취소", Atspi.Role.PUSH_BUTTON)
    wait("safe button focused by default", lambda: focused(cancel))
    key("Escape")
    wait("confirmation dismissed", lambda: not named(app, "휴지통으로"))
    assert all((folder / name).exists() for name in ("a.bin", "b.bin", "c.bin"))
    click(trash)
    confirm = find(app, "휴지통으로", Atspi.Role.PUSH_BUTTON)
    assert confirm.get_action_iface().do_action(0)
    try:
        label(app, "중복 묶음 0 · 낭비 0 B")
    except AssertionError as error:
        raise AssertionError([node.get_name() for node in descendants(app)
                              if showing(node) and node.get_role() == Atspi.Role.LABEL]) from error
    label(app, "2개를 휴지통으로 옮겼습니다")
    assert table.get_table_iface().get_n_rows() == 0
    assert (folder / "a.bin").read_bytes() == b"same!!"
    assert not (folder / "b.bin").exists() and not (folder / "c.bin").exists()
    click(find(app, "휴지통 열기", Atspi.Role.PUSH_BUTTON))
    contents = find(app, "휴지통 항목")
    assert row(contents, "b.bin", 1) and row(contents, "c.bin", 1)

    navigate(app, large)
    open_duplicates(app)
    start(app)
    wait("duplicate stage is visible", lambda: any(
        label_has(app, stage) for stage in ("1/3 크기 모으는 중", "2/3 앞부분 비교", "3/3 전체 비교")))
    find(app, "취소 Esc", Atspi.Role.PUSH_BUTTON)
    key("Escape")
    label(app, "중복 찾기를 취소했습니다")
    start(app)
    find(app, "취소 Esc", Atspi.Role.PUSH_BUTTON)
    close(app, via_action=True)


if __name__ == "__main__":
    directory = Path(sys.argv[2])
    folder = directory / "home" / "copies"
    folder.mkdir()
    for name in ("a.bin", "b.bin", "c.bin"):
        (folder / name).write_bytes(b"same!!")
    (folder / "linked.bin").write_bytes(b"linked")
    os.link(folder / "linked.bin", folder / "hardlink.bin")
    (folder / "same-size.bin").write_bytes(b"other!")
    (folder / "empty").touch()
    large = directory / "large"
    large.mkdir()
    for index in range(100):
        with (large / f"bulk-{index}.bin").open("wb") as stream:
            stream.truncate(8 * 1024**2)
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, folder, large))
    print("PASS R4 duplicates, minimum size, group safety, trash, cancellation and shutdown")
