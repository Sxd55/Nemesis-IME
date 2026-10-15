@echo off
rem ============================================================
rem unregister.bat - unregister the minimal TSF TIP
rem MUST be run as Administrator.
rem ASCII-only on purpose.
rem ============================================================
setlocal
cd /d "%~dp0"

if not exist "tip_x64.dll" (
    echo [ERROR] tip_x64.dll not found. regsvr32 must load the DLL
    echo         to run DllUnregisterServer; put it back first.
    exit /b 1
)

echo Unregistering %CD%\tip_x64.dll ...
regsvr32 /s /u "%CD%\tip_x64.dll"
if errorlevel 1 (
    echo [ERROR] unregistration failed. Are you Administrator?
    exit /b 1
)
echo [OK] unregistered.
endlocal
