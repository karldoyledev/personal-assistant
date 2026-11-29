<#
.SYNOPSIS
  Instigator / diagnostic report for a live smoke test log. Parses a smoke-*.log
  (as produced by tools\smoke_test.ps1) and prints a structured investigation:
  boot state, firmware version markers, AI/HTTP hop trace, error anomalies,
  warning categories (e.g. the LVGL glyph flood), the BEAT cadence (hang check)
  and a final verdict.

.DESCRIPTION
  Used automatically by tools\flash_smoke.ps1 after every upload, or standalone.
  Known-good signatures are treated as context; anything abnormal is surfaced
  with the exact log lines as evidence so a fix can be made from the report.

.PARAMETER Path
  The smoke log to analyse. Default: the most recent smoke-*.log in the project
  root.

.EXAMPLE
  .\tools\smoke_investigate.ps1
  .\tools\smoke_investigate.ps1 -Path .\smoke-20261129-105931.log
#>
param(
  [string]$Path = ""
)

$root = Split-Path -Parent $PSScriptRoot
if (-not $Path) {
  $Path = Get-ChildItem -LiteralPath $root -Filter "smoke-*.log" |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $Path -or -not (Test-Path -LiteralPath $Path)) {
  Write-Host "investigate: no smoke log found (run tools\smoke_test.ps1 first)"; exit 2
}
$lines = Get-Content -LiteralPath $Path
Write-Host ("=== smoke investigation report ===")
Write-Host ("    log        : " + $Path)
Write-Host ("    lines      : " + $lines.Count)

function Show-If([string]$Name, [string[]]$Patterns) {
  $hits = $lines | Where-Object { $p=$null; foreach($pat in $Patterns){ if($_ -match $pat){$p=$true;break} }; $p }
  if ($hits) {
    Write-Host ("  [" + $Name + "]")
    $hits | Select-Object -First 6 | ForEach-Object { Write-Host ("      " + $_) }
  }
}

# --- 1. boot banner -------------------------------------------------------
Write-Host "--- 1. boot state ---"
$boot = $lines | Select-String -Pattern "ESP32-Display \||Chip\s*:|Reset\s*:|Boot time|WiFi\s*:|WiFi status|NTP\s*:|Audio\s*:|AI\s*: tier"
$boot | ForEach-Object { Write-Host ("    " + $_.Line) }
$bootOkSeen = [bool]($boot | Select-String -Pattern "boot OK")
if (-not $bootOkSeen) {
  Write-Host "    !!! no boot banner - a fresh boot did NOT happen (or banner scrolled before relay attach)"
}

# --- 2. firmware version markers ------------------------------------------
Write-Host "--- 2. firmware build markers ---"
if ($lines | Select-String -Pattern "models: llm=") { Write-Host "    applyModel detail logging : PRESENT (new build)" }
else { Write-Host "    applyModel detail logging : ABSENT (board runs an OLD build)" }
if ($lines | Select-String -Pattern "GET http://example.com/ -> HTTP") { Write-Host "    net_http request/response : PRESENT (new build)" }
else { Write-Host "    net_http request/response : ABSENT (old transport format)" }
if ($lines | Select-String -Pattern "job done: code") { Write-Host "    worker job summary        : PRESENT (new build)" }

# --- 3. command echo sequence ---------------------------------------------
Write-Host "--- 3. commands sent ---"
$cmds = $lines | Select-String -Pattern "^>>> " | ForEach-Object { $_.Line }
if ($cmds) { $cmds | ForEach-Object { Write-Host ("    " + $_) } } else { Write-Host "    (none captured)" }

# --- 4. AI / HTTP hop trace ------------------------------------------------
Write-Host "--- 4. AI + HTTP hop trace ---"
$trace = $lines | Select-String -Pattern "\[AI\] |\[NET\] HTTP|\[NET\] tls:|\[TXT\] A:|\[MODEL\]|\[CMD-IN\] chat|job done: code|STT |LLM |speech ok|pipeline ok|HTTP -1|STT failed|LLM failed|TTS failed"
$trace | Select-Object -Last 25 | ForEach-Object { Write-Host ("    " + $_.Line) }

# --- 5. error anomalies ----------------------------------------------------
Write-Host "--- 5. error / anomaly scan ---"
$anomalies = $lines | Where-Object {
  $_ -match "PANIC|No bootable app partitions|watchdog|brownout|Guru Meditation|I2S begin FAILED|time sync FAILED|connect FAILED|HTTP -1|request FAILED|chat failed|AI error|=>=400|>=400: server|NoMatch"
}
if ($anomalies) {
  $anomalies | Select-Object -First 12 | ForEach-Object { Write-Host ("    " + $_) }
} else {
  Write-Host "    (no error anomalies matched)"
}

# --- 6. warning categories --------------------------------------------------
Write-Host "--- 6. warning summary ---"
$warns = $lines | Where-Object { $_ -match "\[Warn\]" }
if ($warns) {
  $sum = @{}
  foreach ($w in $warns) {
    $k = if ($w -match "glyph dsc\. not found") { "LVGL glyph not found (missing font char)" } else { "other LVGL / deprecation" }
    if ($sum.ContainsKey($k)) { $sum[$k]++ } else { $sum[$k] = 1 }
  }
  foreach ($k in $sum.Keys) { Write-Host ("    " + $sum[$k] + "x  " + $k) }
  # if the glyph flood is present, show the offending character
  $glyph = $warns | Where-Object { $_ -match "glyph dsc\. not found for U\+(.+)" } | Select-Object -First 1
  if ($glyph) {
    if ($glyph -match "for U\+([0-9A-Fa-f]+)") {
      $cp = [Convert]::ToInt32($Matches[1], 16)
      Write-Host ("    first missing codepoint U+" + $Matches[1] + " (char: " + [char]$cp + ") - font lacks it; chat text should be sanitized")
    }
  }
} else {
  Write-Host "    (no [Warn] lines)"
}

# --- 7. BEAT cadence (is the loop alive?) ----------------------------------
Write-Host "--- 7. loop heartbeat (BEAT) ---"
$beats = $lines | Select-String -Pattern "\s*\[\s*(\d+)\s*ms\] \[BEAT\] alive" | ForEach-Object {
  if ($_.Line -match "\[\s*(\d+)\s*ms\] \[BEAT\] alive") { [uint64]$Matches[1] }
}
if ($beats.Count -ge 2) {
  $gaps = @()
  for ($i = 1; $i -lt $beats.Count; $i++) { $gaps += [int64]($beats[$i] - $beats[$i - 1]) }
  $maxGap = ($gaps | Measure-Object -Maximum).Maximum
  $last   = $beats[-1]
  Write-Host ("    beats: " + $beats.Count + " | last uptime: " + $last + " ms | max inter-beat gap: " + $maxGap + " ms")
  if ($maxGap -gt 60000) { Write-Host "    !!! gap > 60 s - the loop (or serial) stalled; see BEAT times above" }
} elseif ($beats.Count -eq 1) {
  Write-Host ("    beats: 1 (uptime " + $beats[0] + " ms) - no second heartbeat captured")
} else {
  Write-Host "    (no heartbeat - board not running the app)"
}

# --- 8. verdict ------------------------------------------------------------
Write-Host "--- 8. verdict ---"
$bootOk  = [bool]($lines | Select-String -Pattern "boot OK")
$noCrash = -not [bool]($lines | Select-String -Pattern "PANIC|No bootable app partitions")
$alive   = $beats.Count -ge 1
$newB    = [bool]($lines | Select-String -Pattern "models: llm=")
if ($noCrash -and $alive) {
  if (-not $bootOk) {
    Write-Host "    BOARD RUNNING (heartbeat + no crash), but the boot banner scrolled before the relay attached - for a full fresh-boot pass, power-cycle the board then re-smoke."
  } elseif ($newB) {
    Write-Host "    BOARD HEALTHY (new build verified on device)"
  } else {
    Write-Host "    BOARD HEALTHY but RUNNING AN OLD BUILD - flash the newest firmware and re-smoke"
  }
} else {
  Write-Host "    PROBLEM DETECTED - investigate the sections above before trusting the board."
}
