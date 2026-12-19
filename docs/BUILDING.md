# Building HyNIX on Windows

HyNIX 1.2.1 / HyCORE 0.9.3. The EDK II package name is still `AIOSPkg`
for the existing build setup.

## 1. Install the tools

| Tool | Notes |
|---|---|
| Visual Studio Build Tools | "Desktop development with C++" workload |
| Git | https://git-scm.com |
| Python 3 | needed by EDK II (`py -3`) |
| NASM | add to PATH, or set `NASM_PREFIX` |
| QEMU | to run the result (https://www.qemu.org) |

## 2. Folder layout (EDK II workspace)

```
C:\AIOS\
  edk2\                  EDK II checkout          (not part of this repo)
  src\AIOSPkg\           this repo's src\AIOSPkg  (the package)
  USB\                   staging folder that QEMU boots from
  aios.bat               aios.bat from this repo
```

```bat
cd C:\AIOS
git clone https://github.com/tianocore/edk2.git
cd edk2
git submodule update --init
```

## 3. Package files

`src\AIOSPkg\AIOSPkg.dsc` lists the modules under `[Components]`:

```
src/AIOSPkg/Application/HyNIX.inf
src/AIOSPkg/Application/Hello.inf
```

and the USB network drivers from MdeModulePkg (`UsbRndis`, `UsbCdcEcm`,
`UsbCdcNcm`, `NetworkCommon`). The library classes are listed under
`[LibraryClasses]` (`UefiLib`, `BaseLib`, `BaseMemoryLib`, `PrintLib`,
`DevicePathLib`, `UefiBootServicesTableLib`, `UefiRuntimeServicesTableLib`,
`MemoryAllocationLib`, `UefiUsbLib`, ...). `HyNIX.inf` also names the
protocols used: file system, block I/O, graphics output, CPU I/O 2,
PCI root bridge I/O, USB I/O, simple network, IPv4 config, DNS4, TCP4.

## 4. Build with the repo script

From the repo folder:

```bat
build.bat
```

`build.bat` copies `src\AIOSPkg` into `C:\AIOS\src\AIOSPkg`, sets up
Visual Studio and EDK II, builds with `-a X64 -t VS2026 -b DEBUG`, then
copies the result to `HyNIX.efi` and `EFI\BOOT\BOOTX64.EFI` in the repo
folder (both are in `.gitignore`). Pass a different workspace root as the
first argument: `build.bat D:\AIOS`.

To build by hand, open a Developer Command Prompt for VS and run:

```bat
cd C:\AIOS\edk2
call edksetup.bat Reconfig
set PACKAGES_PATH=C:\AIOS\src
call BaseTools\BinWrappers\WindowsLike\build.bat -p C:\AIOS\src\AIOSPkg\AIOSPkg.dsc -a X64 -t VS2026 -b DEBUG
```

(use your own toolchain tag: `VS2022`, `VS2026`, ...). The result is
`Build\AIOSPkg\DEBUG_VS2026\X64\HyNIX.efi`.

## 5. Run

`aios.bat` builds, stages `EFI\BOOT\BOOTX64.EFI` and
`EFI\HyNIX\BOOTX64.EFI` in `C:\AIOS\USB` and starts QEMU with OVMF and a
network adapter. `aios run` skips the build. If `C:\AIOS\dos.img` exists
it is attached as a second disk for the DOS emulator.

`tools\make-release.ps1` builds and makes the `Downloads\HyNiX-<version>`
release folder from the version in `main.c`:

```bat
powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-release.ps1
```

Other tools: `tools\gen_font.py` makes `hyfont.inc`, `tools\gen_logo.py`
makes `logo.png`, `tools\mkwinhello.bat` and `tools\mkwintest.bat` build
the Windows layer test programs (`WINHELLO.EXE`, `WINTEST.EXE`,
`WINTESTDRV.SYS`).

## Troubleshooting

- **`unresolved external symbol memset`** - the compiler turned a loop into a library call; use `SetMem`/`CopyMem`
  instead of hand-written fill/copy loops.
- **`C2268 ... compiler predefined library helper`** - same cause (see above).
- **Build stops instantly with no error** - `PACKAGES_PATH` does not point at the folder containing `AIOSPkg`.
