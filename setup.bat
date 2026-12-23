@echo off
setlocal
cd /d "%~dp0"

echo ====================================================================
echo   Fire Emblem: Awakening 5e -- Windows Local Setup
echo   This script simply runs setup.py locally (zero downloads).
echo ====================================================================

where py >nul 2>nul
if %ERRORLEVEL%==0 (
    py -3 setup.py %*
    goto :done
)

where python >nul 2>nul
if %ERRORLEVEL%==0 (
    python setup.py %*
    goto :done
)

echo.
echo [ERROR] Python 3 was not found on your PATH.
echo         Install Python 3.10+ from https://www.python.org/downloads/
echo         (check "Add python.exe to PATH") and run setup.bat again.
echo.
pause
exit /b 1

:done
set RC=%ERRORLEVEL%
echo.
if %RC% neq 0 (
    echo Setup exited with error code %RC%.
)
pause
exit /b %RC%
