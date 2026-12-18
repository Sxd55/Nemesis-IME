@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-snapshot mkdir artifacts\memory-snapshot
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\memory-snapshot\snapshot.pdb /fsanitize=address /Od /utf-8 tests\native-memory-snapshot.cpp /Fe:artifacts\memory-snapshot\native-memory-snapshot.exe /Fo:artifacts\memory-snapshot\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-snapshot\native-memory-snapshot.exe
