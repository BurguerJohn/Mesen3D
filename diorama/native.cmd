@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call ..\tools\compiler.cmd || exit /b 1
if not exist ..\player mkdir ..\player
if not exist ..\work\native mkdir ..\work\native
cl.exe /nologo /EHsc /W3 /std:c++17 /O2 /fp:fast /utf-8 /LD /I "..\engine\Core\SNES" /Fo"..\work\native\Casa3D.obj" src\casa.cpp /link d3d11.lib d3dcompiler.lib /OUT:..\work\native\Casa3D.dll /IMPLIB:..\work\native\Casa3D.lib || exit /b 1
copy /Y ..\work\native\Casa3D.dll ..\player\Casa3D.dll || exit /b 1
if exist ..\lab\Mesen.exe copy /Y ..\work\native\Casa3D.dll ..\lab\Casa3D.dll
