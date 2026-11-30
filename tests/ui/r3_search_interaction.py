"""Drive the R3 search controls through GTK's accessible interface."""
import os
from pathlib import Path
import sys
import time

from history_interaction import focused, label
from interaction import click, close, find, key, named, replace_text, row, run, wait
from r2_interaction import navigate
from gi.repository import Atspi


def exercise(app, root):
    navigate(app, root)
    key("f", "Control_L", "Shift_L")
    search = find(app, "이 폴더에서 검색")
    wait("condition shortcut focuses search", lambda: focused(search))
    label(app, "이름을 입력해야 찾습니다")
    content = find(app, "내용 포함 문자열")
    replace_text(content, "todo")
    assert named(app, "파일 목록") and not named(app, "검색 결과")

    assert search.get_component_iface().grab_focus()
    for letter in "note":
        key(letter)
        time.sleep(0.04)
        assert not named(app, "검색 결과")
    assert Atspi.Text.get_text(search, 0, -1) == "note"
    label(app, "2개 찾음")
    label(app, "내용 건너뜀 1")
    results = find(app, "검색 결과")
    assert row(results, "notes.md")
    assert row(results, "notes.txt")

    click(find(app, "이름 방식: glob"))
    replace_text(search, "*.md")
    replace_text(find(app, "최소 크기"), "8")
    replace_text(find(app, "최대 크기"), "100")
    replace_text(find(app, "수정 날짜 시작"), "2025-01-01")
    replace_text(find(app, "수정 날짜 끝"), "2025-01-31")
    label(app, "1개 찾음")
    assert results.get_table_iface().get_n_rows() == 1
    assert row(results, "notes.md")

    click(find(app, "이름 방식: 정규식"))
    replace_text(search, "[")
    label(app, "조건을 확인하세요")
    assert search.get_description() and not named(app, "검색 결과")

    minimum = find(app, "최소 크기")
    assert minimum.get_component_iface().grab_focus()
    key("Escape")
    wait("Escape closes conditions and returns focus", lambda: focused(search)
         and not named(app, "내용 포함 문자열"))
    replace_text(search, "")
    find(app, "파일 목록")
    assert not named(app, "검색 결과")
    print("PASS R3 search debounce, combined conditions, end date, content skips and errors")
    close(app)


def main():
    root = Path(sys.argv[2]) / "home" / "search"
    root.mkdir()
    for name, data in {
        "notes.md": b"TODO: main fixture",
        "notes.txt": b"todo: wrong suffix",
        "notes-binary.md": b"todo\x00qualifies by name",
        "other.md": b"todo",
    }.items():
        path = root / name
        path.write_bytes(data)
        os.utime(path, (1738324800, 1738324800))  # 2025-01-31 12:00 UTC
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, root))


if __name__ == "__main__":
    main()
