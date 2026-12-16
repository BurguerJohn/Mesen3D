@echo off
setlocal
cd /d "%~dp0.."
if not defined VSCMD_VER call tools\compiler.cmd || exit /b 1
set "CL=/MP5"
set "M3D_SDK=%CD%\sdk\include"
if not exist "%M3D_SDK%\m3d\plugin.h" exit /b 1
set "INCLUDE=%M3D_SDK%;%INCLUDE%"
set "AVALONIA_TELEMETRY_OPTOUT=1"
MSBuild.exe engine\InteropDLL\InteropDLL.vcxproj /p:SolutionDir="%CD%\engine\\" /p:Configuration=Release /p:Platform=x64 /m:2 /nologo /v:minimal || exit /b 1
rem A portable player already carries hostfxr. Mixing it with a framework-
rem dependent runtimeconfig prevents .NET from discovering the system runtime.
set "RUNTIME="
if exist "player\hostfxr.dll" set "RUNTIME=-p:SelfContained=true"
if exist "engine\bin\win-x64\Release\hostfxr.dll" set "RUNTIME=-p:SelfContained=true"
dotnet build engine\UI\UI.csproj -c Release -p:SolutionDir="%CD%\engine/" -nologo %RUNTIME% %* || exit /b 1
set "OUT=engine\bin\win-x64\Release"
if not defined M3D_BUILD_TEST (
  if not exist player mkdir player
  for %%F in ("%OUT%\*.dll" "%OUT%\Mesen.exe" "%OUT%\Mesen.deps.json" "%OUT%\Mesen.runtimeconfig.json" "%OUT%\DiligentCore-License.txt") do (
    copy /Y "%%~fF" player\ >nul || exit /b 1
  )
)
for /d %%P in (packs\*) do if exist "%%P\tools\build.cmd" (
  if defined M3D_BUILD_TEST (
    call "%%P\tools\build.cmd" test || exit /b 1
  ) else (
    call "%%P\tools\build.cmd" || exit /b 1
  )
  cd /d "%~dp0.."
)
if defined M3D_BUILD_TEST (echo Test build complete. Player unchanged.) else (echo Build complete. Run play.cmd to start.)
