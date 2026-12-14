@echo off
rem Narrator Suite - podepsani AAX pluginu nastroji PACE (Windows)
rem Pred spustenim: zapoj USB klic iLok, vypln podepisovani.txt
setlocal
cd /d "%~dp0"

for /f "usebackq eol=# tokens=1,* delims==" %%a in ("podepisovani.txt") do set "%%a=%%b"
if "%PACE_ACCOUNT%"=="" goto :missing
if "%PACE_WCGUID%"=="" goto :missing
if "%SIGNID_WIN%"=="" goto :missing

set "WRAPTOOL="
for %%p in ("%ProgramFiles(x86)%\PACEAntiPiracy\Eden\Fusion\Versions\5\wraptool.exe" "%ProgramFiles%\PACEAntiPiracy\Eden\Fusion\Versions\5\wraptool.exe") do if exist %%p set "WRAPTOOL=%%~p"
if "%WRAPTOOL%"=="" for /f "delims=" %%w in ('where wraptool 2^>nul') do set "WRAPTOOL=%%w"
if "%WRAPTOOL%"=="" (
    echo Nenasel jsem program wraptool. Nainstaluj nastroje PACE Eden ^(Fusion^), ktere ti posle PACE.
    pause & exit /b 1
)

if not exist "Narrator Suite.aaxplugin" (
    echo Ve slozce chybi "Narrator Suite.aaxplugin".
    pause & exit /b 1
)
if exist "Podepsano\Narrator Suite.aaxplugin" rmdir /s /q "Podepsano\Narrator Suite.aaxplugin"
if not exist "Podepsano" mkdir "Podepsano"

for /f "usebackq delims=" %%p in (`powershell -NoProfile -Command "$s = Read-Host 'Heslo k uctu iLok' -AsSecureString; [Runtime.InteropServices.Marshal]::PtrToStringAuto([Runtime.InteropServices.Marshal]::SecureStringToBSTR($s))"`) do set "ILOKPW=%%p"

echo Podepisuji Narrator Suite (ucet %PACE_ACCOUNT%)...
"%WRAPTOOL%" sign --verbose --account "%PACE_ACCOUNT%" --password "%ILOKPW%" --wcguid "%PACE_WCGUID%" --signid "%SIGNID_WIN%" --in "%CD%\Narrator Suite.aaxplugin" --out "%CD%\Podepsano\Narrator Suite.aaxplugin"
set "STATUS=%errorlevel%"
set "ILOKPW="
if not "%STATUS%"=="0" (
    echo.
    echo Podepisovani se nepovedlo ^(kod %STATUS%^). Zkopiruj vypis vyse a posli ho Claudovi.
    pause & exit /b 1
)

echo.
echo Kontrola podpisu:
"%WRAPTOOL%" verify --verbose --in "%CD%\Podepsano\Narrator Suite.aaxplugin"
echo.
echo Hotovo. Podepsany plugin je ve slozce "Podepsano".
echo Na kazdem pocitaci ho nainstalujes skriptem "Instalovat AAX (Windows).bat".
pause
exit /b 0

:missing
echo V souboru podepisovani.txt chybi PACE_ACCOUNT, PACE_WCGUID nebo SIGNID_WIN.
pause
exit /b 1
