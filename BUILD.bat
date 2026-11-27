@echo off
setlocal
cd /d "%~dp0"

set "BUILD_DIR=%LOCALAPPDATA%\Chord15-build"
set "DIST=%~dp0dist"

where cmake >nul 2>nul
if not errorlevel 1 goto build

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_cmake
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto no_cmake
set "PATH=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"

:build
echo.
echo === configure ===
cmake -S . -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto fail

echo.
echo === build ===
cmake --build "%BUILD_DIR%" --config Release
if errorlevel 1 goto fail

if not exist "%DIST%" mkdir "%DIST%"
robocopy "%BUILD_DIR%\Chord15_artefacts\Release\VST3\Chord15.vst3" "%DIST%\Chord15.vst3" /E /NFL /NDL /NJH /NJS >nul
copy /y "%BUILD_DIR%\Chord15_artefacts\Release\Standalone\Chord15.exe" "%DIST%\" >nul 2>nul

rem --- install for FL Studio (ignored if no admin rights) ---
set "VSTDIR=%CommonProgramFiles%\VST3\Chord15.vst3"
robocopy "%DIST%\Chord15.vst3" "%VSTDIR%" /E /NFL /NDL /NJH /NJS >nul 2>nul
if errorlevel 8 set "VSTDIR=%LOCALAPPDATA%\Programs\Common\VST3\Chord15.vst3"
if not exist "%CommonProgramFiles%\VST3\Chord15.vst3" robocopy "%DIST%\Chord15.vst3" "%VSTDIR%" /E /NFL /NDL /NJH /NJS >nul 2>nul

echo.
echo === done ===
echo VST3 installed to: %VSTDIR%
echo Local copy: %DIST%\Chord15.vst3
echo.
pause
exit /b 0

:no_cmake
echo CMake not found and Visual Studio 2022 not detected.
echo Install VS 2022 with "Desktop development with C++" and run this again.
pause
exit /b 1

:fail
echo.
echo BUILD FAILED - scroll up for the first error.
pause
exit /b 1
