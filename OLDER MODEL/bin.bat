@echo off
rem TRAIN - Duplo remote, Heemol classic CYD (ESP32-2432S028)
rem Compile and export binaries into build\esp32.esp32.esp32\
rem TRAIN.ino.merged.bin in that folder is the single-file image
rem for a web flasher, flashed at offset 0x0.
set FQBN=esp32:esp32:esp32
cd /d "%~dp0"

rem Find arduino-cli: PATH first, then beside this file or in the repo
rem root, then the copy bundled with Arduino IDE 2.x. No winget needed.
set CLI=
where arduino-cli >nul 2>nul && set CLI=arduino-cli
if not defined CLI if exist "%~dp0arduino-cli.exe" set CLI="%~dp0arduino-cli.exe"
if not defined CLI if exist "%~dp0..\arduino-cli.exe" set CLI="%~dp0..\arduino-cli.exe"
if not defined CLI if exist "C:\apps\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" set CLI="C:\apps\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI if exist "%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" set CLI="%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI if exist "%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" set CLI="%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI if exist "%LOCALAPPDATA%\Programs\arduino-ide\resources\app\lib\backend\resources\arduino-cli.exe" set CLI="%LOCALAPPDATA%\Programs\arduino-ide\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI if exist "%ProgramFiles%\arduino-ide\resources\app\lib\backend\resources\arduino-cli.exe" set CLI="%ProgramFiles%\arduino-ide\resources\app\lib\backend\resources\arduino-cli.exe"
if not defined CLI (
  echo arduino-cli not found on PATH, beside this file, or in Arduino IDE.
  echo Either install Arduino IDE 2.x ^(it bundles arduino-cli^), or download
  echo the Windows ZIP from https://arduino.github.io/arduino-cli/installation/
  echo and put arduino-cli.exe next to this batch file. No winget needed.
  echo Or skip the batch files and use the IDE compile/upload buttons.
  pause
  exit /b 1
)

%CLI% compile --fqbn %FQBN% --export-binaries .
if errorlevel 1 (
  echo Compile failed, no binaries exported.
  pause
  exit /b 1
)
echo.
echo Exported binaries:
dir /b "build\esp32.esp32.esp32\*.bin"
echo.
echo Web flasher file: build\esp32.esp32.esp32\TRAIN.ino.merged.bin
pause
