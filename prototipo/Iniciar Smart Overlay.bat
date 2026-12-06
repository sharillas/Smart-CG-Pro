@echo off
rem Arranca o Smart Overlay em modo de desenvolvimento.
cd /d "%~dp0"
if not exist node_modules (
  echo A instalar dependencias, so na primeira vez...
  call npm install || goto :erro
)
call npm start
goto :eof
:erro
echo.
echo A instalacao falhou. Ver as mensagens acima.
pause
