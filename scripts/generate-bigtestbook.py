#!/usr/bin/env python3
"""Generate the deterministic BigTestBook fixture in the native WriterOS format."""

import argparse
import json
from pathlib import Path
import random
import uuid
import zipfile


TITLE = "BigTestBook"
CHAPTERS = 10
PAGES_PER_CHAPTER = 80
WORDS_PER_PARAGRAPH = 50
PARAGRAPHS_PER_PAGE = 5
TIMESTAMP = "2026-12-09T00:00:00Z"
ARCHIVE_TIMESTAMP = (2026, 12, 9, 0, 0, 0)
VOCABULARY = """
    acorn after alder along amber anchor antler apple arch arrow autumn awake
    balance barley basin basket beach beech bell berry birch blanket bloom blue
    board boat bottle branch bread bridge bright brook brush bucket butter
    candle canvas canyon cedar cellar chalk chapter cherry circle clear cliff
    clock cloud clover coast copper cottage crane creek crown crystal current
    curtain daisy dawn deer deep delta dew distant dome door dove drift dune
    early earth echo edge elm ember evening fall fern field finch flame flask
    flax flicker floating floor flush forest forge fountain fox frame fresh
    frost garden gate gather gentle glass glint goat gold grain grass gravel
    green grove harbor harvest hazel hearth hedge heron hill hollow honey
    horizon house hush ink iron island ivy jasmine jar jewel journey kettle
    key kiln lake lantern lark leaf leather ledge lemon letter light lilac
    lily linen little locket long maple marble marsh meadow melon mist moon
    moss moth mountain muse nest net nickel night north note oak ocean olive
    onion open orange orchard orchid otter over owl pale paper pasture path
    peach pear pebble pepper petal pier pine planet plank plum pocket pond
    poplar poppy porch pottery prairie quartz quilt quiet rain raven reed reef
    ribbon ridge river road robin roof root rope rose round rowan rust sable
    saddle sail salt sand scarf seal seed shadow shell shore silver sky slate
    slow small snow soft song south sparrow spark spring spruce stag star steam
    steel still stone storm stream summer sun swallow swift table tall tea
    thorn thread tide timber tin tower trail tray tree trout tulip valley vine
    violet wake wall walnut water wave wax way west wheat wheel white willow
    wind window winter wire wood wool wren yard yellow yew young zinc
""".split()


def book_files():
    ids = random.Random(4)
    words = random.Random(200000)

    def new_id():
        return str(uuid.UUID(int=ids.getrandbits(128), version=4))

    section = {"id": new_id(), "type": "section", "title": "Test book", "children": []}
    project = {"id": new_id(), "title": TITLE, "createdUtc": TIMESTAMP,
               "modifiedUtc": TIMESTAMP, "children": [section]}
    for chapter_number in range(1, CHAPTERS + 1):
        chapter = {"id": new_id(), "type": "chapter", "title": f"{chapter_number}", "children": []}
        section["children"].append(chapter)
        for _ in range(PAGES_PER_CHAPTER):
            page_id = new_id()
            filename = f"pages/{page_id}.md"
            chapter["children"].append({"id": page_id, "type": "page", "title": "",
                                        "contentFile": filename, "children": []})
            paragraphs = [" ".join(VOCABULARY[int(words.random() * len(VOCABULARY))]
                                   for _ in range(WORDS_PER_PARAGRAPH))
                          for _ in range(PARAGRAPHS_PER_PAGE)]
            yield filename, ("\n\n".join(paragraphs) + "\n").encode("utf-8")

    book = {"format": "writeros-book", "version": 3, "project": project}
    yield "book.json", (json.dumps(book, indent=2) + "\n").encode("utf-8")


def write_fixture(destination, files):
    (destination / "pages").mkdir(parents=True, exist_ok=True)
    for filename, content in files:
        path = destination / filename
        try:
            with path.open("xb") as stream:
                stream.write(content)
        except FileExistsError:
            if path.read_bytes() != content:
                raise SystemExit(f"File contains different content: {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="directory for book.json and pages")
    parser.add_argument("--archive", type=Path, help="optional new ZIP of the project")
    args = parser.parse_args()
    files = list(book_files())
    write_fixture(args.destination, files)
    if args.archive is not None:
        args.archive.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.archive, "x") as archive:
            for filename, content in files:
                entry = zipfile.ZipInfo(f"{TITLE}/{filename}", ARCHIVE_TIMESTAMP)
                archive.writestr(entry, content, compress_type=zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    main()
