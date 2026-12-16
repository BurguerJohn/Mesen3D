@echo off
setlocal
if not defined VSCMD_VER call "%~dp0..\compiler.cmd" || exit /b 1
cl.exe /nologo /O2 /EHsc /std:c++17 /utf-8 /W4 /LD /I "%~dp0..\..\engine\Core\SNES" "%~dp0monitor.cpp" /link bcrypt.lib /OUT:monitor.dll || exit /b 1
