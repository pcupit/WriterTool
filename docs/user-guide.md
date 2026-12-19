# Write a book in WriterOS

## Open a book and start typing

The left pane shows your **Books** when no book is open. Select a book and press **Enter**, or use **Book → Open**. Use **Book → Create** to name a new book. The bundled **My Book** is a small example and **BigTestBook** is a generated 200,000-word sample for trying a large manuscript.

Inside a book, the left pane becomes the **Organizer**. Expand a section or chapter, choose a page, and click the editor or press **Enter**. The title and summary sit above the text. The word and character counts appear below it.

Use **Structure** or the Organizer’s context menu to add, rename, move, or edit summaries. Sections sit at book level, chapters under sections, and pages under chapters. Numbering follows the order of the manuscript. Select multiple entries for compatible cut, copy, and paste operations from **Edit** or the Organizer’s context menu. Deleting an entry with children also removes those children after confirmation.

Click an item in the Organizer to record a visit. **Prev** and **Next** step through that book’s visits, and **Curr** returns to the most recent one. A green name marks a page whose text was edited this session, or a chapter or section containing such a page.

For a new empty book, choose **Structure → Add Section**, then select that section and choose **Add Chapter**. Select the chapter and choose **Add Page**. You can leave item names blank and work with just the automatic numbering.

![Book library showing the two generated examples](screenshots/book-library.png)

## Editing and finding text

- **Ctrl+S** saves. Autosave also records page and Organizer edits, and WriterOS remembers your page and caret when you reopen a book.
- **F4** toggles the page preview. The editor stores plain UTF-8 text and supports Markdown source.
- **Ctrl+F** opens Find. Choose the search scope in the dialog. The Organizer and editor context menus also let you start from the current selection. Search can use regular expressions, and Replace offers review or automatic replacement.
- Use **View** to choose editor fonts and size. Use **Pomodoro** to set a focus interval and a break. **F5** starts the timer, **F6** pauses, and **F8** stops it.
- Double-click a word to select it for cutting or copying. Use **Edit → Undo** and **Edit → Redo** to step through text edits anywhere in the open book. In the editor, **Ctrl+Z** and **Ctrl+Y** do the same. In the Organizer, those shortcuts undo and redo structure changes.
- Use **File → Close Book** to return to the library. When you reopen the book during the same Linux boot, it still has its visit history, green highlights, and text undo and redo history. Linux reboot starts a fresh session.

## Back up and recover

Books live in the `Books` folder on **WriterOS Data** on the device that booted WriterOS. Keep backups on a different drive.

- **File → Export as ZIP** packages the complete book with its page files and snapshots. Choose an external USB drive and eject it from the success dialog before unplugging it. Markdown, HTML, and Word exports are single-file reading or editing copies.
- **File → Save snapshot** records a version inside the book. **File → Version history** lets you restore a snapshot after confirming that it will replace the current version. Export a ZIP before restoring if you want a separate record of the present version.
- You can also copy the entire book folder with WriterOS shut down. To recover a ZIP by file copy, first make a separate export or copy of any current folder of the same name. Extract the backup as its own folder under `Books` on **WriterOS Data**. The immediate contents should include `book.json` and `pages/`. Avoid loading two copies of the same book ID in one library.
- After an interrupted save, WriterOS can recognise recovery drafts or offer the previous valid book metadata. If storage errors continue, shut down, preserve a copy of the volume, and use the read-only recovery entry. [Troubleshooting](troubleshooting.md)

Use **File → Shut down** or **Ctrl+Q** before disconnecting the system drive. The **Eject USB** button after an external export is for the separate export drive.

## Optional command shell

**Tools → Command shell** or **Ctrl+F12** opens an offline Bash shell under the `writeros` account. Type `exit` or press **Alt+F1** to return. If you edit manuscript files outside the app, WriterOS checks for changes and asks you to reload before you overwrite them. [Milestone 11 controls](MILESTONE_11.md)
