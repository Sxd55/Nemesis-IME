@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /DUNICODE /D_UNICODE /DNOMINMAX tools\run-windows-engine.cpp WindowsPinyin.cpp /Foartifacts\candidate-accuracy-20261022\ /Feartifacts\candidate-accuracy-20261022\mtf-adapter-experiment.exe /link windowsapp.lib ole32.lib
if errorlevel 1 exit /b 1
if not "%~1"=="" artifacts\candidate-accuracy-20261022\mtf-adapter-experiment.exe "%~1" > "%~2"
