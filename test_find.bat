@echo off
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
cl /nologo /O2 test_find_webui.cpp user32.lib >nul
test_find_webui.exe
