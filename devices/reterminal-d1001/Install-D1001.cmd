@echo off
setlocal
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" goto fail
.venv\Scripts\python.exe -m serial.tools.list_ports -v
.venv\Scripts\python.exe -c "import sys,install; sys.argv=['install.py',input('Enter D1001 P4 COM port, e.g. COM12 > ').strip()]; install.main()"
pause
exit /b
:fail
echo Run Setup-Windows.cmd first.
pause
exit /b 1
