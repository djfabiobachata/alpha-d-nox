@echo off
REM Alpha D-NOX - installer for Windows (VST3 + stand-alone app). Right click > "Run as administrator".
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
set "APPDIR=%ProgramFiles%\Alpha D-NOX"
if not exist "%APPDIR%" mkdir "%APPDIR%"
copy /Y "%~dp0Alpha D-NOX.exe" "%APPDIR%\Alpha D-NOX.exe" >nul
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('CommonDesktopDirectory')+'\Alpha D-NOX.lnk'); $s.TargetPath=$env:ProgramFiles+'\Alpha D-NOX\Alpha D-NOX.exe'; $s.Save()" >nul 2>&1
echo.
echo Alpha D-NOX VST3 installato in: %DEST%
echo App stand-alone installata in: %APPDIR% (collegamento sul desktop)
echo Apri FL Studio - Options - Manage plugins - Find more plugins.
pause
