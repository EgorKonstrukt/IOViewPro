@echo off
REM IOViewPro - Windows build wrapper: delegates to tools\build-windows.ps1.
REM Qt/MSVC auto-detection, tests and deploy live in the PowerShell script.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-windows.ps1" %*
exit /b %ERRORLEVEL%
