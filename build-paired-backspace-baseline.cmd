@echo off
setlocal
cd /d "%~dp0"
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-windows-tsf-tests.py
if errorlevel 1 exit /b 1
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-paired-backspace-baseline.py
if errorlevel 1 exit /b 1
if not exist artifacts\typing-fixes-20261022\paired-baseline mkdir artifacts\typing-fixes-20261022\paired-baseline
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /FI"%CD%\tests\commit-isolated-ipc.h" artifacts\typing-fixes-20261022\paired-baseline-src\native-paired-backspace.cpp CandidateWindow.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /I"%CD%" /I"%CD%\tests" /Foartifacts\typing-fixes-20261022\paired-baseline\ /Fdartifacts\typing-fixes-20261022\paired-baseline\baseline.pdb /Feartifacts\typing-fixes-20261022\paired-baseline\native-paired-backspace.exe /link windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 exit /b 2
artifacts\typing-fixes-20261022\paired-baseline\native-paired-backspace.exe
