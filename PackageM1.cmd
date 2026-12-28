@echo off
setlocal
set "UE=D:\unreal5 engine\UE_5.9\Engine"
set "PROJECT=%~dp0Diablo\Diablo.uproject"
call "%UE%\Build\BatchFiles\Build.bat" DiabloEditor Win64 Development "-Project=%PROJECT%" -WaitMutex
if errorlevel 1 exit /b 1
call "%UE%\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=%PROJECT%" -noP4 -platform=Win64 -clientconfig=Development -build -cook -map=/Engine/Maps/Entry -stage -pak -iostore -package -unattended -utf8output
if errorlevel 1 exit /b 1
echo Use PlayM1Standalone.cmd to enter M1.
