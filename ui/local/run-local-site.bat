@echo off
rem Starts the Frisian Draughts local site on http://localhost:8080/ (needs only Node 14 or newer).
rem Double-click this file in the unzipped site folder. Close the window to stop the server.
cd /d "%~dp0"
where node >nul 2>nul
if errorlevel 1 (
  echo Node is not installed. Get it from https://nodejs.org/ and run this again.
  pause
  exit /b 1
)
node serve.js %*
pause
