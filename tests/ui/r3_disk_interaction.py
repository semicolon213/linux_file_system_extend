"""Exercise disk usage, analysis, result navigation, cancellation and shutdown."""
import os
from pathlib import Path
import re
import sys
import time

from interaction import click, close, descendants, find, focus_window, key, named, row, run, showing, wait
from r2_interaction import navigate
import gi

gi.require_version("Gdk", "3.0")
from gi.repository import Atspi, Gdk


def size(value):
    for unit in ("B", "KB", "MB", "GB"):
        if value < 1000 or unit == "GB":
            return f"{value:.{0 if unit == 'B' else 1}f} {unit}"
        value /= 1000


def action(app, text, role=None):
    node = find(app, text, role)
    click(node)
    return node


def row_named(table, name):
    model = table.get_table_iface()
    for index in range(model.get_n_rows()):
        cell = model.get_accessible_at(index, 0)
        if cell.get_name() == name or any(child.get_name() == name for child in descendants(cell)):
            return index, cell


def activate(app, table_name, name):
    table = find(app, table_name)
    index, cell = wait(f"{name} in {table_name}", lambda: row_named(table, name))
    click(cell)
    wait(f"{name} selected", lambda: table.get_table_iface().is_row_selected(index))
    key("Return")


def selected_file(app, name):
    files = find(app, "파일 목록")
    wait(f"{name} selected in file list", lambda: (cell := row(files, name)) and
         cell.get_state_set().contains(Atspi.StateType.SELECTED))


def summary(app, files, dirs):
    prefix = f"파일 {files} · 폴더 {dirs} · 할당 "
    return wait("analysis summary", lambda: next(
        (node.get_name() for node in descendants(app)
         if showing(node) and node.get_name().startswith(prefix) and node.get_name().endswith(" 분석")),
        None))


def exercise(app, root, large):
    frame = find(app, "FileScope", Atspi.Role.FRAME)
    focus_window(frame)
    navigate(app, root)
    before = os.statvfs(root)
    action(app, "디스크 사용량", Atspi.Role.PUSH_BUTTON)
    find(app, f"디스크: {root.name}")
    after = os.statvfs(root)
    total = size(before.f_blocks * before.f_frsize)
    usage = wait("statvfs usage label", lambda: next(
        (node.get_name() for node in descendants(app)
         if showing(node) and node.get_name().startswith(f"디스크 사용량: 전체 {total} 중 ")),
        None))
    match = re.fullmatch(r"디스크 사용량: 전체 .+ 중 (.+) 사용, (.+) 사용 가능", usage)
    assert match, usage
    amounts = []
    rounding_error = 0
    for shown, counts in zip(match.groups(), (
            (before.f_blocks - before.f_bfree, after.f_blocks - after.f_bfree),
            (before.f_bavail, after.f_bavail))):
        units = {"B": 1, "KB": 1000, "MB": 1000**2, "GB": 1000**3}
        amount, unit = shown.split()
        rounded = round(float(amount) * units[unit])
        amounts.append(rounded)
        half_step = units[unit] // 20
        rounding_error += half_step
        # Other processes share the tmpfs and can change its free blocks between reads.
        tolerance = half_step + 4 * 1024**2
        assert min(counts) * before.f_frsize - tolerance <= rounded <= (
            max(counts) * before.f_frsize + tolerance), (usage, counts, before.f_frsize)
    volume = (before.f_blocks - before.f_bfree + before.f_bavail) * before.f_frsize
    assert abs(sum(amounts) - volume) <= rounding_error, (usage, volume)
    action(app, "분석 시작")
    title = summary(app, 5, 5)
    assert f" · 논리 {size(17_411)} · " in title, title
    find(app, "접근 불가 1 · 하드 링크 1개는 한 번만 셈 · 분석 이후 변경은 반영되지 않습니다")
    action(app, "자세히")
    wait("details shows unreadable path", lambda: any(
        showing(node) and str(root / "denied") in node.get_name() for node in descendants(app)))
    key("Escape")
    find(app, "디렉터리 용량")

    action(app, "지도")
    chart = find(app, "디스크 용량 지도")
    assert chart.get_component_iface().grab_focus()
    description = wait("map contains three visible cells", lambda:
                       (desc := chart.get_description()).startswith("3개 칸") and desc)
    assert "alpha, 할당" in description, description
    key("Right")
    wait("arrow moves to the other top-level cell",
         lambda: "beta, 할당" in chart.get_description())
    key("Return")
    wait("map drills into a leaf", lambda: chart.get_description() == "나눌 하위 폴더가 없습니다")
    assert named(app, str(root / "beta")), [
        node.get_name() for node in descendants(app) if showing(node) and str(root) in node.get_name()]
    key("BackSpace")
    wait("Backspace goes to the root map", lambda: "alpha, 할당" in chart.get_description())
    if screenshot := os.environ.get("FILESCOPE_DISK_CAPTURE"):
        Gdk.init([])
        screen = Gdk.get_default_root_window()
        capture = Gdk.pixbuf_get_from_window(screen, 0, 0, screen.get_width(), screen.get_height())
        assert capture.savev(screenshot, "png", [], [])

    action(app, "확장자")
    extensions = find(app, "확장자별 용량")
    index = wait("bin extension present", lambda: row_named(extensions, ".bin"))[0]
    model = extensions.get_table_iface()
    assert model.get_accessible_at(index, 1).get_name() == "2"
    assert model.get_accessible_at(index, 4).get_name() == size(17000)
    assert model.get_accessible_at(index, 3).get_name() == size(
        sum((root / file).stat().st_blocks * 512 for file in ("alpha/large.bin", "beta/small.bin")))

    action(app, "논리 크기")
    summary(app, 5, 5)
    action(app, "숨김 항목 포함")
    summary(app, 4, 5)
    action(app, "큰 항목")
    action(app, "폴더", Atspi.Role.RADIO_BUTTON)
    assert row_named(find(app, "큰 폴더 목록"), "alpha")
    action(app, "파일", Atspi.Role.RADIO_BUTTON)
    activate(app, "큰 파일 목록", "large.bin")
    selected_file(app, "large.bin")

    navigate(app, root)
    action(app, "디스크 사용량", Atspi.Role.PUSH_BUTTON)
    key("F5")
    summary(app, 5, 5)
    action(app, "정리 대상")
    find(app, "빈 파일 1")
    action(app, "빈 폴더 1")
    activate(app, "빈 폴더", "empty")
    selected_file(app, "empty")
    free_button = wait("disk free-space button", lambda: next(
        (node for node in descendants(app)
         if showing(node) and node.get_role() == Atspi.Role.PUSH_BUTTON and
         node.get_name().startswith("디스크 사용 가능 ")), None))
    click(free_button)
    action(app, "분석 시작")
    summary(app, 5, 5)
    action(app, "정리 대상")
    action(app, "끊어진 링크 1")
    activate(app, "끊어진 링크", "dangling")
    selected_file(app, "dangling")

    navigate(app, large)
    action(app, "메인 메뉴", Atspi.Role.TOGGLE_BUTTON)
    action(app, "디스크 사용량", Atspi.Role.MENU_ITEM)
    find(app, f"디스크: {large.name}")
    focus_window(frame)
    analyze = find(app, "분석", Atspi.Role.PUSH_BUTTON)
    key("F5")
    wait("analysis shows cancellation control", lambda: analyze.get_name() == "취소 Esc")
    key("Escape")
    find(app, "분석을 취소했습니다")
    action(app, "디스크 탭 닫기")
    find(app, "파일 목록")
    action(app, "디스크 사용량", Atspi.Role.PUSH_BUTTON)
    start = time.monotonic()
    key("F5")
    report = summary(app, 48000, 25)
    assert re.search(r"\d\d:\d\d:\d\d 분석$", report), report
    print(f"PASS R3 disk usage, analysis, map, result rows and cancel (48,000 files: "
          f"{time.monotonic() - start:.2f}s)", flush=True)

    analyze = find(app, "분석", Atspi.Role.PUSH_BUTTON)
    key("F5")
    wait("analysis active before window shutdown", lambda: analyze.get_name() == "취소 Esc")
    close(app)


def main():
    home = Path(sys.argv[2]) / "home"
    root = home / "disk-fixture"
    for directory in ("alpha/child", "beta", "empty", "denied"):
        (root / directory).mkdir(parents=True)
    (root / "alpha/large.bin").write_bytes(b"a" * 16000)
    (root / "alpha/child/nested").write_bytes(b"b" * 400)
    (root / "beta/small.bin").write_bytes(b"c" * 1000)
    (root / "beta/blank.txt").touch()
    (root / ".hidden").write_bytes(b"h" * 11)
    (root / "dangling").symlink_to("missing-target")
    os.link(root / "alpha/child/nested", root / "alpha/child/nested-hardlink")
    (root / "denied").chmod(0)

    large = home / "large-fixture"
    for index in range(24):
        directory = large / str(index)
        directory.mkdir(parents=True)
        for child in range(2000):
            (directory / str(child)).touch()
    try:
        run(sys.argv[1], lambda app: exercise(app, root, large))
    finally:
        (root / "denied").chmod(0o700)


if __name__ == "__main__":
    main()
