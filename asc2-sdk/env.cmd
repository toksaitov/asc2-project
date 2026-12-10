@echo off
if not exist "%~dp0bin\asa.exe" exit /b 1
set "PATH=%~dp0bin;%PATH%"
