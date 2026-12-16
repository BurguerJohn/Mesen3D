@echo off
setlocal
cd /d "%~dp0..\.."
set "ID=magical-quest-us-r1"
if exist "work\%ID%\demos\states\treetops.mss" (
    python launch.py --pack "%ID%" --scene treetops %*
) else (
    python launch.py --rom "roms\Magical Quest Starring Mickey Mouse, The (USA) (Rev 1).sfc" %*
)
if errorlevel 1 (
    pause
    exit /b 1
)
