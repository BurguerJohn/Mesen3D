@echo off
setlocal
cd /d "%~dp0.."
if not defined VSCMD_VER call ..\..\tools\compiler.cmd || exit /b 1
for %%S in (SceneVS SunVS ScreenVS) do fxc.exe /nologo /O3 /T vs_5_0 /E %%S /Fo assets\%%S.cso src\scene.hlsl || exit /b 1
for %%S in (ScenePS VeilPS LightPS FilmPS) do fxc.exe /nologo /O3 /T ps_5_0 /E %%S /Fo assets\%%S.cso src\scene.hlsl || exit /b 1
fxc.exe /nologo /O3 /T vs_5_0 /E TrailVS /Fo assets\TrailVS.cso src\particles.hlsl || exit /b 1
fxc.exe /nologo /O3 /T ps_5_0 /E TrailPS /Fo assets\TrailPS.cso src\particles.hlsl || exit /b 1
