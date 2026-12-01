"""Drive rename history, folder pagination, checkpoints and binary comparison."""
from contextlib import closing
import os
from pathlib import Path
import sqlite3
import sys

from history_interaction import diff_text, label, select_file
from interaction import click, close, find, key, named, replace_text, row, run, wait
from r2_interaction import navigate
from gi.repository import Atspi


def exercise(app, home):
    note = home / "notes.md"
    select_file(app, note.name)
    label(app, "새 파일 · 이전 버전 없음")
    note.write_text("updated notes\n")
    label(app, "v1 → v2")
    renamed = note.rename(home / "doc.md")
    select_file(app, renamed.name)
    click(find(app, "전체 이력"))
    label(app, "이전 이름: notes.md")
    timeline = find(app, "전체 이력 버전 목록")
    assert row(timeline, "→ 이름 변경", 1)
    click(find(app, "버전만"))
    wait("versions-only timeline hides events", lambda: not row(timeline, "→ 이름 변경", 1))
    click(row(timeline, "v1", 1))
    key("Return")
    wait("old path's baseline compared", lambda: "original notes" in diff_text(app))
    click(find(app, "v1으로 되돌리기"))
    label(app, "notes.md 시절 v1 내용으로 지금 doc.md를 되돌립니다")
    click(find(app, "되돌리기 확정"))
    wait("original version written to the current name",
         lambda: renamed.read_text() == "original notes\n")
    assert not note.exists()

    # Folder history freezes its contents when opened. The scan follows readdir order.
    database = Path(os.environ["XDG_DATA_HOME"]) / "filescope/history.db"
    with closing(sqlite3.connect(f"{database.as_uri()}?mode=ro", uri=True)) as history:
        wait("folder baseline has all 501 files", lambda: history.execute(
            "SELECT count(*) FROM versions WHERE CAST(path AS TEXT) GLOB ? AND number = 1",
            (str(home / "project" / "entry-*.txt"),)).fetchone()[0] == 501, timeout=30)
    select_file(app, "project")
    click(find(app, "폴더 이력"))
    folder = find(app, "폴더 이력 타임라인")
    wait("first folder history page has 500 rows",
         lambda: folder.get_table_iface().get_n_rows() == 500)
    more = find(app, "이전 기록 더 보기")
    assert folder.get_table_iface().get_n_rows() == 500
    click(more)
    wait("next page appended", lambda: folder.get_table_iface().get_n_rows() > 500)
    dates = [folder.get_table_iface().get_accessible_at(i, 0).get_name()
             for i in range(folder.get_table_iface().get_n_rows())]
    assert dates == sorted(dates, reverse=True)

    click(find(app, "체크포인트 만들기"))
    memo = find(app, "체크포인트 메모")
    create = find(app, "만들기")
    assert not create.get_state_set().contains(Atspi.StateType.SENSITIVE)
    replace_text(memo, "가" * 67)
    label(app, "201 / 200 바이트")
    assert not create.get_state_set().contains(Atspi.StateType.SENSITIVE)
    replace_text(memo, "발표 전")
    click(create)
    label(app, "체크포인트를 만들었습니다: 발표 전")
    find(app, "체크포인트 목록")
    changed = home / "project" / "entry-000.txt"
    changed.write_text("after checkpoint\n")
    (home / "project" / "new.txt").write_text("created after checkpoint\n")
    navigate(app, changed.parent)
    select_file(app, changed.name)
    label(app, "v1 → v2")
    key("Up", "Alt_L")
    select_file(app, "project")
    click(find(app, "폴더 이력"))
    click(find(app, "체크포인트"))
    checkpoints = find(app, "체크포인트 목록")
    checkpoint = find(checkpoints, "발표 전")
    assert checkpoint.get_component_iface().grab_focus()
    key("Return")
    label(app, "이후 바뀐 파일")
    files = find(app, "체크포인트 이후 바뀐 파일")
    click(row(files, "project/entry-000.txt"))
    key("Return")
    label(app, "체크포인트 시점 v1 ↔ 현재 v2")
    wait("checkpoint version compared with current", lambda: "after checkpoint" in diff_text(app))
    click(find(app, "← 체크포인트 이후 바뀐 파일"))
    files = find(app, "체크포인트 이후 바뀐 파일")
    click(row(files, "project/new.txt"))
    key("Return")
    label(app, "체크포인트 시점 버전 없음")
    click(find(app, "← 체크포인트 이후 바뀐 파일"))
    click(find(app, "← 체크포인트 목록"))
    remove = find(app, "체크포인트 삭제: 발표 전")
    assert remove.get_action_iface().do_action(0)
    label(app, "체크포인트가 없습니다")

    binary = home / "bytes.bin"
    select_file(app, binary.name)
    label(app, "바이너리 변경")
    updated = bytearray(binary.read_bytes())
    updated[10], updated[590] = 1, 2
    updated.extend(bytes(50))
    binary.write_bytes(updated)
    label(app, "바뀐 바이트 2 · 구간 2 · 첫 차이 0x0000000a")
    ranges = find(app, "바뀐 구간 목록")
    before = find(app, "이전 버전 HEX")
    after = find(app, "현재 버전 HEX")
    assert Atspi.Text.get_text(before, 0, -1).startswith("00000000:")
    assert Atspi.Text.get_text(after, 0, -1) != Atspi.Text.get_text(before, 0, -1)
    click(row(ranges, "1"))
    key("Down")
    wait("second range moves both HEX windows", lambda:
         all(Atspi.Text.get_text(view, 0, -1).startswith("0000023e:") for view in (before, after)))
    wait("a range beyond the old file is labelled", lambda:
         Atspi.Text.get_text(before, 0, -1).endswith("(파일 끝)"))
    assert "(파일 끝)" not in Atspi.Text.get_text(after, 0, -1)

    binary.write_bytes(updated + b"\x00")
    label(app, "바뀐 바이트 0 · 구간 0 · 첫 차이 0x0000028a")
    before = find(app, "이전 버전 HEX")
    assert Atspi.Text.get_text(before, 0, -1).endswith("(파일 끝)")
    print("PASS R3 rename and restore, folder paging, checkpoints and interactive binary HEX")
    close(app)


def main():
    home = Path(sys.argv[2]) / "home"
    (home / "notes.md").write_text("original notes\n")
    (home / "bytes.bin").write_bytes(bytes(600))
    project = home / "project"
    project.mkdir()
    for i in range(501):
        (project / f"entry-{i:03}.txt").write_text(f"before checkpoint {i}\n")
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, home))


if __name__ == "__main__":
    main()
