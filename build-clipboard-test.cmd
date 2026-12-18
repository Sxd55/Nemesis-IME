@echo off
setlocal
cd /d "%~dp0"
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-windows-tsf-tests.py
if %errorlevel% neq 0 exit /b %errorlevel%
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if %errorlevel% neq 0 exit /b %errorlevel%
if not exist artifacts\clipboard mkdir artifacts\clipboard
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /FI"%CD%\tests\commit-isolated-ipc.h" tests\native-clipboard.cpp CandidateWindow.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /I"%CD%\artifacts\windows-engine-20261021" /I"%CD%\tests" /I"%CD%" /Foartifacts\clipboard\ /Fdartifacts\clipboard\clipboard.pdb /Feartifacts\clipboard\native-clipboard.exe /link windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib crypt32.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\clipboard\native-clipboard.exe
exit /b %errorlevel%
