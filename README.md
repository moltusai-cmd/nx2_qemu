# nx2_qemu

Hybrid **HLE (High-Level Emulation)** environment for running **real decrypted Nintendo Switch 2 (Ounce 23.0.1) system modules and applets** under **QEMU `mach-virt` (ARM64)** with **Atmosphère Mesosphere** and a host **Vulkan GPU daemon** (`gpu_host`).

> **Legal Notice:** This repository contains **NO Nintendo firmware, NO cryptographic keys, NO ROMs, and NO proprietary binaries**. You must dump your own Switch 2 console using the included homebrew dumper sources (`dumpers/nx2-fw-dumper` and `dumpers/nx2-romfs-dumper`).

---

## Screenshots

All screenshots below were captured directly from real Switch 2 `23.0.1` `SystemProgram` applets running on QEMU + Mesosphere + `gpu_host` (Vulkan on Intel Iris Xe).

### HOME Menu (`0400000000001000` — `System`)

![HOME Menu](docs/screenshots/home_menu.png)

### System Applets

| Account Icon Picker (`1007`) | Controllers (`1003`) |
|---|---|
| ![Account Icon Picker](docs/screenshots/account_icons.png) | ![Controllers](docs/screenshots/controller.png) |

| Parental Controls PIN (`1001`) | Virtual Keyboard — `NxSwkbd` (`1041`) |
|---|---|
| ![Parental Controls PIN](docs/screenshots/pin.png) | ![Virtual Keyboard](docs/screenshots/nxswkbd.png) |

| Maintenance / Recovery Mode (`1015`) | GameShare — `Splay` (`1048`) |
|---|---|
| ![Maintenance Mode](docs/screenshots/maintenance.png) | ![GameShare](docs/screenshots/splay_gameshare.png) |

| User Page — `MyPage` (`1013`) |
|---|
| ![MyPage](docs/screenshots/mypage.png) |

---

## Architecture

Instead of emulating Switch 2 BootROM, T239 crypto, and low-level UFS hardware, `nx2_qemu` runs an 8-core **Atmosphère Mesosphere** (`qemu_virt`) kernel on patched **QEMU 9.2.0 `mach-virt`**, paired with four custom HLE KIP1 modules (`sm_nx2`, `fs_nx2`, `pm_nx2`, `nx2_loader`) that serve decrypted Switch 2 `NSO0` processes and `RomFS` images dumped from your console.

```text
+-------------------------------------------------------------------+
| Real Switch 2 SystemProgram / Applets (EL0 ARM64 NSO0, 23.0.1)    |
|  settings, ns, am, adraw, System (qlaunch), Pin, Account, ...     |
+---------------------------------+---------------------------------+
                                  | SVC + CMIF / TIPC IPC
                                  v
+-------------------------------------------------------------------+
| Atmosphère Mesosphere (8-core qemu_virt, patched)                 |
|  HLE KIPs: sm_nx2 | fs_nx2 | pm_nx2 | nx2_loader                  |
+----------------+--------------------------------+-----------------+
                 | MMIO 0x090C0000                | MMIO 0x090D0000
                 | (nx2-gpu-bridge)               | (nx2-save-bridge)
                 v                                v
+----------------------------------+   +----------------------------+
| gpu_host (C++20 / Vulkan)        |   | Host SaveData directory    |
|  - Eglantine MME64 interpreter   |   |  (NX2_SAVE_DIR)            |
|  - Ampere SASS -> Maxwell -> SPV |   +----------------------------+
|  - BlockLinear/ASTC/DXT textures |
|  - X11 window + HID input inject |
+----------------------------------+
```

### Validated Applets (`23.0.1`)

| Title ID | Name | Status |
|---|---|---|
| `0400000000001000` | `System` (HOME Menu) | Working |
| `0400000000001001` | `Pin` (Parental Controls) | Working |
| `0400000000001003` | `Controller` | Working |
| `0400000000001007` | `Account` (Profile / Icon Picker) | Working |
| `0400000000001009` | `MiiEdit` | Working |
| `0400000000001013` | `MyPage` | Working |
| `0400000000001015` | `Maintenance` (Recovery Mode) | Working |
| `0400000000001041` | `NxSwkbd` (Virtual Keyboard) | Working |
| `0400000000001048` | `Splay` (GameShare) | Working |

---

## Repository Layout

```text
nx2_qemu/
├── docs/screenshots/      # Verified HOME Menu & applet screenshots
├── qemu/
│   ├── hw_misc/           # Custom QEMU MMIO devices (GPU/HID & SaveData bridges)
│   └── patches/           # Minimal patch on top of upstream QEMU v9.2.0
├── patches/               # Atmosphère Mesosphere patch for 8-core qemu_virt
├── gpu_host/              # Host Vulkan GPU daemon (Ampere->Maxwell->SPIR-V + MME64)
├── hle/                   # HLE KIP1 modules & userland harness NROs
│   ├── sm_nx2/            # Service Manager HLE
│   ├── fs_nx2/            # Filesystem HLE (sysdata/sysprog RomFS + SaveData bridge)
│   ├── pm_nx2/            # Process/OS/GPU/HID/Applet HLE server
│   ├── nx2_loader/        # Dynamic NSO0/NPDM process loader
│   ├── applet_host/       # SystemApplet NRO harness
│   └── nro_test/          # Minimal userland test NRO
├── tools/                 # Packing, launch, and applet testing scripts
├── dumpers/               # Switch 2 homebrew dumper NRO sources (libounce)
│   ├── nx2-fw-dumper/     # Dumps ExeFS + sysdata RomFS
│   └── nx2-romfs-dumper/  # Dumps SystemProgram (applet) RomFS via SD or TCP
└── scripts/
    ├── setup_deps.sh      # Fetches & patches QEMU, Atmosphère, Eglantine
    └── build_all.sh       # Builds QEMU, Mesosphere, gpu_host, dumpers, HLE KIPs
```

---

## Prerequisites

Tested on **Linux x86_64** with an **Intel Iris Xe** Vulkan GPU (`1.4`).

- **Build tools:** `git`, `gcc`, `g++` (C++20), `make`, `meson`, `ninja-build`, `pkg-config`, `python3`, `python3-pil` (Pillow)
- **Libraries:** `libvulkan-dev`, `libx11-dev`, `libglib2.0-dev`, `libpixman-1-dev`, `zlib1g-dev`
- **Console toolchain:** [devkitPro](https://devkitpro.org/) (`devkitA64`, `libnx`, `elf2kip`, `elf2nro`) with `DEVKITPRO` exported (typically `/opt/devkitpro`), plus [libounce](https://github.com/ouncebrew/libounce) installed into `$DEVKITPRO/libounce` for building Switch 2 NROs.

---

## Step 1: Dump Your Own Switch 2 (`23.0.1`)

Build the dumper NROs on your PC:

```bash
export DEVKITPRO=/opt/devkitpro
./scripts/build_all.sh --dumpers-only
```

1. **ExeFS & `sysdata` RomFS:** run `dumpers/nx2-fw-dumper/nx2-fw-dumper.nro` on your Switch 2.
2. **Applet (`sysprog`) RomFS:** run `dumpers/nx2-romfs-dumper/nx2-romfs-dumper.nro` on your Switch 2 (see [`dumpers/nx2-romfs-dumper/README.md`](dumpers/nx2-romfs-dumper/README.md) for SD or TCP receiver usage with `tools/romfs_receiver.py`).

Place the resulting dump under `./dump` (or point `NX2_DUMP_DIR` to it):

```text
dump/
├── nx2_exefs_dump/
│   ├── 0400000000000008/  # main + main.npdm
│   ├── 0400000000001000/  # System (qlaunch)
│   └── ...
└── nx2_romfs_dump/
    ├── sysdata/           # 04000000000008xx.romfs
    └── sysprog/           # 04000000000010xx.romfs
```

---

## Step 2: Fetch Dependencies & Build

```bash
./scripts/setup_deps.sh
NX2_DUMP_DIR=/path/to/your/dump ./scripts/build_all.sh
```

`setup_deps.sh` clones the pinned upstream commits into `third_party/` and applies:
- `qemu/patches/qemu-9.2.0-nx2.patch` + `qemu/hw_misc/nx2_{gpu,save}_bridge.c` onto QEMU `v9.2.0`
- `patches/atmosphere-mesosphere-nx2.patch` onto Atmosphère
- [Eglantine](https://github.com/Eglantine-Community/Eglantine) (headers used by `gpu_host` for MME64 & Ampere SASS lowering)

---

## Step 3: Run & Test

### 1. Verify the Vulkan GPU host

```bash
./gpu_host/nx2_gpu_host --self-test
```

Expected final line: `[self-test] ALL CHECKS PASSED`.

### 2. Boot the HOME Menu (windowed)

```bash
NX2_DUMP_DIR=/path/to/your/dump ./tools/run_virt8.sh 120
```

Useful environment variables:
- `NX2_GPU_HEADLESS=1` — run without an X11 window
- `NX2_SAVE_DIR=/path/to/saves` — persistent host SaveData directory (default: `./savedata`, set `""` to disable)
- `NX2_QEMU_ACCEL=tcg,thread=single,tb-size=128` — default TCG tuning (measured fastest & lowest host CPU cost for this workload)

### 3. Launch a specific applet (headless + verdict + screenshot)

```bash
NX2_DUMP_DIR=/path/to/your/dump python3 tools/applet_harness.py 0400000000001001 105
```

Outputs are written to `shots/`:
- `ser_<tid>.log` — guest UART serial log
- `gpu_<tid>.log` — Vulkan GPU host log & counters
- `frame_<tid>.ppm` / `frame_<tid>.png` — rendered framebuffer snapshot
- `verdict_<tid>.txt` — automated `PASS`/`FAIL` summary

To run the full validated applet matrix:

```bash
NX2_DUMP_DIR=/path/to/your/dump ./tools/run_matrix.sh 105
```

---

## Credits & Licenses

This repository is distributed under the **GNU General Public License v3.0** (`LICENSE`), matching Eglantine. Upstream projects fetched by `scripts/setup_deps.sh` retain their own licenses:

- **QEMU** (GPLv2+): <https://www.qemu.org/>
- **Atmosphère / Mesosphere** (GPLv2): <https://github.com/Atmosphere-NX/Atmosphere>
- **Eglantine** (GPLv3): <https://github.com/Eglantine-Community/Eglantine>
- **libounce** (ISC): <https://github.com/ouncebrew/libounce>
- **devkitPro**: <https://devkitpro.org/>
