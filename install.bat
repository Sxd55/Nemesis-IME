@echo off
rem install.bat - one-click install (delegates to setup.ps1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup.ps1" -Install
echo.
pause
