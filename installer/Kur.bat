@echo off
rem Kolay pluginlerini (Karakter, Tune, Vibe, Mix) Windows'un VST3 klasorune kurar.
rem Bu dosyaya SAG TIKLA - "Yonetici olarak calistir" de.

net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo Bu dosyaya sag tikla ve "Yonetici olarak calistir" sec.
    echo.
    pause
    exit /b 1
)

set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"

if not exist "%~dp0KolayTune.vst3" (
    echo KolayTune.vst3 bulunamadi. Zip dosyasini once klasore cikardigindan emin ol.
    pause
    exit /b 1
)

xcopy /E /I /Y "%~dp0KolayTune.vst3" "%DEST%\KolayTune.vst3" >nul
xcopy /E /I /Y "%~dp0KolayVibe.vst3" "%DEST%\KolayVibe.vst3" >nul
if exist "%~dp0KolayMix.vst3" xcopy /E /I /Y "%~dp0KolayMix.vst3" "%DEST%\KolayMix.vst3" >nul
if exist "%~dp0KolayKarakter.vst3" xcopy /E /I /Y "%~dp0KolayKarakter.vst3" "%DEST%\KolayKarakter.vst3" >nul

echo.
echo Kurulum bitti. Kurulan yer: %DEST%
echo Simdi FL Studio'yu ac: Options ^> Manage plugins ^> Find installed plugins
echo.
pause
