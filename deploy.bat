@echo off
rem ---------------------------------------------------------------------------
rem  Install the built Wave Ember into the system-wide VST3 folder that
rem  Cubase, FL Studio and most other hosts scan:
rem
rem    C:\Program Files\Common Files\VST3
rem
rem  That location requires Administrator, so this script re-launches itself
rem  elevated.
rem
rem    deploy.bat              install Release
rem    deploy.bat Debug        install Debug
rem    deploy.bat Release force  legacy alias; force is now the default
rem
rem  Always attempt installation even if a DAW is running. Windows can still
rem  refuse to replace a loaded module; the script reports that failure.
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

set "CONFIG=Release"
if /i "%~1"=="Debug" set "CONFIG=Debug"
if not "%~1"=="" if /i not "%~1"=="Debug" if /i not "%~1"=="Release" (
    echo Usage: deploy.bat [Release^|Debug] [force]
    pause
    exit /b 1
)
set "DEPLOY_SCRIPT=%~f0"

powershell -NoProfile -Command "if (([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { exit 0 } else { exit 1 }"
if errorlevel 1 (
    echo Requesting administrator rights...
    powershell -NoProfile -Command "try { $q = [char]34; $cmd = '/d /c ' + $q + $q + $env:DEPLOY_SCRIPT + $q + ' ' + $env:CONFIG + $q; $p = Start-Process -FilePath $env:ComSpec -Verb RunAs -ArgumentList $cmd -Wait -PassThru -ErrorAction Stop; exit $p.ExitCode } catch { Write-Host ('Unable to start administrator process: ' + $_.Exception.Message); exit 1 }"
    if errorlevel 1 (
        echo Administrator launch or deployment failed. Please try again.
        pause
        exit /b 1
    )
    exit /b 0
)

rem The copy itself lives in deploy.ps1 so that hashes are verified and a failed
rem swap restores the previous bundle when possible.

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0deploy.ps1" -Configuration "%CONFIG%"
set "RC=%ERRORLEVEL%"

echo.
if not "%RC%"=="0" (
    echo Deployment failed with code %RC%.
) else (
    echo Rescan plugins in your DAW. If it was running, reload the plugin.
)
pause
exit /b %RC%




