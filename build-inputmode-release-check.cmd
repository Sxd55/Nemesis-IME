@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 tests\native-dll-safety.cpp /Foartifacts\taskbar-indicator-native-20261023\ /Feartifacts\taskbar-indicator-native-20261023\release-dll-safety.exe /link ole32.lib uuid.lib
if errorlevel 1 exit /b 1
artifacts\taskbar-indicator-native-20261023\release-dll-safety.exe "%CD%\artifacts\release\tip_x64.dll" "{3C914C65-C118-4EF8-B2D6-1A1C62312406}"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE tests\native-input-indicator-release.cpp /Foartifacts\taskbar-indicator-native-20261023\ /Feartifacts\taskbar-indicator-native-20261023\release-native-indicator.exe /link ole32.lib oleaut32.lib user32.lib uuid.lib
if errorlevel 1 exit /b 1
artifacts\taskbar-indicator-native-20261023\release-native-indicator.exe "%CD%\artifacts\taskbar-indicator-native-20261023\dll-fixture\tip_x64.dll"
if errorlevel 1 exit /b 1
mt.exe -nologo -inputresource:artifacts\release\MMfreeIME-Setup.exe;#1 -out:artifacts\taskbar-indicator-native-20261023\installer-manifest.xml
