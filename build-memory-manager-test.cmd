@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\memory-manager-tests mkdir artifacts\memory-manager-tests
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 tests\native-memory-manager.cpp /Fo:artifacts\memory-manager-tests\ /Fe:artifacts\memory-manager-tests\native-memory-manager.exe /link user32.lib gdi32.lib gdiplus.lib comctl32.lib
if errorlevel 1 exit /b 1
artifacts\memory-manager-tests\native-memory-manager.exe
