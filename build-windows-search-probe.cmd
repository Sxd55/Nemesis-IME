@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE tools\probe-windows-search-provider.cpp /Foartifacts\typing-fixes-20261022\ /Feartifacts\typing-fixes-20261022\search-provider-probe.exe /link ole32.lib oleaut32.lib uuid.lib user32.lib
