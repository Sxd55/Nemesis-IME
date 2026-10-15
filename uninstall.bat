@echo off
rem uninstall.bat - one-click uninstall (delegates to setup.ps1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup.ps1" -Uninstall
echo.
pause
