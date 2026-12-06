@echo off
rem Compila tudo para a pasta build\.
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."
cmake --preset dev || exit /b 1
cmake --build --preset dev || exit /b 1
exit /b 0
