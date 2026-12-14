@echo off
rem Narrator Suite - instalace AAX pluginu pro Pro Tools (Windows)

net session >nul 2>&1
if %errorLevel% neq 0 (
    echo Je potreba spustit jako spravce, ptam se Windows o povoleni...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)
cd /d "%~dp0"

set "SRC=Podepsano\Narrator Suite.aaxplugin"
if not exist "%SRC%" (
    set "SRC=Narrator Suite.aaxplugin"
    echo Pozor: podepsana verze neexistuje, instaluji NEPODEPSANOU verzi.
    echo Ta funguje jen v Pro Tools Developer, ne v beznem Pro Tools.
    echo.
)

set "DEST=%CommonProgramFiles%\Avid\Audio\Plug-Ins"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\Narrator Suite.aaxplugin" rmdir /s /q "%DEST%\Narrator Suite.aaxplugin"
xcopy /e /i /y /q "%SRC%" "%DEST%\Narrator Suite.aaxplugin" >nul
if %errorLevel% neq 0 (
    echo Kopirovani se nepovedlo. Zkopiruj slozku rucne do: %DEST%
    pause
    exit /b 1
)
echo.
echo Hotovo. Spust Pro Tools - Narrator Suite najdes v insertech v kategorii Dynamics.
pause
