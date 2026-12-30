# WriterOS test plan

See the [Milestone 15 checklist](docs/MILESTONE_15.md#thinkpad-11e-checklist) for sign-in, wired sharing, single-file books, and the current physical hardware checks.

## 1. Test principles

- Test the model and persistence independently of LVGL.
- Treat QEMU as integration evidence, not proof of ThinkPad compatibility.
- Test the production image, not only a debug/host build.
- Preserve exact commands, versions, logs, screenshots, measurements, and failures.
- Never write to a physical block device. All automated target tests use a regular disk-image file under `out/`.

## 2. Required environments

| Environment | Purpose | Required for Milestone 1 |
|---|---|---|
| Linux/WSL2 host, GCC/Clang, CMake, CTest | model/persistence/unit tests | yes |
| Buildroot 2025.02.20 LTS host | full cross-build | yes |
| QEMU x86_64 + OVMF | UEFI/graphics/input/persistence integration | yes |
| ThinkPad 11e, exact generation recorded | physical DRM/input/performance | yes for final hardware acceptance; may be explicitly pending |

Before hardware work, record firmware mode/version, CPU, RAM, GPU (`lspci`), storage controller, input devices, panel mode, and exact model. Do not record serial numbers in public logs.

## 3. Host automated tests

### Schema/sample

- Validate `schema/book.schema.json` against Draft 2020-12.
- Validate `sample/book.json` against the schema.
- Check every sample UUID is unique/canonical.
- Check nesting semantics and unique `contentFile` paths.

### Model operations

- Parse sample; assert exact preorder titles/types/count.
- Add permitted node at root/section/chapter and reject add under page.
- Rename preserves ID, children, order, and content path.
- Move up/down changes only sibling order; boundaries are no-ops/errors.
- Delete removes exact subtree and leaves no dangling selection/model pointer.
- Cancellation performs no mutation.
- IDs survive serialise/parse and repeated saves.
- UUID generator sets version and RFC 4122 variant bits and handles entropy failure.
- Depth 16 and 10,000 nodes accepted; depth 17 and 10,001 rejected without leaks/stack overflow.
- Unicode titles, 200 scalar values, whitespace-only, invalid UTF-8, embedded NUL, and long input cases.

### Validation negatives

Fixtures shall cover malformed JSON, wrong format/version, missing properties, unknown properties, invalid UUID, duplicate ID, duplicate content path, page children, chapter containing chapter/section, absolute path, `..`, backslash/drive path, depth/count/size overflow, and invalid UTF-8.

Every rejection returns a stable error code plus useful path/message and does not partially replace the active model.

### Persistence/fault injection

Use a temporary directory on one filesystem. Inject failure at open, write (including short write), temp `fsync`, backup create/rename, primary rename, and directory `fsync`.

Assertions:

- before primary rename, the original primary bytes remain unchanged and valid;
- after reported success, primary parses and exactly matches the model;
- dirty state clears only on durable success;
- temp files are cleaned when safe;
- backup remains valid;
- corrupt primary is preserved and explicit backup recovery works;
- symlink destinations and unsafe paths are rejected;
- permissions are restrictive.

Run with ASan and UBSan under GCC or Clang. Run Valgrind if available, but do not substitute it for sanitizers.

## 4. Host UI checks

An SDL host preview is optional but recommended. It is never included in production.

At 1024x600, 1280x720, 1366x768, and 1920x1080:

- compare layout with `docs/UI_SPEC.md`;
- exercise mouse and keyboard-only paths;
- verify tab/focus order and modal focus trap;
- test long/Unicode titles and deep indentation;
- test empty project, maximum visible rows, error banner, read-only state;
- capture at least one screenshot per reference resolution.

## 5. Build and static audits

From a clean output directory:

1. fetch/verify pinned Buildroot and LVGL sources;
2. apply `writeros_x86_64_defconfig` and build;
3. repeat using a clean directory or reproducibility job;
4. run Buildroot legal-info and package manifest generation;
5. record image checksum and size.

Audits:

- `make savedefconfig` produces no unexpected diff;
- WriterOS code compiles with warnings as errors;
- production dynamic dependencies contain expected C/libdrm/libinput/udev/cJSON/LVGL dependencies only;
- no SDL, X11, Wayland, Qt, GTK, browser, Python runtime, compiler, or debug server in production;
- no DHCP, SSH, web, FTP/Telnet, Wi-Fi, package manager, remote logging, CA bundle, or update service;
- kernel networking is disabled if dependencies permit; otherwise document the remaining kernel surface and prove no interfaces/services/configuration;
- GRUB and image partition labels match the architecture.

## 6. QEMU/OVMF tests

The implementation provides `scripts/run-qemu.sh`; it must:

- resolve the image to a regular file beneath `out/` and reject block devices;
- use Q35 and OVMF pflash with a disposable copied variable store;
- attach only the generated image as target storage;
- use virtio-vga (or the documented DRM-capable virtual GPU), USB tablet, and USB keyboard;
- expose serial logs;
- pass `-nic none`;
- never call `sudo` or touch host firmware/boot configuration.

Suggested shape (paths are resolved by the script, not hard-coded):

```sh
qemu-system-x86_64 \
  -machine q35,accel=kvm:tcg -m 1024 -cpu max \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$WRITABLE_OVMF_VARS" \
  -drive file="$WRITEROS_IMAGE",format=raw,if=virtio \
  -device virtio-vga -display gtk \
  -device qemu-xhci -device usb-tablet -device usb-kbd \
  -nic none -serial stdio
```

Execute the end-to-end scenario in `MILESTONE_01.md`. Additionally test:

- cold boot and warm reboot;
- application crash/restart backoff;
- input hotplug if QEMU setup allows it;
- editor key rollover. Press `M`, press `N` while `M` is still held, release `M`, press `O` while `N` is held, then release `N` and `O`. The editor should show `mno`. Repeat briskly with Shift and punctuation, then save, reboot, and check the page text;
- editor responsiveness during automatic persistence. Stall a temporary-file sync in the host framebuffer test. Confirm the editor accepts a later edit while the older write is blocked, that the older write leaves the newer text unsaved, and that a final save commits the newer text;
- missing/corrupt book, valid backup, full/read-only data filesystem;
- 30-minute idle: no runaway CPU/memory and no screen corruption;
- 500 expand/collapse/select operations and 100 mutation/save cycles in a test project;
- graphical shell remains usable after a failed save.

Record boot-to-interactive time, idle CPU, total/app memory, image size, panel mode, selected DRM connector, input devices, and application/library versions.

### Milestone 4 workflow checks

- Verify the Organizer heading and absence of the old name in the source. Import BigTestBook, verify its 10 chapters and 800 pages, then expand the Organizer and open its last page. Validate 250 words per page and 200,000 words in total. Save and confirm that the book reopens to the selected page.

## Milestone 5 project library

- Close a book from **Project → Close Book**. Confirm that the left pane lists saved projects with no modal overlay and that **Project** occupies the **Structure** menu slot.
- Verify **Create**, **Open**, and **Rename** in the library's **Project** menu. Create a book, close it, rename it in the list, and reopen the same project.
- With enough projects to extend beyond the pane, use **Ctrl+Down** and **Ctrl+Up** to select off-screen entries. Verify that the highlighted row scrolls into view. Restart from the library and check that the project titles persist.
- With a book open, verify that **Structure** returns and **Project** offers **Close Book**. Inspect the affected menu labels for missing glyphs and confirm that **Save snapshot** is the sole manual book-version action in **File**. Save a snapshot and check **Version history**.
- Import BigTestBook via **File → Import project** and repeat its Milestone 4 checks on the Milestone 5 image.

## Milestone 6 Organizer, import, and search

- Use both the Structure menu and keyboard shortcuts to verify chapters require a selected section and pages require a selected chapter. Add a section from a page and check that it lands at the root.
- Use **Move to Top** and **Move to Bottom** and verify the item keeps its current parent, ID, and selection. Check boundaries and verify Undo.
- Browse to `/usr/share/writeros/BigTestBook` in **File → Import project**, then choose `book.json` from the listed files. Verify folders, the parent folder button, and Markdown page import into a selected chapter.
- In **Search**, check **Find in book**, review a literal replacement with **Skip** and **Replace**, then run and confirm a regex **Replace All** using capture groups. Verify the resulting text after save and reload. Check invalid expressions, zero-width matches, and the page-size limit.
- At 1024×600, confirm **Cancel**, **Discard changes**, and **Save and shut down** fit in the save-changes dialog. Repeat with **Close Book**.
- At the end of a chapter, move a page Down into the next chapter. Move it Up to return it. Repeat for a chapter at a section boundary. Validate parents, order, UUIDs and page content after reopening.
- Open the Organizer context menu with a right click and with Shift+F10. Apply a multi-line précis, save, and confirm that it displays under the item's count after reopening.
- Shut down with the caret inside a page. Reopen and type a character without clicking the editor. Verify the insertion point. Repeat after moving only the caret in an otherwise saved book.
- Close a dirty book and exercise Cancel, Save and close, and Discard changes. Close to the left-hand library, rename a book without opening it, create another book, and verify both the closed-library and open-book startup paths.
- Select the recovery boot entry and try Save. Verify that the same book remains visible and that the entire disposable image has the same checksum after shutdown.

### Milestone 7 books and editing

- Boot the USB image and confirm BigTestBook is present in the Books list. Check its `book.json` and 800 pages in `Books/BigTestBook` on WriterOS Data. Create and rename a book and verify its folder name changes with it.
- Save a snapshot, add text, cancel a restore and confirm the edit remains, then restore and confirm the edit disappears from the same book. Inspect its `Snapshots` directory and verify the restored text after reboot.
- Drag the proportional scrollbar thumb up and down in the editor, Organizer, and a book list longer than its pane. Check Home, End, Page Up, Page Down, and a held typing key.
- Use Ctrl+F from a page and check the page match highlight. Repeat using Find in Book. Right-click a chapter and edit its summary. Add a section while the chapter is selected and confirm the new section is immediately above its parent.
- Jump to each Organizer end and compare the saved UUID order before and after the jumps.

#### ThinkPad 11e hands-on checklist

On 11 December 2026, the owner reported that all checks in this Milestone 7 hands-on checklist passed on the ThinkPad 11e. The exact laptop generation and USB image hash were unrecorded.

For a repeat run, use the built-in keyboard and touchpad. Create a disposable book with a page longer than the editor viewport. Use **BigTestBook** to test Organizer scrolling and a library with more books than the list can display to test book-list scrolling.

**Run date** __________ · **ThinkPad model/generation** __________ · **USB image filename or hash** __________ · **Input devices** __________

| ID | Check and expected result | Pass / Fail / Not tested | Notes or issue |
| --- | --- | --- | --- |
| S1 | Type `Before snapshot`, choose **File → Save snapshot**, then add `After snapshot` on a new line and press **Ctrl+S**. Open **File → Version history**, select the snapshot, and click **Cancel** at the overwrite prompt. Both lines should remain. | | |
| S2 | Open **File → Version history** again, select the same snapshot, and click **Restore snapshot**. The same book should stay open with `Before snapshot` still present and `After snapshot` gone. Shut down, boot again, and check that the restored text persists. | | |
| B1 | Drag the editor scrollbar thumb down and back up. Down reveals the end of the text and up reveals the beginning. The thumb size should reflect how much of the page is visible. | | |
| B2 | Expand a long chapter in **BigTestBook** and drag the Organizer thumb in both directions. The visible rows should follow the thumb, whose size should reflect how much of the Organizer is visible. | | |
| B3 | Close the book and drag the Books list thumb in both directions. The visible books should follow the thumb, whose size should reflect how much of the list is visible. Mark **Not tested** if all books fit in the pane. | | |
| K1 | Place the caret partway through a line. **Home** moves it to the start of that line and **End** moves it to the end. | | |
| K2 | From the middle of a long page, press **Page Down** and then **Page Up**. The caret and viewport should move roughly one screen in each direction. | | |
| K3 | Tap a letter once, then hold it. A tap inserts one character, a hold repeats, and releasing stops the repeat. Check that **Backspace** also repeats while held and stops on release. | | |
| K4 | Put a search term on the open page and a different term on another page. Press **Ctrl+F**, enter the current page's term, and press **Enter** to highlight the page match. Open the search again, enter the other term, and choose **Find in Book** to locate it. | | |

**Issue details** (copy for each issue)

```text
Check ID:
Steps and exact keys or touchpad actions:
Actual result or error message:
How often it happens:
Reproduces after reboot:
```

#### Milestone 7 internal-drive installer

On 12 December 2026, the owner reported that installation on the ThinkPad 11e worked. The exact generation, storage type, and individual hardware check results are unrecorded.

- In QEMU/OVMF, attach a copy of the installer image as USB and a separate disposable virtual internal disk with an existing partition table. Let the boot menu time out to **Try WriterOS from USB**. Confirm the book library opens and the internal disk hash is unchanged after shutdown.
- Choose the installer, select the virtual internal disk, and cancel at the erase prompt. Compare the full hashes of both disks before and after. On the next attempt, confirm with `ERASE` and the drive name. Check that the installer excludes the USB from the list and the USB image hash remains unchanged by installation.
- Boot from the installed disk with the USB detached, including once with fresh OVMF variables. Check that the WriterOS menu appears, the book library opens, and a saved book survives another cold boot. Boot the USB with the installed disk attached and confirm the test and installed libraries are separate.
- On the dedicated ThinkPad 11e, first test USB startup and cancellation. Run the confirmed whole-drive installation only when ready to replace the existing OS. After shutdown, remove the USB and verify internal startup and save/reopen. Record the exact ThinkPad generation, storage type, image hash, and results.

### Milestone 8 startup, editor, and Pomodoro

On 12 December 2026, the owner reported that revision 2 (WriterOS 8.0.1) ran successfully from USB and installed successfully to the internal drive on the ThinkPad 11e.

- For revision 2, look for **8.0.1** in the startup choices and in **Help → About WriterOS**. Boot it with a Milestone 7 disk attached and confirm that booting from the new USB opens the new app and uses the USB's book storage.
- Boot the release image in QEMU as USB. Confirm the five-second USB default and check that a centered WriterOS wordmark appears for about 2.4 seconds before the editor. Repeat the installer checks above using a separate disposable disk.
- Open the example and verify `Page 1, 1, 4` starts the second section. Add a page under a chapter and confirm that it opens without a naming dialog. Move it within that chapter, to another chapter, then across a section boundary and verify the resulting numbers and the editor heading. Check that F2 cannot rename a page and that right-click can rename a section and a chapter. Open BigTestBook and check the first page in Chapter 2 is `Page 1, 81, 81`.
- Put the same term in the current page, another page under the same chapter, and a page in a different chapter. Right-click in the editor and verify that **Find** highlights the page match. In **Find and Replace**, review a match and replace it. Verify that only the open page changed. Repeat from the Organizer using **Replace All** for a selected chapter and verify the other chapter remains unchanged.
- Toggle **Find in Book**, check that results include matches outside the previous scope, and exercise **Regular expression (Perl)**. Toggle the replacement checkbox off and back on and check the field visibility and available buttons each time. Confirm a read-only boot offers search and disables replacement.
- Set focus and break to one minute. Start with F5 and confirm the lower-right countdown. Use F6 to pause, wait, and use F6 to resume. Check the automatic transition to break and press F8 to remove the countdown. Reopen the newly saved sample or test book after a cold boot.

### Milestone 9 Organizer autosave and USB synchronisation

Exercise the page naming, renumbering, summaries, and structure-only autosave flows. For two-way sync, boot a disposable installed image with a separate USB volume image, then verify the preview, cancellation, and resulting files on both volumes. [Milestone 9 acceptance checks](docs/MILESTONE_09.md#acceptance-checks)

## 7. ThinkPad 11e hardware validation

The owner reported that an earlier WriterOS image ran successfully on their ThinkPad 11e. The exact laptop generation, image revision, and results for the general hardware checks below were unrecorded. [Milestone 7 hands-on result](#thinkpad-11e-hands-on-checklist)

### Safety gate

Codex does not run or provide an automated command that writes the image to a USB stick or raw disk. The user controls media preparation with a separately chosen, verified process. Internal storage installation is not part of Milestone 1. Keep the laptop's existing drive untouched; prefer the firmware's temporary boot menu.

Before boot:

- confirm exact ThinkPad 11e generation/model and x86_64 UEFI support;
- confirm current backups and recovery options outside this project;
- note that Secure Boot may need to be disabled by the user for the unsigned image;
- review kernel config for Intel i915, storage, USB/HID, keyboard/touchpad, and panel.

Test checklist:

- UEFI entry appears and GRUB/kernel boot without modifying firmware boot order permanently;
- internal panel uses correct/native mode; no flicker, blanking, tearing severe enough to impede use, or cursor trails;
- built-in keyboard and touchpad work; external USB mouse/keyboard hotplug works;
- all corners/menus/tree rows are reachable and clicks align with the cursor;
- full keyboard-only acceptance path works;
- data partition mounts with intended flags/ownership and persists across two cold boots;
- power button produces the documented safe behaviour; accidental presses do not corrupt JSON;
- lid close/suspend is explicitly disabled or documented as unsupported for Milestone 1;
- boot, input latency, idle CPU, memory, and 30-minute thermal/idle behaviour are measured;
- production audit still shows no networking/desktop services.

If any item is not run, mark it `NOT TESTED`; do not mark the milestone hardware-passed.

## 8. Acceptance evidence template

```text
Build host / date:
Git commit:
Buildroot / kernel / LVGL versions:
Source archive SHA-256 values:
Clean build command and result:
Host tests / sanitizers:
Schema/sample validation:
Image path, SHA-256, bytes:
QEMU command/script version:
OVMF version/path:
Boot-to-interactive:
DRM connector/mode:
Input devices:
Idle CPU / memory:
End-to-end scenario result:
Production network/desktop audit:
ThinkPad exact model and firmware:
ThinkPad test result or NOT TESTED:
Screenshots/log paths:
Known failures/exceptions:
Physical media written by automation: NO
```

## 9. Exit rule

QEMU-complete and hardware-complete are separate labels. Final Milestone 1 acceptance requires both unless the owner explicitly accepts `QEMU PASS / HARDWARE PENDING` for continued development.

## Milestone 10

Run the [Milestone 10 acceptance checks](docs/MILESTONE_10.md#acceptance-checks) on a disposable QEMU image and on the ThinkPad 11e. Record the USB and installed boot results separately. Use `-Audio` to exercise the bell in Windows QEMU.

The [10.0.1 checklist](docs/RELEASE_10_0_1.md#thinkpad-11e-checklist) also covers the single-cycle timer, fixed top menu, BigTestBook ZIP exports, and the Linux command shell.

## Milestone 11

Use the [ThinkPad 11e test checklist and results sheet](docs/MILESTONE_11.md#thinkpad-11e-checklist) to record the USB and internal exports, numbered filenames, overwrite confirmation and cancellation, and opening the Word export in Microsoft Word. It also covers USB boot, BigTestBook, and the expanded command-line tools.

## Milestone 12

- With a book open, verify the top menu order and **File → Close Book**. In the library, verify that the **Book** menu still opens and manages books.
- Right-click a single Organizer item and a marked set. Exercise cut, copy, and paste, including a valid destination and a destination that the hierarchy disallows.
- Click several sections, chapters, and pages. Use **Prev**, **Next**, and **Curr**, including a target in a collapsed chapter. Close and reopen the book and verify that its history returns.
- Edit text on two pages. Verify green names for those pages and their ancestors. Double-click a word and cut or copy it. Undo and redo across both pages using **Edit** and the keyboard. In the Organizer, verify **Ctrl+Z** and **Ctrl+Y** still act on the structure.
- In QEMU, restart the application within the same Linux boot and verify visit history, highlights, and text undo and redo. Boot the same image again and verify the session history resets while manuscript text persists.
- Allow GRUB to boot the USB by default. Separately select the installer with a disposable internal QEMU disk attached, complete installation, boot that disk, and shut down cleanly.

## Milestone 13

Run `sh scripts/test-host.sh --ui` for the menu, toolbar, timer, and Organizer move regressions. In Windows QEMU, boot a disposable image in a visible window and check the guest's 1680 × 1050 mode. Repeat headless at 1280 × 720 when changing the launcher. The [Milestone 13 requirements](docs/MILESTONE_13.md) link each check to its implementation and test.

## Milestone 14

Run `sh scripts/test-host.sh --ui` for the real browser HTTP handlers, all four downloads, ZIP import, and the existing core and framebuffer tests. In QEMU without a network adapter, run the transfer test against the installed service over guest loopback. Then complete the [ThinkPad 11e hotspot checklist](docs/MILESTONE_14.md#thinkpad-11e-checklist) with a second device to verify Wi-Fi association, DHCP, and transfers over the air.

## Milestone 15.1

### WriterOS v15.1.0 on the ThinkPad 11e

- Test date and ThinkPad model ____________________
- Booted from USB or internal storage ____________________
- Image filename or SHA-256 ____________________

Record **Pass**, **Fail**, or **Not tested** for each check. For any issue, note what happened and how to reproduce it.

#### Markdown round trip through Windows

Use the network share on an internal installation for these checks.

| Check | Result | Issues or notes |
| --- | --- | --- |
| Open a test book with several pages. Choose **File → Export as Markdown** and save to internal storage. | | |
| In Windows, copy the `.md` file from **Exports** and open it in Notepad or another plain-text editor. Check for a JSON comment above each page, CRLF prose wrapping near 76 columns, and book JSON at the end. | | |
| Edit a sentence on two pages, keeping the JSON comments in place, and save. If the editor trims trailing whitespace, turn that setting off for this file so WriterOS can recognise the generated wraps. | | |
| Copy the edited file into **Incoming**. Close the current book in WriterOS, choose **Book → Import book**, and open the imported copy. Check both edits, the section and chapter hierarchy, page order, names, and summaries. | | |

#### Colours after reboot

| Check | Result | Issues or notes |
| --- | --- | --- |
| Open **Tools → Interface colours**. Try **Warm paper**, then choose **Night** and customise one background and one text colour. Save and verify the menus, Organizer, and page editor. | | |
| Shut down and restart the ThinkPad. Sign in and open a different book. Check that the custom colours are still applied. | | |

#### Both Markdown menus

| Check | Result | Issues or notes |
| --- | --- | --- |
| Select a word and choose **Markdown → Bold** beside the page heading. Check that it becomes `**word**`. | | |
| Select another word, right-click in the editor, and choose **Format Markdown → Italic**. Check that it becomes `*word*`. | | |
| Press **Ctrl+Z** and **Ctrl+Y**. Check that the italic formatting is removed and restored. | | |
| Select link text, choose **Link** from either Markdown menu, and replace the URL placeholder. Check that the resulting Markdown contains the selected text and the new URL. | | |

#### USB boot

| Check | Result | Issues or notes |
| --- | --- | --- |
| Let the USB boot by default and check that the internal installation option appears in GRUB. | | |

### WriterOS v15.1.1 startup and NVMe boot entry repair

The ThinkPad 11e photo from v15.1.0 showed the installer reach the internal boot-file stage and then fail to activate `Boot0000`. Record the current laptop model, drive name, and image version when running these checks.

| Check | Result | Issues or notes |
| --- | --- | --- |
| Start WriterOS twice. Check that the vine starts from a screen edge and grows into a different shape each time, with smaller branching shoots, green leaves, and red and white flowers. Check that the title remains readable and the Books screen or editor appears after about 15 seconds. | | |
| From the v15.1.1 USB, choose **Install WriterOS on the internal drive**, select the existing WriterOS NVMe drive, then enter `REPAIR` and the displayed drive name. Verify the installer reports the UEFI entry ready and the repair complete. | | |
| Shut down, remove the USB, and start from the internal NVMe drive. Verify that the existing books and settings are present. | | |
| Run repair a second time. Confirm it reports the same boot entry number and the firmware menu has no additional WriterOS entry for that partition. | | |
| If testing a fresh installation separately, use a disposable virtual disk or an explicitly selected test drive with a backup. Verify the first install creates an entry and a reinstall reuses it. | | |

### WriterOS v15.1.2 startup and colour setups

| Check | Result | Issues or notes |
| --- | --- | --- |
| Boot a fresh USB image. Verify the password setup panel is centred and explains saved sign-in and sharing credentials. Enter mismatched passwords once, then set a valid password and verify it works on reboot. | | |
| After sign-in, confirm the larger title fits inside the light panel. Watch a curved vine grow and flower inside it before the screen closes in about 10 seconds. When a branch reaches the title, it should stay visible across the lettering. | | |
| Set `splashSeconds` to 4 in `settings.json` and restart. Confirm the flowers open before the four-second splash ends. | | |
| From Books and from an open book, select **View → Interface colours**. Click a hex value, use the RGB sliders, and verify the hex value and swatch update. Create and save a named setup, then reopen it after a reboot. | | |
| Change and save a built-in setup, restore its original colours and save again. Verify the restored values and confirm the custom setup is still available. | | |
