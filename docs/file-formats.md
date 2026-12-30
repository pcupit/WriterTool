# Manuscript files and storage

WriterOS uses a Windows-readable NTFS data volume labelled **WriterOS Data**. In the running system it is mounted at `/data`. A bootable USB and an internal installation each have a separate data volume.

```text
WriterOS Data/
  Books/
    Book Name/
      book.json
      Snapshots/
        <snapshot ID>/
          book.json
  exports/
  Incoming/
  settings.json
```

`book.json` is UTF-8 JSON in WriterOS book format version 4. It contains the book ID, section and chapter tree, each page’s `text`, names, summaries, and editor location. UUIDs remain stable through renaming and reordering. Arrays define the order of children. Page text accepts up to 64 KiB of UTF-8. A book JSON file can be up to 64 MiB. See the [JSON schema](../schema/book.schema.json).

On the first save of a version 2 or 3 book, WriterOS reads the legacy page files and any recovered page drafts. It publishes the complete version 4 file atomically and retains the old manifest as `book.json.legacy` alongside the legacy `pages/` directory for recovery. Opening an older snapshot also reads its legacy page files. Each new snapshot is a complete book JSON. The last-known-good copy is `.book.json.bak`. The current boot’s edit recovery journal lives on `/run`. Device preferences and the last-open book live in `settings.json`.

Organizer visits, green edit highlights, and text undo and redo belong to the current Linux boot. WriterOS records this state on the temporary `/run` filesystem so it survives an application restart. It clears on reboot and stays outside the book folder and ZIP exports.

ZIP contains one `book.json`. Copy the whole book folder while WriterOS is shut down if you also need the snapshot history and migration backups. Export files go to the selected USB drive or to `exports/` on **WriterOS Data**.

## Round-trip Markdown

Each page begins with a one-line JSON comment containing its ID, page number, title, and optional synopsis. Edit the Markdown text that follows. The final `<!-- writeros-book-v2` comment contains the book and Organizer metadata, including the section and chapter names and the ordered page IDs. Page names and summaries come from the comments above the pages. Keep the page blocks in their original order and retain the final comment.

The export uses UTF-8 and Windows CRLF line endings. Plain prose wraps near 76 characters without breaking words. Headings, indented lines, fenced code, and other Markdown syntax retain their line breaks. A generated wrap ends with the space or tab specified in that page’s `wrap` field. WriterOS joins marked lines on import and keeps unmarked line breaks. If your external editor trims trailing whitespace, the file remains importable and the trimmed wrap lines remain separate lines. A backslash quotes a manuscript line beginning with `<!-- writeros-`.

WriterOS also imports the earlier Markdown format with a fenced book header and separate end-of-page markers. HTML and Word contain reading text and headings.

**Book → Import book** accepts version 4 JSON, WriterOS Markdown, and single-book ZIP. It assigns a new book ID and preserves the section, chapter, and page IDs within that copy. Its default folder is `Incoming` on **WriterOS Data**.

## Interface colours

`settings.json` stores the six interface colours under `colours` as `#RRGGBB` strings. The keys are `menuBackground`, `menuText`, `organizerBackground`, `organizerText`, `editorBackground`, and `editorText`. Missing or invalid values use the default colour for that field.

`colourPreset` records the selected setup by name. `colourPresets` contains overrides for built-in setups. `customColourPresets` holds up to 16 named setups. Both objects map setup names to the same six colour keys. Restoring a built-in setup removes its overrides when you save.

`splashSeconds` accepts whole numbers from 1 to 60 and defaults to 10 when absent or invalid.
