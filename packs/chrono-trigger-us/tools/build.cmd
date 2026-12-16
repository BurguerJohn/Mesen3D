@echo off
setlocal
cd /d "%~dp0.."
if not defined VSCMD_VER call ..\..\tools\compiler.cmd || exit /b 1
for %%D in (.) do set "PACK=%%~nxD"
set "OBJ=..\..\work\%PACK%\native"
set "OUT=..\..\player\renderers\%PACK%"
set "INCLUDE=%CD%\..\..\sdk\include;%INCLUDE%"
if /i "%~1"=="test" set "OUT=%OBJ%"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%OUT%" mkdir "%OUT%"
python tools\registry.py "%OBJ%\room_table.inc" || exit /b 1
call tools\shaders.cmd "%OBJ%" || exit /b 1
for %%S in (NormalsPS DepthPS CutoutPS) do fxc.exe /nologo /O3 /T ps_5_0 /E %%S /Fh "%OBJ%\%%S.h" /Vn %%S src\scene.hlsl || exit /b 1
cl.exe /nologo /I "%OBJ%" /EHsc /W3 /std:c++17 /O2 /fp:fast /utf-8 /LD /I "..\..\engine\Core\SNES" /Fo"%OBJ%\renderer.obj" src\renderer.cpp /link d3d11.lib d3dcompiler.lib /OUT:"%OUT%\renderer.dll" /IMPLIB:"%OBJ%\renderer.lib" || exit /b 1

if /i not "%~1"=="test" copy /y "%OBJ%\*.cso" assets\ >nul || exit /b 1
