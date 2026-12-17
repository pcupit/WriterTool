"""Write a ZIP or Word document from the book on descriptor 3 to stdout."""

import html
import json
import os
import shutil
import stat
import sys
import zipfile

WORD = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
PACKAGE = "http://schemas.openxmlformats.org/package/2006"
RELATIONS = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
PART_TYPE = "application/vnd.openxmlformats-officedocument.wordprocessingml"
XML_DECLARATION = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
INVALID_XML = {value: "\ufffd" for value in (*range(9), 11, 12, *range(14, 32), 0xFFFE, 0xFFFF)}


def copy_book(output):
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as archive:
        for folder, directories, files, parent in os.fwalk(".", dir_fd=3, follow_symlinks=False, onerror=fail):
            directories.sort()
            for name in directories:
                if not stat.S_ISDIR(os.stat(name, dir_fd=parent, follow_symlinks=False).st_mode):
                    raise ValueError(f"Cannot archive a linked directory: {name}")
            if folder != ".":
                archive.mkdir(folder.removeprefix("./"))
            for name in sorted(files):
                if name.startswith(".tmp-"):
                    continue
                descriptor = os.open(name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=parent)
                with os.fdopen(descriptor, "rb") as source:
                    if not stat.S_ISREG(os.fstat(source.fileno()).st_mode):
                        raise ValueError(f"Cannot archive a special file: {name}")
                    entry = os.path.join(folder, name).removeprefix("./")
                    with archive.open(entry, "w", force_zip64=True) as target:
                        shutil.copyfileobj(source, target)


def fail(error):
    raise error


def read_text(directory, name):
    flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
    with os.fdopen(os.open(name, flags, dir_fd=directory), encoding="utf-8") as source:
        if not stat.S_ISREG(os.fstat(source.fileno()).st_mode):
            raise ValueError(f"Cannot read a special file: {name}")
        return source.read()


def write_xml(stream, text):
    stream.write(text.encode("utf-8"))


def paragraph(stream, text, style=None):
    properties = f'<w:pPr><w:pStyle w:val="{style}"/></w:pPr>' if style else ""
    pieces = (f'<w:t xml:space="preserve">{html.escape(part.translate(INVALID_XML), quote=False)}</w:t>'
              for part in text.split("\t"))
    write_xml(stream, f'<w:p>{properties}<w:r>{"<w:tab/>".join(pieces)}</w:r></w:p>')


def heading(stream, kind, number, node, style):
    title = node["title"]
    paragraph(stream, f"{kind} {number}" + (f" — {title}" if title else ""), style)


def relationships(target, kind):
    return (f'{XML_DECLARATION}<Relationships xmlns="{PACKAGE}/relationships">'
            f'<Relationship Id="rId1" Type="{RELATIONS}/{kind}" Target="{target}"/></Relationships>')


def styles():
    output = [f'{XML_DECLARATION}<w:styles xmlns:w="{WORD}">',
              '<w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/></w:style>']
    for label, name, size, depth in (("Title", "Title", 44, None), ("Heading1", "heading 1", 36, 0),
                                     ("Heading2", "heading 2", 30, 1), ("Heading3", "heading 3", 26, 2)):
        outline = f'<w:outlineLvl w:val="{depth}"/>' if depth is not None else ""
        output.append(f'<w:style w:type="paragraph" w:styleId="{label}"><w:name w:val="{name}"/>'
                      f'<w:basedOn w:val="Normal"/><w:next w:val="Normal"/><w:qFormat/>'
                      f'<w:pPr><w:keepNext/><w:spacing w:before="240" w:after="120"/>{outline}</w:pPr>'
                      f'<w:rPr><w:b/><w:sz w:val="{size}"/></w:rPr></w:style>')
    return "".join(output) + "</w:styles>"


def write_word(output):
    book = json.loads(read_text(3, "book.json"))["project"]
    pages_flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    try:
        pages = os.open("pages", pages_flags, dir_fd=3)
    except FileNotFoundError:
        pages = None
    try:
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as document:
            document.writestr("[Content_Types].xml", f'{XML_DECLARATION}<Types xmlns="{PACKAGE}/content-types">'
                              f'<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                              f'<Override PartName="/word/document.xml" ContentType="{PART_TYPE}.document.main+xml"/>'
                              f'<Override PartName="/word/styles.xml" ContentType="{PART_TYPE}.styles+xml"/></Types>')
            document.writestr("_rels/.rels", relationships("word/document.xml", "officeDocument"))
            document.writestr("word/_rels/document.xml.rels", relationships("styles.xml", "styles"))
            document.writestr("word/styles.xml", styles())
            with document.open("word/document.xml", "w", force_zip64=True) as stream:
                write_xml(stream, f'{XML_DECLARATION}<w:document xmlns:w="{WORD}"><w:body>')
                paragraph(stream, book["title"], "Title")
                chapter_number = 0
                page_number = 0
                for section_number, section in enumerate(book["children"], start=1):
                    heading(stream, "Section", section_number, section, "Heading1")
                    for chapter in section["children"]:
                        chapter_number += 1
                        heading(stream, "Chapter", chapter_number, chapter, "Heading2")
                        for page in chapter["children"]:
                            page_number += 1
                            heading(stream, "Page", page_number, page, "Heading3")
                            if pages is None:
                                continue
                            name = page["contentFile"].removeprefix("pages/")
                            if "/" in name or "\\" in name or name in ("", ".", ".."):
                                raise ValueError("Invalid page path in book")
                            for candidate in (name + ".draft", name):
                                try:
                                    text = read_text(pages, candidate)
                                    break
                                except FileNotFoundError:
                                    text = ""
                            for line in text.split("\n"):
                                paragraph(stream, line)
                write_xml(stream, "</w:body></w:document>")
    finally:
        if pages is not None:
            os.close(pages)


with os.fdopen(os.dup(1), "w+b") as destination:
    if sys.argv[1] == "docx":
        write_word(destination)
    else:
        copy_book(destination)
