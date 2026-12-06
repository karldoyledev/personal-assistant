<#
.SYNOPSIS
  Stops the Face Sprite Studio server (http://localhost:5180).

.DESCRIPTION
  Finds whatever is listening on port 5180 (the Sprite Studio) and stops it,
  plus any dotnet processes running FaceSpriteLab.dll. Safe to run when the
  server is already stopped - it just says so and exits.

  Run it with:
      powershell -ExecutionPolicy Bypass -File .\stop_sprite_lab.ps1

.EXAMPLE
  .\stop_sprite_lab.ps1
#>
$ErrorActionPreference = 'SilentlyContinue'
$Port = '5180'

function Test-Listening {
    return [bool](Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue)
}

Write-Host "Checking Face Sprite Studio on port $Port..."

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
    Where-Object { $_.CommandLine -like '*FaceSpriteLab.dll*' -or $_.CommandLine -like '*FaceSpriteLab*' } |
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
Write-Host "Face Sprite Studio is stopped." -ForegroundColor Green
Write-Host "Start it again anytime with:  .\run_sprite_lab.cmd" -ForegroundColor Green
