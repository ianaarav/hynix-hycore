@echo off
rem ============================================================
rem  HyNIX one-click build + boot  (save as C:\AIOS\aios.bat)
rem  Usage:  aios         build, stage and boot in QEMU
rem          aios run     skip the build, just boot
rem
rem  If C:\AIOS\dos.img exists it is attached as a second disk, so
rem  the HyNIX command  DOS #1  can run it.
rem ============================================================

set HYNIX_ROOT=C:\AIOS
set VCVARS="C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set QEMU_DIR=C:\Program Files\qemu
set EFI_OUT=%HYNIX_ROOT%\edk2\Build\AIOSPkg\DEBUG_VS2026\X64\HyNIX.efi
set HELLO_OUT=%HYNIX_ROOT%\edk2\Build\AIOSPkg\DEBUG_VS2026\X64\HELLO.efi
set BOOT_DIR=%HYNIX_ROOT%\USB\EFI\BOOT
set HYNIX_DIR=%HYNIX_ROOT%\USB\EFI\HyNIX

if /I "%1"=="run" goto :boot

rem ---------- Build ----------
call %VCVARS% >nul
if errorlevel 1 (
    echo [HyNIX] Could not initialise the Visual Studio environment.
    pause & exit /b 1
)

cd /d %HYNIX_ROOT%\edk2
call edksetup.bat Reconfig >nul 2>&1
set PACKAGES_PATH=%HYNIX_ROOT%\src

echo [HyNIX] Building...
call build -p AIOSPkg\AIOSPkg.dsc -a X64 -t VS2026 -b DEBUG
if errorlevel 1 (
    echo.
    echo [HyNIX] BUILD FAILED - scroll up for the error.
    pause & exit /b 1
)

rem ---------- Stage ----------
if not exist "%BOOT_DIR%" mkdir "%BOOT_DIR%"
if not exist "%HYNIX_DIR%" mkdir "%HYNIX_DIR%"
copy /Y "%EFI_OUT%" "%BOOT_DIR%\BOOTX64.EFI" >nul
if errorlevel 1 (
    echo [HyNIX] Could not copy %EFI_OUT%
    pause & exit /b 1
)
copy /Y "%EFI_OUT%" "%HYNIX_DIR%\BOOTX64.EFI" >nul
if exist "%HELLO_OUT%" copy /Y "%HELLO_OUT%" "%HYNIX_ROOT%\USB\HELLO.EFI" >nul
rem USB tethering drivers (RNDIS, CDC-ECM, CDC-NCM) next to HyNIX.efi
set DRV_OUT=%HYNIX_ROOT%\edk2\Build\AIOSPkg\DEBUG_VS2026\X64
for %%D in (UsbRndis.efi UsbCdcEcm.efi UsbCdcNcm.efi NetworkCommon.efi) do (
    if exist "%DRV_OUT%\%%D" copy /Y "%DRV_OUT%\%%D" "%HYNIX_DIR%\%%D" >nul
)
echo [HyNIX] Staged BOOTX64.EFI in EFI\BOOT and EFI\HyNIX

:boot
rem ---------- Boot ----------
if not exist "%HYNIX_ROOT%\OVMF_VARS.fd" copy "%QEMU_DIR%\share\edk2-i386-vars.fd" "%HYNIX_ROOT%\OVMF_VARS.fd" >nul

set "DOSDISK="
if exist "%HYNIX_ROOT%\dos.img" set "DOSDISK=-drive format=raw,file=%HYNIX_ROOT%\dos.img"

echo [HyNIX] Booting in QEMU...
"%QEMU_DIR%\qemu-system-x86_64.exe" ^
  -machine q35 -m 1024M ^
  -drive if=pflash,format=raw,readonly=on,file="%QEMU_DIR%\share\edk2-x86_64-code.fd" ^
  -drive if=pflash,format=raw,file="%HYNIX_ROOT%\OVMF_VARS.fd" ^
  -drive format=raw,file=fat:rw:"%HYNIX_ROOT%\USB" ^
  %DOSDISK% ^
  -netdev user,id=n0 -device e1000,netdev=n0
