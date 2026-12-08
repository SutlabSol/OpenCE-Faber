@echo off
title FaberCE Visual UI & HUD Theme Studio
where python >nul 2>&1
if %errorlevel%==0 (
    python "%~dp0server.py" %*
    goto :done
)
where py >nul 2>&1
if %errorlevel%==0 (
    py -3 "%~dp0server.py" %*
    goto :done
)
echo Python 3 was not found on PATH.
echo Please install Python 3.9+ from https://www.python.org/downloads/
pause
:done
