@echo off
setlocal
cd /d "%~dp0..\..\.."
if not defined VSCMD_VER call tools\compiler.cmd || exit /b 1
set "ID=magical-quest-us-r1"
set "HOME_DIR=%CD%\packs\%ID%"
set "TARGET=%CD%\player\renderers\%ID%"
set "INCLUDES=%CD%\engine\Core\SNES"
set "INCLUDE=%CD%\sdk\include;%INCLUDE%"
set "B=%CD%\work\%ID%\native"
if not exist "%B%" mkdir "%B%"
cd /d "%B%"
for %%S in (WorldVS ShadowVS ScreenVS HudVS) do (
    fxc.exe /nologo /O3 /T vs_5_0 /E %%S /Vn mq%%S /Fh %%S.h /Fo %%S.cso "%HOME_DIR%\shaders\scene.hlsl" >nul || exit /b 1
)
for %%S in (SkyPS PaintPS FinishPS HudPS) do (
    fxc.exe /nologo /O3 /T ps_5_0 /E %%S /Vn mq%%S /Fh %%S.h /Fo %%S.cso "%HOME_DIR%\shaders\scene.hlsl" >nul || exit /b 1
)
cl.exe /nologo /EHsc /O2 /fp:fast /std:c++17 /utf-8 /W4 /LD /I "." /I "%INCLUDES%" "%HOME_DIR%\src\graphics.cpp" "%HOME_DIR%\src\scene.cpp" /link d3d11.lib /OUT:renderer.dll || exit /b 1
if /i "%~1"=="test" (
    cl.exe /nologo /EHsc /std:c++17 /utf-8 /W4 /I "%INCLUDES%" "%HOME_DIR%\tests\scene_selection.cpp" /Fe:scene_selection.exe || exit /b 1
    scene_selection.exe || exit /b 1
    exit /b 0
)
if not exist "%TARGET%" mkdir "%TARGET%"
copy /Y renderer.dll "%TARGET%\renderer.dll" >nul || exit /b 1
echo Built %ID%
