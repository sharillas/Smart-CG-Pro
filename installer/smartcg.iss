; Instalador do Smart CG Pro (Inno Setup 6). Corre-se por scripts\package.bat, que prepara a pasta com os
; programas e passa a versão:  ISCC /DAppVersion=0.1.0 /DStageDir=<pasta> /DOutputDir=<pasta> smartcg.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef StageDir
  #define StageDir "..\build-release\pacote"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={{6E0D5B0C-7B5E-4C6B-9B0A-5C1F3A7D2E41}
AppName=Smart CG Pro
AppVersion={#AppVersion}
AppVerName=Smart CG Pro {#AppVersion}
AppPublisher=sharillas
DefaultDirName={autopf}\Smart CG Pro
DefaultGroupName=Smart CG Pro
DisableProgramGroupPage=yes
; Instala só para o utilizador atual, sem pedir administrador; quem quiser instala para todos.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19045
OutputDir={#OutputDir}
OutputBaseFilename=SmartCGPro-{#AppVersion}-setup
SetupIconFile=..\studio\resources\icon.ico
UninstallDisplayIcon={app}\smartcg.exe
UninstallDisplayName=Smart CG Pro
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\Portuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar um atalho no ambiente de trabalho"; Flags: unchecked

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Smart CG Pro"; Filename: "{app}\smartcg.exe"
Name: "{autodesktop}\Smart CG Pro"; Filename: "{app}\smartcg.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\smartcg.exe"; Description: "Abrir o Smart CG Pro"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Não se consegue apagar um programa a correr: fecha o Studio, a guarda e o motor antes de desinstalar.
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM smartcg.exe /IM smartcg-guard.exe /IM smartcg-engine.exe"; Flags: runhidden; RunOnceId: "FecharSmartCGPro"
