@echo off
rem Stop the TTS Persona Lab (http://localhost:5178)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0stop_tts_lab.ps1"
pause
