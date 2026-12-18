@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\taskbar-indicator-native-20261023 mkdir artifacts\taskbar-indicator-native-20261023
pushd artifacts\taskbar-indicator-native-20261023
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX ..\..\tools\render-inputmode-icons.cpp /Fe:render-inputmode-icons.exe /link user32.lib gdi32.lib gdiplus.lib oleaut32.lib uuid.lib
if errorlevel 1 exit /b 1
render-inputmode-icons.exe native-mode-icons.png
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX ..\..\tools\inputmode-category.cpp /Fe:inputmode-category.exe /link ole32.lib uuid.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX ..\..\tests\native-input-indicator-system.cpp /Fe:native-input-indicator-system.exe /link user32.lib gdi32.lib ole32.lib oleaut32.lib uuid.lib
if errorlevel 1 exit /b 1
popd
