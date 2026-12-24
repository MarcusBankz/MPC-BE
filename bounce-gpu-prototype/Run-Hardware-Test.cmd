@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-Hardware-Test.ps1" %*
set "RC=%ERRORLEVEL%"
echo.
echo Test exit code: %RC%
pause
exit /b %RC%
