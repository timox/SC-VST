; Build from the payload of the published Direct ZIP.
#define Product "Timox SC FX Direct"
#define Version "1.2.7"
#define Bundle Product + ".vst3"
#ifndef Payload
  #error Pass /DPayload=<extracted Direct ZIP directory>
#endif
#ifdef TestRoot
  #define AppDir TestRoot + "\Application"
  #define Plugins TestRoot + "\VST3"
#else
  #define AppDir "{autopf}\Timox\SC FX Direct"
  #define Plugins "{commoncf64}\VST3"
#endif

[Setup]
AppName={#Product}
AppVersion={#Version}
AppPublisher=Timox
AppPublisherURL=https://github.com/timox/SC-VST
#ifdef TestRoot
AppId=Timox.SC-FX.Direct.InstallerTest
PrivilegesRequired=lowest
CreateUninstallRegKey=no
#else
AppId=Timox.SC-FX.Direct
PrivilegesRequired=admin
#endif
DefaultDirName={#AppDir}
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
UsePreviousAppDir=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=no
RestartApplications=no
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
OutputBaseFilename=Timox-SC-FX-Direct-{#Version}-Setup-x64
UninstallDisplayName={#Product}
SetupLogging=yes

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[Files]
Source: "{#Payload}\probe.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\Timox SC Probe.vst3\*"; DestDir: "{#Plugins}\Timox SC Probe.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion sharedfile
Source: "{#Payload}\analyzer.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\sc-probe.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\Timox SC Analyzer.vst3\*"; DestDir: "{#Plugins}\Timox SC Analyzer.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion sharedfile
Source: "{#Payload}\{#Bundle}\*"; DestDir: "{#Plugins}\{#Bundle}"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#Payload}\Presets\*.scfx"; DestDir: "{app}\Presets"; Flags: ignoreversion
Source: "..\docs\guide-direct.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "{#Payload}\docs\images\*.png"; DestDir: "{app}\docs\images"; Flags: ignoreversion
Source: "install-presets.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Code]
const
  ScInstaller = 'SuperCollider-3.14.1_Release-x64-VS-426edf6.exe';
  ScURL = 'https://github.com/supercollider/supercollider/releases/download/Version-3.14.1/';
  ScSHA256 = 'ebb27352978539ad5d0e8bb6707cee10c3c59abcd9acb0c2b2d6221081396f30';
var
  DependencyPage: TInputOptionWizardPage;
  DownloadPage: TDownloadWizardPage;

function HasSuperCollider: Boolean;
var
  Root: string;
begin
  Root := ExpandConstant('{commonpf64}\SuperCollider-3.14.1');
  Result := FileExists(Root + '\sclang.exe') and DirExists(Root + '\plugins');
end;

procedure InitializeWizard;
begin
  DependencyPage := CreateInputOptionPage(wpWelcome, 'SuperCollider est requis',
    'Direct utilise SuperCollider 3.14.1 x64 pour compiler vos effets.',
    'Installation absente ou incomplète. Gardez le dossier Program Files proposé par SuperCollider.',
    True, False);
  DependencyPage.Add('Télécharger et lancer l’installeur officiel de SuperCollider');
  DependencyPage.Add('Installer Direct seul et ajouter SuperCollider plus tard');
  DependencyPage.SelectedValueIndex := 0;
  DownloadPage := CreateDownloadPage('Téléchargement de SuperCollider', 'Vérification du fichier officiel avant son lancement.', nil);
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = DependencyPage.ID) and HasSuperCollider;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Status: Integer;
begin
  Result := True;
  if (CurPageID <> DependencyPage.ID) or WizardSilent or HasSuperCollider or
     (DependencyPage.SelectedValueIndex <> 0) then Exit;
  Result := False;
  DownloadPage.Clear;
  DownloadPage.Add(ScURL + ScInstaller, ScInstaller, ScSHA256);
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
    except
      if not DownloadPage.AbortedByUser then MsgBox(GetExceptionMessage, mbError, MB_OK);
      Exit;
    end;
  finally
    DownloadPage.Hide;
  end;
  if not Exec(ExpandConstant('{tmp}\') + ScInstaller, '', '', SW_SHOW, ewWaitUntilTerminated, Status) then
    MsgBox('Lancement impossible : ' + SysErrorMessage(Status), mbError, MB_OK)
  else if not HasSuperCollider then
    MsgBox('SuperCollider reste introuvable. Réessayez ou choisissez d’installer Direct seul.', mbInformation, MB_OK)
  else Result := True;
end;

function CreateFileW(Name: string; Access, Share: Cardinal; Security: Integer;
  Disposition, Attributes: Cardinal; Template: Integer): Integer;
  external 'CreateFileW@kernel32.dll stdcall';
function CloseHandle(Handle: Integer): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';

function PrepareToInstall(var NeedsRestart: Boolean): string;
var
  Path: string;
  Handle: Integer;
begin
  Path := ExpandConstant('{#Plugins}\{#Bundle}\Contents\x86_64-win\{#Bundle}');
  if FileExists(Path) then begin
    Handle := CreateFileW(Path, $40000000, 0, 0, 3, 0, 0);
    if Handle = -1 then
      Result := 'Le VST3 est en cours d’utilisation ou inaccessible en écriture. Fermez les hôtes qui utilisent Direct, puis cliquez sur Réessayer.'
    else
      CloseHandle(Handle);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Params: string;
  ResultCode: Integer;
begin
  if CurStep <> ssPostInstall then Exit;
  Params := '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' +
    ExpandConstant('{app}\install-presets.ps1') + '"';
#ifdef TestRoot
  Params := Params + ' -Destination "{#TestRoot}\Bibliotheque"';
#endif
  if not ExecAsOriginalUser(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
      Params, '', SW_HIDE, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
    RaiseException('La copie des presets a échoué. Les originaux sont disponibles dans ' + ExpandConstant('{app}\Presets'));
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then begin
    WizardForm.FinishedLabel.Caption := 'Ouvrez votre logiciel audio et actualisez la liste des effets VST3. Recherchez « Timox SC FX Direct ».';
    if not HasSuperCollider then
      WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 +
        'Pour utiliser Direct, installez aussi SuperCollider 3.14.1 x64 dans le dossier Program Files.';
  end;
end;
