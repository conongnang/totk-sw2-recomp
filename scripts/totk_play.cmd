@echo off
rem Play TotK from the last build: scripts\totk_play.ps1 says what it does. Arguments pass through (-Fresh, -Profile).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0totk_play.ps1" %*
if not "%errorlevel%"=="0" pause
