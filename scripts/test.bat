@echo off
rem Compila e corre todos os testes.
setlocal
call "%~dp0build.bat" || exit /b 1
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."
ctest --preset dev %*
exit /b %ERRORLEVEL%
