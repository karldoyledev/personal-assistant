<#
.SYNOPSIS
  Diagnostic capture for the two live issues seen on the board:
    (1) the async `ping`/`http` GET job producing no trace, and
    (2) the PTT "AI offline" pre-flight probe.

.DESCRIPTION
  Starts the serial relay (auto-detects the ESP32-S3 COM port), drives a
  scripted command sequence that exercises ONLY what's needed to pin down the
  cause, and crucially finishes with a `log` command - the on-board 48-line
  ring that logLine() pushes to regardless of whether the relay capture drops a
  fast burst. So even if live.log is missing a line, the ring will show what the
  firmware actually recorded.

  If -PttSec is > 0 the script PAUSES after the serial commands and asks you to
  physically reproduce the "AI offline" by doing a push-to-talk (hold BOOT, speak,
  release) while the relay keeps capturing; it then dumps the ring again.

  This is diagnostic only: no PASS/FAIL, no exit-code gate. It writes a
  timestamped diag_<ts>.log and prints exactly which lines to look for.

.PARAMETER PttSec
  Seconds to keep the relay live waiting for a manual PTT reproduction
  (default 0 = skip the PTT step).

.PARAMETER GetWaitSec
  Seconds to wait after `http`/`ping` for the async GET to finish (default 8).

.PARAMETER Port
  COM port override (default: auto-detect via Espressif VID 0x303A).

.EXAMPLE
  .\tools\diag_live.ps1
  .\tools\diag_live.ps1 -PttSec 25 -GetWaitSec 10
#>
param(
  [int]$PttSec = 0,
  [int]$GetWaitSec = 8,
  [string]$Port = ""
)

$ErrorActionPreference = "Stop"
$root     = Split-Path -Parent $PSScriptRoot
$logPath  = Join-Path $root "live.log"
$cmdPath  = Join-Path $root "cmd.in"
$stamp    = Get-Date -Format "yyyyMMdd-HHmmss"
$outPath  = Join-Path $root ("diag_" + $stamp + ".log")
$relayPy  = Join-Path $root "tools\serial_relay.py"
$killPs1  = Join-Path $root "kill_relay.ps1"
$relayArgs = @($relayPy)
if ($Port) { $relayArgs = @($relayPy, "--port", $Port) }

Write-Host "=== ESP32-Display LIVE DIAGNOSTICS ==="
Write-Host ("    save : " + $outPath)

# --- 1. clean slate + one relay ---------------------------------------------
if (Test-Path $killPs1) { & $killPs1 | Out-Null }
Start-Sleep -Milliseconds 600
Set-Content -LiteralPath $cmdPath -Value ""      # clear pending commands
Set-Content -LiteralPath $logPath -Value ""      # clean live.log

Write-Host "--- starting relay (auto-detect ESP32 port) ---"
$relay = Start-Process -FilePath "python" -ArgumentList $relayArgs `
          -WorkingDirectory $root -WindowStyle Hidden -PassThru

$t0 = Get-Date
$conn = $false
while ((Get-Date) -lt $t0.AddSeconds(25)) {
  if ($relay.HasExited) { Write-Host "relay exited - is the board USB connected?"; Exit 1 }
  if (Test-Path $logPath -and (Select-String -Path $logPath -Pattern "\[relay\] connected" -Quiet -ErrorAction SilentlyContinue)) { $conn = $true; break }
  Start-Sleep -Milliseconds 400
}
if (-not $conn) {
  Write-Host "FATAL: relay never connected. Re-seat USB and retry."
  Stop-Process -Id $relay.Id -Force -ErrorAction SilentlyContinue; exit 1
}

# wait for the app console (boot banner or a heartbeat)
$t0 = Get-Date
while ((Get-Date) -lt $t0.AddSeconds(25)) {
  if (Select-String -Path $logPath -Pattern "boot OK|\[BEAT\] alive" -Quiet -ErrorAction SilentlyContinue) { break }
  Start-Sleep -Milliseconds 400
}

function Send-Cmd([string]$cmd) { Add-Content -LiteralPath $cmdPath -Value $cmd }

# --- 2. diagnostic command sequence -----------------------------------------
Write-Host "--- diagnostics ---"
Send-Cmd "info"                                  # config: tier / base / key<set> / models
Send-Cmd "ip"                                    # <- AI reach : yes / NO (the offline probe)
Start-Sleep -Seconds 4

Write-Host "    sending 'http' + 'ping' (async GET to example.com)..."
Send-Cmd "http"                                  # bare http -> example.com GET
Start-Sleep -Seconds 3
Send-Cmd "ping"                                  # same code path -> example.com GET
Start-Sleep -Seconds $GetWaitSec                 # enough for GET 200 / fail / timeout

Send-Cmd "state"                                 # machine state (offline abort -> IDLE)
Start-Sleep -Seconds 2

# The on-board ring: newest-first dump of what logLine() actually recorded,
# independent of relay capture. This is the ground truth for the GET trace.
Send-Cmd "log"
Start-Sleep -Seconds 2

# --- 3. optional PTT reproduction -------------------------------------------
if ($PttSec -gt 0) {
  Write-Host ""
  Write-Host ">>> NOW DO A PUSH-TO-TALK: hold BOOT, speak, release (reproduce 'AI offline')."
  Write-Host (">>> relay stays live " + $PttSec + " s. Then a fresh ring dump is taken.")
  Start-Sleep -Seconds $PttSec
  Send-Cmd "state"
  Send-Cmd "log"
  Start-Sleep -Seconds 2
}

# --- 4. finalise ------------------------------------------------------------
Stop-Process -Id $relay.Id -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 500
Copy-Item -LiteralPath $logPath -Destination $outPath -ErrorAction SilentlyContinue

Write-Host ""
Write-Host "=== what to look for in the diag log ==="
Write-Host ("  saved : " + $outPath)
Write-Host '--- 1) async GET (success looks like):'
Write-Host '        [HTTP] GET http://example.com/'
Write-Host '        [NET]  worker: job started / job done: code 200 | ... B reply'
Write-Host '        [HTTP] GET http://example.com/ -> HTTP 200 | ... B'
Write-Host '    If instead you see a NEW "[NET] netJobStart: <reason> - not started"'
Write-Host '    line, that is the exact silent-spawn failure being diagnosed.'
Write-Host '--- 2) PTT offline probe:'
Write-Host '        AI reach   : yes (tcp connect ok)      <- offline NOT expected'
Write-Host '        AI reach   : NO - check router / internet'
Write-Host '        host unreachable: <which base>          <- the STT hop that failed'
Write-Host '        AI offline - cannot reach AI / no network / network lost'
Write-Host ""
Write-Host "Paste the full diag log (or its key lines) back into the session."