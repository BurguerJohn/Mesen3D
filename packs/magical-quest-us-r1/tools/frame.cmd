@echo off
setlocal
if not defined VSCMD_VER call "%~dp0..\..\..\tools\compiler.cmd" || exit /b 1
set "INCLUDE=%~dp0..\..\..\sdk\include;%INCLUDE%"
cl.exe /nologo /EHsc /O2 /fp:fast /std:c++17 /utf-8 /W4 /I "%~dp0..\..\..\engine\Core\SNES" "%~dp0frame.cpp" "%~dp0..\src\scene.cpp" /Fe:frame.exe || exit /b 1
.\frame.exe || exit /b 1
