@echo off
setlocal
cd /d "%~dp0"
set "CASE=%~1"
if "%CASE%"=="" exit /b 2
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-windows-tsf-tests.py
if errorlevel 1 exit /b 1
if not exist artifacts\windows-engine-20261021\tsf mkdir artifacts\windows-engine-20261021\tsf
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN %MNEMOSYNE_TEST_FLAGS% /FI"%CD%\tests\commit-isolated-ipc.h" artifacts\windows-engine-20261021\tsf-tests-src\%CASE%.cpp CandidateWindow.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /I"%CD%\tests" /Foartifacts\windows-engine-20261021\tsf\ /Fdartifacts\windows-engine-20261021\tsf\%CASE%.pdb /Feartifacts\windows-engine-20261021\tsf\%CASE%.exe /link windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 exit /b 1
artifacts\windows-engine-20261021\tsf\%CASE%.exe
