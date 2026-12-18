@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 tests\native-dll-safety.cpp /Foartifacts\candidate-accuracy-20261022\ /Feartifacts\candidate-accuracy-20261022\release-dll-safety.exe /link ole32.lib uuid.lib
if errorlevel 1 exit /b 1
artifacts\candidate-accuracy-20261022\release-dll-safety.exe "%CD%\artifacts\release\tip_x64.dll" "{3C914C65-C118-4EF8-B2D6-1A1C62312406}"
if errorlevel 1 exit /b 1
mt.exe -nologo -inputresource:artifacts\release\MMfreeIME-Setup.exe;#1 -out:artifacts\candidate-accuracy-20261022\installer-manifest.xml
