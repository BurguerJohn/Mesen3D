@echo off
setlocal
set "ROOT=%~dp0.."
if not defined VSCMD_VER call "%ROOT%\tools\compiler.cmd" || exit /b 1
cl.exe /nologo /EHsc /std:c++17 /utf-8 /W4 /I "%ROOT%\sdk\include" "%~dp0reload.cpp" /Fe:reload.exe /link d3d11.lib || exit /b 1
.\reload.exe || exit /b 1
