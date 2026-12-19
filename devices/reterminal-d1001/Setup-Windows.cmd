@echo off
setlocal
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
  py -3 -m venv .venv || goto fail
)
.venv\Scripts\python.exe -m pip install -r requirements.txt || goto fail
.venv\Scripts\python.exe setup.py || goto fail
echo Pairing complete. Use Install-D1001.cmd when ready.
pause
exit /b 0
:fail
echo Setup stopped. Check Python and the message above.
pause
exit /b 1
