@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 tools\probe-windows-spelling.cpp /Foartifacts\windows-engine-20261021\ /Feartifacts\windows-engine-20261021\windows-spelling-probe.exe /link ole32.lib
if errorlevel 1 exit /b 1
artifacts\windows-engine-20261021\windows-spelling-probe.exe
