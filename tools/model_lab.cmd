@echo off
rem Fall Model Lab: shows the model and tests it on simulated and phone-recorded rides.
rem Refresh the ride list first (new phone recordings in data\real\rides, new sim rides in data\lab).
cd /d %~dp0
python -W ignore lab_export.py
start "" http://127.0.0.1:8766/tools/model_lab.html
python -m http.server 8766 --bind 127.0.0.1 --directory "%~dp0.."
