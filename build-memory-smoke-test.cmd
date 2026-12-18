@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\memory-smoke mkdir artifacts\memory-smoke
cl /nologo /std:c++17 /EHsc /O2 /utf-8 test_learn.cpp PinyinEngine.cpp CscLog.cpp /Fo:artifacts\memory-smoke\ /Fe:artifacts\memory-smoke\test_learn.exe /link user32.lib
if errorlevel 1 exit /b 1
artifacts\memory-smoke\test_learn.exe
