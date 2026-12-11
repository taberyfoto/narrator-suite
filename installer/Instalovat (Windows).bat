@echo off
rem Narrator Suite - instalace pro Windows (zkopiruje plugin do slozky VST3)

net session >nul 2>&1
if %errorLevel% neq 0 (
    echo Je potreba spustit jako spravce, ptam se Windows o povoleni...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\Narrator Suite.vst3" rmdir /s /q "%DEST%\Narrator Suite.vst3"

xcopy /e /i /y /q "%~dp0Narrator Suite.vst3" "%DEST%\Narrator Suite.vst3" >nul
if %errorLevel% neq 0 (
    echo.
    echo Kopirovani se nepovedlo. Zkopiruj slozku "Narrator Suite.vst3" rucne do:
    echo %DEST%
    pause
    exit /b 1
)

echo.
echo Hotovo. Plugin je nainstalovany v:
echo %DEST%\Narrator Suite.vst3
echo.
echo Ted otevri Pro Tools, vloz na stopu Blue Cat's PatchWork a v nem vyber Narrator Suite.
echo.
pause
