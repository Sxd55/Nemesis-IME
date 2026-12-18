@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist artifacts\settings-memory mkdir artifacts\settings-memory
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /DNOMINMAX tests\native-settings-memory.cpp /Fo:artifacts\settings-memory\ /Fe:artifacts\settings-memory\native-settings-memory.exe /link user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib advapi32.lib comctl32.lib dwmapi.lib bcrypt.lib iphlpapi.lib
if errorlevel 1 exit /b 1
artifacts\settings-memory\native-settings-memory.exe
