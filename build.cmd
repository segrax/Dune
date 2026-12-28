@echo off
setlocal
cd /d "%~dp0"
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
if not defined VSCMD_VER for /f "usebackq delims=" %%i in (`vswhere -latest -products * -property installationPath`) do call "%%i\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo
if errorlevel 1 exit /b 1
if not defined VSCMD_VER (
    echo Cannot find Visual Studio with the C++ tools.
    exit /b 1
)
cd /d "%~dp0"
if not exist build\CMakeCache.txt cmake -S . -B build -A x64
if errorlevel 1 exit /b 1
cmake --build build --config Release --parallel
if errorlevel 1 exit /b 1
if /i "%1"=="--test" call :tests %2
if errorlevel 1 exit /b 1
call "%~dp0package.cmd"
exit /b %errorlevel%

:tests
rem The tests read DUNE.DAT and DNCDPRG.EXE from data\.
ctest --test-dir build -C Release --parallel 4 --output-on-failure
if errorlevel 1 exit /b 1
if /i not "%1"=="--compare" exit /b 0
rem Emulates DNCDPRG.EXE under Unicorn and compares it with the port.
set PYTHONDONTWRITEBYTECODE=1
cmake --build build --config Release --target check_dos
exit /b %errorlevel%
