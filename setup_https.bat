@echo off
REM Creates the HTTPS certificate for LudoVerse on THIS PC (needs mkcert, see README "Voice chat over HTTPS").
REM Run it once, and again whenever this PC's Wi-Fi/LAN address changes.
setlocal
cd /d "%~dp0"

where mkcert >nul 2>nul
if errorlevel 1 goto nomkcert

set "LANIP="
for /f "usebackq delims=" %%i in (`powershell -NoProfile -Command "(Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -ne $null -and $_.NetAdapter.Status -eq 'Up' } | Select-Object -First 1).IPv4Address.IPAddress"`) do set "LANIP=%%i"
if not "%LANIP%"=="" goto haveip
echo Could not detect this PC's Wi-Fi/LAN address automatically.
set /p LANIP=Type it (run ipconfig, "IPv4 Address", e.g. 192.168.1.25): 
:haveip
echo Using LAN address: %LANIP%

echo.
echo Step 1: mkcert creates a private "local certificate authority" and trusts it on THIS PC
echo         (Windows may ask you to confirm - click Yes).
mkcert -install
if errorlevel 1 goto failed

if not exist certs mkdir certs
echo.
echo Step 2: creating the certificate for localhost, %LANIP% and %COMPUTERNAME% ...
mkcert -cert-file certs\server.pem -key-file certs\server-key.pem localhost 127.0.0.1 ::1 %LANIP% %COMPUTERNAME%
if errorlevel 1 goto failed

for /f "usebackq delims=" %%r in (`mkcert -CAROOT`) do copy /y "%%r\rootCA.pem" certs\rootCA.pem >nul
echo.
echo Done.
echo   Certificate:        certs\server.pem  /  certs\server-key.pem   (keep the key private)
echo   File for the OTHER laptops to trust:  certs\rootCA.pem
echo   Next: run start_https.bat, then follow README "Voice chat over HTTPS" for the other laptops.
exit /b 0

:nomkcert
echo mkcert was not found. Install it once, open a NEW terminal, then run this file again:
echo     winget install FiloSottile.mkcert
echo   (or: choco install mkcert  -  or download mkcert-...-windows-amd64.exe from
echo    https://github.com/FiloSottile/mkcert/releases and rename it to mkcert.exe in a folder on your PATH)
exit /b 1

:failed
echo Certificate creation failed - see the message above.
exit /b 1
