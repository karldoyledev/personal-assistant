@echo off
REM ===========================================================================
REM  restart_relay.cmd - stop every serial relay, then start exactly ONE.
REM
REM  Why:  the board talks on its native USB serial port (Espressif VID 303A).
REM  Only ONE process may own that COM port at a time. If duplicate
REM  serial_relay.py processes are alive (or you opened the PlatformIO Serial
REM  Monitor), they contend for the port and the log gets "open COM failed ...
REM  retrying" spam / the stream looks dead.
REM
REM  NOTE on the COM number: the ESP32-S3 native-USB port can renumber across
REM  resets (e.g. COM5 -> COM4). So this helper runs the relay WITHOUT --port,
REM  letting it auto-detect the Espressif VID 0x303A port automatically.
REM
REM  Use:
REM    - Double-click this file, OR run:   restart_relay.cmd
REM    - It runs the relay in THIS window. Leave the window open while testing.
REM    - Close the window (or Ctrl+C) to stop the relay when you're done.
REM
REM  Watch live in a SEPARATE terminal (does not touch the port):
REM      Get-Content -Wait -Tail 40 .\live.log
REM  Send a command to the board (separate terminal):
REM      Add-Content .\cmd.in -Value record
REM ===========================================================================
setlocal
cd /d "%~dp0"

echo Stopping any existing serial_relay.py processes...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0kill_relay.ps1"

echo.
echo Starting single relay (auto-detects the ESP32 USB port; log=live.log, cmd=cmd.in)...
echo Watch with:  Get-Content -Wait -Tail 40 .\live.log
echo Close this window to stop the relay.
echo.
python tools\serial_relay.py

echo.
echo Relay stopped.
endlocal