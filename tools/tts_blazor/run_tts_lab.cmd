@echo off
title TTS Persona Lab
echo ============================================================
echo   TTS Persona Lab  -  http://localhost:5178
echo.
echo   Clearing any previous TTS Lab servers on port 5178...
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0stop_tts_lab.ps1"
echo.
echo   Publishing the app (first/second runs take ~10-20 s)...
echo   Keep this window OPEN while you use the page.
echo ============================================================
echo.
cd /d "%~dp0TtsPersonaLab"
dotnet publish -c Release -o "%~dp0publish" -v q --nologo
if errorlevel 1 (
    echo.
    echo  Publish failed - see messages above.
    pause
    exit /b 1
)
cd /d "%~dp0publish"
dotnet TtsPersonaLab.dll --urls http://localhost:5178
