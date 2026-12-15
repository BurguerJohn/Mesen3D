@echo off
setlocal
cd /d "%~dp0"
python iniciar.py %*
if errorlevel 1 (
  pause
  exit /b 1
)
