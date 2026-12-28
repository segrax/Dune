@echo off
setlocal
cd /d "%~dp0"
if not exist build\Release\dune.exe (
    echo Build build\Release\dune.exe first.
    exit /b 1
)
if exist build\package rmdir /s /q build\package
mkdir build\package
copy /y build\Release\dune.exe build\package\ >nul
copy /y third_party\nuked-opl3\LICENSE build\package\NUKED-OPL3-LICENSE.txt >nul
if exist build\dune.zip del build\dune.zip
tar.exe -a -cf build\dune.zip -C build\package dune.exe NUKED-OPL3-LICENSE.txt
if errorlevel 1 exit /b 1
echo Created build\dune.zip
