@echo off
rem Builds OTTer (VST3 + Standalone + tests) with MSVC + Ninja.
rem Usage: build.bat [target]   (default: all)   e.g. build.bat OTTerTests
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    for %%v in (18 2022) do for %%e in (Community Professional Enterprise BuildTools) do (
        if not defined VSDIR if exist "%ProgramFiles%\Microsoft Visual Studio\%%v\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VSDIR=%ProgramFiles%\Microsoft Visual Studio\%%v\%%e"
    )
)
if not defined VSDIR (echo Visual Studio with C++ tools not found & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist build\build.ninja (
    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 1
)
if "%~1"=="" (
    cmake --build build || exit /b 1
) else (
    cmake --build build --target %1 || exit /b 1
)
