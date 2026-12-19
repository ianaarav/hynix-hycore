# make-release.ps1 - build HyNIX and make its release folder.
#
# Usage (from this project folder):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-release.ps1
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-release.ps1 -NoBuild
#
# The version comes from HYNIX_VERSION in main.c (for example 1.2.0).
# The release folder is created in the Downloads folder as HyNiX-<version>.
# It holds the source, tools, docs, build.bat and the built HyNIX.efi.
# Bump HYNIX_VERSION and HYCORE_VERSION first, then run this script.

param(
  [string]$Root = "C:\AIOS",
  [switch]$NoBuild
)

$ErrorActionPreference = "Stop"

$proj = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$main = Get-Content (Join-Path $proj "main.c") -Raw
if ($main -match '#define\s+HYNIX_VERSION\s+L"([0-9]+\.[0-9]+\.[0-9]+)"') {
  $ver = $Matches[1]
} else {
  throw "Cannot find HYNIX_VERSION in main.c"
}
if ($main -notmatch '#define\s+HYCORE_VERSION\s+L"([0-9]+\.[0-9]+\.[0-9]+)"') {
  throw "Cannot find HYCORE_VERSION in main.c"
}
$shellver = $Matches[1]

$downloads = Join-Path $env:USERPROFILE "Downloads"
$out = Join-Path $downloads ("HyNiX-" + $ver)

Write-Host "[release] HyNIX $ver / HyCORE $shellver -> $out"

if (-not $NoBuild) {
  # Put the sources into the EDK II workspace and build.
  $dstApp = Join-Path $Root "src\AIOSPkg\Application"
  New-Item -ItemType Directory -Force -Path $dstApp | Out-Null
  Copy-Item -Force "$proj\main.c","$proj\*.inc","$proj\HyNIX.inf","$proj\Hello.c","$proj\Hello.inf" $dstApp

  $vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
  if (-not (Test-Path $vcvars)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
      $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
      if ($vs) { $vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat" }
    }
  }
  # Write a small .bat and run it: cmd /c with one long quoted line mangles quotes.
  $bat = Join-Path $env:TEMP "hynix-release-build.bat"
  @(
    "@echo off",
    "call `"$vcvars`"",
    "cd /d `"$Root\edk2`"",
    "call `"$Root\edk2\edksetup.bat`" Reconfig",
    "set PACKAGES_PATH=$Root\src",
    "call `"$Root\edk2\BaseTools\BinWrappers\WindowsLike\build.bat`" -p $Root\src\AIOSPkg\AIOSPkg.dsc -a X64 -t VS2026 -b DEBUG",
    "exit /b %ERRORLEVEL%"
  ) | Set-Content -Path $bat -Encoding ASCII
  & cmd.exe /c $bat
  if ($LASTEXITCODE -ne 0) { throw "EDK II build failed" }
}

$efi = Join-Path $Root "edk2\Build\AIOSPkg\DEBUG_VS2026\X64\HyNIX.efi"
if (-not (Test-Path $efi)) { throw "Built file not found: $efi" }

# Layout of the release folder.
$srcPkg = Join-Path $out "src\AIOSPkg"
$srcApp = Join-Path $srcPkg "Application"
$bootDir = Join-Path $out "EFI\BOOT"
New-Item -ItemType Directory -Force -Path $srcApp, $bootDir, (Join-Path $out "tools"), (Join-Path $out "docs") | Out-Null

Copy-Item -Force (Join-Path $proj "main.c"),(Join-Path $proj "*.inc"),(Join-Path $proj "HyNIX.inf"),(Join-Path $proj "Hello.c"),(Join-Path $proj "Hello.inf"),(Join-Path $proj "logo.svg"),(Join-Path $proj "logo.png") $srcApp
Copy-Item -Force (Join-Path $Root "src\AIOSPkg\AIOSPkg.dec"),(Join-Path $Root "src\AIOSPkg\AIOSPkg.dsc") $srcPkg
Copy-Item -Force (Join-Path $proj "tools\*") (Join-Path $out "tools")
Copy-Item -Force (Join-Path $proj "CHANGELOG.md"),(Join-Path $proj "README.md"),(Join-Path $proj "WIFI.md") $out
Copy-Item -Force (Join-Path $proj "aios.bat"),(Join-Path $proj "make-usb.bat"),(Join-Path $proj "build.bat") $out
Copy-Item -Force $efi (Join-Path $out "HyNIX.efi")
Copy-Item -Force $efi (Join-Path $bootDir "BOOTX64.EFI")
if (Test-Path (Join-Path $proj "docs")) { Copy-Item -Force (Join-Path $proj "docs\*") (Join-Path $out "docs") }

# The GitHub readme, if the Desktop copy exists.
$gh = Join-Path $env:USERPROFILE "Desktop\AIOS\# HyNIX.md"
if (Test-Path $gh) { Copy-Item -Force $gh (Join-Path $out "HyNIX.md") }
$ch = Join-Path $env:USERPROFILE "Desktop\AIOS\aios-github\aios-github\CHANGELOG.md"
if (Test-Path $ch) { Copy-Item -Force $ch (Join-Path $out "CHANGELOG.md") }

Write-Host "[release] done: $out"
Get-ChildItem $out | Select-Object Name, Length | Format-Table -AutoSize
