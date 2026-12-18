@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-privacy mkdir artifacts\memory-privacy
cl /nologo /std:c++17 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE tests\native-memory-privacy.cpp CscLog.cpp /Fe:artifacts\memory-privacy\native-memory-privacy.exe /Fo:artifacts\memory-privacy\ /link ole32.lib oleaut32.lib user32.lib uuid.lib
if errorlevel 1 exit /b 1
artifacts\memory-privacy\native-memory-privacy.exe
