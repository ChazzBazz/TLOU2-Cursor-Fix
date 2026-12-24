@echo off
rem Builds TLOU2CursorFix.addon64. Needs Visual Studio with the "Desktop development with C++" workload.
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio was not found.& pause & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo The C++ workload was not found.& pause & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
rc /nologo /fo version.res version.rc || (pause & exit /b 1)
cl /nologo /O2 /GS- /W3 /c TLOU2CursorFix.c || (pause & exit /b 1)
link /nologo /DLL /ENTRY:DllMain /NODEFAULTLIB /SUBSYSTEM:WINDOWS /OUT:TLOU2CursorFix.addon64 TLOU2CursorFix.obj version.res kernel32.lib user32.lib gdi32.lib || (pause & exit /b 1)
echo Done: TLOU2CursorFix.addon64
pause
