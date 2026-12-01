"""Exercise Git UI with real repositories and isolated executable fixtures."""
import os
from pathlib import Path
import shlex
import subprocess
import sys
import time

from history_interaction import label
from interaction import click, close, descendants, find, key, named, row, row_index, run, showing, wait
from r2_f04_interaction import right_click
from r2_interaction import navigate
from gi.repository import Atspi


def git(repo, *args):
    result = subprocess.run(["/usr/bin/git", "-C", repo, *args], check=True, capture_output=True)
    return result.stdout.decode().strip()


def status(app, filename, description, timeout=8):
    files = find(app, "파일 목록")

    def read():
        index = row_index(files, filename)
        if index is not None:
            cell = files.get_table_iface().get_accessible_at(index, 1)
            return cell is not None and cell.get_name() == description
        return False

    wait(f"{filename} Git status {description!r}", read, timeout)


def branch_menu(app, name):
    branch = find(app, name)
    click(branch)
    return find(app, "Git 상태 새로 고침", Atspi.Role.MENU_ITEM)


def log_table(app):
    return wait("Git log table", lambda: next(
        (node for node in descendants(app) if node.get_name() == "Git 로그"
         and showing(node) and node.get_table_iface() is not None), None))


def exercise(app, repo, args):
    navigate(app, repo)
    branch = find(app, "Git 브랜치 main, 앞섬 1, 뒤처짐 1")
    assert branch.get_description() == "프로젝트: CMake, Node"
    find(app, "CMake")
    find(app, "Node")
    status(app, "modified.txt", "작업 트리 수정")
    status(app, "added.txt", "인덱스 추가")
    status(app, "untracked.txt", "추적 안 함")
    status(app, "nested", "하위에 Git 변경 있음")
    label(app, "Git M ")
    (repo / "clean.txt").write_text("outside change\n")
    status(app, "clean.txt", "작업 트리 수정", 1)

    branch_menu(app, "Git 브랜치 main, 앞섬 1, 뒤처짐 1")
    click(find(app, "Git 로그 보기", Atspi.Role.MENU_ITEM))
    log = log_table(app)
    assert row(log, "main change", 1)
    assert row(log, "initial fixture", 1)
    original = git(repo, "rev-parse", "HEAD")
    assert row(log, original[:8])
    click(row(log, original[:8]))
    key("c", "Control_L")
    label(app, "해시를 복사했습니다")
    key("l", "Control_L")
    address = find(app, "주소 입력 및 폴더 자동완성")
    key("a", "Control_L")
    key("v", "Control_L")
    wait("full commit hash copied",
         lambda: Atspi.Text.get_text(address, 0, -1) == original)
    key("Escape")

    files = find(app, "파일 목록")
    right_click(row(files, "clean.txt"))
    click(find(app, "Git 로그", Atspi.Role.MENU_ITEM))
    find(app, "파일: clean.txt ×")
    log = log_table(app)
    assert row(log, "initial fixture", 1)
    assert not row(log, "main change", 1)
    click(find(app, "파일: clean.txt ×"))
    wait("whole repository is visible again",
         lambda: row(log_table(app), "main change", 1))

    navigate(app, repo / "nested")
    find(app, "Git 브랜치 main, 앞섬 1, 뒤처짐 1")
    status(app, "nested.txt", "작업 트리 수정")
    right_click(find(app, "파일 목록"), blank=True)
    editors = find(app, "편집기로 열기")
    click(editors)
    click(find(app, "Visual Studio Code", Atspi.Role.MENU_ITEM))
    wait("editor writes argv", args.exists)
    assert args.read_text().splitlines() == ["1", str(repo / "nested")]
    navigate(app, repo.parent)
    files = find(app, "파일 목록")
    wait("branch hidden outside the repository",
         lambda: not named(app, "Git 브랜치 main, 앞섬 1, 뒤처짐 1"))
    find(app, "Make")
    assert not row(files, "작업 트리 수정", 1)
    close(app)


def manual(app, repo):
    navigate(app, repo)
    label(app, "Git 상태: 수동")
    status(app, "modified.txt", "")
    (repo / "modified.txt").write_text("manual change\n")
    time.sleep(0.65)
    status(app, "modified.txt", "")
    click(branch_menu(app, "Git 브랜치 …"))
    status(app, "modified.txt", "작업 트리 수정")
    close(app)


def missing(app, repo):
    navigate(app, repo)
    branch = find(app, "Git 없음")
    assert not branch.get_state_set().contains(Atspi.StateType.SENSITIVE)
    label(app, "git이 설치되어 있지 않습니다")
    log_tab = find(app, "Git 로그", Atspi.Role.RADIO_BUTTON)
    assert not log_tab.get_state_set().contains(Atspi.StateType.SENSITIVE)
    assert row(find(app, "파일 목록"), "modified.txt")
    close(app)


def stop_running(app, repo, pidfile):
    navigate(app, repo)
    wait("status process is running", lambda: pidfile.exists() and pidfile.stat().st_size > 0)
    pid = int(pidfile.read_text())
    assert Path(f"/proc/{pid}").exists()
    close(app)
    wait("cancelled status process reaped", lambda: not Path(f"/proc/{pid}").exists(), 2)


def write_executable(path, body):
    path.write_text("#!/bin/sh\n" + body)
    path.chmod(0o700)


def main():
    binary = str(Path(sys.argv[1]).resolve())
    folder = Path(sys.argv[2])
    repo = folder / "home" / "git repo"
    repo.mkdir()
    (repo.parent / "Makefile").write_text("")
    (repo / "nested").mkdir()
    git(repo, "init", "-b", "main")
    git(repo, "config", "user.email", "fixture@example.test")
    git(repo, "config", "user.name", "Fixture")
    for name in ("CMakeLists.txt", "package.json", "modified.txt", "clean.txt", "nested/nested.txt"):
        (repo / name).write_text("initial\n")
    git(repo, "add", ".")
    git(repo, "commit", "-m", "initial fixture")
    git(repo, "switch", "-c", "upstream")
    (repo / "upstream.txt").write_text("upstream\n")
    git(repo, "add", "upstream.txt")
    git(repo, "commit", "-m", "upstream change")
    git(repo, "switch", "main")
    git(repo, "branch", "--set-upstream-to=upstream")
    (repo / "main.txt").write_text("main\n")
    git(repo, "add", "main.txt")
    git(repo, "commit", "-m", "main change")
    for name in ("modified.txt", "added.txt", "untracked.txt", "nested/nested.txt"):
        (repo / name).write_text("modified\n")
    git(repo, "add", "added.txt")

    fake = folder / "bin"
    fake.mkdir()
    args = folder / "editor-args"
    write_executable(fake / "code", f"printf '%s\\n' \"$#\" \"$@\" > {shlex.quote(str(args))}\n")
    path = os.environ["PATH"]
    os.environ["PATH"] = os.pathsep.join((str(fake), path))
    run(binary, lambda app: exercise(app, repo, args))
    os.environ["FILESCOPE_TEST_GIT_FOREIGN_OWNER"] = "1"
    run(binary, lambda app: manual(app, repo))
    del os.environ["FILESCOPE_TEST_GIT_FOREIGN_OWNER"]
    os.environ["PATH"] = str(fake)
    run(binary, lambda app: missing(app, repo))
    pidfile = folder / "git-pid"
    write_executable(fake / "git", f"echo $$ > {shlex.quote(str(pidfile))}\nexec /usr/bin/sleep 10\n")
    run(binary, lambda app: stop_running(app, repo, pidfile))
    os.environ["PATH"] = path
    print("PASS R3 Git branch, status, log, editor argv, owner and missing Git, and shutdown")


if __name__ == "__main__":
    main()
