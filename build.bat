@echo off
rem ============================================================
rem  HyNiX 1.2.1 - build this release folder into HyNIX.efi
rem
rem  Usage:  build.bat [AIOS root]
rem          The root defaults to C:\AIOS.  It needs:
rem            - EDK II source in <root>\edk2\
rem            - Visual Studio Build Tools (vcvars64.bat)
rem  The script copies src\AIOSPkg into <root>\src\AIOSPkg,
rem  builds HyNIX with EDK II, then copies HyNIX.efi here and
rem  into EFI\BOOT\BOOTX64.EFI.
rem ============================================================
setlocal
set "REL=%~dp0"
set "HYNIX_ROOT=C:\AIOS"
if not "%~1"=="" set "HYNIX_ROOT=%~1"

if not exist "%HYNIX_ROOT%\edk2" (
  echo [HyNIX] EDK II not found at %HYNIX_ROOT%\edk2
  echo         Pass the root folder as the first argument: build.bat C:\AIOS
  exit /b 1
)

rem ---------- Put this release's source into the workspace ----------
if not exist "%HYNIX_ROOT%\src\AIOSPkg\Application" mkdir "%HYNIX_ROOT%\src\AIOSPkg\Application"
xcopy /E /I /Y /Q "%REL%src\AIOSPkg" "%HYNIX_ROOT%\src\AIOSPkg" >nul
if errorlevel 1 (
  echo [HyNIX] Could not copy the source into %HYNIX_ROOT%\src\AIOSPkg
  exit /b 1
)

rem ---------- Visual Studio environment ----------
if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
  call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
) else if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
  call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
) else (
  echo [HyNIX] vcvars64.bat not found. Install Visual Studio Build Tools.
  exit /b 1
)

rem ---------- Build ----------
cd /d "%HYNIX_ROOT%\edk2"
call "%HYNIX_ROOT%\edk2\edksetup.bat" Reconfig >nul 2>&1
set "PACKAGES_PATH=%HYNIX_ROOT%\src"
echo [HyNIX] Building HyNIX.efi ...
call "%HYNIX_ROOT%\edk2\BaseTools\BinWrappers\WindowsLike\build.bat" -p "%HYNIX_ROOT%\src\AIOSPkg\AIOSPkg.dsc" -a X64 -t VS2026 -b DEBUG
if errorlevel 1 (
  echo.
  echo [HyNIX] BUILD FAILED - scroll up for the error.
  exit /b 1
)

rem ---------- Copy the result ----------
set "EFI_OUT=%HYNIX_ROOT%\edk2\Build\AIOSPkg\DEBUG_VS2026\X64\HyNIX.efi"
if not exist "%EFI_OUT%" (
  echo [HyNIX] Build output not found: %EFI_OUT%
  exit /b 1
)
copy /Y "%EFI_OUT%" "%REL%HyNIX.efi" >nul
if not exist "%REL%EFI\BOOT" mkdir "%REL%EFI\BOOT"
copy /Y "%EFI_OUT%" "%REL%EFI\BOOT\BOOTX64.EFI" >nul
echo [HyNIX] Done: %REL%HyNIX.efi
exit /b 0
