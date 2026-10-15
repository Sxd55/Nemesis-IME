@echo off
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /utf-8 /DUNICODE /D_UNICODE calc_layout.cpp CandidateWindow.cpp user32.lib gdi32.lib advapi32.lib shell32.lib gdiplus.lib >nul
calc_layout.exe
