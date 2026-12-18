@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
artifacts\taskbar-indicator-native-20261023\native-input-indicator-system.exe
exit /b %errorlevel%
