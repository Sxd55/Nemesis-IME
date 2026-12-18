@echo off
setlocal
cd /d "%~dp0"
if not exist artifacts\windows-engine-20261021 mkdir artifacts\windows-engine-20261021
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX tools\probe-windows-engine-interfaces.cpp /Foartifacts\windows-engine-20261021\ /Feartifacts\windows-engine-20261021\windows-engine-interfaces.exe /link windowsapp.lib ole32.lib oleaut32.lib uuid.lib
