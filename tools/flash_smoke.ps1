<#
.SYNOPSIS
  Flash -> smoke -> investigate pipeline for the ESP32-Display. Builds the
  firmware (optional), flashes it to the board (with a smart wait for the
  physical download-mode latch), waits for the app to come back, runs the live
  smoke test, then AUTO-INVESTIGATES the captured live log.

.DESCRIPTION
  Handling the board's known USB quirks automatically:
    - upload needs the ROM bootloader: if esptool can't connect, it prints the
      "hold BOOT + tap RESET" instruction and RETRIES in a loop until you latch
      it (or the -BootWaitSec timeout) - no need to babysit.
    - after a successful flash the board sometimes stays in download mode; the
      script detects "no app console" and asks for a USB re-seat, then retries.
    - once the app is alive it runs tools\smoke_test.ps1 and then
      tools\smoke_investigate.ps1 on the produced smoke-*.log.

.PARAMETER NoBuild
  Skip `pio run` - flash whatever firmware.bin already exists.

.PARAMETER SkipFlash
  Skip the upload entirely (board already on the newest build); just smoke +
  investigate.

.PARAMETER BootWaitSec
  Max seconds to wait for download-mode to be latched (or for the app console
  after flash). Default 120.

.PARAMETER Auto
  Invoked by the PlatformIO post-upload hook (tools\pio_after_upload.py) after a
  successful `pio run -t upload`. Skips the rebuild + reflash (PlatformIO just did
  both) but STILL waits for the app console (with the USB re-seat retry) before
  running smoke + investigate - so a board left stuck in download mode after the
  flash is handled automatically.

.PARAMETER Chat
  Prompt used by the smoke test's live LLM check.

.EXAMPLE
  .\tools\flash_smoke.ps1                         # build + flash + smoke + investigate
  .\tools\flash_smoke.ps1 -SkipFlash               # board already flashed: smoke + investigate
  .\tools\flash_smoke.ps1 -NoBuild -BootWaitSec 30 # don't rebuild, short latch wait
  .\tools\flash_smoke.ps1 -Auto                    # after-upload hook: wait for app + smoke + investigate
#>
param(
  [switch]$Auto,
  [switch]$NoBuild,
  [switch]$SkipFlash,
  [int]$BootWaitSec = 120,
  [string]$Chat = "What is 2+2? Reply in one short sentence."
)

# -Auto mode: PlatformIO already built + flashed, so re-run nothing - only smoke.
# Unlike -SkipFlash it still runs the app-console wait below (step 3).
if ($Auto) { $NoBuild = $true; $SkipFlash = $true }

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$pio  = "C:/Users/karle/.platformio/penv/Scripts/pio.exe"
if (-not (Test-Path $pio)) { $pio = "pio" }
$smoke = Join-Path $root "tools\smoke_test.ps1"
$invest = Join-Path $root "tools\smoke_investigate.ps1"

Write-Host ""
Write-Host "### ESP32-Display: flash -> smoke -> investigate ###"
Write-Host ("      root: " + $root)

# --- 1. build -------------------------------------------------------------
if (-not $NoBuild) {
  Write-Host "--- [1/4] build ---"
  & $pio run -e freenove_esp32_s3_wroom 2>&1 | Out-Host
  if ($LASTEXITCODE -ne 0) { Write-Host "FATAL: build failed"; exit 1 }
} else {
  if ($Auto) { Write-Host "--- [1/4] build (skipped -Auto: PlatformIO already built) ---" }
  else       { Write-Host "--- [1/4] build (skipped -NoBuild) ---" }
}

# --- 2. flash (with boot-mode latch wait) ----------------------------------
Write-Host "--- [2/4] flash ---"
if ($SkipFlash) {
  if ($Auto) { Write-Host "      (skipped -Auto: PlatformIO already flashed the newest build)" }
  else       { Write-Host "      (skipped -SkipFlash)" }
} else {
  Write-Host "      Upload needs the ROM bootloader."
  Write-Host "      If the board is running the app: HOLD BOOT, tap RESET, release."
  Write-Host "      If you can't reach RESET: unplug USB, HOLD BOOT, plug back in, release."
  # Silence the post-upload auto-smoke hook for THIS internal upload: this script
  # runs smoke + investigate itself in step 4, so we must not trigger a second
  # (hooked) smoke here (and a hook failure must not feed this retry loop).
  $savedAutoSmoke = $env:PLATFORMIO_AUTO_SMOKE
  $env:PLATFORMIO_AUTO_SMOKE = "0"
  $deadline = (Get-Date).AddSeconds($BootWaitSec)
  $flashed  = $false
  try {
    while ((Get-Date) -lt $deadline) {
      $out = (& $pio run -t upload -e freenove_esp32_s3_wroom 2>&1 | Out-String)
      if ($LASTEXITCODE -eq 0 -and $out -match "\[SUCCESS\]") {
        $flashed = $true
        Write-Host "      flash OK (hash verified)"
        break
      }
      if ($out -match "No serial data received|Failed to connect|Failed to erase") {
        Write-Host ("      . esptool can't connect yet - waiting " + $BootWaitSec + "s for you to latch download mode...")
        Start-Sleep -Seconds 6
      } else {
        Write-Host "      upload FAILED - retrying..."
        Write-Host ($out | Select-Object -Last 5)
        Start-Sleep -Seconds 4
      }
    }
  } finally {
    if ($null -eq $savedAutoSmoke) { Remove-Item Env:\PLATFORMIO_AUTO_SMOKE -ErrorAction SilentlyContinue }
    else                            { $env:PLATFORMIO_AUTO_SMOKE = $savedAutoSmoke }
  }
  if (-not $flashed) { Write-Host "FATAL: flash did not succeed in time - board still not in download mode."; exit 1 }
}

# --- helper: is the app console alive (boots + BEATs)? ---------------------
function Test-BoardAlive([int]$ListenSec) {
  $killPs1 = Join-Path $root "kill_relay.ps1"
  if (Test-Path $killPs1) { & $killPs1 | Out-Null }
  Start-Sleep -Milliseconds 600
  Set-Content -LiteralPath (Join-Path $root "cmd.in") -Value ""
  Set-Content -LiteralPath (Join-Path $root "live.log") -Value ""
  $relay = Start-Process -FilePath "python" -ArgumentList (Join-Path $root "tools\serial_relay.py") `
            -WorkingDirectory $root -WindowStyle Hidden -PassThru
  $t0 = Get-Date
  $alive = $false
  while ((Get-Date) -lt $t0.AddSeconds($ListenSec)) {
    if (Select-String -Path (Join-Path $root "live.log") -Pattern "boot OK|\[BEAT\] alive" -Quiet -ErrorAction SilentlyContinue) {
      $alive = $true; break
    }
    Start-Sleep -Milliseconds 400
  }
  Stop-Process -Id $relay.Id -Force -ErrorAction SilentlyContinue
  return $alive
}

# --- 3. wait for the app to boot after flash -------------------------------
Write-Host "--- [3/4] wait for app console ---"
if (-not $Auto -and $SkipFlash) {
  Write-Host "      (flash skipped - assuming app already up)"
} else {
  $deadline = (Get-Date).AddSeconds(60)
  $up = Test-BoardAlive 12
  while (-not $up -and (Get-Date) -lt $deadline) {
    Write-Host "      board not in app mode (still in bootloader / no console)."
    Write-Host "      Please UNPLUG + RE-SEAT the USB cable now - waiting up to 60 s..."
    Start-Sleep -Seconds 8
    $up = Test-BoardAlive 10
  }
  if (-not $up) { Write-Host "FATAL: app console never appeared after flash."; exit 1 }
  Write-Host "      app is up (boot OK / BEAT seen)"
}

# --- 4. smoke + investigate ------------------------------------------------
Write-Host "--- [4/4] smoke test -> investigate ---"
& powershell -NoProfile -ExecutionPolicy Bypass -File $smoke
$smokeExit = $LASTEXITCODE

$latest = Get-ChildItem -LiteralPath $root -Filter "smoke-*.log" |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($latest) {
  & powershell -NoProfile -ExecutionPolicy Bypass -File $invest -Path $latest.FullName
} else {
  Write-Host "investigate: no smoke log produced"; exit 1
}

Write-Host ""
Write-Host ("### DONE - smoke exit code: " + $smokeExit + " ###")
Write-Host ("    full live log saved: " + $(if ($latest) { $latest.FullName } else { "-" }))
exit $smokeExit
