"""Exercise the R3 trash filters and each restore conflict choice."""
import os
from pathlib import Path
import sys
from urllib.parse import quote

from history_interaction import focused, label, label_has
from interaction import click, close, find, key, named, replace_text, row, row_index, run, wait
from r2_interaction import focus_transient, navigate
from gi.repository import Atspi


def seed_trash(trash, source, contents, date=None, hour=12):
    (trash / "files" / source.name).write_text(contents)
    if date:
        (trash / "info" / (source.name + ".trashinfo")).write_text(
            f"[Trash Info]\nPath={quote(str(source))}\nDeletionDate={date}T{hour:02}:00:00\n"
        )


def exercise(app, home, trash):
    directory = home / "destination"
    navigate(app, directory)
    click(find(app, "휴지통 4"))
    table = find(app, "휴지통 항목")
    model = table.get_table_iface()
    assert model.get_accessible_at(0, 1).get_name() == "restore.txt"
    assert model.get_accessible_at(3, 3).get_name() == "—"
    header = model.get_column_header(3)
    click(header)
    wait("ascending deletion date", lambda: model.get_accessible_at(0, 1).get_name() == "old.txt")
    assert model.get_accessible_at(3, 3).get_name() == "—"

    click(row(table, "old.txt", 1))
    label(app, "1개 선택")
    key("f", "Control_L")
    query = find(app, "휴지통 거르기")
    wait("Ctrl+F focuses trash filter", lambda: focused(query))
    replace_text(query, "restore.txt")
    label(app, "4개 중 1개")
    assert not label_has(app, "1개 선택")
    assert not find(app, "영구 삭제…").get_state_set().contains(Atspi.StateType.SENSITIVE)
    key("Escape")
    label(app, "1개 선택")
    assert row(table, "old.txt", 1).get_state_set().contains(Atspi.StateType.SELECTED)

    click(find(app, "삭제 날짜 범위"))
    click(find(app, "직접 지정"))
    replace_text(find(app, "삭제 날짜 시작"), "2025-02-01")
    replace_text(find(app, "삭제 날짜 끝"), "2025-02-28")
    label(app, "4개 중 1개")
    assert row(table, "middle.txt", 1)
    click(find(app, "전체", Atspi.Role.RADIO_BUTTON))
    key("Escape")
    wait("date options closed", lambda: not named(app, "직접 지정"))

    click(row(table, "missing.txt", 1))
    label(app, "원래 위치 정보가 없어 다른 위치로만 복원할 수 있습니다")
    assert not find(app, "원래 위치로 복원").get_state_set().contains(Atspi.StateType.SENSITIVE)
    click(find(app, "다른 위치로 복원…"))
    click(find(app, "여기에 복원"))
    wait("missing-info item restored in chosen folder", lambda: (directory / "missing.txt").exists())
    label(app, "1개를 " + str(directory) + "에 복원했습니다")
    click(find(app, "폴더 열기"))
    find(app, "파일 목록")
    find(app, "휴지통 3")
    click(find(app, "휴지통 3"))
    table = find(app, "휴지통 항목")
    model = table.get_table_iface()

    original = home / "restore.txt"
    original.write_text("occupant")

    def conflict():
        index = row_index(table, original.name, 1)
        table.get_selection_iface().clear_selection()
        assert table.get_table_iface().add_row_selection(index)
        restore = find(app, "원래 위치로 복원")
        wait("ready to restore selected item",
             lambda: restore.get_state_set().contains(Atspi.StateType.SENSITIVE))
        click(restore)
        return find(app, "복원할 위치에 같은 이름이 있습니다", Atspi.Role.DIALOG)

    dialog = conflict()
    click(find(dialog, "건너뛰기"))
    wait("skip dialog dismissed", lambda: not named(app, "건너뛰기"))
    assert original.read_text() == "occupant"
    assert (trash / "files" / "restore.txt").read_text() == "recover"

    dialog = conflict()
    click(find(dialog, "덮어쓰기…"))
    label(app, "기존 항목은 영구 삭제하지 않고 휴지통으로 옮긴 뒤 복원합니다")
    with focus_transient():
        wait("return focused on overwrite confirmation", lambda: focused(find(dialog, "돌아가기")))
        key("Return")
        wait("returns to restore conflict choices", lambda: named(dialog, "덮어쓰기…"))
        click(find(dialog, "취소"))
        wait("overwrite cancelled", lambda: not named(app, "덮어쓰기…"))
    assert original.read_text() == "occupant"

    dialog = conflict()
    click(find(dialog, "덮어쓰기…"))
    click(find(dialog, "덮어쓰기"))
    wait("overwrite restores original bytes", lambda: original.read_text() == "recover")
    victim = wait("occupant moved to trash", lambda: next(
        (item for item in (trash / "files").iterdir() if item.read_text() == "occupant"), None))
    wait("overwritten occupant appears in the trash list",
         lambda: row(table, "restore.txt", 1) and not any(
             model.get_accessible_at(i, 3).get_name() == "13:00:00"
             for i in range(model.get_n_rows())))

    dialog = conflict()
    click(find(dialog, "둘 다 유지"))
    duplicate = home / "restore (1).txt"
    wait("kept-both name created", lambda: duplicate.exists())
    assert duplicate.read_text() == "occupant" and original.read_text() == "recover"
    assert not victim.exists()
    print("PASS R3 deletion-date sorting/filtering, hidden selection, chooser and restore conflicts")
    close(app)


def main():
    home = Path(sys.argv[2]) / "home"
    (home / "destination").mkdir()
    trash = Path(os.environ["XDG_DATA_HOME"]) / "Trash"
    (trash / "files").mkdir(parents=True)
    (trash / "info").mkdir()
    seed_trash(trash, home / "old.txt", "old", "2025-01-01")
    seed_trash(trash, home / "middle.txt", "middle", "2025-02-01")
    seed_trash(trash, home / "restore.txt", "recover", "2025-03-01", 13)
    seed_trash(trash, home / "missing.txt", "other location")
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, home, trash))


if __name__ == "__main__":
    main()
