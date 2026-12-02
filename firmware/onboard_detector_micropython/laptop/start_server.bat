@echo off
title Motorbike Tilt Monitor
cd /d "%~dp0"

set "PYTHON_CMD="
py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)" >nul 2>&1
if not errorlevel 1 set "PYTHON_CMD=py -3"
if defined PYTHON_CMD goto have_python
python -c "import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)" >nul 2>&1
if not errorlevel 1 set "PYTHON_CMD=python"
if defined PYTHON_CMD goto have_python

echo Python 3.10 or newer was not found.
echo Install it from https://www.python.org/downloads/
echo When installing, tick "Add python.exe to PATH". See README.txt.
goto failed

:have_python
if exist ".venv\.ready" goto run

echo First-time setup. This takes a minute or two and needs internet...
%PYTHON_CMD% -m venv .venv
if errorlevel 1 goto setup_failed
".venv\Scripts\python.exe" -m pip install --quiet --disable-pip-version-check -r requirements.txt
if errorlevel 1 goto setup_failed
echo ready> ".venv\.ready"
echo Setup finished.

:run
".venv\Scripts\python.exe" -u motorbike_server.py %*
if errorlevel 1 goto failed
exit /b 0

:setup_failed
if exist ".venv" rmdir /s /q ".venv"
echo Setup failed. Check your internet connection, then try again.

:failed
echo.
pause
exit /b 1
