# Write a book in WriterOS

## Open a book and start typing

On first boot, the centred password dialog asks you to create and confirm a password. WriterOS remembers it for later sign-ins. Use the same password and the account name `writeros` when connecting to file sharing on an internal installation. Each boot drive has its own account file. Direct access to the Windows-readable data volume still exposes the book files.

After sign-in, the WriterOS splash grows a flowering vine across the title panel for 10 seconds by default. The branches can cross the lettering as they grow. To change the duration, edit `splashSeconds` in the drive’s `settings.json` before starting WriterOS. Use a whole number from 1 to 60.

The left pane shows your **Books** when no book is open. Select a book and press **Enter**, or use **Book → Open**. Use **Book → Create** to name a new book. The bundled **My Book** is a small example and **BigTestBook** is a generated 200,000-word sample for trying a large manuscript.

Inside a book, the left pane becomes the **Organizer**. Expand a section or chapter, choose a page, and click the editor or press **Enter**. The title and summary sit above the text. The word and character counts appear below it.

Use **Structure** or the Organizer’s context menu to add, rename, move, or edit summaries. Sections sit at book level, chapters under sections, and pages under chapters. Numbering follows the order of the manuscript. Deleting an entry with children also removes those children after confirmation.

To move Organizer entries, use **Cut** in **Edit** or the right-click menu, select a destination, and choose **Paste**. Paste pages into a chapter, chapters into a section, and sections after another section. You can cut or copy multiple items of the same type. Cut holds the selection until you paste, and you can undo the completed move in **Structure**.

The toolbar appears below the menus when a book is open. Click an item in the Organizer to record a visit. In the **Navigation** group, **Prev** and **Next** step through that book’s visits, and **Curr** returns to the most recent one. A green name marks a page whose text was edited this session, or a chapter or section containing such a page.

For a new empty book, choose **Structure → Add Section**, then select that section and choose **Add Chapter**. Select the chapter and choose **Add Page**. You can leave item names blank and work with just the automatic numbering.

![Book library showing the two generated examples](screenshots/book-library.png)

## Editing and finding text

- **Ctrl+S** saves. Autosave also records page and Organizer edits, and WriterOS remembers your page and caret when you reopen a book.
- **F4** toggles the page preview. The editor stores plain UTF-8 text and supports Markdown source.
- Select text and use the **Markdown** button beside the page heading, or right-click in the editor and choose **Format Markdown**. The same choices include bold, italic, code, links, headings, quotes, and lists. Use **Ctrl+Z** to undo a formatting action.
- **Ctrl+F** opens Find. Choose the search scope in the dialog. The Organizer and editor context menus also let you start from the current selection. Search can use regular expressions, and Replace offers review or automatic replacement.
- Use **View** to choose editor fonts and size. Use the **Pomodoro** menu to set a focus interval and a break. The toolbar's **Pomodoro** group has **Start**, **Pause** or **Resume**, and **Stop**. **F5**, **F6**, and **F8** run the same actions.
- Double-click a word to select it for cutting or copying. Use **Edit → Undo** and **Edit → Redo** to step through text edits anywhere in the open book. In the editor, **Ctrl+Z** and **Ctrl+Y** do the same. In the Organizer, those shortcuts undo and redo structure changes.
- Use **File → Close Book** to return to the library. When you reopen the book during the same Linux boot, it still has its visit history, green highlights, and text undo and redo history. Linux reboot starts a fresh session.

## Interface colours

Choose **View → Interface colours** from Books or while editing. Click a hex colour or its swatch to open the red, green, and blue sliders. You can also type a hex value such as `#243246` in the picker. Choose **Use colour** to return to the setup.

To keep the current choices under a new name, type a name in **New setup name** and select **Add setup**. To reset a built-in setup, select **WriterOS defaults**, **Warm paper**, or **Night**, then choose **Restore original**. **Save colours** applies the selected setup and keeps your changes across reboots.

## Back up and recover

Books live in the `Books` folder on **WriterOS Data** on the device that booted WriterOS. Keep backups on a different drive.

- **File → Export as ZIP** packages the complete current `book.json`. To include snapshot history, copy the whole book folder with WriterOS shut down. Choose an external USB drive and eject it from the success dialog before unplugging it.
- **File → Save snapshot** records a version inside the book. **File → Version history** lets you restore a snapshot after confirming that it will replace the current version. Export a ZIP before restoring if you want a separate record of the present version.
- To edit a manuscript elsewhere, choose **File → Export as Markdown**. In your text editor, edit the prose below each page’s JSON comment. Keep the comments in place, including the book JSON at the end. Copy the file into **Incoming** and choose **Book → Import book** from the library. WriterOS opens the result as a separate book. Word and HTML exports are for reading and sharing.
- After an interrupted save, WriterOS can recover edits from the current boot or offer its previous valid book file. If storage errors continue, shut down, preserve a copy of the volume, and use the read-only recovery entry. [Troubleshooting](troubleshooting.md)

### Connect to the local network

On an internal installation, plug in Ethernet and WriterOS requests an address from your router. To join Wi-Fi, choose **Tools → Wi-Fi settings**, enter the network name and WPA2 or WPA3 Personal password, then choose **Save and connect**. WriterOS reconnects after sign-in on subsequent boots. Return to the same dialog to change the saved details or disable Wi-Fi. The profile belongs to the drive you booted from, and direct access to that drive exposes its settings.

The Ethernet and Wi-Fi icons at the upper right turn green once the respective connection has an IPv4 address. Gray means the connection has no address yet.

### Transfer files over Wi-Fi or Ethernet

1. Start an internal installation and connect it to your local network. Your other computer can use Wi-Fi or Ethernet on the same network.
2. Choose **Tools → Network sharing → Start sharing**. The panel shows the Windows Explorer paths for each active connection.
3. In Windows Explorer’s address bar, enter a path shown in WriterOS, such as `\\192.168.1.42\Books`. Sign in as `writeros` with your WriterOS password. Copy from **Books** or **Exports**. Choose internal storage in WriterOS to place a new export in **Exports**.
4. Copy a WriterOS ZIP, JSON, or Markdown file into **Incoming**. Close the current book and choose **Book → Import book**.
5. Choose **Stop sharing** when you finish. Shutting down also stops sharing.

Use **File → Shut down** or **Ctrl+Q** before disconnecting the system drive. The **Eject USB** button after an external export is for the separate export drive.

## Optional command shell

**Tools → Command shell** or **Ctrl+F12** opens an offline Bash shell under the `writeros` account. Type `exit` or press **Alt+F1** to return. If you edit manuscript files outside the app, WriterOS checks for changes and asks you to reload before you overwrite them. [Milestone 11 controls](MILESTONE_11.md)
