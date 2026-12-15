@echo off
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto missing
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "MESEN_VS=%%I"
if not defined MESEN_VS goto missing
call "%MESEN_VS%\VC\Auxiliary\Build\vcvars64.bat"
exit /b %errorlevel%
:missing
echo Install Visual Studio 2022 C++ tools and the Windows SDK.
exit /b 1
