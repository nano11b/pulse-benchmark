@echo off
setlocal
cd /d "%~dp0"
if "%PULSE_AUTO_UPDATE%"=="1" (
    "%~dp0pulse-cloud.exe" offer
    if errorlevel 10 if not errorlevel 11 exit /b 0
    if errorlevel 1 echo Update check failed. Starting your installed build.
)
start "" "%~dp0Pulse-3.2.exe"
