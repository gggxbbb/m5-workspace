@echo off
cd /d "%~dp0"
uv run python monitor.py
if errorlevel 1 pause
