<#
.SYNOPSIS
  Live smoke test for the ESP32-Display firmware. Drives the real board over the
  serial relay, verifies functionality against the LIVE logs, and saves a
  timestamped copy of the live log for review.

.DESCRIPTION
  - Stops any stale relay, clears live.log/cmd.in, starts ONE relay
    (auto-detects the Espressif port, so COM4<->COM5 drift is fine).
  - Sends a scripted command sequence: info, ip, state, model atlas, chat, ping,
    model echo.
  - Waits, then asserts on the captured live log:
      * clean boot (boot OK, no PANIC / boot-loop),
      * WiFi + NTP up,
      * the applyModel detail logging (models: llm=...),
      * a live LLM reply from `chat` (real network + key),
      * HTTP GET (ping) response,
  - Writes the full live stream to  smoke-<timestamp>.log  and prints PASS/FAIL.

.PARAMETER NoRelay
  Do not start/stop the relay - assume one is already running (e.g. from
  restart_relay.cmd). Only drive cmd.in and analyse live.log.

.PARAMETER Chat
  Prompt sent to the live LLM for the chat check (default 'What is 2+2? Reply
  in one short sentence.').

.PARAMETER WaitSec
  Seconds to wait for each command's reply (default 12; the chat hop can take a
  few seconds on free tiers).

.EXAMPLE
  .\tools\smoke_test.ps1
  .\tools\smoke_test.ps1 -NoRelay
#>
param(
  [switch]$NoRelay,
  [string]$Chat = "What is 2+2? Reply in one short sentence.",
  [int]$WaitSec = 12
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$logPath = Join-Path $root "live.log"
$cmdPath = Join-Path $root "cmd.in"
$stamp  = Get-Date -Format "yyyyMMdd-HHmmss"
$outPath = Join-Path $root ("smoke-" + $stamp + ".log")
$relayPy = Join-Path $root "tools\serial_relay.py"
$killPs1 = Join-Path $root "kill_relay.ps1"

# --- helpers -------------------------------------------------------------
function Wait-Until([scriptblock]$Test, [int]$TimeoutSec, [string]$What) {
  $t0 = Get-Date
  while ((Get-Date) -lt $t0.AddSeconds($TimeoutSec)) {
    if (& $Test) { return $true }
    Start-Sleep -Milliseconds 300
  }
  Write-Host ("    (!) timeout waiting for: " + $What)
  return $false
}

function Send-HttpLogCmd([string]$cmd, [int]$wait) {
  Add-Content -LiteralPath $cmdPath -Value $cmd
  Start-Sleep -Seconds $wait
}

Write-Host "=== ESP32-Display live smoke test ==="
Write-Host ("    root       : " + $root)

# --- 1. relay ------------------------------------------------------------
$relay = $null
if (-not $NoRelay) {
  Write-Host "--- stopping stale relays + clearing logs ---"
  if (Test-Path $killPs1) { & $killPs1 | Out-Null }
  Start-Sleep -Milliseconds 600
}
Set-Content -LiteralPath $cmdPath -Value ""      # clear pending commands
Set-Content -LiteralPath $logPath -Value ""      # clean slate for this run

if (-not $NoRelay) {
  Write-Host "--- starting relay (auto-detect ESP32 port) ---"
  $relay = Start-Process -FilePath "python" -ArgumentList $relayPy `
            -WorkingDirectory $root -WindowStyle Hidden -PassThru
  $ok = Wait-Until { (Test-Path $logPath) -and (Select-String -Path $logPath `
                     -Pattern "\[relay\] connected" -Quiet -ErrorAction SilentlyContinue) } 25 "relay to connect"
  if (-not $ok) { Write-Host "FATAL: relay never connected - is the board USB plugged in?"; exit 1 }
}

# let the board finish booting (banner + first BEAT every 5 s)
Wait-Until { (Test-Path $logPath) -and (Select-String -Path $logPath `
            -Pattern "\[BEAT\] alive|boot OK" -Quiet -ErrorAction SilentlyContinue) } 25 "board boot"
Start-Sleep -Seconds 2

# --- 2. command sequence ---------------------------------------------------
Write-Host "--- scripted commands ---"
Send-HttpLogCmd "info"   4
Send-HttpLogCmd "ip"     4
Send-HttpLogCmd "state"  2
Send-HttpLogCmd "model atlas" 2      # exercises applyModel detail logging
Send-HttpLogCmd "chat $Chat" $WaitSec
Send-HttpLogCmd "ping"   6
Send-HttpLogCmd "buffers" 2           # report the compiled AI buffer tuning
Send-HttpLogCmd "model echo" 2       # restore default tier (persisted NVS)
# (v1.39.0) FULL voice pipeline on the real board: record 3 s -> STT -> LLM ->
# TTS -> playback. `chat` above is text-only and never reaches the TTS hop,
# which is how the v1.36.0 uninitialised-cfg TTS crash shipped with a green
# smoke test. Room noise is enough for Whisper to return some text.
Send-HttpLogCmd "record" 30
# (v1.40.0) LONG answer path: `say` a ~460-char paragraph. Groq TTS takes at most
# 200 chars per request, so this must play as 3+ parts with no gap failure.
Send-HttpLogCmd "say The lighthouse keeper climbed the spiral stairs every evening, counting each of the one hundred and twelve steps. At the top he wound the great clockwork, polished the brass, and lit the lamp that swept across the dark water. Ships far out at sea saw the beam and knew the rocks were near, so they turned away and sailed on safely. In the morning he climbed down again, made a pot of tea, and wrote a single line in the logbook: all quiet tonight." 45
Start-Sleep -Seconds 1

# --- 3. finalise log -------------------------------------------------------
if ($relay) { Stop-Process -Id $relay.Id -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 500
if (-not (Test-Path $logPath)) { Write-Host "FATAL: no live.log produced"; exit 1 }
$log = Get-Content -LiteralPath $logPath -Raw
Copy-Item -LiteralPath $logPath -Destination $outPath

# --- 4. assertions ---------------------------------------------------------
$fails = @()
function Assert-Log([string]$Name, [string]$Pattern, [bool]$Must = $true) {
  $hit = [regex]::IsMatch($log, $Pattern)
  if ($Must) {
    if ($hit) { Write-Host ("  [PASS] " + $Name) }
    else      { Write-Host ("  [FAIL] " + $Name + "   <- missing: " + $Pattern); $script:fails += $Name }
  } else {
    if ($hit) { Write-Host ("        " + $Name + " (informational: " + $Pattern + ")") }
  }
}

Write-Host "--- results ---"
# hard failures (the board must not be crash/loop/panic)
if ([regex]::IsMatch($log, "No bootable app partitions")) {
  Write-Host "  [FAIL] boot partition-loop (firmware not flashed/bootable)"; $fails += "boot"
}
if ([regex]::IsMatch($log, "CRASHED in AI job")) {
  Write-Host "  [FAIL] board crashed inside the AI pipeline job"; $fails += "ai-job-crash"
}
if ([regex]::IsMatch($log, "Reset\s*:\s*PANIC|PANIC \(crash")) {
  Write-Host "  [FAIL] PANIC reboot detected"; $fails += "panic"
}

# boot-only checks: a board that was ALREADY running when the relay attached
# will have scrolled its boot banner, so those checks are SKIPped (the hard
# failures above + heartbeat below still catch a real boot problem).
$alreadyRunning = -not [bool]([regex]::IsMatch($log, "boot OK"))
if ($alreadyRunning -and [regex]::IsMatch($log, "\[BEAT\] alive")) {
  Write-Host "  (note: board was already running - relay attached after boot, banner scrolled)"
  Write-Host "  [SKIP] boot banner (board already running)"
  Write-Host "  [SKIP] clean reset (board already running)"
  Assert-Log "wifi connected"    "WiFi status : connected|connected - IP|WiFi\s*:\s*connected"
} else {
  Assert-Log "boot banner"       "boot OK"
  Assert-Log "clean reset"       "Reset\s*:\s*(power-on|software restart)"
  Assert-Log "wifi connected"    "connected - IP|WiFi\s*:\s*connected"
}
Assert-Log "ntp synced"         "time sync OK|NTP\s*:\s*synced"
Assert-Log "state cmd works"    "\[CMD-IN\] state"
Assert-Log "applyModel models"  "models: llm="
Assert-Log "applyModel tier"    "tier 'atlas' \[MEDIUM / groq\] armed"
Assert-Log "live LLM reply"     "\[TXT\] A: .+"
Assert-Log "no chat failure"    "chat failed" -Must $false   # informational if it failed
Assert-Log "http GET (ping)"    "GET http://example.com/"
Assert-Log "http GET response"  "GET http://example.com/ -> HTTP 200"
Assert-Log "buffers command"    "written answer - MAX"       # buffer tuning surface present
Assert-Log "voice pipeline STT" "STT ok \("
Assert-Log "voice pipeline TTS" "speech ok: \d+ B wav"        # (v1.39.0) the hop that crashed
Assert-Log "voice job finished" "job done: code 2\d\d"
Assert-Log "long answer part 3" "speak: part 3"               # (v1.40.0) multi-part playback
Assert-Log "long answer last"   "speak: part \d+ \([\d.]+ s\) - last part"
Assert-Log "long answer gap"    "speak: next part did not arrive|speak: part \d+ failed" -Must $false
Assert-Log "no AI length error" "LLM failed|-933|-941|AI error \(code -9" -Must $false

Write-Host "--- log saved ---"
Write-Host ("    " + $outPath)
Write-Host "--- summary ---"
if ($fails.Count -eq 0) {
  Write-Host "  SMOKE TEST: PASS (all checks green)"
  exit 0
} else {
  Write-Host ("  SMOKE TEST: FAIL - " + $fails.Count + " check(s): " + ($fails -join ", "))
  exit 1
}
