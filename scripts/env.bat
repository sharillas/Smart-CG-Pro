@echo off
rem Ambiente de compilacao do Smart CG Pro.
rem Se as ferramentas estiverem noutro sitio, define SMARTCG_QT_DIR e SMARTCG_VCVARS antes de chamar.
if not defined SMARTCG_QT_DIR set "SMARTCG_QT_DIR=H:\DevTools\Qt\6.8.3\msvc2022_64"
if not defined SMARTCG_VCVARS set "SMARTCG_VCVARS=H:\DevTools\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat"
rem O SDK DeckLink e opcional: sem ele compila-se tudo, sem saidas SDI.
if not defined SMARTCG_DECKLINK_SDK if exist "H:\DevTools\BlackmagicSDK\Blackmagic DeckLink SDK 16.6\Win\include\DeckLinkAPI.idl" set "SMARTCG_DECKLINK_SDK=H:\DevTools\BlackmagicSDK\Blackmagic DeckLink SDK 16.6\Win\include"
rem Sem o Visual Studio Build Tools no sitio de origem, serve o MSVC portatil de H:\Tools\msvc.
if not exist "%SMARTCG_VCVARS%" if exist "H:\Tools\msvc\setup_x64.bat" (
  set "SMARTCG_VCVARS=H:\Tools\msvc\setup_x64.bat"
  if not defined CXXFLAGS set "CXXFLAGS=/DWIN32 /D_WINDOWS /GR /EHsc"
)
if not exist "%SMARTCG_VCVARS%" (
  echo Nao encontro o Visual Studio Build Tools em "%SMARTCG_VCVARS%".
  exit /b 1
)
if not exist "%SMARTCG_QT_DIR%\bin\Qt6Core.dll" (
  echo Nao encontro o Qt em "%SMARTCG_QT_DIR%".
  exit /b 1
)
if not defined VSCMD_VER call "%SMARTCG_VCVARS%" >nul
set "PATH=%SMARTCG_QT_DIR%\bin;%PATH%"
exit /b 0
