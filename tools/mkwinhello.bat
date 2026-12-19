@echo off
rem Build the tiny Windows test program for the HyNIX Windows layer.
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0\.."
cl /nologo /c /Od /Oi- /GS- /Gs- /W3 /D_AMD64_ tools\winhello.c /Fo"%TEMP%\winhello.obj"
if errorlevel 1 exit /b 1
link /nologo /NODEFAULTLIB /SUBSYSTEM:CONSOLE /MACHINE:X64 /ENTRY:main /OUT:WINHELLO.EXE "%TEMP%\winhello.obj" kernel32.lib
if errorlevel 1 exit /b 1
echo Built WINHELLO.EXE
