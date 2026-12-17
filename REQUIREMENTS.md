# WriterOS requirements

## 1. Product intent

WriterOS turns a low-powered laptop into a focused writing appliance. It should feel immediate and calm: power on, see the book, navigate its structure, and eventually write without a general-purpose desktop competing for attention.

Milestone 1 proves the complete vertical path—UEFI firmware to Linux to DRM/KMS to LVGL to persistent book structure—before prose editing is built.

## 2. Functional requirements

### Boot and runtime

- **FR-001** The deliverable shall be an x86_64 GPT disk image bootable through UEFI using GRUB2 EFI.
- **FR-002** Linux shall start WriterOS automatically without launching a desktop environment, display manager, compositor, or terminal UI.
- **FR-003** The production image shall use BusyBox init/base utilities and shall not use systemd.
- **FR-004** If WriterOS exits unexpectedly, init shall restart it after a bounded delay and shall avoid a tight crash loop.
- **FR-005** The application shall use the active DRM/KMS connector and native/current mode where possible, with a documented deterministic QEMU mode.
- **FR-006** The system shall render correctly at 1024x600, 1280x720, 1366x768, and 1920x1080; 1024x600 is the minimum supported layout.

### Pointer and keyboard

- **FR-010** A visible cursor shall track mouse/touchpad movement across the full display.
- **FR-011** Primary-button clicks shall activate menus, tree rows, disclosure controls, and buttons.
- **FR-012** Keyboard focus shall always be visible.
- **FR-013** `Tab`/`Shift+Tab` shall traverse major controls; arrow keys shall navigate menus and the Organizer.
- **FR-014** Organizer shortcuts shall include `Enter` to open/toggle, `F2` to rename, `Delete` to request deletion, and `Ctrl+S` to save.
- **FR-015** Pointer and keyboard discovery shall not depend on hard-coded `/dev/input/eventN` numbering in the normal target configuration.

### Graphical shell

- **FR-020** A persistent top graphical menu bar shall expose File, Structure, View, and Help menus.
- **FR-021** A resizable-looking but fixed-for-Milestone-1 left Organizer pane shall show the book hierarchy using indentation and disclosure glyphs.
- **FR-022** A right pane shall show the selected node title/type and a clear Milestone 2 editor/preview placeholder.
- **FR-023** Selecting a row shall update both row highlight and right-pane details.
- **FR-024** Expand/collapse state shall be maintained for the running session. Persistence of view state is not required.
- **FR-025** Empty/error/loading states shall be legible and shall not expose a blank screen.

### Book structure operations

- **FR-030** The model shall support `section`, `chapter`, and `page` nodes.
- **FR-031** Every project and node shall have a lowercase canonical UUIDv4 string that remains unchanged for that object's lifetime.
- **FR-032** Sibling order shall be represented solely by array order.
- **FR-033** The UI shall add a permitted child relative to the current selection using Structure menu commands.
- **FR-034** The UI shall rename the selected node with a non-empty title after trimming surrounding whitespace.
- **FR-035** The UI shall move a selected node up or down within its existing parent.
- **FR-036** The UI shall delete the selected node only after a confirmation dialog; deleting a container recursively deletes its descendants.
- **FR-037** Invalid commands shall be disabled and shall not mutate the model (for example, adding a child to a page or moving the first sibling upward).
- **FR-038** Drag-and-drop and cross-parent moves are not required in Milestone 1.

### JSON model and persistence

- **FR-040** The canonical project structure shall be UTF-8 JSON matching `schema/book.schema.json` and application semantic validation.
- **FR-041** The top-level format shall be `writeros-book`, with schema version integer `1`.
- **FR-042** A page shall have an empty `children` array and a `contentFile` relative path reserved for Milestone 2.
- **FR-043** Section and chapter nodes may contain ordered children. A section may contain sections, chapters, or pages; a chapter may contain pages only.
- **FR-044** IDs shall be unique across the entire project; `contentFile` values shall be unique, relative, and remain beneath the project directory.
- **FR-045** Load shall reject malformed JSON, unsupported versions, duplicate IDs, invalid nesting, missing required fields, excessive nesting, and unsafe paths with an actionable on-screen error.
- **FR-046** Limits shall be enforced: maximum 10,000 nodes, depth 16, title 200 Unicode scalar values, and JSON file size 8 MiB.
- **FR-047** `Ctrl+S` and File > Save shall persist a dirty valid model using a same-directory temporary file, file `fsync`, atomic replacement, and directory `fsync`.
- **FR-048** A last-known-good `.bak` shall be maintained without introducing a non-atomic primary replacement.
- **FR-049** Startup shall load `/data/book.json`; if absent it shall atomically seed it from the installed sample. It shall not overwrite an existing file.
- **FR-050** A successful save followed by process restart and full system reboot shall preserve IDs, titles, hierarchy, and sibling order.
- **FR-051** Unsaved changes shall be indicated. File > Reload with a dirty model shall require confirmation.

### Production isolation

- **FR-060** The production image shall contain no network configuration, DHCP client, SSH server/client, web server, browser, package manager, remote logging, telemetry, or update service.
- **FR-061** QEMU tests shall use `-nic none`.
- **FR-062** Development conveniences shall not leak into the production defconfig.

## 3. Quality requirements

- **QR-001 Responsiveness:** pointer feedback and focus/selection changes should be visible within 100 ms under normal load on the target laptop.
- **QR-002 Idle use:** after settling, the shell should average under 10% of one CPU core in QEMU and on the ThinkPad, excluding debug builds. Record measurements rather than hiding misses.
- **QR-003 Memory:** target resident memory for the application is under 128 MiB at 1366x768; total system steady-state use should remain under 256 MiB.
- **QR-004 Boot:** target time from GRUB selection to interactive shell is 20 seconds or less in the reference QEMU configuration and 15 seconds or less on the ThinkPad 11e. Until hardware is known, hardware boot time is a measured goal rather than a release blocker.
- **QR-005 Image size:** the raw Milestone 1 image should be no larger than 1 GiB and used filesystem content should be reported. Optimisation is secondary to correctness.
- **QR-006 Reproducibility:** a clean build shall use pinned source versions and verified hashes; generated Buildroot configuration shall be savedefconfig'd.
- **QR-007 Diagnostics:** fatal boot/application errors shall be visible through the QEMU serial log and a user-readable graphical recovery screen when graphics are available.
- **QR-008 Robustness:** a corrupt primary JSON file shall never be silently replaced. Recovery from `.bak` requires a clear prompt or explicit documented policy and preserves the corrupt file for diagnosis.
- **QR-009 Maintainability:** model, persistence, platform input/display, and UI rendering shall have separate interfaces and host-testable code.
- **QR-010 Accessibility:** text/background and focus indicators shall meet at least WCAG 2.1 AA contrast ratios where applicable to this appliance UI; minimum normal text is 16 px at 1x scale.

## 4. Milestone 1 acceptance summary

Milestone 1 is accepted only when all of the following are evidenced:

1. Clean Buildroot build produces a UEFI disk image.
2. QEMU/OVMF boots it with networking disabled into the graphical shell.
3. Mouse movement, visible cursor, clicking, and keyboard navigation work.
4. Menus and the three-pane shell match `docs/UI_SPEC.md` at minimum resolution.
5. Sample JSON loads and the Organizer expands, collapses, and selects correctly.
6. Add, rename, same-parent reorder, and confirmed delete work by mouse and keyboard-accessible commands.
7. Save/restart/reboot round trips preserve the model; forced save-failure tests do not corrupt the primary.
8. Host model/persistence tests, schema validation, and production package audits pass.
9. Results on the real ThinkPad are either documented or explicitly marked outstanding; they are never inferred from QEMU.
10. No script or test writes to physical USB/storage devices.

Detailed procedures and evidence are in `TEST_PLAN.md`.
