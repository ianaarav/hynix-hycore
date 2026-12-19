@echo off
rem Build the Windows layer test programs (WINTEST.EXE and WINTESTDRV.SYS).
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0\.."

cl /nologo /c /Od /Oi- /GS- /Gs- /W3 /D_AMD64_ tools\wintest.c /Fo"%TEMP%\wintest.obj"
if errorlevel 1 exit /b 1
link /nologo /NODEFAULTLIB /SUBSYSTEM:CONSOLE /MACHINE:X64 /ENTRY:main /OUT:WINTEST.EXE "%TEMP%\wintest.obj" kernel32.lib user32.lib ucrt.lib
if errorlevel 1 exit /b 1

cl /nologo /c /Od /Oi- /GS- /Gs- /W3 /D_AMD64_ tools\windrv.c /Fo"%TEMP%\windrv.obj"
if errorlevel 1 exit /b 1
link /nologo /NODEFAULTLIB /SUBSYSTEM:NATIVE /DRIVER /MACHINE:X64 /ENTRY:DriverEntry /OUT:WINTESTDRV.SYS "%TEMP%\windrv.obj"
if errorlevel 1 exit /b 1
echo Built WINTEST.EXE and WINTESTDRV.SYS
