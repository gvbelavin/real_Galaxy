@echo off
setlocal
cd /d "%~dp0.."
if not exist "%~dp0build\RealGalaxyClarity.exe" (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1"
    if errorlevel 1 (
        echo Build failed. See the messages above.
        pause
        exit /b 1
    )
)
start "" "%~dp0build\RealGalaxyClarity.exe"
endlocal
