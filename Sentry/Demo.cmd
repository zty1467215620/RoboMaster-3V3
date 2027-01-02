@echo off
cd /d "%~dp0"
python -B jetson\bridge.py --demo --open
pause
