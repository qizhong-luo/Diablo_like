@echo off
setlocal
set "GAME=%~dp0Diablo\Saved\StagedBuilds\Windows\Diablo.exe"
if not exist "%GAME%" (
    echo Run PackageM1.cmd first.
    pause
    exit /b 1
)
start "" "%GAME%" /Engine/Maps/Entry?game=/Script/Diablo.M1Arena -windowed -ResX=1440 -ResY=810 -nosplash %*
