"""Exercise snapshot creation, dry-run, keyboard-safe confirmation and restore."""
from pathlib import Path
import sys

from history_interaction import focused, label, select_file
from interaction import click, close, find, key, named, replace_text, row, run, wait
from r2_interaction import navigate
from gi.repository import Atspi


def create_snapshot(app, folder, title):
    files = select_file(app, folder.name)
    assert files.get_component_iface().grab_focus()
    key("F10", "Shift_L")
    click(find(app, "스냅샷 만들기…", Atspi.Role.MENU_ITEM))
    memo = find(app, "스냅샷 메모")
    create = find(app, "만들기")
    assert not create.get_state_set().contains(Atspi.StateType.SENSITIVE)
    replace_text(memo, title)
    click(create)
    label(app, "스냅샷을 만들었습니다: " + title)
    return find(app, "스냅샷 목록")


def exercise(app, folder):
    snapshots = create_snapshot(app, folder, "복원 기준")
    changed, removed, extra = (folder / name for name in ("changed.txt", "removed.txt", "extra.txt"))
    changed.write_text("changed")
    removed.unlink()
    extra.write_text("extra")
    entry = find(snapshots, "복원 기준")
    assert entry.get_component_iface().grab_focus()
    key("Return")
    label(app, "되돌릴 파일 2")
    preview = find(app, "스냅샷 복원 미리보기")
    assert row(preview, "changed.txt", 1) and row(preview, "removed.txt", 1)
    assert not row(preview, "extra.txt", 1)
    click(find(app, "스냅샷에 없는 새 파일은 휴지통으로"))
    label(app, "휴지통으로 1")
    preview = find(app, "스냅샷 복원 미리보기")
    assert row(preview, "extra.txt", 1)

    click(find(app, "복원…"))
    back = find(app, "돌아가기")
    wait("restoration confirmation focuses the safe action", lambda: focused(back))
    key("Return")
    wait("confirmation closed", lambda: not named(app, "돌아가기"))
    assert not removed.exists() and changed.read_text() == "changed" and extra.exists()

    click(find(app, "복원…"))
    label(app, "휴지통에서 되살릴 수 있습니다")
    click(find(app, "되돌리기"))
    label(app, "되돌렸습니다: 파일 2 · 폴더 0 · 휴지통 1")
    assert changed.read_text() == "original" and removed.read_text() == "original"
    assert not extra.exists()
    click(find(app, "← 스냅샷 목록"))
    entry = find(find(app, "스냅샷 목록"), "복원 기준")
    click(entry)
    key("Delete")
    label(app, "스냅샷이 없습니다")
    click(find(app, "휴지통 1"))
    trash = find(app, "휴지통 항목")
    assert row(trash, "extra.txt", 1)
    close(app)


def close_during_restore(app, folder, paths):
    navigate(app, folder.parent)
    snapshots = create_snapshot(app, folder, "종료 점검")
    for path in paths:
        path.write_bytes(b"changed")
    entry = find(snapshots, "종료 점검")
    assert entry.get_component_iface().grab_focus()
    key("Return")
    label(app, f"되돌릴 파일 {len(paths)}")
    click(find(app, "복원…"))
    wait("confirmation is open", lambda: focused(find(app, "돌아가기")))
    click(find(app, "되돌리기"))
    label(app, "되돌리는 중…")
    close(app, via_action=True)


if __name__ == "__main__":
    folder = Path(sys.argv[2]) / "home" / "project"
    folder.mkdir()
    for name in ("changed.txt", "removed.txt"):
        (folder / name).write_text("original")
    binary = str(Path(sys.argv[1]).resolve())
    run(binary, lambda app: exercise(app, folder))
    bulk = folder.parent.parent / "bulk"
    bulk.mkdir()
    paths = [bulk / f"restore-{i:04}.txt" for i in range(720)]
    saved = b"x" * (128 << 10)
    for path in paths:
        path.write_bytes(saved)
    run(binary, lambda app: close_during_restore(app, bulk, paths))
    contents = {path.read_bytes() for path in paths}
    assert b"changed" in contents and contents <= {saved, b"changed"}
    print("PASS R4 snapshot creation, preview, confirmed restore, trash, deletion and restore shutdown")
