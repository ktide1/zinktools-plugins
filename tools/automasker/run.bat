@echo off
rem ZT Auto Masker runner: run.bat "<image>" "<job folder>" [5090|3060|low]
rem Called by the ZT Auto Masker effect. You can also run it by hand.
setlocal
set "ZTAM=%~dp0.."
"%ZTAM%\venv\Scripts\python.exe" "%~dp0automasker.py" %*
exit /b %ERRORLEVEL%
