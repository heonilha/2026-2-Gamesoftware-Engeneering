@echo off
rem Starts the local monitoring server and opens the dashboard.
cd /d "%~dp0"
start "" http://127.0.0.1:8080
python monitor_server.py %*
