@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /W3 /utf-8 /bigobj /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"%CD%" /FI"%CD%\tests\commit-isolated-ipc.h" /fsanitize=address /Zi artifacts\rea-20261021\caret-sync\baseline\frozen-editing-52.cpp CandidateWindow.cpp PinyinEngine.cpp Lexicon.cpp CscLog.cpp LicenseCheck.cpp /Foartifacts\rea-20261021\caret-sync\baseline\ /Fdartifacts\rea-20261021\caret-sync\baseline\test.pdb /Feartifacts\rea-20261021\caret-sync\baseline\native-caret-baseline.exe /link ole32.lib oleaut32.lib advapi32.lib user32.lib gdi32.lib uuid.lib bcrypt.lib iphlpapi.lib shell32.lib gdiplus.lib
if errorlevel 1 exit /b 1
artifacts\rea-20261021\caret-sync\baseline\native-caret-baseline.exe
