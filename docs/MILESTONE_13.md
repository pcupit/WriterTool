# Milestone 13 — toolbar and Organizer controls

Use the requirement IDs below to find the matching code comments and regression tests. For example, run `rg -n 'M13-03' app scripts docs TEST_PLAN.md` from the repository root. Keep IDs stable as the implementation evolves. [Development guide](developing.md#connect-requirements-to-code-and-tests)

### M13-01 — Windows QEMU display

The visible Windows QEMU window starts WriterOS at 1680 × 1050. Use SDL for the visible window and retain 1280 × 720 in headless mode for existing automated input coordinates. [Launcher](../scripts/run-qemu.ps1)

Verify by booting a disposable image with the Windows launcher. Check the `writeros: DRM` line and the visible window after the application starts. In a headless run, check the serial log or framebuffer dimensions for 1280 × 720.

### M13-02 — Move Organizer items with Cut and Paste

Remove **Mark item to move**, **Move marked item here**, and **Ctrl+M**. Use **Cut** and **Paste** to move pages into chapters and chapters into sections. Cut holds the source until a valid paste. The move retains item IDs and manuscript text and can be undone as a single structural change. **Move Up**, **Move Down**, and copying retain their behavior. [Organizer implementation](../app/src/ui_organizer.c) · [Clipboard tests](../app/tests/test_persistence.c) · [UI tests](../app/tests/test_ui_smoke.c)

### M13-03 — Navigation toolbar buttons

Move **Prev**, **Next**, and **Curr** into the toolbar just below the menu bar. Preserve the per-book visit history and its previous, next, and most recent behavior. Disable controls that have no destination. [Toolbar implementation](../app/src/ui_toolbar.c) · [UI tests](../app/tests/test_ui_smoke.c)

### M13-04 — Pomodoro toolbar buttons

Expose **Start**, **Pause** or **Resume**, and **Stop** as toolbar buttons. They control the same timer as the existing menu and shortcuts. Show **Resume** while paused, and disable pause and stop while the timer is stopped. [Toolbar implementation](../app/src/ui_toolbar.c) · [Timer implementation](../app/src/ui_pomodoro.c) · [UI tests](../app/tests/test_ui_smoke.c)

### M13-05 — Labeled toolbar groups

Use separate rounded rectangular outlines labeled **Navigation** and **Pomodoro**. Show the toolbar while a book is open. Keep both groups within the screen at the minimum supported resolution. [Toolbar implementation](../app/src/ui_toolbar.c) · [UI tests](../app/tests/test_ui_smoke.c)

### M13-06 — Aligned menu shortcuts

Use a fixed right inset for the shortcut column in every menu that displays shortcuts, including Pomodoro and the book library context menu. Check that captions and shortcuts fit without overlapping. [Menu implementation](../app/src/ui_menu.c) · [UI tests](../app/tests/test_ui_smoke.c)
