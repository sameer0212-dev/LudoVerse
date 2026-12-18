@echo off
REM Starts the LudoVerse server AND the HTTPS front door (https://<this PC>:8443).
REM Needs: build\ludoverse_server.exe (build_windows_mingw.bat), certs\ (setup_https.bat), Node.js (only for HTTPS mode).
cd /d "%~dp0"
if not exist build\ludoverse_server.exe goto nobuild
if not exist certs\server.pem goto nocerts
where node >nul 2>nul
if errorlevel 1 goto nonode

start "LudoVerse server (close to stop)" build\ludoverse_server.exe
timeout /t 2 /nobreak >nul
echo Close this window (or press Ctrl+C) to stop the HTTPS proxy; close the other window to stop the game server.
node tools\https-proxy.js
exit /b 0

:nobuild
echo Build the server first: build_windows_mingw.bat
exit /b 1
:nocerts
echo Create the certificate first: setup_https.bat
exit /b 1
:nonode
echo Node.js is needed (only for HTTPS mode). Install the LTS version from https://nodejs.org and try again.
exit /b 1
