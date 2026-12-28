@echo off
rem Faz o instalador do Smart CG Pro: dist\SmartCGPro-<versao>-setup.exe
rem Precisa do Inno Setup 6. Se o ISCC.exe estiver noutro sitio, define SMARTCG_ISCC antes de chamar.
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."

set "BUILD=build-release"
set "STAGE=%CD%\%BUILD%\pacote"

if not defined SMARTCG_ISCC if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "SMARTCG_ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not defined SMARTCG_ISCC if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "SMARTCG_ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined SMARTCG_ISCC (
  echo Nao encontro o Inno Setup 6 ^(ISCC.exe^). Instala-o ou define SMARTCG_ISCC.
  exit /b 1
)

rem O runtime de C++ que vai ao lado dos programas.
set "CRT="
if defined VCToolsRedistDir if exist "%VCToolsRedistDir%x64\Microsoft.VC143.CRT\vcruntime140.dll" set "CRT=%VCToolsRedistDir%x64\Microsoft.VC143.CRT"
if not defined CRT for /d %%D in ("%VCINSTALLDIR%Redist\MSVC\14.*") do if exist "%%D\x64\Microsoft.VC143.CRT\vcruntime140.dll" set "CRT=%%D\x64\Microsoft.VC143.CRT"
rem MSVC portatil (sem a pasta Redist): os DLLs do runtime estao ao lado do compilador; os de depuracao (...d.dll) nao vao.
if not defined CRT if defined VCToolsInstallDir if exist "%VCToolsInstallDir%bin\Hostx64\x64\vcruntime140.dll" (
  set "CRT=%BUILD%\runtime"
  if exist "%BUILD%\runtime" rmdir /s /q "%BUILD%\runtime"
  mkdir "%BUILD%\runtime" || exit /b 1
  for %%F in (vcruntime140 vcruntime140_1 msvcp140 msvcp140_1 msvcp140_2 msvcp140_atomic_wait msvcp140_codecvt_ids concrt140) do if exist "%VCToolsInstallDir%bin\Hostx64\x64\%%F.dll" copy /y "%VCToolsInstallDir%bin\Hostx64\x64\%%F.dll" "%BUILD%\runtime\" >nul
  set "CRT=%CD%\%BUILD%\runtime"
)
if not defined CRT (
  echo Nao encontro o runtime redistribuivel do Visual C++ ^(VC\Redist\MSVC^).
  exit /b 1
)

echo == Compilar em Release
rem Uma configuracao antiga pode apontar para ferramentas que ja nao existem: volta-se a configurar.
if exist "%BUILD%\CMakeCache.txt" del /q "%BUILD%\CMakeCache.txt"
cmake -S . -B %BUILD% -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=%SMARTCG_QT_DIR%" || exit /b 1
cmake --build %BUILD% --target smartcg smartcg-engine smartcg-guard || exit /b 1

echo == Juntar os ficheiros
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%" || exit /b 1
copy /y "%BUILD%\studio\smartcg.exe" "%STAGE%\" >nul || exit /b 1
copy /y "%BUILD%\engine\smartcg-engine.exe" "%STAGE%\" >nul || exit /b 1
copy /y "%BUILD%\guard\smartcg-guard.exe" "%STAGE%\" >nul || exit /b 1
windeployqt --release --no-translations --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw --no-compiler-runtime "%STAGE%\smartcg.exe" "%STAGE%\smartcg-engine.exe" >nul || exit /b 1
copy /y "%CRT%\*.dll" "%STAGE%\" >nul || exit /b 1
xcopy /e /i /q /y exemplos "%STAGE%\exemplos" >nul || exit /b 1
xcopy /e /i /q /y biblioteca "%STAGE%\biblioteca" >nul || exit /b 1
xcopy /e /i /q /y installer\licencas "%STAGE%\licencas" >nul || exit /b 1
mkdir "%STAGE%\ferramentas\illustrator" || exit /b 1
copy /y "ferramentas\illustrator\Exportar para Smart CG Pro.jsx" "%STAGE%\ferramentas\illustrator\" >nul || exit /b 1
copy /y LICENSE "%STAGE%\LICENSE.txt" >nul || exit /b 1
copy /y installer\LICENCAS-TERCEIROS.txt "%STAGE%\" >nul || exit /b 1

rem O ffmpeg (so para importar videos para HAP): uma versao LGPL, nunca GPL, numa pasta com ffmpeg.exe e a sua licenca.
rem Sem SMARTCG_FFMPEG_DIR o instalador sai sem ele: o HAP e as sequencias de imagens tocam na mesma.
if defined SMARTCG_FFMPEG_DIR (
  if not exist "%SMARTCG_FFMPEG_DIR%\ffmpeg.exe" (
    echo Nao encontro ffmpeg.exe em "%SMARTCG_FFMPEG_DIR%".
    exit /b 1
  )
  copy /y "%SMARTCG_FFMPEG_DIR%\ffmpeg.exe" "%STAGE%\" >nul || exit /b 1
  if exist "%SMARTCG_FFMPEG_DIR%\LICENSE*" copy /y "%SMARTCG_FFMPEG_DIR%\LICENSE*" "%STAGE%\licencas\" >nul
  echo ffmpeg incluido a partir de "%SMARTCG_FFMPEG_DIR%".
) else (
  echo AVISO: sem SMARTCG_FFMPEG_DIR o instalador nao traz o ffmpeg: so se importam HAP e sequencias de imagens.
)

rem A versao e a que o motor diz, ja a correr a partir da pasta do pacote (prova que nao lhe falta nenhuma DLL).
set "VERSION="
for /f "usebackq delims=" %%V in (`"%STAGE%\smartcg-engine.exe" --version`) do set "VERSION=%%V"
if not defined VERSION (
  echo O motor empacotado nao arrancou.
  exit /b 1
)

echo == Fazer o instalador da versao %VERSION%
if not exist dist mkdir dist
"%SMARTCG_ISCC%" /Qp "/DAppVersion=%VERSION%" "/DStageDir=%STAGE%" "/DOutputDir=%CD%\dist" installer\smartcg.iss || exit /b 1
echo Feito: dist\SmartCGPro-%VERSION%-setup.exe
exit /b 0
