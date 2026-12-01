"""Exercise editable rules, dry-run enforcement, conflict policies and queued moves."""
from pathlib import Path
import sys

from history_interaction import focused, label
from interaction import click, close, descendants, find, focus_window, key, replace_text, row, run
from interaction import showing, wait
from r2_f04_interaction import right_click
from r2_interaction import navigate
from gi.repository import Atspi


def menu(app, folder, *, blank=False):
    if blank:
        right_click(find(app, "파일 목록"), blank=True)
    else:
        click(find(app, "메인 메뉴", Atspi.Role.TOGGLE_BUTTON))
    click(find(app, "정리 규칙 실행…", Atspi.Role.MENU_ITEM))
    dialog = find(app, f"정리 규칙 · {folder.name}", Atspi.Role.DIALOG)
    focus_window(dialog)
    return dialog


def fields(dialog, name):
    return [node for node in descendants(dialog) if showing(node) and node.get_name() == name]


def sensitive(node):
    return node.get_state_set().contains(Atspi.StateType.SENSITIVE)


def exercise(app, folder):
    frame = find(app, "FileScope", Atspi.Role.FRAME)
    focus_window(frame)
    navigate(app, folder)
    dialog = menu(app, folder)
    assert len(fields(dialog, "규칙 이름")) == 4
    move = find(dialog, "옮기기")
    assert not sensitive(move)
    preview = find(dialog, "미리보기", Atspi.Role.PUSH_BUTTON)
    ext = fields(dialog, "확장자 목록")[0]
    replace_text(ext, ".png")
    wait("invalid extension prevents preview", lambda: not sensitive(preview))
    click(find(dialog, "기본값으로"))
    wait("default rules allow preview", lambda: sensitive(preview))
    target = fields(dialog, "대상 폴더")[0]
    replace_text(target, "missing/Images/")
    wait("missing parent is flagged", lambda: "사용할 수 없습니다" in target.get_description())
    assert not sensitive(preview)
    replace_text(target, "Images/")
    wait("valid target allows preview", lambda: sensitive(preview))

    key("Return", "Control_L")
    label(dialog, "옮길 파일 2 · 새 폴더 1 · 같은 이름 1")
    label(dialog, "새로 만들 폴더 Images")
    table = find(dialog, "정리 규칙 이동 미리보기")
    assert row(table, "a.PNG") and row(table, "b.txt") and not row(table, "nested.png")
    assert (folder / "a.PNG").exists() and not (folder / "Images").exists()

    recursive = find(dialog, "하위 폴더 포함")
    assert recursive.get_component_iface().grab_focus()
    wait("recursive toggle receives focus", lambda: focused(recursive))
    key("space")
    wait("recursive option checked",
         lambda: recursive.get_state_set().contains(Atspi.StateType.CHECKED))
    assert not sensitive(find(dialog, "옮기기"))
    policy = find(dialog, "같은 이름이 있으면", Atspi.Role.COMBO_BOX)
    assert policy.get_selection_iface().select_child(1)
    wait("keep both is selected",
         lambda: (choice := policy.get_selection_iface().get_selected_child(0))
         and choice.get_name() == "둘 다 유지")
    wait("recursive preview available", lambda: sensitive(preview))
    click(preview)
    label(dialog, "옮길 파일 4 · 새 폴더 1 · 같은 이름 1")
    assert row(table, "nested.png")
    assert (folder / "sub" / "nested.png").exists() and not (folder / "Images").exists()
    key("Return", "Control_L")
    wait("approved moves finish", lambda: all(
        (folder / name).is_file() for name in
        ("Images/a.PNG", "Images/nested.png", "Documents/b.txt", "Documents/c (1).pdf")))
    assert (folder / "Documents" / "c.pdf").read_text() == "existing"
    assert (folder / "Documents" / "c (1).pdf").read_text() == "source"
    assert (folder / ".hidden.png").exists()
    assert (folder / "unmatched").exists()
    vanished = folder / "vanished.zip"
    vanished.write_text("source")
    (folder / "remaining.png").write_text("source")
    focus_window(frame)

    dialog = menu(app, folder, blank=True)
    assert len(fields(dialog, "규칙 이름")) == 4
    assert not sensitive(find(dialog, "옮기기"))
    click(find(dialog, "규칙 더하기"))
    wait("rule added for this run", lambda: len(fields(dialog, "규칙 이름")) == 5)
    key("Delete")
    wait("Delete removes the focused rule", lambda: len(fields(dialog, "규칙 이름")) == 4)
    preview = find(dialog, "미리보기", Atspi.Role.PUSH_BUTTON)
    wait("restored rules allow preview", lambda: sensitive(preview))
    click(preview)
    label(dialog, "옮길 파일 2")
    vanished.unlink()
    click(find(dialog, "2개 옮기기", Atspi.Role.PUSH_BUTTON))
    label(app, "일부 정리 규칙을 실행할 수 없습니다")
    wait("another destination still moves", lambda: (folder / "Images/remaining.png").is_file())
    close(app)


if __name__ == "__main__":
    folder = Path(sys.argv[2]) / "home" / "organize"
    (folder / "Documents").mkdir(parents=True)
    (folder / "sub").mkdir()
    for file in ("a.PNG", "b.txt", "c.pdf", ".hidden.png", "sub/nested.png", "unmatched"):
        (folder / file).write_text("source")
    (folder / "Documents" / "c.pdf").write_text("existing")
    run(str(Path(sys.argv[1]).resolve()), lambda app: exercise(app, folder))
    print("PASS R4 organize dry-run, validation, recursion, conflicts and confirmed moves")
