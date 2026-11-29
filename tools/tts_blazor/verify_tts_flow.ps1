<#
.SYNOPSIS
  End-to-end self-check for the TTS Persona Lab "Synthesize & play" button.

.DESCRIPTION
  Simulates exactly what clicking the 🔊 Synthesize & play button on
  http://localhost:5178 does, then proves the resulting file is real and
  playable:

    1. the web page is served and contains the button (id="synthBtn")
    2. /api/status works and the chosen provider has an API key
    3. POST /api/tts with the same JSON payload the page's collectConfig() builds
    4. the response is a non-empty file
    5. the file is a structurally valid WAV (RIFF/fmt/data consistent) and the
       Python `wave` decoder accepts it, at the expected sample rate, with
       audible (non-silent) content

  The server is used as-is if it is already running; if it is not reachable it
  is started the same way run_tts_lab.cmd does it (publish + start). Pass
  -StartServer to force a clean rebuild/restart first.

  Results go to the console and to
      %LOCALAPPDATA%\TtsPersonaLab\verify.log
  Exit code 0 = all checks passed, 1 = something failed.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\verify_tts_flow.ps1
  powershell -ExecutionPolicy Bypass -File .\verify_tts_flow.ps1 -StartServer
  powershell -ExecutionPolicy Bypass -File .\verify_tts_flow.ps1 -NoResample
#>
[CmdletBinding()]
param(
    [string]$Base       = 'http://127.0.0.1:5178',
    [string]$Root       = $PSScriptRoot,
    [switch]$StartServer,     # force a clean publish + server restart before testing
    [string]$Provider   = 'groq',
    [string]$Text       = "Hi! I'm your assistant. [cheerful] What would you like to know today?",
    [string]$Model      = 'canopylabs/orpheus-v1-english',
    [string]$Voice      = 'troy',
    [string]$Format     = 'wav',
    [int]$SampleRate    = 16000,
    [int]$ResampleRate  = 16000,
    [switch]$NoResample # uncheck "Resample to 16 kHz" (expect the native rate back)
)
$ErrorActionPreference = 'Stop'
$ProgressPreference     = 'SilentlyContinue'

$logDir  = Join-Path $env:LOCALAPPDATA 'TtsPersonaLab'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$logFile = Join-Path $logDir 'verify.log'
$script:failures = 0

function Log([string]$msg, [ConsoleColor]$color = 'Gray') {
    Write-Host $msg -ForegroundColor $color
    Add-Content -LiteralPath $logFile -Value ("[{0}] {1}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $msg)
}
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    if ($ok) { Log ("  PASS  {0}{1}" -f $name, $(if ($detail) { ' - ' + $detail } else { '' })) 'Green' }
    else     { Log ("  FAIL  {0}{1}" -f $name, $(if ($detail) { ' - ' + $detail } else { '' })) 'Red'; $script:failures++ }
}

function Test-Up {
    try { $null = Invoke-WebRequest -UseBasicParsing "$Base/api/health" -TimeoutSec 3; return $true } catch { return $false }
}
function Start-Lab {
    # Mirror of run_tts_lab.cmd: free port 5178, publish current code, start hidden.
    Get-NetTCPConnection -LocalPort 5178 -State Listen -ErrorAction SilentlyContinue |
        ForEach-Object { Stop-Process -Id $_.OwningProcess -Force -ErrorAction SilentlyContinue }
    Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -like '*TtsPersonaLab*' } |
        ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 500

    Push-Location (Join-Path $Root 'TtsPersonaLab')
    try {
        & dotnet publish -c Release -o (Join-Path $Root 'publish') -v q --nologo | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed with exit code $LASTEXITCODE" }
    } finally { Pop-Location }

    Start-Process -FilePath 'dotnet' `
        -ArgumentList 'TtsPersonaLab.dll', '--urls', $Base `
        -WorkingDirectory (Join-Path $Root 'publish') -WindowStyle Hidden `
        -RedirectStandardOutput (Join-Path $logDir 'server-stdout.log') `
        -RedirectStandardError  (Join-Path $logDir 'server-stderr.log') | Out-Null
}

function Wait-Up([int]$seconds = 120) {
    for ($i = 0; $i -lt ($seconds * 2); $i++) {
        Start-Sleep -Milliseconds 500
        if (Test-Up) { return $true }
    }
    return $false
}

# ------------------------------------------------------------------ server up
Log '=============================================='
Log "TTS Persona Lab flow check  ($(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))"
Log ("  server: {0}   provider: {1}   model: {2}   voice: {3}" -f $Base, $Provider, $Model, $Voice)
Log '=============================================='

if ($StartServer) {
    Log 'Restarting server (publish + start)...'
    Start-Lab
}
if (-not (Test-Up)) {
    Log "Server not reachable at $Base - starting it (same as run_tts_lab.cmd)..."
    Start-Lab
    if (-not (Wait-Up)) {
        Log 'FATAL: server did not become reachable. See server-stderr.log.'
        Get-Content (Join-Path $logDir 'server-stderr.log') -ErrorAction SilentlyContinue | Select-Object -Last 15
        exit 1
    }
}
Check 'server reachable (/api/health 200)' $true "$Base"
# ------------------------------------------------------------------ 1. page + button exists
$pageHtml = ''
try {
    $page = Invoke-WebRequest -UseBasicParsing "$Base/" -TimeoutSec 10
    $pageHtml = $page.Content
    Check 'web page served (status 200)' ($page.StatusCode -eq 200) "$($page.StatusCode)"
    Check 'page has "Synthesize & play" button (id=synthBtn)' ($pageHtml -match 'id="synthBtn"') ''
} catch {
    Check 'web page served (status 200)' $false $_.Exception.Message
}

# ------------------------------------------------------------------ 2. status / provider key
try {
    $status = Invoke-RestMethod -Uri "$Base/api/status" -TimeoutSec 15
    $keyOk  = [bool]$status.keys.$Provider
    Check 'provider API key present (/api/status)' $keyOk "keys.$Provider = $keyOk"
} catch {
    Check 'provider API key present (/api/status)' $false $_.Exception.Message
}

# ------------------------------------------------------------------ 3. click the button: POST exactly what collectConfig() sends
$wavPath = Join-Path $env:TEMP ('tts_verify_{0:yyyyMMdd_HHmmss}.wav' -f (Get-Date))
$cfg = [ordered]@{
    provider    = $Provider
    text        = $Text
    model       = $Model
    voice       = $Voice
    format      = $Format
    sample_rate = $SampleRate
}
if (-not $NoResample) { $cfg['resample'] = $true; $cfg['resample_rate'] = $ResampleRate }
$json = $cfg | ConvertTo-Json -Compress
Log "POST /api/tts  body: $json"

$respData = $null
try {
    $resp = Invoke-WebRequest -UseBasicParsing -Uri "$Base/api/tts" -Method POST `
        -ContentType 'application/json' `
        -Body ([System.Text.Encoding]::UTF8.GetBytes($json)) `
        -TimeoutSec 120
    # PS 5.1: -OutFile returns $null, so we take the body straight from .Content
    # (a byte[] for the audio/wav response) and write it out ourselves.
    $bytes = if ($resp.Content -is [byte[]]) { $resp.Content }
             else { [System.Text.Encoding]::UTF8.GetBytes([string]$resp.Content) }
    [System.IO.File]::WriteAllBytes($wavPath, $bytes)
    $respData = @{
        status = $resp.StatusCode
        id     = $resp.Headers['X-TTS-Id']
        nrate  = $resp.Headers['X-TTS-Native-Rate']
        orate  = $resp.Headers['X-TTS-Out-Rate']
        ms     = $resp.Headers['X-TTS-Ms']
        length = $bytes.Length
    }
    Check 'POST /api/tts returned 200' ($respData.status -eq 200) "HTTP $($respData.status)"
    Check 'TTS response has X-TTS-Id header' ([bool]$respData.id) "id=$($respData.id)"
    Check 'file came back with content (>1 KB)' ($bytes.Length -gt 1024) "$($bytes.Length) bytes"
} catch {
    Check 'POST /api/tts returned 200' $false $_.Exception.Message
    Check 'TTS response has X-TTS-Id header' $false ''
    Check 'file came back with content (>1 KB)' $false ''
}

# ------------------------------------------------------------------ 4. playable?
if ($respData -and $respData.length -gt 1024) {
    $hex4 = -join ([System.Text.Encoding]::ASCII.GetString($bytes[0..3]))
    Check 'file starts with "RIFF" magic' ($hex4 -eq 'RIFF') "got '$hex4'"

    $expectRate = if ($NoResample) { [int]$respData.nrate } else { $ResampleRate }
    Check 'X-TTS-Out-Rate matches expectation' ([string]$expectRate -eq [string]$respData.orate) "expected $expectRate, got $($respData.orate)"

    $pyPath = Join-Path $env:TEMP 'tts_verify_wav.py'
    @'
import json, struct, sys, wave

path = sys.argv[1]
out = {"ok": False, "error": None, "info": None}
try:
    b = open(path, "rb").read()
    if len(b) < 44:
        out["error"] = "too small for a WAV"
    elif b[0:4] != b"RIFF" or b[8:12] != b"WAVE":
        out["error"] = "not a RIFF/WAVE file"
    else:
        off, fmt, dsz = 12, None, None
        while off + 8 <= len(b):
            cid = b[off:off+4]
            (sz,) = struct.unpack_from("<I", b, off + 4)
            if cid == b"fmt ":
                fmt = struct.unpack_from("<HHIIHH", b, off + 8)
            if cid == b"data":
                dsz = sz
            off += 8 + sz + (sz & 1)
        if fmt is None:
            out["error"] = "missing fmt chunk"
        elif dsz is None:
            out["error"] = "missing data chunk"
        else:
            tag, ch, rate, avg, align, bits = fmt
            if tag != 1:
                out["error"] = "not PCM (format tag %d)" % tag
            elif align != ch * (bits // 8) or bits not in (8, 16, 24, 32):
                out["error"] = "inconsistent header: align=%d bits=%d ch=%d" % (align, bits, ch)
            elif avg != rate * ch * (bits // 8):
                out["error"] = "avg bytes/sec %d != rate*ch*bps %d" % (avg, rate * ch * (bits // 8))
            else:
                w = wave.open(path, "rb")
                params = w.getparams()
                n = w.getnframes()
                if n <= 0:
                    out["error"] = "zero audio frames"
                else:
                    data = w.readframes(n)
                    vals = struct.unpack("<%dh" % n, data) if w.getsampwidth() == 2 else []
                    if vals:
                        peak = max(abs(v) for v in vals)
                        rms = (sum(v * v for v in vals) / len(vals)) ** 0.5
                        zc = sum(1 for i in range(1, len(vals)) if (vals[i-1] < 0) != (vals[i] < 0))
                        zcr = zc / float(n) * params.framerate  # crossings per second
                        peak_rms = peak / rms if rms else 0
                    else:
                        peak = rms = zcr = peak_rms = 0
                    out.update({
                        "ok": True,
                        "info": {
                            "params": str(params),
                            "rate_ok": params.framerate == rate,
                            "duration_s": round(n / float(rate), 2),
                            "peak": peak,
                            "peak_rms": round(peak_rms, 1),
                            "zcr": round(zcr, 0),
                        },
                    })
                w.close()
except Exception as e:
    out["error"] = "%s: %s" % (type(e).__name__, e)
print(json.dumps(out))
'@ | Set-Content -LiteralPath $pyPath -Encoding UTF8
    $pyOutText = (& python $pyPath $wavPath 2>&1) -join ''
    if ($LASTEXITCODE -ne 0 -or -not $pyOutText) {
        Check 'WAV decodes as a playable file' $false "python validator failed (exit $LASTEXITCODE)"
    } else {
        $obj = $null
        try { $obj = $pyOutText | ConvertFrom-Json } catch { }
        if (-not $obj -or -not $obj.psObject.Properties['ok']) {
            Check 'WAV decodes as a playable file' $false "python returned: $pyOutText"
        } elseif (-not $obj.ok) {
            Check 'WAV decodes as a playable file' $false $obj.error
        } else {
            $i = $obj.info
            $rateMatch = ($i.rate_ok -and $i.params -match "framerate=$expectRate")
            Check 'WAV decodes as a playable file' $true "params=$($i.params); duration=$($i.duration_s)s"
            Check 'WAV sample rate is the expected one' $rateMatch "expected $expectRate Hz"
            Check 'WAV contains audible (non-silent) audio' ($i.peak -gt 200) "peak amplitude=$($i.peak)"
            # static/byte-shifted audio still decodes fine (peak stays high), so also
            # prove it sounds like speech: real speech keeps rms well below the peak
            # and a low zero-crossing rate; static measures ~2.1 and >4000 zc/s.
            $speechLike = ($i.peak_rms -ge 3.0 -and $i.zcr -le 4000)
            Check 'WAV content is speech, not static' $speechLike "peak/rms=$($i.peak_rms); zero-crossings/s=$($i.zcr)"
        }
        Log ("  saved checked file to {0}" -f $wavPath)
    }
    Remove-Item -LiteralPath $pyPath -Force -ErrorAction SilentlyContinue
} else {
    Check 'WAV decodes as a playable file' $false 'no file to validate'
}

# ------------------------------------------------------------------ summary
Log '----------------------------------------------'
if ($script:failures -eq 0) {
    Log 'RESULT: ALL CHECKS PASSED  (button flow works end to end)'
    Log 'The Synthesize & play button delivers a file that is non-empty and playable.'
    exit 0
} else {
    Log ("RESULT: {0} CHECK(S) FAILED" -f $script:failures)
    Log 'Browser-side errors from real browser sessions land in %LOCALAPPDATA%\TtsPersonaLab\browser-errors.log'
    exit 1
}

