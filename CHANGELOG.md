# Changelog

## 1.2.1 — Wi-Fi scan, firmware search and WINDRV diagnostics
HyNIX 1.2.1 / HyCORE 0.9.3
- PCI access now uses the UEFI PCI Root Bridge I/O protocol (ports 0xCF8/0xCFC as fallback) and walks every root bridge, bus, device and function
- New `WIFI SCAN` command lists every PCI device (address, vendor:device, subsystem, revision, class), marks class 0x02 network controllers with `NETWORK` and known 9462 IDs with `[9462 ID]`
- `WIFI PROBE` accepts all known 9462 IDs: 9DF0, A370, 02F0, 00A0, 00A4, 02A0, 02A4, 40A4, 42A4, 31DC (PCIe and CNVi forms, for example 00:14.3). If no ID matches, it prints the IDs checked and asks for the output of `WIFI SCAN`
- `WIFI FIRMWARE` searches the USB root and common folders (`\`, `\EFI\HyNIX`, `\EFI\BOOT`) on every drive, prints each path it tries (`try ... found` / `not found`), states the file name it wants (`IWLWIFI.9462.UCODE`) and lists the result
- `WINDRV`: every failure prints the reason, the value found and the UEFI status text. If the file is not in the current folder, WINDRV also searches the drive root, `\EFI\HyNIX` and `\EFI\BOOT` on every drive and names the paths it tried. Error code 71 was not reproduced in QEMU: `WINDRV WINTESTDRV.SYS` loads the test driver cleanly with the same build
- Version numbers: HyNIX 1.2.1 and HyCORE 0.9.3

## 1.2.0 — Wi-Fi bring-up and wider Windows layer
HyNIX 1.2.0 / HyCORE 0.9.2
- Wi-Fi card bring-up for the Intel Wireless-AC 9462 (PCI 8086:9DF0): `WIFI PROBE` finds the card, enables memory space and bus mastering, maps BAR0, resets and powers it on, takes PCI ownership, and shows the registers, HW revision, MAC address and RF-kill state (Stage A)
- `WIFI FIRMWARE [file]` reads an Intel ucode file (default `IWLWIFI.9462.UCODE`), checks the IWL magic, the 88-byte header, the API version and the TLV sections; `WIFI STATUS` shows the last result
- Firmware load into the card, scan and WPA2 connect are not done yet (see `WIFI.md`)
- Windows layer stage 1b: more kernel32 calls (console mode, code-page conversion, version, IDs, system info, critical sections, interlocked functions), a small C run-time (`msvcrt.dll`, `ucrtbase.dll`, `vcruntime140.dll`, API-set CRT names) with printf/sprintf, malloc, string and memory functions
- `CreateThread` (runs the thread function at once and returns its exit code), TLS (`TlsAlloc`/`Get`/`Set`/`Free`) and a small TEB/PEB on the GS base
- Small `user32.dll`/`gdi32.dll` set: MessageBoxA, window class, CreateWindowExA, message loop and paint calls (drawing does not paint on the HyNIX desktop yet)
- Driver path start: `WINDRV <file.sys>` maps a 64-bit native driver image and resolves imports against the first kernel shim functions; DriverEntry is not called yet
- Version numbers: HyNIX 1.2.0 and HyCORE 0.9.2 are shown on the splash, in the banner, `VER`, `ABOUT`, the About and System Info windows, the control panel and the boot log

## 1.1.0 — Windows programs
HyNIX 1.1.0 / HyCORE 0.9.1
- Windows subsystem layer stage 1: `WINRUN <file.exe> [args]` (or typing the `.EXE` name) loads a 64-bit Windows PE file from the HyNIX file system, applies relocations, binds imports and runs it
- kernel32 shim: console output, file open/read/write/close, process exit, heap and `VirtualAlloc`, string helpers, timing
- Test program `WINHELLO.EXE` (built by `tools\mkwinhello.bat`) and notes in `winlayer.inc`

## 1.0.0 — HyNIX
HyNIX 1.0.0 / HyCORE 0.9.0
- New name and identity: HyNIX (the OS) and HyCORE (the shell), formerly AIOS
- HyNIX logo: ring-and-H mark with a word mark on the splash, the desktop, the About window and the boot icon (`logo.svg`, `logo.png`)
- New boot splash: pitch black background, HyNIX logo in a loading box in the middle, progress line under the box, status text low on the screen, real boot steps and a quick fade; any key skips it, `CONFIG SET fastboot on` skips it on every boot
- Redesigned desktop: dark chrome, one accent colour, new taskbar with clock and date, launcher with type-to-search, notification centre and toasts
- HyType text rendering: subpixel (ClearType-style) text with red, green and blue samples, 2.2 gamma, hinted Segoe UI glyphs converted by `tools/gen_font.py` (fallback DejaVu Sans Mono)
- New apps: Settings (control panel), System Monitor, Browser, Network Status and the HyNIX installer
- Stable PS/2 mouse and touchpad: PS/2 is used only when the firmware has no pointer of its own, packet sync and overflow checks, 4-byte IntelliMouse packets, 100 Hz, jump clamp and a half-step remainder for small even moves
- Shell features: `SCRIPT <file>` (`.HYS` files run by name), `OPEN <app>`, `CLOSE [app|all]`, `WINDOWS`, `CONFIG`, `LOG`, `SNAPSHOT SAVE|LIST|RESTORE|DELETE`, `RECOVERY`
- Network through the UEFI stack: adapter and link state, IPv4 address, DNS lookup and HTTP for the browser; USB tethering drivers (`UsbRndis.efi`, `UsbCdcEcm.efi`, `UsbCdcNcm.efi`, `NetworkCommon.efi`)
- Safe installer: copies files to one partition you choose and can add a UEFI boot entry; it never formats, partitions or deletes

## 0.8.0 — HyCORE shell and desktop apps
- Shell named HyCORE with its own version number in the banner
- Calculator and System Info added to the desktop; GUI Terminal, Files and Notepad

## 0.7.0 — DOS emulator
- `DOS` command: boots MS-DOS / FreeDOS from a disk image file or a raw disk (`DOS #N`)
- 286 real-mode CPU core validated against 8088 hardware test vectors
- Software BIOS (INT 10h/11h/12h/13h/14h/15h/16h/17h/19h/1Ah), XMS memory manager, A20 line, HMA
- Keyboard translation incl. Alt, Ctrl, Shift+F-keys; CP437 box drawing on the UEFI console

## 0.6.x — Desktop
- `GUI`: windows, taskbar, start menu, clock, desktop icons, gradient title bars, maximize/restore
- Apps: Terminal (real shell, scrollback), Files, Notepad, System Info
- PS/2 mouse driver talking to the keyboard controller directly; keyboard-only mode (`F2`)
- Shortcuts: `F1` menu, `F3` next window, `F4` close window, `F10` exit

## 0.5.0 — Smarter shell
- "Did you mean?" for commands and file names, Tab completion
- Drive letters, `VOL`, `DISKS`, `REN`, `RUN`, cross-drive `COPY`

## 0.4.0 — Shell additions
- `PWD`, `TOUCH`, `INFO`, `RM`

## 0.3.0 — Real shell
- Line editor with history, file commands (`DIR`, `CD`, `TYPE`, `MKDIR`, `DEL`, `COPY`), colors, `MEM`, `REBOOT`

## 0.2.0 — First boot
- UEFI shell application: `HELP`, `VER`, `ABOUT`, `ECHO`, `TIME`, `DATE`, `EFI`, `EXIT`

## kernel/ — BIOS experiment
- Bare-metal x86_64 kernel booted by Limine on legacy BIOS: framebuffer text console, PS/2 keyboard,
  RTC, RAM disk, shell
