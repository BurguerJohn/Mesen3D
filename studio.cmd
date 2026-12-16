@echo off
setlocal
cd /d "%~dp0"
python -m tools.studio %*
if errorlevel 1 (
    if "%~1"=="" pause
    exit /b 1
)
