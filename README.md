# HyNIX

**A modern, DOS-inspired operating system for UEFI.** HyNIX combines a command-line shell, a mouse-driven graphical desktop, a built-in emulator capable of running real MS-DOS and FreeDOS disk images, and a subsystem that runs 64-bit Windows programs.

Built in C using [EDK II](https://github.com/tianocore/edk2).

```text
+--------------------------------------+
|  HyNIX                               |
|  the HyperTract operating system     |
+--------------------------------------+
HyNIX 1.2.1 - the HyperTract operating system (formerly AIOS)
HyCORE shell 0.9.3. Type HELP for commands. Press Tab to complete.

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
- **HyType** — HyNIX's subpixel text engine.
- **Windows layer** — The part of HyNIX that loads and runs Windows executables and drivers.

### How they work together

HyNIX is the overall operating system. HyCORE provides its command-line experience, while the HyNIX GUI provides a graphical way to interact with the system. The GUI also includes a HyCORE Terminal.

**In short: HyNIX is the OS. HyCORE is its shell. Both are part of the HyperTract ecosystem.**

Current versions: **HyNIX 1.2.1**, **HyCORE 0.9.3**. `VER` shows both.

## Features

### HyCORE shell

- DOS-style commands: `DIR`, `CD`, `TYPE`, `COPY`, `REN`, `DEL`, `MKDIR`, `TOUCH`, `INFO`, `COLOR`, `MEM`, and more.
- **Did you mean?** suggestions for mistyped commands and file names.
- **Tab completion** for commands and files. Press Tab again to cycle through suggestions.
- Command history and full line editing with arrow keys, Home, End, Delete, and Esc.
- **Drive letters** (`C:`, `D:`, etc.) for every filesystem visible to UEFI.
- Cross-drive file copying, `VOL`, and `DISKS`.
- Run `.EFI` applications by typing their names using `RUN` or directly.
- Run `.EXE` programs with `WINRUN` or by typing the name.
- **Scripts:** `SCRIPT <file>` runs one command per line; `.HYS` files run by name.
- **Control from the shell:** `OPEN <app>`, `CLOSE [app|all]`, `WINDOWS`.
- **Settings and logs:** `CONFIG [SET key value|RESET]`, `LOG` (the boot log in `\EFI\HyNIX\BOOT.LOG`).
- **Snapshots and recovery:** `SNAPSHOT SAVE|LIST|RESTORE|DELETE <name>` and `RECOVERY`.

### HyNIX GUI

- Windowed desktop with dark chrome, taskbar with centred clock and date, launcher with type-to-search, notification centre and toasts.
- Built-in applications:
  - **HyCORE Terminal** — Runs the actual HyCORE shell with scrollback.
  - **Files** — File browser.
  - **Notepad** — Text editor.
  - **Calculator** — Arithmetic with exact scaled integers.
  - **System Info** — System information viewer.
  - **Settings** — Control panel (theme, wallpaper, accent colour, clock seconds, alerts, PS/2 polling, network and install tools).
  - **System Monitor**, **Browser**, **Network Status** and the **HyNIX installer** (copies files to one partition and can add a UEFI boot entry; it never formats, partitions or deletes).
- **Splash screen:** pitch black background, the HyNIX logo in a loading box, a progress line and the version number; real boot steps and a quick fade. Any key skips it. `CONFIG SET fastboot on` skips it on every boot.
- **HyType text** — subpixel (ClearType-style) rendering with red, green and blue samples, a 2.2 gamma curve and hinted Segoe UI glyphs (converted to glyph tables by `tools/gen_font.py`). Subpixel order is set by `HYTYPE_SUBPIXEL_ORDER` in `gui.inc`.
- Mouse support using PS/2 or the firmware pointer. PS/2 is used only when the firmware has no pointer of its own; packets are synced and checked, 4-byte IntelliMouse/touchpad packets are supported, polling runs at 100 Hz, big jumps are clamped and a half-step remainder smooths small moves.
- Keyboard-only mode (`F2`).
- Window controls: move, minimize, maximize, and close.
- Double-click to open desktop items.

### Windows layer

- `WINRUN <file.exe> [args]` (or typing a `.EXE` name) loads a 64-bit Windows PE file from the HyNIX file system, applies relocations, binds imports and runs it.
- kernel32 shim: console output, file open/read/write/close, process exit, heap and `VirtualAlloc`, string helpers, timing, console mode, code-page conversion, version, process and thread IDs, critical sections, interlocked functions.
- Small C run-time for `msvcrt.dll`, `ucrtbase.dll`, `vcruntime140.dll` and API-set CRT names: printf, sprintf, snprintf, malloc, calloc, realloc, free, string and memory functions, exit and abort.
- `CreateThread` runs the thread function at once and returns its exit code (one thread at a time). TLS works (`TlsAlloc`, `TlsGetValue`, `TlsSetValue`, `TlsFree`). A small TEB/PEB is placed on the GS base.
- Small `user32.dll`/`gdi32.dll` set: MessageBoxA, RegisterClassA, CreateWindowExA, ShowWindow, GetMessageA, DispatchMessageA, DefWindowProcA, PostQuitMessage and paint calls.
- `WINDRV <file.sys>` checks a 64-bit native driver image and its imports against the first kernel shim functions. On failure it prints the reason, the value found and the UEFI status text, and it searches the drive root and common folders when the file is not in the current folder.

### Wi-Fi (Intel Wireless-AC 9462)

- `WIFI SCAN` lists every PCI device on the machine (address, vendor:device, subsystem, revision and class) and marks class 0x02 network controllers with `NETWORK`; known 9462 IDs get `[9462 ID]`. PCI access uses the UEFI PCI Root Bridge I/O protocol and walks every root bridge, bus, device and function, so both the PCIe and CNVi forms (for example 00:14.3) are found.
- `WIFI PROBE` accepts all known 9462 IDs (9DF0, A370, 02F0, 00A0, 00A4, 02A0, 02A4, 40A4, 42A4, 31DC), enables memory space and bus mastering, maps BAR0, resets and powers the card on, takes PCI ownership, and shows the registers, HW revision, MAC address and RF-kill state.
- `WIFI FIRMWARE [file]` checks an Intel ucode file (default `IWLWIFI.9462.UCODE`): IWL magic, 88-byte header, API version and TLV sections. It searches the USB root, `\EFI\HyNIX` and `\EFI\BOOT` on every drive, prints each path it tries and states clearly which file name it wants.
- `WIFI` / `WIFI STATUS` show the last result.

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

For USB tethering, copy `UsbRndis.efi`, `UsbCdcEcm.efi`, `UsbCdcNcm.efi` and `NetworkCommon.efi` into `EFI\HyNIX\` next to a second copy of `BOOTX64.EFI`. For the Wi-Fi firmware check, copy the firmware file (for example `iwlwifi-Qu-b0-jf-b0-77.ucode`) to the USB root (the folder with the `EFI` folder) and name it `IWLWIFI.9462.UCODE`.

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
| `WINRUN <file.exe> [args]` | Run a 64-bit Windows program through the Windows layer |
| `WINDRV <file.sys>` | Check a Windows driver (.SYS) image and its imports (DriverEntry is not called yet) |
| `WIFI [SCAN\|PROBE\|STATUS\|FIRMWARE file]` | Intel Wireless-AC 9462: list PCI devices, find, reset, power on, check a firmware file |
| `GUI [1\|2] [nops2]` | Start the HyNIX GUI |
| `OPEN <app> [url]`, `CLOSE [app\|all]`, `WINDOWS` | Open, close or list desktop windows |
| `SCRIPT <file>` | Run commands from a text file (`.HYS`) |
| `CONFIG [SET key value\|RESET]`, `LOG` | Settings and boot log |
| `SNAPSHOT SAVE\|LIST\|RESTORE\|DELETE`, `RECOVERY` | Save or restore settings, recovery help |
| `NET`, `USBINFO`, `BROWSE <url>` | Network adapters, USB devices, built-in browser |
| `INSTALL [n]`, `SETTINGS`, `MONITOR` | Installer, control panel, system monitor |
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
    main.c                  HyNIX/HyCORE shell, filesystem, commands, version numbers
    gui.inc                 HyNIX GUI desktop, applications, HyType text, mouse
    apps.inc                Settings, Monitor, Browser, Network, Installer
    net.inc                 UEFI network, DNS and HTTP client
    install.inc             Safe installer and UEFI boot entry
    boot.inc                Boot splash
    winlayer.inc            Windows layer (PE64 loader, kernel32/CRT/user32 shim, .SYS check)
    wifi.inc                Intel Wireless-AC 9462 bring-up (Stage A, firmware file check)
    hyfont.inc              HyType font data (generated from Segoe UI)
    dos.inc                 DOS command and UEFI host-side emulator
    x86cpu.inc              286 real-mode CPU core
    x86bios.inc             Software BIOS, XMS memory manager, boot logic
    AIOS.inf                Module description (HyNIX.inf is the current name)
    Hello.c                 Sample UEFI application
    Hello.inf               Sample application description
  tools/
    gen_font.py             Builds hyfont.inc from Segoe UI (fallback DejaVu Sans Mono)
    gen_logo.py             Builds logo.png from logo.svg
    mkwinhello.bat          Builds the WINHELLO.EXE test program
    mkwintest.bat           Builds the WINTEST.EXE and WINTESTDRV.SYS test files
  WIFI.md                   Wi-Fi design notes for the next stage
  README.md                 Developer notes for this version
  CHANGELOG.md              Version history

kernel/                     Experimental bare-metal x86_64 kernel
                            (Limine, legacy BIOS boot)

scripts/aios.bat            Build and run helper
docs/                       Build guide and DOS emulator guide
```

## Limitations

- HyNIX currently runs as a UEFI application, not as a standalone operating system kernel.
- The `kernel/` directory contains a separate experimental bare-metal kernel project.
- Wi-Fi: only Stage A (PCI, reset, power on) and the firmware file check exist. Firmware load into the card, network scan and WPA2 connect are not done yet.
- Windows layer: 64-bit PE programs only. `CreateThread` runs one thread at a time (not pre-emptive). GUI apps do not draw on the HyNIX desktop yet; MessageBoxA prints to the terminal and window drawing calls return success without painting. No exceptions. `ExitProcess` marks the program as ended but cannot unwind the stack; programs should return from their entry point after it. Drivers are mapped and their imports checked, but `DriverEntry` is not called and there is no kernel-mode switch yet.
- DOS emulator limitations:
  - Text mode only; VGA/CGA graphics are not yet implemented.
  - No mouse support inside DOS.
  - No sound, printer, or EMS support.
  - No 386-specific programs such as Windows 3.x or EMM386.
- Mouse support uses the firmware pointer when present, else PS/2. Without either, use keyboard-only mode (`F2`).
- Touchpad movement is better but still not fully smooth at high sensitivity.
- Testing has primarily been performed in QEMU/OVMF, with limited real-hardware testing.

## Roadmap

- [ ] Wi-Fi Stage B: load firmware into the card and wait for ALIVE; scan for networks.
- [ ] Wi-Fi connect with WPA2 and send simple packets.
- [ ] Windows layer: paint GUI apps on the HyNIX desktop and feed them mouse and keyboard input.
- [ ] Windows layer: real threads and exception handling.
- [ ] Driver path: kernel-mode shim and start of `.SYS` drivers.
- [ ] Mouse and graphics modes inside the DOS emulator.
- [ ] Run DOS inside a desktop window.
- [ ] Battery charge and health reporting.
- [ ] More desktop applications.

## Credits

- [EDK II](https://github.com/tianocore/edk2) (TianoCore) — Build system and UEFI libraries (BSD-2-Clause-Patent).
- HyType glyph data is generated from Segoe UI (Microsoft); only the converted glyph tables are included.
- Intel `iwlwifi` firmware files are from the public linux-firmware repository (see its licence); they are not part of the source tree.
- [SingleStepTests/8088](https://github.com/SingleStepTests/8088) — Hardware test vectors used to validate the CPU core.
- [FreeDOS](https://www.freedos.org/) — Used for testing the DOS emulator.
- [Limine](https://github.com/limine-bootloader/limine) — Bootloader for the experimental BIOS kernel.

## License

[MIT License](https://github.com/ianaarav/aios/blob/main/LICENSE)
