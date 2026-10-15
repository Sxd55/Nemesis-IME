@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /EHsc /utf-8 /DUNICODE /D_UNICODE export_all_11_styles.cpp CandidateWindow.cpp ole32.lib user32.lib gdi32.lib gdiplus.lib advapi32.lib shell32.lib
export_all_11_styles.exe
