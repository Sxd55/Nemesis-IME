@echo off
rem ============================================================
rem register.bat - register the minimal TSF TIP
rem MUST be run as Administrator (writes HKCR\CLSID + CTF keys)
rem ASCII-only on purpose.
rem ============================================================
setlocal
cd /d "%~dp0"

if not exist "tip_x64.dll" (
    echo [ERROR] tip_x64.dll not found. Run build.bat first.
    exit /b 1
)

echo Registering %CD%\tip_x64.dll ...
regsvr32 /s "%CD%\tip_x64.dll"
if errorlevel 1 (
    echo [ERROR] registration failed. Are you Administrator?
    exit /b 1
)
echo [OK] registered. Press Win+Space to switch input method.
endlocal
