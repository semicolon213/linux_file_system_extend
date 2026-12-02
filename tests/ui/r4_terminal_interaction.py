"""Drive the optional VTE panel using keyboard input and VTE's accessible text."""
import os
from pathlib import Path
import pwd
import socket
import subprocess
import sys

from history_interaction import focused, label, select_file
from interaction import click, close, find, focus_window, key, named, row, run, wait
from gi.repository import Atspi


def shell_line(command):
    plain = {" ": "space", "'": "apostrophe", "-": "minus", ".": "period",
             "/": "slash", ";": "semicolon", "\\": "backslash", "]": "bracketright"}
    shifted = {"%": "5", ":": "semicolon", "_": "minus"}
    for char in command:
        if char in shifted or char.isupper():
            key(shifted.get(char, char.lower()), "Shift_L")
        else:
            key(plain.get(char, char))
    key("Return")


def shell_children(app):
    children = set()
    for thread in Path(f"/proc/{app.get_process_id()}/task").glob("*/children"):
        try:
            for pid in thread.read_text().split():
                child = Path("/proc") / pid
                try:
                    if (child / "exe").readlink() == Path("/usr/bin/bash"):
                        children.add(child)
                except FileNotFoundError:
                    pass
        except FileNotFoundError:
            pass
    return children


def new_shell(app, before, directory):
    child = wait("new bash child", lambda: next(iter(shell_children(app) - before), None))
    assert (child / "cwd").readlink() == directory
    return child


def terminal(frame, directory):
    return find(frame, f"터미널: {directory}", Atspi.Role.TERMINAL)


def terminal_text(node):
    return Atspi.Text.get_text(node, 0, -1)


def report_directory(directory, hostname):
    uri = directory.as_uri().replace("file://", "file://" + hostname, 1)
    shell_line(f"printf '\\033]7;%s\\007' '{uri}'")


def exercise(app, home, newline_folder, manual, following, available):
    frame = find(app, "FileScope", Atspi.Role.FRAME)
    focus_window(frame)
    files = select_file(frame, "context")
    assert files.get_component_iface().grab_focus()
    if not available:
        assert not named(frame, "터미널")
        key("t", "Control_L", "Shift_L")
        key("Menu")
        find(app, "스냅샷 만들기…", Atspi.Role.MENU_ITEM)
        assert not named(app, "이 폴더에서 터미널 열기", Atspi.Role.MENU_ITEM)
        assert not shell_children(app)
        key("Escape")
        close(app)
        print("PASS R4 terminal controls absent without VTE", flush=True)
        return

    click(find(frame, "터미널"))
    first = new_shell(app, set(), home)
    primary = terminal(frame, home)
    panel = find(frame, "터미널 패널")
    wait("bash prompt", lambda: "filescope> " in terminal_text(primary))
    assert not named(panel, str(home), Atspi.Role.LABEL)
    shell_line("echo hi")
    wait("echo output in VTE text", lambda: "hi" in terminal_text(primary).splitlines())
    original = terminal_text(primary)

    key("t", "Control_L", "Shift_L")
    second = new_shell(app, {first}, home)
    key("Page_Up", "Control_L")
    wait("previous tab retains the original shell output",
         lambda: terminal_text(terminal(frame, home)) == original)
    key("Page_Down", "Control_L")
    wait("next tab has a clean prompt",
         lambda: "filescope>" in (value := terminal_text(terminal(frame, home)))
         and "echo hi" not in value)
    key("F6")
    wait("F6 focuses the file list", lambda: focused(files))

    select_file(frame, "context")
    key("Menu")
    click(find(app, "이 폴더에서 터미널 열기", Atspi.Role.MENU_ITEM))
    context = new_shell(app, {first, second}, home / "context")
    assert len(shell_children(app)) == 3
    active = terminal(frame, home / "context")
    wait("context tab prompt", lambda: "filescope>" in terminal_text(active))
    assert not named(panel, str(home / "context"), Atspi.Role.LABEL)

    report_directory(manual, "remote.invalid")
    wait("remote OSC command completes",
         lambda: "remote.invalid" in (value := terminal_text(active))
         and value.rstrip().endswith("filescope>"))
    assert not named(frame, "여기로 이동")
    via_context = home / "context" / ".." / manual.name
    report_directory(via_context, "localhost")
    label(panel, str(via_context))
    report_directory(manual, socket.gethostname())
    label(panel, str(manual))
    breadcrumb = find(frame, "현재 경로")
    assert not named(breadcrumb, manual.name, Atspi.Role.PUSH_BUTTON)
    click(find(frame, "여기로 이동"))
    find(breadcrumb, manual.name, Atspi.Role.PUSH_BUTTON)
    wait("go button disappears after moving", lambda: not named(frame, "여기로 이동"))

    click(find(frame, "탐색기 따라가기", Atspi.Role.CHECK_BOX))
    click(active)
    report_directory(following, socket.gethostname())
    label(panel, str(following))
    find(breadcrumb, following.name, Atspi.Role.PUSH_BUTTON)
    assert not named(frame, "여기로 이동")

    key("F6")
    wait("file list focuses again", lambda: focused(find(frame, "파일 목록")))
    click(find(breadcrumb, home.name, Atspi.Role.PUSH_BUTTON))
    folder_row = wait("folder with a newline in the file list",
                      lambda: row(find(frame, "파일 목록"), newline_folder.name))
    click(folder_row)
    key("Return")
    find(breadcrumb, newline_folder.name, Atspi.Role.PUSH_BUTTON)
    key("t", "Control_L", "Shift_L")
    newline = new_shell(app, {first, second, context}, newline_folder)
    active = terminal(frame, newline_folder)
    wait("literal newline folder prompt", lambda: "filescope>" in terminal_text(active))
    assert [line.strip() for line in terminal_text(active).splitlines() if line.strip()] == [
        "filescope>"]
    assert not find(frame, "탐색기 따라가기").get_state_set().contains(Atspi.StateType.CHECKED)

    shell_line("exit 3")
    find(frame, "종료됨 (코드 3)", Atspi.Role.LABEL)
    wait("exited shell is reaped", lambda: not newline.exists(), timeout=1)
    click(find(frame, "다시 시작"))
    restarted = new_shell(app, {first, second, context}, newline_folder)
    find(frame, f"터미널 닫기: {newline_folder.name}")
    key("w", "Control_L", "Shift_L")
    wait("closed shell is reaped", lambda: not restarted.exists(), timeout=1)
    click(find(frame, "터미널 닫기: context"))
    wait("tab close button reaps shell", lambda: not context.exists(), timeout=1)

    for _ in range(6):
        before = shell_children(app)
        click(find(frame, "새 터미널"))
        new_shell(app, before, newline_folder)
    add = find(frame, "새 터미널")
    wait("ninth tab button disabled",
         lambda: not add.get_state_set().contains(Atspi.StateType.SENSITIVE))
    children = shell_children(app)
    assert len(children) == 8
    key("t", "Control_L", "Shift_L")
    key("F6")
    wait("file focus after rejected ninth tab", lambda: focused(find(frame, "파일 목록")))
    assert shell_children(app) == children
    for _ in range(5):
        click(terminal(frame, newline_folder))
        before = shell_children(app)
        key("w", "Control_L", "Shift_L")
        wait("shell reaped after close", lambda: len(shell_children(app)) == len(before) - 1,
             timeout=1)
    children = shell_children(app)
    assert len(children) == 3
    close(app)
    wait("all terminal children disappear after window close",
         lambda: all(not child.exists() for child in children), timeout=1)
    print("PASS R4 terminal input, cwd, OSC 7, tab limit, restart and child cleanup", flush=True)


def main():
    home = Path(sys.argv[2]) / "home"
    binary = Path(sys.argv[1]).resolve()
    libraries = subprocess.check_output(["ldd", str(binary)], text=True)
    available = "libvte-2.91.so" in libraries
    if binary.parent.name == "minimal":
        assert not available, libraries
    if available and (not Path("/bin/bash").is_file()
                      or Path(pwd.getpwuid(os.getuid()).pw_shell).resolve() != Path("/usr/bin/bash")):
        print("NOT_RUN R4 terminal shell scenarios (login shell is not /bin/bash)", flush=True)
        return
    context, newline_folder, manual, following = (
        home / name for name in ("context", "line\nbreak", "osc-manual", "osc-follow"))
    for folder in (context, newline_folder, manual, following):
        folder.mkdir()
        (folder / "entry").touch()
    (home / ".bashrc").write_text("unset PROMPT_COMMAND\nPS1='filescope> '\n")
    (home / ".sudo_as_admin_successful").touch()
    os.environ["SHELL"] = "/bin/false"
    run(str(binary), lambda app: exercise(app, home, newline_folder, manual, following, available))

    if available:
        def missing_shell(app):
            frame = find(app, "FileScope", Atspi.Role.FRAME)
            click(find(frame, "터미널"))
            label(frame, "셸을 찾지 못했습니다")
            find(frame, "새 터미널")
            assert not shell_children(app)
            close(app)

        os.environ["FILESCOPE_TEST_EMPTY_PW_SHELL"] = "1"
        run(str(binary), missing_shell)
        print("PASS R4 terminal empty login shell handling", flush=True)


if __name__ == "__main__":
    main()
