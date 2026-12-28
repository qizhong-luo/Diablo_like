@echo off
setlocal
set "UE=D:\unreal5 engine\UE_5.9\Engine"
if not exist "%UE%\Binaries\Win64\UnrealEditor.exe" (
    echo Set UE to the Unreal Engine 5.9 Engine folder in this script.
    pause
    exit /b 1
)
if not exist "%~dp0Diablo\Binaries\Win64\UnrealEditor-Diablo.dll" (
    call "%UE%\Build\BatchFiles\Build.bat" DiabloEditor Win64 Development "-Project=%~dp0Diablo\Diablo.uproject" -WaitMutex
    if errorlevel 1 (
        pause
        exit /b 1
    )
)
start "" "%UE%\Binaries\Win64\UnrealEditor.exe" "%~dp0Diablo\Diablo.uproject" /Engine/Maps/Entry?game=/Script/Diablo.M1Arena -game -windowed -ResX=1440 -ResY=810 -nosplash -NoLiveCoding -ModelContextProtocolPort=18072 -log=M1Play.log
