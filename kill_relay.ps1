# kill_relay.ps1 - stop every serial_relay.py process (used by restart_relay.cmd).
# Kept as its own .ps1 so the quoting is cmd-safe (cmd.exe does NOT support \" ).
# The relay (python tools/serial_relay.py) owns the ESP32 COM port; only one may run.
Get-CimInstance Win32_Process -Filter "Name like 'python%'" |
  Where-Object { $_.CommandLine -like '*serial_relay.py*' } |
  ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 500