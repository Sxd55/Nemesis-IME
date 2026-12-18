@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\windows-engine-20261021 mkdir artifacts\windows-engine-20261021
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX tests\native-windows-engine.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\windows-engine-20261021\ /Fdartifacts\windows-engine-20261021\windows-engine-test.pdb /Feartifacts\windows-engine-20261021\windows-engine-test.exe /link windowsapp.lib ole32.lib
if errorlevel 1 exit /b 1
artifacts\windows-engine-20261021\windows-engine-test.exe
