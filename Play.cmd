@echo off
setlocal
cd /d "%~dp0"
set "GAME=%~dp0local\999-Standalone.3dsx"
if not exist "%GAME%" set "GAME=%~dp0local\999-A01.3dsx"
if not exist "%GAME%" (
  echo No local build found. See README.md and run Build.ps1 first.
  pause
  exit /b 1
)
for /D %%D in ("%~dp0local\azahar-*") do (
  if exist "%%~fD\azahar.exe" (
    start "" "%%~fD\azahar.exe" "%GAME%"
    exit /b 0
  )
)
echo Portable Azahar missing. See README.md for the directory layout.
pause
exit /b 1
