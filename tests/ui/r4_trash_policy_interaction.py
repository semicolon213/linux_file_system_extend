"""Exercise confirmed automatic cleanup and protection through the trash UI."""
import configparser
from datetime import datetime, timedelta
import os
from pathlib import Path
import sys

from history_interaction import focused, label
from interaction import click, close, find, key, named, row, run, wait
from r2_interaction import focus_transient
from r3_trash_interaction import seed_trash
from gi.repository import Atspi


def policy_value(key_name):
    ini = Path(os.environ["XDG_CONFIG_HOME"]) / "filescope" / "trash.ini"
    config = configparser.ConfigParser()
    config.read(ini)
    return config.get("policy", key_name, fallback=None)


def settings(app):
    control = find(app, "휴지통 정리 설정")
    wait("cleanup settings loaded", lambda: control.get_state_set().contains(Atspi.StateType.SENSITIVE))
    click(control)


def confirm_enable(app, switch):
    if not named(app, switch):
        settings(app)
    click(find(app, switch, Atspi.Role.TOGGLE_BUTTON))
    label(app, "자동으로 영구 삭제됩니다")
    cancel = find(app, "취소")
    wait("permanent deletion defaults to cancel", lambda: focused(cancel))
    return cancel


def configure_age(app):
    click(find(app, "휴지통 3"))
    settings(app)
    confirm_enable(app, "오래된 항목 자동 삭제")
    key("Return")
    wait("settings confirmation cancelled", lambda: not named(app, "켜기"))
    assert policy_value("auto_cleanup") is None
    confirm_enable(app, "오래된 항목 자동 삭제")
    click(find(app, "켜기"))
    wait("age policy saved", lambda: policy_value("auto_cleanup") == "true")
    label(app, "자동 정리 30일")
    key("Escape")

    table = find(app, "휴지통 항목")
    click(row(table, "protected.txt", 1))
    key("F10", "Shift_L")
    click(find(app, "보호", Atspi.Role.MENU_ITEM))
    label(app, "보호했습니다")
    label(app, "보호됨 · 자동 정리와 비우기에서 빠집니다")
    click(find(app, "영구 삭제…"))
    label(app, "보호한 항목이 들어 있습니다")
    with focus_transient():
        key("Return")
        wait("deletion cancelled", lambda: not named(app, "1개 영구 삭제"))
    close(app)


def cleanup_age(app, trash):
    label(app, "휴지통 자동 정리: 1개 영구 삭제", timeout=10)
    assert not (trash / "files" / "old.txt").exists()
    assert (trash / "files" / "protected.txt").exists()
    click(find(app, "휴지통 2"))
    settings(app)
    confirm_enable(app, "휴지통 크기 제한")
    click(find(app, "켜기"))
    wait("size policy saved", lambda: policy_value("size_limit") == "true")
    unit = find(app, "휴지통 크기 단위")
    wait("capacity controls re-enabled", lambda: unit.get_state_set().contains(Atspi.StateType.SENSITIVE))
    click(unit)
    click(find(app, "MB", Atspi.Role.MENU_ITEM))
    size = find(app, "휴지통 크기 한도")
    wait("value converted from GB to MB", lambda: Atspi.Text.get_text(size, 0, -1) == "5120")
    assert Atspi.Value.set_current_value(size, 1)
    wait("size limit saved", lambda: policy_value("max_total_bytes") == "1048576")
    key("Escape")
    close(app)


def cleanup_size(app, trash, home):
    label(app, "휴지통 자동 정리: 1개 영구 삭제", timeout=10)
    assert not (trash / "files" / "recent.txt").exists()
    assert (trash / "files" / "protected.txt").exists()
    seed_trash(trash, home / "unprotected.txt", "temporary", datetime.now().date().isoformat())
    click(find(app, "휴지통 1"))
    table = find(app, "휴지통 항목")
    wait("refresh displays the extra item", lambda: row(table, "unprotected.txt", 1))
    click(find(app, "휴지통 비우기…"))
    label(app, "보호 항목 1개는 남습니다")
    click(find(app, "1개 영구 삭제"))
    wait("empty leaves only the protected file",
         lambda: sorted(p.name for p in (trash / "files").iterdir()) == ["protected.txt"])
    click(row(table, "protected.txt", 1))
    key("p", "Control_L")
    label(app, "보호를 풀었습니다")
    close(app)


if __name__ == "__main__":
    binary = str(Path(sys.argv[1]).resolve())
    home = Path(os.environ["HOME"])
    trash = Path(os.environ["XDG_DATA_HOME"]) / "Trash"
    (trash / "files").mkdir(parents=True)
    (trash / "info").mkdir()
    old = (datetime.now() - timedelta(days=40)).date().isoformat()
    seed_trash(trash, home / "old.txt", "old", old)
    seed_trash(trash, home / "protected.txt", "protected", old)
    seed_trash(trash, home / "recent.txt", "x" * (2 << 20), datetime.now().date().isoformat())
    run(binary, configure_age)
    os.environ["FILESCOPE_TEST_TRASH_CLEANUP_SECONDS"] = "2"
    run(binary, lambda app: cleanup_age(app, trash))
    run(binary, lambda app: cleanup_size(app, trash, home))
    print("PASS R4 trash settings, timer, protection and empty")
