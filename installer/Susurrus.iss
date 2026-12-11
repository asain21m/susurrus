; Susurrus installer (Inno Setup 6.3+). Built by installer\build-installer.ps1, which passes
; AppVersion and SourceDir; the defaults below let the script also compile on its own.
; Installs VST3 (Common Files\VST3), CLAP (Common Files\CLAP) and the standalone app (Program Files\Susurrus).
; User data (Documents\VibeFX, %APPDATA%\VibeFX) is never part of the install.

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\build-dist\VibeFX_artefacts\Release"
#endif
#ifndef OutputName
  #define OutputName "Susurrus-Setup-" + AppVersion
#endif

[Setup]
; never change AppId: it is how updates find the installed copy
AppId={{14714F9F-035D-4999-8D03-6FB61A5E06E2}
AppName=Susurrus
AppVersion={#AppVersion}
AppVerName=Susurrus {#AppVersion}
AppPublisher=Susurrus
VersionInfoVersion={#AppVersion}
VersionInfoProductName=Susurrus
VersionInfoDescription=Susurrus Setup
DefaultDirName={autopf}\Susurrus
DisableDirPage=yes
DefaultGroupName=Susurrus
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern
SetupIconFile=Susurrus.ico
UninstallDisplayIcon={app}\Susurrus.ico
UninstallDisplayName=Susurrus
OutputDir=..\dist
OutputBaseFilename={#OutputName}
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
SetupLogging=yes

[Languages]
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
ru.TypeFull=Полная установка
ru.TypeCustom=Выборочная установка
ru.CompVst3=Плагин VST3 (для DAW)
ru.CompStandalone=Отдельное приложение (без DAW)
ru.CompClap=Плагин CLAP (Reaper, Bitwig, FL Studio, Studio One)
ru.NoAvx2=Не удалось подтвердить, что процессор поддерживает AVX2. Без AVX2 Susurrus не запустится.%n%nВсё равно продолжить установку?
ru.DeleteSettings=Удалить также настройки и кэш Susurrus (AppData\Roaming\VibeFX)?%n%nБиблиотека моделей и пресеты в Документы\VibeFX останутся в любом случае.
ru.LaunchApp=Запустить Susurrus
ru.ReadReadme=Открыть README
en.TypeFull=Full installation
en.TypeCustom=Custom installation
en.CompVst3=VST3 plugin (for a DAW)
en.CompStandalone=Standalone app (no DAW needed)
en.CompClap=CLAP plugin (Reaper, Bitwig, FL Studio, Studio One)
en.NoAvx2=Setup could not confirm that this CPU supports AVX2. Susurrus will not run without it.%n%nContinue anyway?
en.DeleteSettings=Also delete Susurrus settings and cache (AppData\Roaming\VibeFX)?%n%nYour model library and presets in Documents\VibeFX are kept either way.
en.LaunchApp=Launch Susurrus
en.ReadReadme=Open README

[Types]
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "vst3"; Description: "{cm:CompVst3}"; Types: full custom
#if FileExists(SourceDir + "\CLAP\Susurrus.clap")
Name: "clap"; Description: "{cm:CompClap}"; Types: full
#endif
Name: "standalone"; Description: "{cm:CompStandalone}"; Types: full

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Components: standalone; Flags: unchecked

[InstallDelete]
; builds from before the rename shipped the same plugin (same plugin ID) as VibeFX.vst3:
; left in place, a DAW would list it twice
Type: filesandordirs; Name: "{commoncf64}\VST3\VibeFX.vst3"

[Files]
Source: "{#SourceDir}\VST3\Susurrus.vst3\*"; DestDir: "{commoncf64}\VST3\Susurrus.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
#if FileExists(SourceDir + "\CLAP\Susurrus.clap")
Source: "{#SourceDir}\CLAP\Susurrus.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
#endif
Source: "{#SourceDir}\Standalone\Susurrus.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "Susurrus.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Susurrus"; Filename: "{app}\Susurrus.exe"; IconFilename: "{app}\Susurrus.ico"; Components: standalone
Name: "{autodesktop}\Susurrus"; Filename: "{app}\Susurrus.exe"; IconFilename: "{app}\Susurrus.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\Susurrus.exe"; Description: "{cm:LaunchApp}"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked
Filename: "{app}\README.txt"; Description: "{cm:ReadReadme}"; Flags: shellexec nowait postinstall skipifsilent unchecked

[Code]
const
  PF_AVX2_INSTRUCTIONS_AVAILABLE = 40;

function IsProcessorFeaturePresent(Feature: Cardinal): BOOL;
  external 'IsProcessorFeaturePresent@kernel32.dll stdcall';

function InitializeSetup(): Boolean;
begin
  Result := True;
  // older Windows 10 builds do not know this flag and answer "no": warn, do not block
  if not IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE) then
    Result := SuppressibleMsgBox(CustomMessage('NoAvx2'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDYES) = IDYES;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Settings: String;
begin
  if CurUninstallStep <> usPostUninstall then
    Exit;
  Settings := ExpandConstant('{userappdata}\VibeFX');
  if (not UninstallSilent) and DirExists(Settings) then
    if MsgBox(CustomMessage('DeleteSettings'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      DelTree(Settings, True, True, True);
end;
