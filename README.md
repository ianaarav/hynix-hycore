# HyNIX

**A modern, DOS-inspired operating system for UEFI.** HyNIX combines a command-line shell, a mouse-driven graphical desktop, and a built-in emulator capable of running real MS-DOS and FreeDOS disk images.

Built in C using [EDK II](https://github.com/tianocore/edk2).

```text
====================================
             Welcome to HyNIX
====================================
HyCORE shell version 0.8.0
Type HELP to see available commands. Press Tab to complete.

HyCORE C:\> _
```

> **Platform:** HyNIX currently supports UEFI-only machines (without legacy BIOS/CSM). Legacy BIOS support is planned for a future release.

> **Project status:** Hobby project under active development. Tested using QEMU/OVMF and real UEFI hardware. HyNIX is not yet a replacement for a full standalone operating system. See [Limitations](#limitations).

## Naming and architecture

The HyperTract OS project uses a unified name for the complete operating system, with separate names for its components.

- **HyNIX** — The complete operating system, including its command-line and graphical interfaces.
- **HyCORE** — The command-line shell and command environment within HyNIX.
- **HyNIX GUI** — The graphical user interface and desktop environment.
- **HyCORE Terminal** — The terminal application within the GUI, providing access to the HyCORE shell.

### How they work together

HyNIX is the overall operating system. HyCORE provides its command-line experience, while the HyNIX GUI provides a graphical way to interact with the system. The GUI also includes a HyCORE Terminal.

**In short: HyNIX is the OS. HyCORE is its shell. Both are part of the HyperTract ecosystem.**

## Features

### HyCORE shell

- DOS-style commands: `DIR`, `CD`, `TYPE`, `COPY`, `REN`, `DEL`, `MKDIR`, `TOUCH`, `INFO`, `COLOR`, `MEM`, and more.
- **Did you mean?** suggestions for mistyped commands and file names.
- **Tab completion** for commands and files. Press Tab again to cycle through suggestions.
- Command history and full line editing with arrow keys, Home, End, Delete, and Esc.
- **Drive letters** (`C:`, `D:`, etc.) for every filesystem visible to UEFI.
- Cross-drive file copying, `VOL`, and `DISKS`.
- Run `.EFI` applications by typing their names using `RUN` or directly.

### HyNIX GUI

- Windowed desktop with taskbar, Start menu, clock, desktop icons, and gradient title bars.
- Built-in applications:
  - **HyCORE Terminal** — Runs the actual HyCORE shell with scrollback.
  - **Files** — File browser.
  - **Notepad** — Text editor.
  - **System Info** — System information viewer.
- Mouse support using PS/2 hardware input.
- Keyboard-only mode (`F2`).
- Window controls: move, minimize, maximize, and close.
- Double-click to open desktop items.

### DOS emulator (`DOS`)

- Software **286-class PC** emulation, including CPU, BIOS services (video, keyboard, disk, clock, and timer), XMS memory, and A20 line.
- Boots real **MS-DOS 6.22** and **FreeDOS** from disk image files or raw disks.
- CPU core validated against tens of thousands of real 8088 hardware test vectors.
- Designed to run classic DOS applications, including programs such as Word for DOS 6.

## Quick start (prebuilt)

1. Download the UEFI executable from the [Releases](https://github.com/ianaarav/aios/releases) page.
2. Prepare a FAT32 USB drive with the following directory structure:

```text
USB:\
└── EFI\
    └── BOOT\
        └── BOOTX64.EFI
```

3. Copy the downloaded executable into the `BOOT` folder and rename it to `BOOTX64.EFI`.
4. Boot your computer using the UEFI USB option.

### Running in QEMU

Install [QEMU](https://www.qemu.org/download/#windows), then run the following command, adjusting paths as necessary:

```bat
"C:\Program Files\qemu\qemu-system-x86_64.exe" ^
  -machine q35 -m 512M ^
  -drive if=pflash,format=raw,readonly=on,file="C:\Program Files\qemu\share\edk2-x86_64-code.fd" ^
  -drive if=pflash,format=raw,file=OVMF_VARS.fd ^
  -drive format=raw,file=fat:rw:USB ^
  -net none
```

`OVMF_VARS.fd` is a copy of `edk2-i386-vars.fd` from the QEMU `share` folder.

HyNIX can also boot on real UEFI machines from a FAT32 USB drive using the same `EFI\BOOT\BOOTX64.EFI` directory structure.

## Building from source (Windows)

### Requirements

- Visual Studio Build Tools (C++ workload)
- Git
- Python 3
- NASM
- EDK II source code

For the complete walkthrough, see [docs/BUILDING.md](https://github.com/ianaarav/aios/blob/main/docs/BUILDING.md).

Basic setup:

```bat
git clone https://github.com/tianocore/edk2.git C:\AIOS\edk2
git clone https://github.com/ianaarav/aios.git C:\AIOS\src-repo

rem Copy or link src\AIOSPkg into C:\AIOS\src\AIOSPkg, then:
scripts\aios.bat
```

`scripts/aios.bat` builds the project using EDK II, stages the output, and launches it in QEMU.

## Commands

| Command | Description |
|---|---|
| `HELP` | List all available commands |
| `DIR` / `LS`, `CD`, `PWD` | Browse directories |
| `TYPE` / `CAT` | Display a text file |
| `COPY` / `CP`, `REN`, `DEL` / `RM`, `MKDIR` / `MD`, `TOUCH` | File management |
| `INFO <path>` | Display file details |
| `VOL`, `DISKS` | List volumes and physical disks |
| `RUN <prog>` | Launch an `.EFI` application |
| `GUI [1\|2] [nops2]` | Start the HyNIX GUI |
| `DOS <image or #N> [/RO] [/A]` | Run MS-DOS or FreeDOS from an image or physical disk |
| `COLOR`, `MEM`, `TIME`, `DATE`, `HISTORY`, `EFI`, `VER`, `ABOUT` | Utilities |
| `REBOOT`, `SHUTDOWN`, `EXIT` | System control and exit |

### GUI keyboard shortcuts

- `F1` — Open menu
- `F2` — Keyboard-only mode
- `F3` — Switch to next window
- `F4` — Close window
- `F10` — Exit GUI

### DOS emulator controls

- `F12` — Leave the DOS emulator.

## Running DOS

Use `DISKS` to identify your DOS disk, then start the emulator:

```text
DISKS                 (Find the number of your DOS disk, e.g. Disk 1)
DOS #1                (Boot it; answer y to the write warning)
DOS #1 /RO             (Boot without writing to the disk)
DOS floppy.img         (Run a disk image directly from a file)
```

For configuration advice, `CONFIG.SYS` recommendations, and troubleshooting, see [docs/DOS-EMULATOR.md](https://github.com/ianaarav/aios/blob/main/docs/DOS-EMULATOR.md).

> **Copyright notice:** Do not commit or distribute MS-DOS, Windows, or Microsoft Word disk images. They are copyrighted software. FreeDOS is free software and is suitable for testing.

## Project layout

```text
src/AIOSPkg/                EDK II package
  AIOSPkg.dsc               Platform description
  Application/
    main.c                  HyCORE shell, filesystem, drive letters, commands
    gui.inc                 HyNIX GUI desktop and applications
    dos.inc                 DOS command and UEFI host-side emulator
    x86cpu.inc              286 real-mode CPU core
    x86bios.inc             Software BIOS, XMS memory manager, boot logic
    AIOS.inf                Module description
    Hello.c                 Sample UEFI application
    Hello.inf               Sample application description

kernel/                     Experimental bare-metal x86_64 kernel
                            (Limine, legacy BIOS boot)

scripts/aios.bat            Build and run helper
docs/                       Build guide and DOS emulator guide
```

## Limitations

- HyNIX currently runs as a UEFI application, not as a standalone operating system kernel.
- The `kernel/` directory contains a separate experimental bare-metal kernel project.
- DOS emulator limitations:
  - Text mode only; VGA/CGA graphics are not yet implemented.
  - No mouse support inside DOS.
  - No sound, printer, or EMS support.
  - No 386-specific programs such as Windows 3.x or EMM386.
- Mouse support requires a PS/2 mouse device. Otherwise, use keyboard-only mode (`F2`).
- Testing has primarily been performed in QEMU/OVMF, with limited real-hardware testing.

## Roadmap

- [ ] Mouse and graphics modes inside the DOS emulator.
- [ ] Run DOS inside a desktop window.
- [ ] `INSTALL` command to install HyNIX to a disk and create a boot entry.
- [ ] Battery charge and health reporting.
- [ ] More desktop applications.
- [ ] Batch scripts, pipes, and redirection in HyCORE.

## Credits

- [EDK II](https://github.com/tianocore/edk2) (TianoCore) — Build system and UEFI libraries (BSD-2-Clause-Patent).
- 8×8 bitmap font — Public domain.
- [SingleStepTests/8088](https://github.com/SingleStepTests/8088) — Hardware test vectors used to validate the CPU core.
- [FreeDOS](https://www.freedos.org/) — Used for testing the DOS emulator.
- [Limine](https://github.com/limine-bootloader/limine) — Bootloader for the experimental BIOS kernel.

## License

[MIT License](https://github.com/ianaarav/aios/blob/main/LICENSE)
