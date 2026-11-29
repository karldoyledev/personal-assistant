<#
.SYNOPSIS
  Stops the TTS Persona Lab server (http://localhost:5178).

.DESCRIPTION
  Finds whatever is listening on port 5178 (the TTS Lab) and stops it,
  plus any dotnet processes running TtsPersonaLab.dll. Safe to run when
  the server is already stopped - it just says so and exits.

  Run it with:
      powershell -ExecutionPolicy Bypass -File .\stop_tts_lab.ps1
      (or right-click -> Run with PowerShell if that setting is enabled)

.EXAMPLE
  .\stop_tts_lab.ps1
#>
$ErrorActionPreference = 'SilentlyContinue'
$Port = '5178'

function Test-Listening {
    return [bool](Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue)
}

Write-Host "Checking TTS Persona Lab on port $Port..."

# 1) stop whatever process is listening on the port
$conns = Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue
if ($conns) {
    $pids = $conns.OwningProcess | Sort-Object -Unique
    foreach ($procId in $pids) {
        $proc = Get-Process -Id $procId -ErrorAction SilentlyContinue
        if ($proc) {
            Write-Host ("  Stopping {0} (PID {1})" -f $proc.ProcessName, $procId) -ForegroundColor Cyan
            Stop-Process -Id $procId -Force -ErrorAction SilentlyContinue
        }
    }
}

# 2) belt & braces: also stop any dotnet process hosting the app dll
Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -like '*TtsPersonaLab.dll*' -or $_.CommandLine -like '*TtsPersonaLab*' } |
    ForEach-Object {
        Write-Host ("  Stopping dotnet (PID {0})" -f $_.ProcessId) -ForegroundColor Cyan
        Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue
    }

Start-Sleep -Milliseconds 600

if (Test-Listening) {
    Write-Host "Error: something is still listening on port $Port." -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "TTS Persona Lab is stopped." -ForegroundColor Green
Write-Host "Start it again anytime with:  .\run_tts_lab.cmd" -ForegroundColor Green
