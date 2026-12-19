@echo off
setlocal
echo Starting Johren. Launch the game normally and keep this window open.
"%~dp0doaxvv-fix.exe" > "%~dp0last-run.log" 2>&1
set "result=%ERRORLEVEL%"
type "%~dp0last-run.log"
if not "%result%"=="0" (
    echo.
    echo The fix did not complete. Read the error above.
    pause
)
