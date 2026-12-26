; Build from the payload of the published TimoxVasio SC FX ZIP:
;   ISCC /DPayload=<extracted ZIP directory> timoxvasio-sc-fx.iss
; TimoxVasio SC FX needs SuperCollider 3.14.1 x64 (the same engine as Direct) and TimoxVasio 1.3.5 or
; later (API 2.0 and shared transport v10). The wizard checks both and offers to download and run their
; official installers, after verifying the SHA-256 of each file.
#define Product "TimoxVasio SC FX"
#ifndef Version
  #define Version "1.2.7"
#endif
#define Bundle Product + ".vst3"
#ifndef Payload
  #error Pass /DPayload=<extracted TimoxVasio SC FX ZIP directory>
#endif
#ifdef TestRoot
  #define AppDir TestRoot + "\Application"
  #define Plugins TestRoot + "\VST3"
#else
  #define AppDir "{autopf}\Timox\TimoxVasio SC FX"
  #define Plugins "{commoncf64}\VST3"
#endif

[Setup]
AppName={#Product}
AppVersion={#Version}
AppPublisher=Timox
AppPublisherURL=https://github.com/timox/SC-VST
#ifdef TestRoot
AppId=Timox.TimoxVasio-SC-FX.InstallerTest
PrivilegesRequired=lowest
CreateUninstallRegKey=no
#else
AppId=Timox.TimoxVasio-SC-FX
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
OutputBaseFilename=TimoxVasio-SC-FX-{#Version}-Setup-x64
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
Source: "{#Payload}\Presets\*.scfx"; DestDir: "{app}\Presets"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\docs\guide-direct.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "install-presets.ps1"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\timoxvasio-sc-loader.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Payload}\loader.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\TimoxVasio SC Loader"; Filename: "{app}\timoxvasio-sc-loader.exe"

[Code]
const
  ScInstaller = 'SuperCollider-3.14.1_Release-x64-VS-426edf6.exe';
  ScURL = 'https://github.com/supercollider/supercollider/releases/download/Version-3.14.1/';
  ScSHA256 = 'ebb27352978539ad5d0e8bb6707cee10c3c59abcd9acb0c2b2d6221081396f30';
  TvVersion = '1.16.4';
  TvInstaller = 'TimoxVasio-1.16.4-Setup.exe';
  TvURL = 'https://github.com/timox/TimoxVasio/releases/download/v1.16.4/';
  TvSHA256 = '6eb78e1845839272d7629bbd58cca147407cc2036056de4a1e2381b4c16670c7';
  TvMinimum = '1.3.5';
  TvDriverKey = 'CLSID\{A4D39126-78CB-4D89-9E0A-54494D4F5856}\InprocServer32';
  UninstallKey = 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall';
var
  DependencyPage: TInputOptionWizardPage;
  DownloadPage: TDownloadWizardPage;
  ScIndex, TvIndex: Integer;

function HasSuperCollider: Boolean;
var
  Root: string;
begin
  Root := ExpandConstant('{commonpf64}\SuperCollider-3.14.1');
  Result := FileExists(Root + '\sclang.exe') and DirExists(Root + '\plugins');
end;

{ Compares dotted versions numerically: -1, 0 or 1. }
function CompareVersions(A, B: string): Integer;
var
  PartA, PartB: Integer;
  DotA, DotB: Integer;
begin
  Result := 0;
  { A suffix such as "-alpha.1" is ignored, as in the plug-in: "1.3.3-alpha.1" equals "1.3.3". }
  if Pos('-', A) > 0 then A := Copy(A, 1, Pos('-', A) - 1);
  if Pos('-', B) > 0 then B := Copy(B, 1, Pos('-', B) - 1);
  while (Result = 0) and ((A <> '') or (B <> '')) do begin
    DotA := Pos('.', A); DotB := Pos('.', B);
    if DotA = 0 then begin PartA := StrToIntDef(A, 0); A := ''; end
    else begin PartA := StrToIntDef(Copy(A, 1, DotA - 1), 0); Delete(A, 1, DotA); end;
    if DotB = 0 then begin PartB := StrToIntDef(B, 0); B := ''; end
    else begin PartB := StrToIntDef(Copy(B, 1, DotB - 1), 0); Delete(B, 1, DotB); end;
    if PartA < PartB then Result := -1 else if PartA > PartB then Result := 1;
  end;
end;

{ Highest version of an installed program whose name contains "TimoxVasio", or '' when none.
  "TimoxVasio SC FX" (this plug-in) is not the engine and is skipped. }
function InstalledTimoxVasio: string;
var
  Roots: array[0..2] of Integer;
  Names: TArrayOfString;
  R, I: Integer;
  Name, Version: string;
begin
  Result := '';
  { The TimoxVasio Setup (electron-builder, per machine) may register in either registry view. }
  Roots[0] := HKLM64; Roots[1] := HKLM32; Roots[2] := HKCU;
  for R := 0 to 2 do
    if RegGetSubkeyNames(Roots[R], UninstallKey, Names) then
      for I := 0 to GetArrayLength(Names) - 1 do
        if RegQueryStringValue(Roots[R], UninstallKey + '\' + Names[I], 'DisplayName', Name) and
           (Pos('timoxvasio', Lowercase(Name)) > 0) and (Pos('sc fx', Lowercase(Name)) = 0) and
           RegQueryStringValue(Roots[R], UninstallKey + '\' + Names[I], 'DisplayVersion', Version) and
           ((Result = '') or (CompareVersions(Version, Result) > 0)) then
          Result := Version;
end;

function HasTimoxVasio: Boolean;
var
  Version: string;
begin
  Version := InstalledTimoxVasio;
  Result := RegKeyExists(HKCR64, TvDriverKey) and (Version <> '') and (CompareVersions(Version, TvMinimum) >= 0);
end;

procedure InitializeWizard;
var
  Missing: string;
begin
  if not HasSuperCollider then Missing := Missing + #13#10 + '• SuperCollider 3.14.1 x64 : moteur de la fonction (le même que Direct).';
  if not HasTimoxVasio then Missing := Missing + #13#10 + '• TimoxVasio ' + TvMinimum + ' ou plus récent : routage de IN et OUT vers les autres logiciels.';
  DependencyPage := CreateInputOptionPage(wpWelcome, 'Composants requis',
    'TimoxVasio SC FX s’appuie sur SuperCollider et sur TimoxVasio.',
    'Composants absents ou trop anciens :' + Missing + #13#10#13#10 +
    'Cochez ceux à télécharger. Chaque installeur officiel est vérifié (SHA-256) avant d’être lancé. ' +
    'Sans TimoxVasio, le plug-in fonctionne comme Direct (IN et OUT sur la piste).',
    False, False);
  ScIndex := -1; TvIndex := -1;
  if not HasSuperCollider then begin
    ScIndex := DependencyPage.Add('Télécharger et lancer l’installeur officiel de SuperCollider 3.14.1');
    DependencyPage.Values[ScIndex] := True;
  end;
  if not HasTimoxVasio then begin
    TvIndex := DependencyPage.Add('Télécharger et lancer l’installeur de TimoxVasio ' + TvVersion);
    DependencyPage.Values[TvIndex] := True;
  end;
  DownloadPage := CreateDownloadPage('Téléchargement des composants', 'Vérification des fichiers officiels avant leur lancement.', nil);
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = DependencyPage.ID) and HasSuperCollider and HasTimoxVasio;
end;

{ Downloads, verifies and runs one official installer; False when the user should stay on the page. }
function RunOfficial(const URL, FileName, SHA256, Title: string; Check: Integer): Boolean;
var
  Status: Integer;
begin
  Result := False;
  DownloadPage.Clear;
  DownloadPage.Add(URL + FileName, FileName, SHA256);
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
  if not Exec(ExpandConstant('{tmp}\') + FileName, '', '', SW_SHOW, ewWaitUntilTerminated, Status) then begin
    MsgBox('Lancement impossible : ' + SysErrorMessage(Status), mbError, MB_OK);
    Exit;
  end;
  if ((Check = 0) and not HasSuperCollider) or ((Check = 1) and not HasTimoxVasio) then
    MsgBox(Title + ' reste introuvable. Réessayez ou décochez-le pour l’installer plus tard.', mbInformation, MB_OK)
  else
    Result := True;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID <> DependencyPage.ID) or WizardSilent then Exit;
  if (ScIndex >= 0) and DependencyPage.Values[ScIndex] and not HasSuperCollider then
    if not RunOfficial(ScURL, ScInstaller, ScSHA256, 'SuperCollider', 0) then begin Result := False; Exit; end;
  if (TvIndex >= 0) and DependencyPage.Values[TvIndex] and not HasTimoxVasio then
    if not RunOfficial(TvURL, TvInstaller, TvSHA256, 'TimoxVasio ' + TvMinimum, 1) then begin Result := False; Exit; end;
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
      Result := 'Le VST3 est en cours d’utilisation ou inaccessible en écriture. Fermez les hôtes qui utilisent TimoxVasio SC FX, puis cliquez sur Réessayer.'
    else
      CloseHandle(Handle);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Params: string;
  ResultCode: Integer;
begin
  if (CurStep <> ssPostInstall) or not DirExists(ExpandConstant('{app}\Presets')) then Exit;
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
    WizardForm.FinishedLabel.Caption := 'Ouvrez votre logiciel audio et actualisez la liste des effets VST3. Recherchez « TimoxVasio SC FX ».';
    if not HasSuperCollider then
      WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 +
        'Pour démarrer SuperCollider, installez aussi SuperCollider 3.14.1 x64 dans le dossier Program Files.';
    if not HasTimoxVasio then
      WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 +
        'Sans TimoxVasio ' + TvMinimum + ', IN et OUT restent sur la piste. Installez-le pour router vers d’autres logiciels.';
  end;
end;
