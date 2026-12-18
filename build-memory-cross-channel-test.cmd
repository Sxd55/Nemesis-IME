@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist artifacts\memory-cross-channel mkdir artifacts\memory-cross-channel
cl /nologo /std:c++17 /EHsc /Zi /Fd:artifacts\memory-cross-channel\cross-channel.pdb /fsanitize=address /Od /utf-8 tests\native-memory-cross-channel.cpp /Fe:artifacts\memory-cross-channel\native-memory-cross-channel.exe /Fo:artifacts\memory-cross-channel\ /link user32.lib advapi32.lib
if errorlevel 1 exit /b 1
artifacts\memory-cross-channel\native-memory-cross-channel.exe
