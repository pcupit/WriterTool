#!/usr/bin/env python3
"""Validate the WriterOS schema, sample, and application-level sample rules."""

from __future__ import annotations

import json
import re
import runpy
import sys
from pathlib import Path, PurePosixPath

try:
    import jsonschema
except ImportError as exc:
    raise SystemExit("jsonschema 4.25.1 is required (install it in a virtual environment)") from exc

ROOT = Path(__file__).resolve().parents[1]
UUID = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$")


def validate_book(book, validator):
    validator.validate(book)
    ids: set[str] = set()
    paths: set[str] = set()
    node_count = 0

    def remember_id(value: str) -> None:
        assert UUID.fullmatch(value), f"non-canonical UUIDv4: {value}"
        assert value not in ids, f"duplicate ID: {value}"
        ids.add(value)

    def visit(node: dict[str, object], depth: int, parent_type: str) -> None:
        nonlocal node_count
        node_count += 1
        assert node_count <= 10_000
        assert depth <= 16
        node_type = str(node["type"])
        remember_id(str(node["id"]))
        assert (node_type == "page" and node["title"] == "") or str(node["title"]).strip()
        assert len(str(node["title"])) <= 200
        children = node["children"]
        assert isinstance(children, list)
        assert node_type == {"project": "section", "section": "chapter", "chapter": "page"}[parent_type]
        if node_type == "page":
            assert not children
            content = str(node["contentFile"])
            path = PurePosixPath(content)
            assert not path.is_absolute() and ".." not in path.parts and "\\" not in content
            assert content not in paths
            paths.add(content)
        for child in children:
            assert isinstance(child, dict)
            visit(child, depth + 1, node_type)

    project = book["project"]
    remember_id(project["id"])
    for root in project["children"]:
        visit(root, 1, "project")
    return node_count, paths


def main() -> int:
    schema = json.loads((ROOT / "schema" / "book.schema.json").read_text(encoding="utf-8"))
    sample = json.loads((ROOT / "sample" / "book.json").read_text(encoding="utf-8"))
    jsonschema.Draft202012Validator.check_schema(schema)
    validator = jsonschema.Draft202012Validator(schema, format_checker=jsonschema.FormatChecker())
    node_count, _ = validate_book(sample, validator)
    print(f"Draft 2020-12 schema/sample and semantic checks: PASS ({node_count} nodes)")

    generator = runpy.run_path(str(ROOT / "scripts" / "generate-bigtestbook.py"))
    files = dict(generator["book_files"]())
    book = json.loads(files.pop("book.json"))
    _, paths = validate_book(book, validator)
    project = book["project"]
    assert project["title"] == "BigTestBook"
    section, = project["children"]
    assert len(section["children"]) == 10
    assert all(len(chapter["children"]) == 80 for chapter in section["children"])
    assert set(files) == paths and len(paths) == 800
    word_counts = [len(content.decode("utf-8").split()) for content in files.values()]
    assert all(count == 250 for count in word_counts) and sum(word_counts) == 200_000
    assert len(set(files.values())) == 800
    print("BigTestBook schema and content: PASS (10 chapters, 800 pages, 200,000 words)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

