# Manuscript files and storage

WriterOS uses a Windows-readable NTFS data volume labelled **WriterOS Data**. In the running system it is mounted at `/data`. A bootable USB and an internal installation each have a separate data volume.

```text
WriterOS Data/
  Books/
    Book Name/
      book.json
      pages/
        <UUID>.md
      Snapshots/
  exports/
  settings.json
```

`book.json` is UTF-8 JSON in WriterOS book format version 3. It contains the book ID, section and chapter tree, page file references, names, summaries, and reading or editing location. UUIDs remain stable through renaming and reordering. Array order defines the order of children. The application enforces additional constraints beyond the [JSON schema](../schema/book.schema.json).

Page files use UTF-8 plain text with Markdown conventions. WriterOS can retain temporary `.draft` files for recovery and a last-known-good JSON backup. Snapshots live under the book folder and hold versions of the tree and page text. `settings.json` stores device-wide preferences and the last-open book.

Organizer visits, green edit highlights, and text undo and redo belong to the current Linux boot. WriterOS records this state on the temporary `/run` filesystem so it survives an application restart. It clears on reboot and stays outside the book folder and ZIP exports.

Copy the whole book folder to preserve both the manuscript and its organisation. ZIP exports contain the complete bundle. Markdown, HTML, and Word exports present the book as a single document. Export files go to the selected USB drive’s root or to `exports/` on **WriterOS Data**. Keep WriterOS shut down or the book closed while copying a live book folder.
