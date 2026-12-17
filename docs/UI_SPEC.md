# WriterOS Milestone 1 UI specification

See [Milestone 2 controls](MILESTONE_02.md) for the editor, revised section placement, and shutdown behavior.

## 1. Design intent

WriterOS should feel like a quiet writing desk with neutral colours, a clear hierarchy, and responsive controls. The Organizer is a persistent outline of the book.

The UI is full-screen. It must remain usable at 1024x600 and scale cleanly through the ThinkPad's likely 1366x768 panel.

## 2. Reference wireframe

Reference size: 1366x768.

```text
┌──────────────────────────────────────────────────────────────────────────────┐
│ File   Structure   View   Help                              WriterOS   ● Saved│ 36
├───────────────────────────────┬──────────────────────────────────────────────┤
│ MY BOOK                       │ Chapter 1 — Arrival                          │
│                               │ Chapter                                      │
│ ▾ Part One                    │                                              │
│   ▾ Chapter 1 — Arrival       │ ┌──────────────────────────────────────────┐ │
│       The Station             │ │                                          │ │
│       First Impressions       │ │  Editor and preview arrive in Milestone 2│ │
│   ▸ Chapter 2 — The Letter    │ │                                          │ │
│ ▸ Part Two                    │ └──────────────────────────────────────────┘ │
│   Notes                       │                                              │
│                               │ Structure: 2 pages                           │
│                               │ ID: 2b89…3d52                                │
│                               │                                              │
│                               │                                              │
├───────────────────────────────┴──────────────────────────────────────────────┤
│ Ready · Ctrl+S Save · F2 Rename · Del Delete                                │ 26
└──────────────────────────────────────────────────────────────────────────────┘
  320 px Organizer                         flexible detail pane
```

At 1024x600 the Organizer is 280 px; above 1280 it is 320 px. It never exceeds 38% of the viewport. Milestone 1 does not require a draggable splitter, but the boundary must be visually clear and its constants centralised for later work.

## 3. Regions

### Top menu bar — 36 px

- Left-aligned menu labels: File, Structure, View, Help.
- Right-aligned application name and save state: `● Saved`, `● Unsaved`, or `! Save failed`.
- Clicking or `Alt` keyboard navigation opens one menu at a time.
- Menus close on Escape, outside click, or command activation.
- Disabled items remain readable, use reduced contrast, cannot activate, and place a short reason in the status line when focused if LVGL permits.

Menu contents:

```text
File
  Save                    Ctrl+S
  Reload                  Ctrl+R
  ─────────────────────────────
  Exit                    Ctrl+Q   (confirmation when dirty)

Structure
  Add Section             Ctrl+Shift+S
  Add Chapter             Ctrl+Shift+C
  Add Page                Ctrl+Shift+P
  ─────────────────────────────
  Rename                  F2
  Move Up                 Ctrl+Up
  Move Down               Ctrl+Down
  Delete…                 Delete

View
  Expand Selected         Right
  Collapse Selected       Left
  Expand All              Ctrl+Shift+Right
  Collapse All            Ctrl+Shift+Left

Help
  About WriterOS
```

Do not show New/Open project commands in Milestone 1 because there is only one fixed project.

### Organizer pane

- Header: project title in 18 px semibold text; not an editable tree row in Milestone 1.
- Tree rows: at least 30 px high, 8 px vertical padding, indentation 20 px per depth.
- Disclosure target is at least 28x28 px. Container glyphs are `▸` collapsed and `▾` expanded; page rows reserve the same space.
- Type icon can be simple LVGL symbols or text-safe shapes; it must not be the only indication of selection.
- Selected row uses a solid accent background with AA-contrast text.
- Focused but unselected row has a 2 px outline.
- Hover is a subtle background tint; it is not persisted.
- Long titles truncate with ellipsis in the row; the full title appears in the detail pane.
- Scrolling keeps the selected row visible.
- A double click on a container toggles it; a single click selects it. A disclosure click toggles without changing selection unless platform behaviour makes that confusing; choose one consistent behaviour and test it.

Keyboard Organizer behaviour:

- Up/Down: previous/next visible row.
- Right: expand a collapsed container; otherwise move to its first child.
- Left: collapse an expanded container; otherwise move to its parent.
- Home/End: first/last visible row.
- Enter/Space: toggle container; for a page, keep selection and move focus to detail pane only when an editor exists in Milestone 2.
- F2/Delete/Ctrl+Up/Ctrl+Down: commands from the menu.

### Detail/editor placeholder pane

- Top: selected node title (24 px) and type label (14 px muted).
- Centre: bordered, low-contrast placeholder card with the text `Editor and preview arrive in Milestone 2`.
- Bottom metadata: child/page count as applicable and a shortened ID; an About/debug option may expose the full ID.
- With no selection: `Choose an item from the Organizer`.
- The pane does not accept typing as document content.

### Status line — 26 px

- Shows the latest command result or contextual shortcut.
- Success messages clear after approximately four seconds; errors persist until the next action or dismissal.
- Never display full document content or sensitive paths. The fixed `/data/book.json` path is acceptable in an error.

## 4. Dialogs

Dialogs are centred modal LVGL objects with an overlay; focus is trapped inside until resolved.

### Add

- Title reflects node type: `Add page`.
- Single text field labelled `Title`, initially focused.
- Buttons: Add (default) and Cancel.
- Enter confirms only when valid; Escape cancels.
- After success, parent expands, new row is selected, and the Organizer scrolls it into view.

### Rename

- Current title preselected in a single field.
- Buttons: Rename and Cancel.
- ID and children are unaffected.

### Delete

- Exact title: `Delete “<title>”?`
- For containers, body states how many descendant items will also be removed.
- Buttons ordered Cancel (default focus) then Delete; Delete uses the danger colour.
- Enter on initial focus cancels; destructive confirmation requires deliberately moving focus/clicking Delete.

### Dirty reload/exit

- States that unsaved structure changes will be lost.
- Buttons: Cancel (default) and Discard changes.
- Saving from within this dialog is not required in Milestone 1; the message tells the user to cancel and press Ctrl+S.

### Load/recovery error

- Shows a human-readable validation reason and, when safe, a JSON path such as `project.children[1].id`.
- Buttons: Retry, Use last-known-good backup (only when valid), and View sample/read-only as appropriate.
- Never silently overwrites the invalid primary.

## 5. Visual tokens

Use one central theme module. Exact hues may be adjusted for panel quality, but contrast requirements remain.

| Token | Suggested value | Use |
|---|---|---|
| background | `#F5F3EE` | main/detail background |
| panel | `#EBE8E1` | Organizer/menu/status |
| text | `#222522` | primary text |
| muted | `#626861` | metadata |
| border | `#C7C3BA` | separators/cards |
| accent | `#315C4B` | selection and primary action |
| accent text | `#FFFFFF` | selected row/button text |
| focus | `#1F6FEB` | 2 px keyboard focus ring |
| danger | `#A12828` | confirmed destructive action |
| error | `#8D2020` | persistent error state |

Fonts: use a compact, redistributable sans-serif embedded or packaged with an explicit licence. Minimum normal text 16 px; menu 16 px; row 16 px; metadata 14 px; title 24 px. Do not depend on host fonts.

## 6. Pointer cursor

- Default arrow is always visible when a pointer device exists.
- It must render above all UI objects and menus.
- Cursor hot spot is the arrow tip.
- Pointer is clamped to display bounds and continues correctly after mode detection.
- Busy cursor is optional; save status in the bar is required.

## 7. Responsive and failure behaviour

- At widths below 900 or heights below 540, show an unsupported-resolution error rather than overlapping controls.
- Layout recalculates on initial DRM mode and any supported mode-change notification.
- If input is missing, show `No pointer/keyboard detected — connect a device` without hiding the shell; hotplug clears it.
- If data is read-only, show a persistent banner and disable Save while allowing navigation.
- No operation may leave the display blank for more than one LVGL frame; use a loading/status state before blocking work.

## 8. UI acceptance checklist

- Reference layout is recognisable at all required resolutions.
- Menu items activate by mouse and keyboard and report disabled states.
- Focus is never invisible or trapped outside a modal.
- Selected row remains visible after expansion, mutation, and resize.
- Add/rename/delete fields reject empty/overlong titles with inline feedback.
- Confirmation defaults protect against accidental destructive action.
- Dirty/saved/error state is visible without opening a menu.
- Cursor remains visible above menus/dialogs and reaches every edge.
