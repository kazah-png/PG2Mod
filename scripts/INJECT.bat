@echo off
chcp 65001 >nul
cd /d "%~dp0"
if "%~1"=="" ( echo Uso: INJECT.bat TU_MODULO.dll & pause & exit /b )
echo Inyectando %~1 (LoadLibrary) en Pixel Gun 2...
"%~dp0PG2Mod.exe" "C:\Program Files (x86)\Steam\steamapps\common\Pixel Gun 2\Pixel Gun 2.exe" %~1 < nul
echo.
echo Hecho.
pause
