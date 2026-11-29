# tools/test_native_san.ps1 - run the FULL host test suite under ASan + UBSan.
#
# ROADMAP-hardening item B2 / FOUNDATION dev rule 1.6. The sanitized test
# binaries are built with clang-MinGW (llvm-mingw) whose runtime DLLs
# (libc++.dll, libclang_rt.asan_dynamic-x86_64.dll, libwinpthread-1.dll, ...)
# live in that toolchain's bin directory. They must be on PATH when the tests
# run, so this wrapper prepends the bin dir and then invokes:
#
#     pio test -e native_san
#
# Both sanitizers are fatal (-fno-sanitize-recover=undefined; ASan aborts by
# design) - any ASan/UBSan finding makes the run fail with the exact source
# location. A clean run prints the normal Unity per-suite PASSED summary.
$ErrorActionPreference = "Stop"

$llvmBin = "C:\Users\karle\.san-toolchain\llvm-mingw-20261117-ucrt-x86_64\bin"
if (!(Test-Path -LiteralPath (Join-Path $llvmBin "x86_64-w64-mingw32-clang++.exe"))) {
    Write-Host "ERROR: llvm-mingw (ASan/UBSan) toolchain not found at: $llvmBin" -ForegroundColor Red
    Write-Host "       Install it per docs/ROADMAP-hardening.md item B2, then fix the" `
              "path here AND in tools/san_env.py." -ForegroundColor Yellow
    exit 1
}

# Locate pio: prefer one already on PATH, else the known penv location.
$pio = Get-Command pio -ErrorAction SilentlyContinue | Select-Object -First 1
if (!$pio) {
    $pioPath = "C:\Users\karle\.platformio\penv\Scripts\pio.exe"
    if (Test-Path -LiteralPath $pioPath) { $pio = @{ Source = $pioPath } }
}
if (!$pio) {
    Write-Host "ERROR: could not find pio (PlatformIO)." -ForegroundColor Red
    exit 1
}

# Keep the sanitizer runtimes + WinLibs host g++ both on PATH: WinLibs first
# (the plain `native` env and its libdeps are still built with it if touched),
# llvm-mingw next so its DLLs load for the sanitized test binaries.
$winlibsBin = "C:\Users\karle\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin"
if (Test-Path -LiteralPath (Join-Path $winlibsBin "g++.exe")) {
    $env:PATH = $winlibsBin + ";" + $env:PATH
}
$env:PATH = $llvmBin + ";" + $env:PATH

Write-Host "== pio test -e native_san   (ASan + UBSan, fatal on first violation) ==" -ForegroundColor Cyan
& $pio.Source test -e native_san
exit $LASTEXITCODE