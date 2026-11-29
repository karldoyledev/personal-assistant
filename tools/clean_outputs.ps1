<#
.SYNOPSIS
  Removes the transient/derived output files that pile up in the project ROOT
  during live development, and prints a summary of what it removed.

.DESCRIPTION
  Live tooling (serial relay, smoke tests, diag capture, echo server, upload /
  device redirects) drops disposable artifacts in the project root. This script
  deletes them on demand so the directory stays clean. Everything removed is
  recreated by the relevant tool the next time it runs:

    - smoke-*.log           smoke_test.ps1 / flash_smoke.ps1 captures
    - diag_*.log            diag_live.ps1 captures
    - live.log              serial_relay.py shared live console log
    - live.relay*.out/err   relay process stdout/stderr captures
    - echo_server.out/err   echo_server.py background-process output
    - cmd.in                relay command-input scratch file
    - dev.txt / up.txt      device/upload command redirect captures

  NOT touched (by design):
    - build_number.txt      version_gate.py monotonic build counter (deleting it
                            resets the build number; git-ignored, regenerated)
    - build_info/, src/version_build.h   regenerated on each build
    - all source / config / docs / tooling (src, lib, include, test, docs,
      tools, platformio.ini, kill_relay.ps1, restart_relay.cmd, SECRETS.md ...)

  NOTE on the serial-port rule: this script never touches the COM port, so it is
  safe to run while a relay is live. If a file is locked open by a running
  process (e.g. a relay with live.log open) it is skipped with a warning rather
  than aborted, so the rest still gets cleaned.

.PARAMETER DryRun
  List what WOULD be removed without deleting anything.

.PARAMETER IncludeDiag
  Also remove diag_*.log files (kept by default: they are the diagnostic
  captures from tools/diag_live.ps1 that are the ground truth for bug reports).

.EXAMPLE
  .\tools\clean_outputs.ps1                # delete transient root outputs
  .\tools\clean_outputs.ps1 -DryRun        # preview first
  .\tools\clean_outputs.ps1 -IncludeDiag   # also delete diag_*.log captures
#>
param(
  [switch]$DryRun,
  [switch]$IncludeDiag
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

# --- patterns of disposable artifacts (relative to $root) -------------------
# Specific files:
$files = @(
  "cmd.in",
  "dev.txt",
  "up.txt",
  "echo_server.out",
  "echo_server.err",
  "live.log"
)

# Wildcards: relay process captures (numbered duplicates) + smoke test logs.
$patterns = @("live.relay*.out", "live.relay*.err") + @("smoke-*.log")
if ($IncludeDiag) { $patterns += @("diag_*.log") }

function Invoke-Remove([string]$path) {
  if ($DryRun) {
    Write-Host ("  [dry-run] would remove    {0}" -f $path)
    return
  }
  try {
    Remove-Item -LiteralPath $path -Force -ErrorAction Stop
    Write-Host ("  [removed]                 {0}" -f $path)
  } catch {
    Write-Warning ("lock/skip (in use?): {0}" -f $path)
  }
}

Write-Host ("=== clean transient root outputs ===")
Write-Host ("    root: " + $root)
$nRemoved = 0

foreach ($f in $files) {
  $p = Join-Path $root $f
  if (Test-Path -LiteralPath $p) { Invoke-Remove $p; $nRemoved++ }
}

foreach ($pat in $patterns) {
  Get-ChildItem -LiteralPath $root -Filter $pat -Force -ErrorAction SilentlyContinue |
    ForEach-Object { Invoke-Remove $_.FullName; $nRemoved++ }
}

Write-Host "--- summary ---"
if ($DryRun) {
  Write-Host ("    would remove " + $nRemoved + " file(s). Run without -DryRun to delete.")
} else {
  Write-Host ("    removed " + $nRemoved + " file(s).")
}
Write-Host "    build_number.txt + build_info/ + src/version_build.h left intact (version counter / build regenerated)."