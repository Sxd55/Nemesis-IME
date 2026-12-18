@echo off
setlocal
cd /d "%~dp0"
if not exist artifacts\background-memory mkdir artifacts\background-memory
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /FI"%CD%\tests\commit-isolated-ipc.h" %* tests\native-background-memory.cpp CandidateWindow.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /Foartifacts\background-memory\ /Feartifacts\background-memory\native-background-memory.exe /link ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 exit /b 1
artifacts\background-memory\native-background-memory.exe
