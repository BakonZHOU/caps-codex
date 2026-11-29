@echo off
setlocal
cd /d "%~dp0"
if defined VSCMD_ARG_TGT_ARCH goto ready
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" exit /b 1
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
:ready
if not exist build mkdir build
if not exist plugin\native mkdir plugin\native
cl /nologo /c /utf-8 /std:c++20 /W4 /O1 /GS /GR- /Zl /Oi /Fobuild\native.obj native\main.cpp
if errorlevel 1 exit /b 1
cl /nologo /c /utf-8 /std:c++17 /W4 /Os /GS- /GR- /Zl /Oi /Fobuild\start.obj native\start.cpp
if errorlevel 1 exit /b 1
link /nologo /NODEFAULTLIB /ENTRY:entry /SUBSYSTEM:WINDOWS /MACHINE:X64 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /CETCOMPAT /OPT:REF /OPT:ICF /OUT:plugin\native\CapsCodexPlugin.exe build\native.obj build\start.obj kernel32.lib user32.lib advapi32.lib libcmt.lib
exit /b %errorlevel%
