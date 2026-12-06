@echo off
title Face Sprite Studio
echo ============================================================
echo   Face Sprite Studio  -  http://localhost:5180
echo.
echo   Clearing any previous Studio server on port 5180...
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0stop_sprite_lab.ps1"
echo.
echo   Publishing the app (first/second runs take ~10-20 s)...
echo   Keep this window OPEN while you use the page.
echo ============================================================
echo.
cd /d "%~dp0FaceSpriteLab"
dotnet publish -c Release -o "%~dp0publish" -v q --nologo
if errorlevel 1 (
    echo.
    echo  Publish failed - see messages above.
    pause
    exit /b 1
)
cd /d "%~dp0publish"
dotnet FaceSpriteLab.dll --urls http://localhost:5180
