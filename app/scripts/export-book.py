"""Write a ZIP or Word document from the book on descriptor 3 to stdout."""

import html
import json
import os
import resource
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


MAX_BOOK_BYTES = 64 * 1024 * 1024


def copy_book(output):
    with os.fdopen(os.dup(3), "rb") as source:
        status = os.fstat(source.fileno())
        if not stat.S_ISREG(status.st_mode) or status.st_size > MAX_BOOK_BYTES:
            raise ValueError("Invalid book.json")
        with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as archive:
            with archive.open("book.json", "w") as target:
                shutil.copyfileobj(source, target)


def unpack_book(output):
    # Keep malformed ZIP directory metadata within the import subprocess's memory budget.
    memory_limit = 256 * 1024 * 1024
    resource.setrlimit(resource.RLIMIT_AS, (memory_limit, memory_limit))
    with os.fdopen(os.dup(3), "rb") as source:
        with zipfile.ZipFile(source) as archive:
            entries = archive.infolist()
            if len(entries) != 1 or entries[0].filename != "book.json" or entries[0].file_size > MAX_BOOK_BYTES:
                raise ValueError("A WriterOS ZIP must contain only book.json")
            with archive.open(entries[0]) as manuscript:
                shutil.copyfileobj(manuscript, output, length=128 * 1024)
                if output.tell() != entries[0].file_size:
                    raise ValueError("Invalid archived book size")


def read_book():
    with os.fdopen(os.dup(3), encoding="utf-8") as source:
        metadata = os.fstat(source.fileno())
        if not stat.S_ISREG(metadata.st_mode) or metadata.st_size > MAX_BOOK_BYTES:
            raise ValueError("Invalid book.json")
        return json.loads(source.read(MAX_BOOK_BYTES + 1))["project"]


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
    book = read_book()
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
                        for line in page["text"].split("\n"):
                            paragraph(stream, line)
            write_xml(stream, "</w:body></w:document>")

with os.fdopen(os.dup(1), "w+b") as destination:
    if sys.argv[1] == "docx":
        write_word(destination)
    elif sys.argv[1] == "zip":
        copy_book(destination)
    elif sys.argv[1] == "unzip":
        unpack_book(destination)
    else:
        raise ValueError("Unknown book archive operation")
