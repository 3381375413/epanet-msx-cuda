@echo off
setlocal

set "curdir=%cd%"
set "SRC=%~1"
set "ARCH=%~2"

if "%SRC%"=="" (
    echo No source file supplied.
    exit /b 1
)

if "%ARCH%"=="" set "ARCH=x64"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo vswhere.exe not found: "%VSWHERE%"
    exit /b 1
)

for /F "tokens=* USEBACKQ" %%F in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VSDIR=%%F"
)

if "%VSDIR%"=="" (
    echo Visual Studio C++ build tools not found.
    exit /b 1
)

call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -arch=%ARCH% > nul
if errorlevel 1 (
    echo Failed to initialize Visual Studio build environment.
    exit /b 1
)

cd /d "%curdir%"
cl /O2 /LD /nologo "%SRC%"

exit /b %errorlevel%
