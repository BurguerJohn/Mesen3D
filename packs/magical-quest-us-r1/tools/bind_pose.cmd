@echo off
setlocal
cd /d "%~dp0..\..\.."
if not defined VSCMD_VER call tools\compiler.cmd || exit /b 1
set "PACK=packs\magical-quest-us-r1"
set "OBJ=work\magical-quest-us-r1\native"
if not exist "%OBJ%" mkdir "%OBJ%"
cl.exe /nologo /EHsc /O2 /fp:fast /std:c++17 /utf-8 /W4 /I sdk\include /I engine\Core\SNES "%PACK%\tools\bind_pose.cpp" /Fo"%OBJ%\bind_pose.obj" /Fe:"%OBJ%\bind_pose.exe" || exit /b 1
"%OBJ%\bind_pose.exe" "%PACK%\assets\treetops.mq3" > "%OBJ%\bind_pose.json" || exit /b 1
copy /y "%OBJ%\bind_pose.json" "%PACK%\blender\bind_pose.json" >nul || exit /b 1
