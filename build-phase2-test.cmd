@echo off
setlocal
cd /d "%~dp0"
"C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe" tools\prepare-windows-tsf-tests.py
if %errorlevel% neq 0 exit /b %errorlevel%
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if %errorlevel% neq 0 exit /b %errorlevel%
if not exist artifacts\phase2\hybrid mkdir artifacts\phase2\hybrid
if not exist artifacts\phase2\local mkdir artifacts\phase2\local
if not exist artifacts\phase2\tsf mkdir artifacts\phase2\tsf
echo === Route B+ hybrid (Windows + local) ===
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX tests\native-phase2-hybrid.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\phase2\hybrid\ /Fdartifacts\phase2\hybrid\hybrid.pdb /Feartifacts\phase2\hybrid\phase2-hybrid.exe /link windowsapp.lib ole32.lib user32.lib advapi32.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\phase2\hybrid\phase2-hybrid.exe
if %errorlevel% neq 0 exit /b %errorlevel%
echo === Route B+ forced local fallback (simulated 0x87B20809) ===
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DMNEMOSYNE_TEST_FORCE_LOCAL tests\native-phase2-hybrid.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp /Foartifacts\phase2\local\ /Fdartifacts\phase2\local\local.pdb /Feartifacts\phase2\local\phase2-local.exe /link windowsapp.lib ole32.lib user32.lib advapi32.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\phase2\local\phase2-local.exe
if %errorlevel% neq 0 exit /b %errorlevel%
echo === TSF end-to-end mixed input ===
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /fsanitize=address /Zi /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /FI"%CD%\tests\commit-isolated-ipc.h" tests\native-phase2-tsf.cpp CandidateWindow.cpp WindowsPinyin.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /I"%CD%\artifacts\windows-engine-20261021" /I"%CD%\tests" /Foartifacts\phase2\tsf\ /Fdartifacts\phase2\tsf\tsf.pdb /Feartifacts\phase2\tsf\phase2-tsf.exe /link windowsapp.lib ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if %errorlevel% neq 0 exit /b %errorlevel%
artifacts\phase2\tsf\phase2-tsf.exe
exit /b %errorlevel%
