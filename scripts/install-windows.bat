@echo off
REM Alpha D-NOX - installer for Windows (VST3). Right click > "Run as administrator".
set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\Alpha D-NOX.vst3" rmdir /s /q "%DEST%\Alpha D-NOX.vst3"
xcopy "%~dp0Alpha D-NOX.vst3" "%DEST%\Alpha D-NOX.vst3\" /E /I /Y >nul
if errorlevel 1 (
  echo.
  echo ERRORE: copia non riuscita. Esegui questo file come amministratore.
  pause
  exit /b 1
)
echo.
echo Alpha D-NOX installato in: %DEST%
echo Apri FL Studio - Options - Manage plugins - Find more plugins.
pause
