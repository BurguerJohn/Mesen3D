@echo off
setlocal
set "ROOT=%~dp0..\..\.."
if not defined VSCMD_VER call "%ROOT%\tools\compiler.cmd" || exit /b 1
set "M3D_TELEMETRY="
python "%~dp0..\tools\registry.py" room_table.inc || exit /b 1
cl.exe /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I . /I "%ROOT%\sdk\include" /I "%ROOT%\engine\Core\SNES" /I "%~dp0..\src" "%~dp0runtime.cpp" /Fe:runtime.exe /link d3d11.lib d3dcompiler.lib || exit /b 1
.\runtime.exe "%~dp0..\src\scene.hlsl" || exit /b 1
