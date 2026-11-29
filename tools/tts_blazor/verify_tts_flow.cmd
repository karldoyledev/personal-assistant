@echo off
rem Verify the TTS Persona Lab "Synthesize & play" button end to end:
rem   page served, /api/status OK, POST /api/tts returns a file that is
rem   non-empty, structurally valid and decodable as playable WAV audio.
rem Results: console + %%LOCALAPPDATA%%\TtsPersonaLab\verify.log
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0verify_tts_flow.ps1" %*
if errorlevel 1 (
    echo.
    echo  TTS flow check FAILED - see messages above and verify.log.
    pause
    exit /b 1
)
echo.
echo  TTS flow check PASSED - the button returns a playable file.
pause
