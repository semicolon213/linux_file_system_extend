"""Exercise indexed search, watch events, stale results and traversal fallback."""
import os
from pathlib import Path
import sys
import time

from history_interaction import label
from interaction import click, close, find, key, named, replace_text, row, run, wait


def exercise(app, home):
    search = find(app, "이 폴더에서 검색")
    tree = find(app, "폴더 트리")
    click(row(tree, "⌂  홈"))
    key("F10", "Shift_L")
    click(find(app, "이 폴더 색인하기"))
    wait("index completed", lambda: "색인 준비됨" in tree.get_description())
    replace_text(search, "report")
    find(app, "색인")
    results = find(app, "검색 결과")
    label(app, "1개 찾음")
    assert row(results, "report.txt")

    key("f", "Control_L", "Shift_L")
    content = find(app, "내용 포함 문자열")
    replace_text(content, "시스템")
    find(app, "색인")
    label(app, "1개 찾음")
    replace_text(content, "스템")
    label(app, "폴더 ")
    assert not named(app, "색인")
    assert row(results, "report.txt")
    replace_text(content, "")
    click(find(app, "이름 방식: 정규식"))
    label(app, "폴더 ")
    assert not named(app, "색인")
    click(find(app, "이름 방식: 부분 일치"))
    find(app, "색인")

    started = time.monotonic()
    (home / "report-new.txt").write_text("fresh")
    replace_text(search, "report-")
    label(app, "반영 대기 ", timeout=1)
    time.sleep(max(0, started + 1.15 - time.monotonic()))
    replace_text(search, "report")
    label(app, "2개 찾음", timeout=max(0, started + 2 - time.monotonic()))
    assert row(results, "report-new.txt")

    replace_text(search, "")
    click(find(app, "감시 중지"))
    wait("root marked stale", lambda: row(tree, "색인 오래됨", 1))
    replace_text(search, "report")
    label(app, "색인이 오래됐을 수 있습니다")
    click(find(app, "순회로 다시 검색"))
    label(app, "2개 찾음 · 폴더")
    assert not named(app, "색인")
    click(row(tree, "⌂  홈"))
    key("F10", "Shift_L")
    click(find(app, "색인 끄기"))
    label(app, "색인을 지웠습니다")
    assert (home / "report.txt").is_file()
    close(app)


def without_index(app):
    tree = find(app, "폴더 트리")
    click(row(tree, "⌂  홈"))
    key("F10", "Shift_L")
    assert not named(app, "이 폴더 색인하기")
    replace_text(find(app, "이 폴더에서 검색"), "report")
    label(app, "2개 찾음 · 폴더")
    assert not named(app, "색인")
    close(app)


def close_during_scan(app):
    tree = find(app, "폴더 트리")
    click(row(tree, "⌂  홈"))
    key("F10", "Shift_L")
    click(find(app, "이 폴더 색인하기"))
    wait("index scan running", lambda: tree.get_description().startswith("색인 ")
         and "준비됨" not in tree.get_description())
    close(app)


if __name__ == "__main__":
    binary = str(Path(sys.argv[1]).resolve())
    home = Path(os.environ["HOME"])
    (home / "report.txt").write_text("파일시스템", encoding="utf-8")
    run(binary, lambda app: exercise(app, home))
    os.environ["FILESCOPE_TEST_INDEX_NOT_SUPPORTED"] = "1"
    run(binary, without_index)
    del os.environ["FILESCOPE_TEST_INDEX_NOT_SUPPORTED"]
    bulk = home / "bulk"
    bulk.mkdir()
    payload = b"x" * 16384
    for i in range(3000):
        (bulk / f"scan-{i}.txt").write_bytes(payload)
    run(binary, close_during_scan)
    print("PASS R4 indexed search, event propagation, stale warning, fallback and scan shutdown")
