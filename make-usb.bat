@echo off
rem ============================================================
rem  HyNIX safe USB maker.
rem
rem  Usage:  make-usb.bat F:
rem
rem  This script NEVER formats a drive and NEVER deletes files.
rem  It only copies files into the EFI folders on the USB stick:
rem
rem      F:\EFI\BOOT\BOOTX64.EFI
rem      F:\EFI\HyNIX\BOOTX64.EFI
rem      F:\EFI\HyNIX\UsbRndis.efi  (and the other USB net drivers)
rem
rem  USB tethering: Samsung and other phones use RNDIS; the drivers
rem  here make the phone appear as a normal UEFI network adapter.
rem
rem  The stick must already be FAT32. Every UEFI PC can boot the
rem  first path without any setup. Your internal disk is not touched.
rem ============================================================

setlocal
set TARGET=%~1
set SRC=%~dp0HyNIX.efi

if "%TARGET%"=="" (
    echo Usage: make-usb.bat F:
    echo   F: is the letter of your USB stick. Check it in File Explorer first.
    exit /b 1
)

if not exist "%TARGET%\" (
    echo [HyNIX] Drive %TARGET% does not exist.
    exit /b 1
)

if not exist "%SRC%" (
    echo [HyNIX] HyNIX.efi not found next to this script.
    echo         Build it first, or copy the released HyNIX.efi here.
    exit /b 1
)

echo.
echo   Target drive : %TARGET%
echo   Files to add : %TARGET%\EFI\BOOT\BOOTX64.EFI
echo                  %TARGET%\EFI\HyNIX\BOOTX64.EFI
echo                  %TARGET%\EFI\HyNIX\UsbRndis.efi (USB tethering)
echo.
echo   This does not format the drive and does not delete anything.
echo   Make sure %TARGET% is your USB stick, not your Windows disk.
echo.
set /p ANSWER=Type YES to continue: 
if /I not "%ANSWER%"=="YES" (
    echo Canceled.
    exit /b 1
)

if not exist "%TARGET%\EFI" mkdir "%TARGET%\EFI"
if not exist "%TARGET%\EFI\BOOT" mkdir "%TARGET%\EFI\BOOT"
if not exist "%TARGET%\EFI\HyNIX" mkdir "%TARGET%\EFI\HyNIX"

copy /Y "%SRC%" "%TARGET%\EFI\BOOT\BOOTX64.EFI" >nul
if errorlevel 1 (
    echo [HyNIX] Copy failed. Is the stick FAT32 and writable?
    exit /b 1
)
copy /Y "%SRC%" "%TARGET%\EFI\HyNIX\BOOTX64.EFI" >nul
for %%D in (UsbRndis.efi UsbCdcEcm.efi UsbCdcNcm.efi NetworkCommon.efi) do (
    if exist "%~dp0%%D" copy /Y "%~dp0%%D" "%TARGET%\EFI\HyNIX\%%D" >nul
)

echo.
echo [HyNIX] Done. Restart the PC, open the boot menu (F12 or F9)
echo         and choose the USB stick.
echo.
echo Tip: from inside HyNIX you can also run INSTALL to copy HyNIX to
echo      another partition and add a UEFI boot entry.
endlocal
