@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /fsanitize=address /Zi tests\native-windows-candidate-data.cpp /Foartifacts\candidate-accuracy-20261022\ /Feartifacts\candidate-accuracy-20261022\candidate-payload-test.exe
if errorlevel 1 exit /b 1
artifacts\candidate-accuracy-20261022\candidate-payload-test.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX tests\native-windows-engine.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\candidate-accuracy-20261022\ /Fdartifacts\candidate-accuracy-20261022\desktop-engine-test.pdb /Feartifacts\candidate-accuracy-20261022\desktop-engine-test.exe /link windowsapp.lib ole32.lib
if errorlevel 1 exit /b 1
artifacts\candidate-accuracy-20261022\desktop-engine-test.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX tests\native-windows-desktop-lifecycle.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\candidate-accuracy-20261022\ /Fdartifacts\candidate-accuracy-20261022\desktop-lifecycle.pdb /Feartifacts\candidate-accuracy-20261022\desktop-lifecycle.exe /link windowsapp.lib ole32.lib
if errorlevel 1 exit /b 1
artifacts\candidate-accuracy-20261022\desktop-lifecycle.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DMNEMOSYNE_WINDOWS_PUBLIC_ONLY tests\native-windows-desktop-lifecycle.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\candidate-accuracy-20261022\ /Fdartifacts\candidate-accuracy-20261022\public-lifecycle.pdb /Feartifacts\candidate-accuracy-20261022\public-lifecycle.exe /link windowsapp.lib ole32.lib
if errorlevel 1 exit /b 1
artifacts\candidate-accuracy-20261022\public-lifecycle.exe
