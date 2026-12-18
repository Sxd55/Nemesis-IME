@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE tools\probe-windows-conversion-options.cpp /Foartifacts\typing-fixes-20261022\ /Feartifacts\typing-fixes-20261022\options-probe.exe /link windowsapp.lib ole32.lib imm32.lib user32.lib
