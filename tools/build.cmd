@echo off
setlocal
cd /d "%~dp0.."
if not defined VSCMD_VER call tools\compiler.cmd || exit /b 1
set "CL=/MP5"
set "AVALONIA_TELEMETRY_OPTOUT=1"
MSBuild.exe engine\InteropDLL\InteropDLL.vcxproj /p:SolutionDir="%CD%\engine\\" /p:Configuration=Release /p:Platform=x64 /m:2 /nologo /v:minimal || exit /b 1
dotnet build engine\UI\UI.csproj -c Release -p:SolutionDir="%CD%\engine/" -nologo %* || exit /b 1
if not exist player mkdir player
set "OUT=engine\bin\win-x64\Release"
for %%F in ("%OUT%\*.dll" "%OUT%\Mesen.exe" "%OUT%\Mesen.deps.json" "%OUT%\Mesen.runtimeconfig.json" "%OUT%\DiligentCore-License.txt") do (
  copy /Y "%%~fF" player\ >nul || exit /b 1
)
for /d %%P in (packs\*) do if exist "%%P\tools\build.cmd" (
  call "%%P\tools\build.cmd" || exit /b 1
  cd /d "%~dp0.."
)
echo Build complete. Run play.cmd to start.
