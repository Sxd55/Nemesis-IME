@echo off
rem selfcheck.bat - one-click self check (data file + engine regression + key cases)
setlocal
cd /d "%~dp0"
if not exist tip_lex.dat (
  echo [SELFCHECK] FAIL: tip_lex.dat missing
  exit /b 2
)
set OUT=%TEMP%\tip_selfcheck.txt
test_engine.exe 1> "%OUT%" 2>&1
if errorlevel 1 (
  echo [SELFCHECK] FAIL: test_engine.exe exit code != 0
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0selfcheck.ps1" "%OUT%"
echo.
echo [SELFCHECK] done. full log: %OUT%
exit /b 0
