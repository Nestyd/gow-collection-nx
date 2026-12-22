@echo off
rem Doble clic, o arrastra encima el zip (o la carpeta) de tu copia del juego.
setlocal
if "%~1"=="" (
  powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0android-base\instalador.ps1"
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0android-base\instalador.ps1" -Juego "%~1"
)
