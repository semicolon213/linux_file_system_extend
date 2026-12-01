"""Drive the R4 optional preview features and their minimal-build fallbacks."""
import ctypes as ct
from pathlib import Path
import shutil
import subprocess
import sys
from zipfile import ZipFile

import gi

gi.require_version("Gdk", "3.0")

from history_interaction import diff_text, focused, label, label_has, select_file
from interaction import click, close, descendants, find, focus_window, key, named, replace_text
from interaction import run, wait
from r3_preview_interaction import png
from gi.repository import Atspi, Gdk


def make_pdf(path):
    cairo = ct.CDLL("libcairo.so.2")
    signatures = {
        "cairo_pdf_surface_create": ([ct.c_char_p, ct.c_double, ct.c_double], ct.c_void_p),
        "cairo_create": ([ct.c_void_p], ct.c_void_p),
        "cairo_set_source_rgb": ([ct.c_void_p, ct.c_double, ct.c_double, ct.c_double], None),
        "cairo_paint": ([ct.c_void_p], None),
        "cairo_show_page": ([ct.c_void_p], None),
        "cairo_destroy": ([ct.c_void_p], None),
        "cairo_surface_finish": ([ct.c_void_p], None),
        "cairo_surface_status": ([ct.c_void_p], ct.c_int),
        "cairo_surface_destroy": ([ct.c_void_p], None),
    }
    for name, (args, result) in signatures.items():
        function = getattr(cairo, name)
        function.argtypes, function.restype = args, result
    surface = cairo.cairo_pdf_surface_create(bytes(path), 595, 842)
    context = cairo.cairo_create(surface)
    for color in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
        cairo.cairo_set_source_rgb(context, *color)
        cairo.cairo_paint(context)
        cairo.cairo_show_page(context)
    cairo.cairo_destroy(context)
    cairo.cairo_surface_finish(surface)
    assert cairo.cairo_surface_status(surface) == 0
    cairo.cairo_surface_destroy(surface)


def make_document(path, paragraph):
    docx = path.suffix == ".docx"
    tag = "w:p" if docx else "text:p"
    body = "".join(f"<{tag}><w:t>{text}</w:t></{tag}>" if docx else f"<{tag}>{text}</{tag}>"
                   for text in ("unchanged first", paragraph, "unchanged last"))
    with ZipFile(path, "w") as document:
        document.writestr("word/document.xml" if docx else "content.xml",
                          f'<document xmlns:w="urn:word" xmlns:text="urn:odt">{body}</document>')


def test_documents(frame, home, available):
    for filename in ("paragraphs.docx", "paragraphs.odt"):
        select_file(frame, filename)
        label(frame, "바이너리 변경")
        make_document(home / filename, "new paragraph")
        label(frame, "v1 → v2")
        if available:
            label(frame, "문단 비교")
            text = wait("changed paragraph appears in Diff",
                        lambda: (value if "+ new paragraph" in (value := diff_text(frame))
                                 else None))
            assert "− old paragraph" in text
            assert sum(line[12:13] in ("+", "−") for line in text.splitlines()) == 2, text
            assert "unchanged first" in text and "unchanged last" in text
        else:
            label(frame, "바이너리 변경")
            assert not label_has(frame, "문단 비교")
            assert not diff_text(frame)
    select_file(frame, "paragraphs.docx")
    (home / "paragraphs.docx").write_bytes(b"PK\x03\x04\x00damaged")
    label(frame, "v2 → v3")
    if available:
        label(frame, "문서 내용을 읽지 못해 바이트로 비교합니다:")
    label(frame, "바이너리 변경")
    assert not diff_text(frame)


def test_archive(frame, available):
    select_file(frame, "contents.zip")
    click(find(frame, "미리보기"))
    if not available:
        find(frame, "HEX", Atspi.Role.TEXT)
        assert not label_has(frame, "압축 목록")
        return

    def table():
        return find(frame, "압축 파일 목록: contents.zip, 6개")

    def activate(index, expected):
        cell = table().get_table_iface().get_accessible_at(index, 0)
        assert expected in [cell.get_name(), *(child.get_name() for child in descendants(cell))]
        click(cell)
        key("Return")

    label(frame, "ZIP")
    activate(0, "../evil")
    label(frame, "이 항목은 열지 않습니다: 위험한 경로: 상위 경로(..)")
    assert not named(frame, "압축 목록으로 돌아가기")
    assert "상위 경로(..)" in table().get_description()
    activate(1, "folder/")
    assert not named(frame, "압축 목록으로 돌아가기")
    activate(2, "folder/entry.txt")
    assert "archive text" in Atspi.Text.get_text(find(frame, "파일 내용", Atspi.Role.TEXT), 0, -1)
    click(find(frame, "압축 목록으로 돌아가기"))
    activate(3, "pixel.png")
    find(frame, "이미지 미리보기: pixel.png, 32×16")
    click(find(frame, "압축 목록으로 돌아가기"))
    activate(4, "table.csv")
    find(frame, "CSV 표: table.csv, 2행 2열")
    click(find(frame, "첫 행은 머리글"))
    assert named(frame, "압축 목록으로 돌아가기")
    click(find(frame, "압축 목록으로 돌아가기"))
    activate(5, "bytes.bin")
    label(frame, "페이지 1 / 2")
    click(find(frame, "다음 64 KiB"))
    label(frame, "페이지 2 / 2")
    assert Atspi.Text.get_text(find(frame, "HEX", Atspi.Role.TEXT), 0, -1).startswith("00010000:")


def test_source(frame, available):
    for filename, language in (("highlight.cpp", "C++"), ("highlight.py", "Python"),
                               ("highlight.md", "Markdown"), ("unknown.filescope-test", "")):
        select_file(frame, filename)
        view = find(frame, "파일 내용", Atspi.Role.TEXT)
        wait("selected text replaces the previous editor buffer",
             lambda: filename in Atspi.Text.get_text(view, 0, -1))
        if available and language:
            label(frame, language)
        else:
            assert not any(label_has(frame, name) for name in ("C++", "Python", "Markdown"))


def test_pdf(app, frame, available, encrypted):
    select_file(frame, "sample.pdf")
    if not available:
        find(frame, "HEX", Atspi.Role.TEXT)
        assert not label_has(frame, "PDF")
        assert not named(frame, "다음 페이지")
        return

    def page(root, n, filename="sample.pdf"):
        return find(root, f"PDF 미리보기: {filename}, 3쪽 중 {n}쪽")

    def pixel_matches(well, channel):
        extent = well.get_component_iface().get_extents(Atspi.CoordType.SCREEN)
        if extent.width <= 1 or extent.height <= 1:
            return False
        image = Gdk.pixbuf_get_from_window(Gdk.get_default_root_window(),
                                           extent.x + extent.width // 2,
                                           extent.y + extent.height // 2, 1, 1)
        return image and image.get_pixels()[:3] == bytes(
            255 if i == channel else 0 for i in range(3))

    first = page(frame, 1)
    wait("first PDF page paints red", lambda: pixel_matches(first, 0))
    label(frame, "A4")
    click(find(frame, "다음 페이지"))
    second = page(frame, 2)
    wait("second PDF page paints green", lambda: pixel_matches(second, 1))
    click(find(frame, "이전 페이지"))
    page(frame, 1)
    click(find(frame, "1 / 3", Atspi.Role.PUSH_BUTTON))
    entry = find(frame, "페이지 번호로 이동")
    replace_text(entry, "3")
    key("Return")
    third = page(frame, 3)
    wait("third PDF page paints blue", lambda: pixel_matches(third, 2))
    assert third.get_component_iface().grab_focus()
    key("Home")
    first = page(frame, 1)
    wait("PDF well regains keyboard focus after rendering", lambda: focused(first))
    key("Page_Down")
    page(frame, 2)
    select_file(frame, "signature-only.data")
    page(frame, 1, "signature-only.data")
    select_file(frame, "too-large.pdf")
    label(frame, "PDF가 커서 미리 보지 않습니다")
    if encrypted:
        select_file(frame, "encrypted.pdf")
        label(frame, "암호로 보호된 PDF입니다")
        find(frame, "기본 프로그램으로 열기")
    files = select_file(frame, "sample.pdf")
    assert files.get_component_iface().grab_focus()
    key("space")
    quick = find(app, "Quick Look — sample.pdf", Atspi.Role.FRAME)
    focus_window(quick)
    page(quick, 1)
    click(find(quick, "다음 페이지"))
    page(quick, 2)
    key("Escape")
    wait("Quick Look closes", lambda: not named(app, "Quick Look — sample.pdf"))


def main():
    home = Path(sys.argv[2]) / "home"
    binary = Path(sys.argv[1]).resolve()
    libraries = subprocess.check_output(["ldd", str(binary)], text=True)
    archive = "libarchive.so" in libraries
    source = "libgtksourceview-4.so" in libraries
    poppler = "libpoppler-glib.so" in libraries
    if binary.parent.name == "minimal":
        assert not (archive or source or poppler), libraries
    for filename in ("paragraphs.docx", "paragraphs.odt"):
        make_document(home / filename, "old paragraph")
    png(home / "fixture.png", 32, 16)
    with ZipFile(home / "contents.zip", "w") as package:
        package.writestr("../evil", "must never open")
        package.writestr("folder/", "")
        package.writestr("folder/entry.txt", "archive text")
        package.write(home / "fixture.png", "pixel.png")
        package.writestr("table.csv", "heading,value\none,two\n")
        package.writestr("bytes.bin", bytes(range(256)) * 257)
    (home / "fixture.png").unlink()
    for filename, text in (("highlight.cpp", "int main() {}"), ("highlight.py", "def demo(): pass"),
                           ("highlight.md", "# Heading"), ("unknown.filescope-test", "Plain text")):
        (home / filename).write_text(f"{text}\n{filename}\n")
    make_pdf(home / "sample.pdf")
    shutil.copyfile(home / "sample.pdf", home / "signature-only.data")
    with (home / "too-large.pdf").open("wb") as stream:
        stream.write(b"%PDF-")
        stream.truncate(64 * 1024 * 1024 + 1)
    encrypted = poppler and shutil.which("qpdf")
    if encrypted:
        subprocess.run([encrypted, "--encrypt", "secret", "secret", "256", "--",
                        str(home / "sample.pdf"), str(home / "encrypted.pdf")], check=True)

    def exercise(app):
        frame = find(app, "FileScope", Atspi.Role.FRAME)
        if not named(frame, "변경 내용"):
            click(find(frame, "변경 내용 패널"))
        test_documents(frame, home, archive)
        test_archive(frame, archive)
        test_source(frame, source)
        test_pdf(app, frame, poppler, encrypted)
        close(app)
        print(f"PASS R4 optional previews (archive={archive}, source={source}, pdf={poppler})",
              flush=True)
        if poppler and not encrypted:
            print("NOT_RUN encrypted PDF fixture (qpdf unavailable)", flush=True)

    run(str(binary), exercise)


if __name__ == "__main__":
    main()
