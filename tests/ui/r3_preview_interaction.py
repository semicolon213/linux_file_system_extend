"""Exercise preview rendering, paging, and Quick Look selection and focus."""
import os
from pathlib import Path
import struct
import sys
import zlib

import gi

from history_interaction import focused, label
from interaction import click, close, find, focus_window, key, named, replace_text, row, run, wait

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import Atspi, GdkPixbuf


def png(path, width, height):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(bytes((width + 1) * height))) + chunk(b"IEND", b""))


def exercise(app, home):
    frame = find(app, "FileScope", Atspi.Role.FRAME)
    files = find(frame, "파일 목록")

    def choose(name):
        click(wait(f"{name} listed", lambda: row(files, name)))

    choose("a.png")
    if not named(frame, "미리보기"):
        click(find(frame, "변경 내용 패널"))
    click(find(frame, "미리보기"))
    image = find(frame, "이미지 미리보기: a.png, 1200×60")
    assert image.get_component_iface().get_extents(Atspi.CoordType.SCREEN).width < 1200
    label(frame, "1200 × 60 · PNG")
    choose("b.jpg")
    find(frame, "이미지 미리보기: b.jpg, 80×40")
    label(frame, "80 × 40 · JPEG")
    choose("c-size.png")
    label(frame, "이미지가 커서 미리 보지 않습니다")
    label(frame, "34.6 MB")
    find(frame, "기본 프로그램으로 열기")
    choose("d-wide.png")
    label(frame, "9000 × 100")
    choose("e-broken.png")
    label(frame, "이미지를 읽을 수 없습니다")

    choose("f.csv")
    table = find(frame, "CSV 표: f.csv, 2행 2열")
    assert row(table, "a,b", 1)
    label(frame, "3번째 레코드에서 형식이 깨졌습니다")
    click(find(frame, "첫 행은 머리글"))
    wait("first record appears as data",
         lambda: row(find(frame, "CSV 표: f.csv, 2행 2열"), "Heading", 1))
    click(find(frame, "첫 행은 머리글"))
    choose("g.tsv")
    label(frame, "탭 구분")
    assert row(find(frame, "CSV 표: g.tsv, 2행 2열"), "two", 2)
    choose("h-truncated.csv")
    label(frame, "처음 10,000행·256열만 보입니다")
    choose("i-invalid.csv")
    label(frame, "텍스트가 아니어서 HEX로 보입니다")
    choose("j.bin")
    label(frame, "페이지 1 / 3 · 0x00000000–0x0000ffff")
    view = find(frame, "HEX", Atspi.Role.TEXT)
    assert Atspi.Text.get_text(view, 0, 74).startswith(
        "00000000: 0001 0203 0405 0607 0809 0a0b 0c0d 0e0f  ................\n")
    click(find(frame, "다음 64 KiB"))
    label(frame, "페이지 2 / 3 · 0x00010000–0x0001ffff")
    entry = find(frame, "오프셋으로 이동")
    replace_text(entry, "0x20001")
    assert entry.get_component_iface().grab_focus()
    key("Return")
    label(frame, "페이지 3 / 3 · 0x00020001–0x0002000f")
    assert Atspi.Text.get_text(find(frame, "HEX", Atspi.Role.TEXT), 0, -1).startswith("00020001:")
    key("g", "Control_L")
    entry = find(frame, "오프셋으로 이동")
    wait("Ctrl+G focuses the offset", lambda: focused(entry))
    replace_text(entry, "0xzz")
    key("Return")
    label(frame, "페이지 3 / 3 · 0x00020001")
    replace_text(entry, "65536")
    key("Return")
    label(frame, "페이지 2 / 3")
    key("Page_Up")
    label(frame, "페이지 1 / 3")

    choose("k-text.txt")
    view = find(frame, "파일 내용", Atspi.Role.TEXT)
    assert "hello text" in Atspi.Text.get_text(view, 0, -1)
    choose("a.png")
    key("space")
    quick = find(app, "Quick Look — a.png", Atspi.Role.FRAME)
    assert focused(files)
    find(quick, "이미지 미리보기: a.png, 1200×60")
    key("Down")
    quick = find(app, "Quick Look — b.jpg", Atspi.Role.FRAME)
    find(quick, "이미지 미리보기: b.jpg, 80×40")
    focus_window(quick)
    key("Up")
    quick = find(app, "Quick Look — a.png", Atspi.Role.FRAME)
    key("Escape")
    wait("Escape closes Quick Look and restores list focus",
         lambda: not named(app, "Quick Look — a.png") and focused(files))
    focus_window(frame)
    key("space")
    find(app, "Quick Look — a.png", Atspi.Role.FRAME)
    for _ in range(5):
        key("Down")
    quick = find(app, "Quick Look — f.csv", Atspi.Role.FRAME)
    find(quick, "CSV 표: f.csv, 2행 2열")
    key("space")
    wait("Space closes Quick Look", lambda: not named(app, "Quick Look — f.csv"))
    choose("k-text.txt")
    key("space")
    quick = find(app, "Quick Look — k-text.txt", Atspi.Role.FRAME)
    (home / "k-text.txt").unlink()
    label(quick, "파일이 없어졌습니다")
    key("Escape")
    close(app)
    print("PASS R3 image limits, CSV and TSV, HEX navigation, Quick Look selection and focus")


def exercise_automatic_close(app, home):
    frame = find(app, "FileScope", Atspi.Role.FRAME)
    files = find(frame, "파일 목록")
    focus_window(frame)
    click(wait("image row is listed", lambda: row(files, "a.png")))
    key("space")
    title = "Quick Look — a.png"
    find(app, title, Atspi.Role.FRAME)
    search = find(frame, "이 폴더에서 검색")
    assert search.get_component_iface().grab_focus()
    wait("search takes focus", lambda: focused(search))
    (home / "a.png").unlink()
    wait("row removal closes Quick Look", lambda: not named(app, title))
    assert focused(search)
    close(app)
    print("PASS automatic Quick Look close preserves focus")


def main():
    home = Path(sys.argv[2]) / "home"
    png(home / "a.png", 1200, 60)
    jpeg = GdkPixbuf.Pixbuf.new(GdkPixbuf.Colorspace.RGB, False, 8, 80, 40)
    jpeg.fill(0x6a7788ff)
    jpeg.savev(str(home / "b.jpg"), "jpeg", [], [])
    png(home / "c-size.png", 40, 20)
    with (home / "c-size.png").open("r+b") as stream:
        stream.truncate(33 * 1024 * 1024)
    png(home / "d-wide.png", 9000, 100)
    (home / "e-broken.png").write_bytes(b"\x89PNG\r\n\x1a\ncorrupt")
    (home / "f.csv").write_text('Heading,Value\n"a,b",two\n"bad"tail,three\n')
    (home / "g.tsv").write_text("header\tvalues\none\ttwo\n")
    (home / "h-truncated.csv").write_text("a,b\n" * 10001)
    (home / "i-invalid.csv").write_bytes(b"\xff,invalid\n")
    (home / "j.bin").write_bytes(bytes(range(256)) * 512 + bytes(range(16)))
    (home / "k-text.txt").write_text("hello text\n")
    binary = str(Path(sys.argv[1]).resolve())
    run(binary, lambda app: exercise(app, home))
    gtk_config = Path(os.environ["XDG_CONFIG_HOME"]) / "gtk-3.0"
    gtk_config.mkdir(exist_ok=True)
    (gtk_config / "settings.ini").write_text("[Settings]\ngtk-enable-animations=false\n")
    run(binary, lambda app: exercise_automatic_close(app, home))


if __name__ == "__main__":
    main()
