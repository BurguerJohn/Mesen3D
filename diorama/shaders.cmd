@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call ..\tools\compiler.cmd || exit /b 1
for %%S in (SceneVS SunVS ScreenVS) do fxc.exe /nologo /O3 /T vs_5_0 /E %%S /Fo ..\packs\chrono-trigger-us\game\%%S.cso src\vitral.hlsl || exit /b 1
for %%S in (ScenePS VeilPS LightPS FilmPS) do fxc.exe /nologo /O3 /T ps_5_0 /E %%S /Fo ..\packs\chrono-trigger-us\game\%%S.cso src\vitral.hlsl || exit /b 1
fxc.exe /nologo /O3 /T vs_5_0 /E TrailVS /Fo ..\packs\chrono-trigger-us\game\TrailVS.cso src\particulas.hlsl || exit /b 1
fxc.exe /nologo /O3 /T ps_5_0 /E TrailPS /Fo ..\packs\chrono-trigger-us\game\TrailPS.cso src\particulas.hlsl || exit /b 1
