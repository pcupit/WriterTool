# WriterOS architecture

## 1. Decision summary

WriterOS is an embedded appliance, not a small desktop distribution. Buildroot produces the entire image; BusyBox boots a single C application; LVGL draws directly through DRM/KMS. The book structure is an independent model rendered by the UI, and persistent data is stored separately from installed sample/configuration files.

| Area | Decision | Reason |
|---|---|---|
| Build | Buildroot 2025.02.20 LTS + `br2-external` | Reproducible small image; project changes stay outside upstream source |
| Boot | x86_64 UEFI, GPT, GRUB2 EFI | QEMU/OVMF and ThinkPad compatibility |
| Kernel | Linux 6.12.120 baseline | Long-term kernel line with modern DRM/input and older Intel support |
| Init | BusyBox init | Minimal, understandable appliance boot |
| Device discovery | eudev + libinput seat0 | Stable hotplug/discovery without hard-coded event numbers |
| Graphics | LVGL 9.6.0, direct DRM/KMS, software renderer | No compositor/desktop; pinned final v9 stability line |
| Input | libinput adapter; optional evdev fallback | Handles pointer, touchpad, keyboard, and hotplug consistently |
| Model | C-owned tree + cJSON boundary | UI-independent, host-testable, small dependency |
| Persistence | JSON + atomic POSIX replacement + backup | Human-inspectable contract and crash resistance |
| Production network | Absent | Core distraction/security requirement |

Version upgrades require a recorded decision and full clean-build/QEMU regression. Archive hashes are recorded by the implementation, not invented here.

## 2. System context

```text
UEFI firmware
  -> GRUB2 EFI on FAT ESP
     -> Linux kernel + root=PARTLABEL=WRITEROS_ROOT
        -> BusyBox init + eudev
           -> /usr/bin/writeros --book /data/book.json
              -> DRM/KMS display
              -> libinput/udev seat0
              -> /data/book.json (+ .bak)
```

The application owns the display session. There is no X server, Wayland compositor, login manager, or shell visible in normal production boot.

## 3. Disk and boot layout

The generated raw image uses GPT and labels rather than device names:

| Partition | Label | Format | Initial size | Purpose |
|---|---|---:|---:|---|
| 1 | `WRITEROS_ESP` | FAT32 | 64 MiB | `BOOTX64.EFI`, GRUB config, kernel |
| 2 | `WRITEROS_ROOT` | ext4 | 384 MiB | root filesystem; read-only hardening is later |
| 3 | `WRITEROS_DATA` | ext4 | 256 MiB | `/data`, book structure and future page files |

The raw image may round up to 768 MiB or 1 GiB for simple alignment. `genimage` creates it. GRUB uses `search --label`/partition labels rather than `/dev/vda` or `/dev/sda`. Kernel parameters include a serial console for QEMU diagnostics and a quiet graphical boot; the development configuration may show more logging.

Milestone 1 mounts `WRITEROS_DATA` read-write with `nodev,nosuid,noexec`. If data mount fails, the application shall show a read-only recovery message and shall not fall back to writing the root filesystem.

The production image is unsigned. Secure Boot support is out of scope.

## 4. Buildroot external tree

Implementation shall create this shape:

```text
buildroot-external/
├── external.desc
├── external.mk
├── Config.in
├── configs/
│   ├── writeros_x86_64_defconfig
│   └── writeros_x86_64_dev_defconfig
├── board/writeros/x86_64/
│   ├── busybox.config
│   ├── linux.config
│   ├── genimage.cfg
│   ├── grub.cfg
│   ├── post-build.sh
│   ├── post-image.sh
│   └── rootfs-overlay/
│       ├── etc/inittab
│       ├── etc/init.d/S99writeros
│       ├── etc/fstab
│       └── etc/udev/rules.d/70-writeros.rules
└── package/
    ├── lvgl-writeros/
    │   ├── Config.in
    │   ├── lvgl-writeros.mk
    │   └── lv_conf.h or defconfig
    └── writeros-app/
        ├── Config.in
        └── writeros-app.mk
```

The three mandatory `br2-external` files follow the Buildroot manual. `external.mk` includes package recipes with a sorted wildcard. Defconfigs live in `configs/` and all non-default kernel/BusyBox configuration is stored under the board directory.

### Production and development defconfigs

Both configurations have no networking. The development configuration may add a serial/login console, debug symbols, sanitised host builds, and verbose logging. The production configuration removes the login shell, debug tools, compilers, and test assets. They share the same graphics/input/application stack.

The kernel configuration must include, at minimum:

- EFI, EFI stub support as applicable, GPT, VFAT, ext4, devtmpfs;
- DRM core, simpledrm/EFI framebuffer handoff as required;
- `virtio-gpu`/virtio block/input for QEMU;
- Intel i915 DRM for ThinkPad 11e variants;
- USB HID, HID generic, i8042/AT keyboard, evdev input;
- common Intel storage (AHCI), NVMe if hardware discovery requires it;
- no wireless drivers/firmware and preferably `CONFIG_NET=n` in production after dependency validation.

Do not blindly enable all hardware. Capture the ThinkPad inventory and trim only after it boots reliably.

## 5. Application architecture

```text
app/
├── CMakeLists.txt
├── include/writeros/
│   ├── model.h
│   ├── persistence.h
│   ├── commands.h
│   ├── platform.h
│   └── ui.h
├── src/
│   ├── main.c
│   ├── model.c
│   ├── validation.c
│   ├── persistence.c
│   ├── commands.c
│   ├── platform_drm.c
│   ├── input_libinput.c
│   ├── input_evdev.c          # optional fallback, not required initially
│   ├── ui_shell.c
│   ├── ui_menu.c
│   ├── ui_Organizer.c
│   ├── ui_detail.c
│   └── ui_dialog.c
└── tests/
    ├── test_model.c
    ├── test_validation.c
    ├── test_persistence.c
    └── fixtures/
```

### Boundaries

- `model` owns memory, IDs, hierarchy, order, dirty state, and semantic validation. It has no LVGL includes.
- `persistence` translates validated models to/from JSON and performs safe I/O. It has no LVGL includes.
- `commands` implements add/rename/move/delete as transactional model operations and exposes undo-ready command boundaries, though undo itself is later.
- `platform` initialises DRM/input and emits normalised pointer/key events. Platform code does not mutate the book.
- `ui` creates LVGL objects, maps user actions to commands, and rerenders affected Organizer rows from model state.
- `main` wires components, reports startup failures, and owns shutdown/reload flow.

LVGL calls occur only on the main/UI thread. Do not call LVGL from udev/libinput callbacks or a persistence worker.

### Event loop

Milestone 1 should remain single-threaded unless profiling proves otherwise:

1. initialise logging, model/persistence, LVGL, DRM, input;
2. obtain libinput's file descriptor and poll it with a short timeout derived from `lv_timer_handler()`;
3. dispatch all pending input events into LVGL input state;
4. run the LVGL timer handler;
5. process queued UI commands synchronously;
6. save only on explicit request, showing a busy state for the brief operation.

This avoids LVGL locking and is sufficient for an 8 MiB maximum JSON structure file. If persistence later moves to a worker, the worker receives immutable snapshots and returns results via a queue.

### Display selection

Use LVGL's Linux DRM backend or a thin v9.6-compatible wrapper derived from the official Linux port. Select the connected connector and preferred mode; in QEMU, the run script requests a known virtual display. If multiple connectors are connected, prefer the internal panel (`eDP`/`LVDS`), then the first preferred-mode connector. Log connector/mode choices to serial.

Software rendering is the baseline. Do not add Mesa, GBM, EGL, or OpenGL only to reach Milestone 1 unless LVGL 9.6's selected DRM path requires them; if it does, document the measured image/memory impact before accepting the dependency.

### Input selection

The normal target backend creates a libinput udev context and assigns `seat0`. It accepts pointer motion/buttons and keyboard press/release. Touch may map to the pointer later. Hotplug is handled through libinput events.

Normal operation must not rely on event-node numbers. A direct evdev backend is allowed for QEMU diagnostics or recovery and must select devices via `/dev/input/by-id`/capabilities or explicit command-line arguments. Never guess `event0`.

The pointer cursor is an LVGL object registered with the pointer input device. Keyboard input uses an LVGL keypad/group with explicit focus order. Key mapping lives in one adapter table and is unit-tested where practical.

## 6. Book model

The JSON contract is defined by `schema/book.schema.json`; `sample/book.json` is the canonical example.

In-memory representation:

```c
typedef enum {
    WRITEROS_NODE_SECTION,
    WRITEROS_NODE_CHAPTER,
    WRITEROS_NODE_PAGE
} writeros_node_type;

typedef struct writeros_node {
    char id[37];
    writeros_node_type type;
    char *title;
    char *content_file;              /* required for page, otherwise NULL */
    struct writeros_node **children; /* ordered */
    size_t child_count;
    size_t child_capacity;
    struct writeros_node *parent;    /* runtime only, never serialised */
} writeros_node;
```

The project owns a synthetic root object; the UI displays its title but displays only its children as Organizer rows. UUIDv4 values are generated from `getrandom(2)`, with version/variant bits set explicitly. Generation failure is a visible error; no timestamp/counter fallback is permitted.

### Semantic validation beyond JSON Schema

- project and node UUIDs are canonical and globally unique;
- titles are non-empty after trimming and within the scalar-value limit;
- total count/depth/file-size limits are enforced before allocation grows unchecked;
- pages have zero children and a unique safe `pages/<uuid>.md` path;
- chapters contain pages only;
- sections contain sections, chapters, or pages;
- the graph is an owned tree with no duplicate object references;
- unknown format/version is rejected without rewriting the file.

JSON object property order is not semantically important. Children array order is authoritative. Serialisation should be deterministic (two-space indent, newline at EOF) to aid review.

## 7. Safe persistence

For `/data/book.json`:

1. validate the in-memory model;
2. serialise to memory and re-parse/validate that representation;
3. open a unique temporary file such as `.book.json.tmp.<pid>.<random>` in `/data` with `O_CREAT|O_EXCL`, mode `0600`, and no symlink following;
4. write fully, check every return value, `fsync` the temp file, then close;
5. if the primary exists and is valid, create/update `.book.json.bak` through its own temp + atomic rename sequence;
6. `rename()` the new temporary file over `book.json` atomically;
7. open and `fsync` the containing directory;
8. clear dirty state only after all required steps succeed.

On any failure before primary rename, unlink only the known temporary file and keep the primary untouched. A directory-fsync failure after rename is reported as an uncertain durability state; do not claim success silently. All temp and backup paths stay on the same filesystem.

On load, do not silently replace a corrupt primary. Preserve it, report the validation error and backup availability, and allow an explicit recovery action in the graphical error screen. For Milestone 1, a recovery choice may copy the backup to a new primary using the same safe-save path.

## 8. Startup and privilege model

Create a locked `writeros` user in the target filesystem, belonging only to the groups required for DRM/input access. Udev rules set group ownership/modes for the relevant devices. `/data` is owned by this user and mode `0700`. The app should not run as root after device permissions are proven.

BusyBox init launches a small `S99writeros` supervisor script. It starts WriterOS, captures exit status to serial, waits at least two seconds after a crash, and applies a longer delay after repeated rapid failures. The script shall not contain an unbounded zero-delay loop.

## 9. Network exclusion

Production verification has three layers:

1. kernel config audit (`CONFIG_NET` absent/disabled where viable);
2. Buildroot/package audit: no network daemons, clients, browsers, remote logging, CA bundle, or update tools;
3. runtime audit: no network interfaces beyond loopback (or no network stack), no listening sockets, and QEMU launched with `-nic none`.

Host networking used to download pinned sources is a build concern and does not change the target requirement.

## 10. Failure surfaces

| Failure | User-visible response | Diagnostic evidence |
|---|---|---|
| No DRM connector/device | serial error; recovery console only in dev image | DRM device/connector enumeration |
| No input device | shell remains visible with banner; keyboard/pointer may hotplug | libinput device-add log |
| Missing book | seed sample atomically | one informational log |
| Invalid book | graphical error with path/reason and backup option | structured validation path |
| Read-only/full data disk | dirty indicator remains; save error dialog | errno + free-space log |
| App crash | init restarts with backoff | serial exit code/signal |

Logs must not contain document contents.
