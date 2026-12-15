@echo off
setlocal
cd /d "%~dp0.."
if not defined VSCMD_VER call ..\..\tools\compiler.cmd || exit /b 1
for %%D in (.) do set "PACK=%%~nxD"
set "OBJ=..\..\work\%PACK%\native"
set "OUT=..\..\player\renderers\%PACK%"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
cl.exe /nologo /EHsc /W3 /std:c++17 /O2 /fp:fast /utf-8 /LD /I "..\..\engine\Core\SNES" /Fo"%OBJ%\renderer.obj" src\renderer.cpp /link d3d11.lib d3dcompiler.lib /OUT:"%OUT%\renderer.dll" /IMPLIB:"%OBJ%\renderer.lib" || exit /b 1
