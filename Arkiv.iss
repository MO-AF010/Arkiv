; ============================================================
;  Arkiv installer (Inno Setup 6.3 or newer)  -  port of Arkiva.iss for the C++/CMake build.
;  Put this file in the project folder (next to CMakeLists.txt).
;  Before compiling:
;    1) Build the x64-release preset in Visual Studio  (output: out\build\x64-release)
;    2) .\Build-ShellPackage.ps1    (creates + signs Arkiv.ShellExtension\Arkiv.Shell.msix)
; ============================================================

#define AppName "Arkiv"
#define AppVersion "1.8.0"
#define AppPublisher "Arkiv"
#define AppExe "Arkiv.exe"
#define BuildDir "out\build\x64-release"


[Setup]
AppId={{B6E2C0D4-5A31-4C7B-9E0F-4A1D7C2E8F10}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=installer
OutputBaseFilename=ArkivSetup-{#AppVersion}
SetupIconFile=Assets\windows\arkiv.ico
UninstallDisplayIcon={app}\{#AppExe}
; Small installer: LZMA2 ultra + solid (the app is statically linked: no VC++ redistributable inside).
Compression=lzma2/ultra64
SolidCompression=yes
LZMAUseSeparateProcess=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes
CloseApplications=force
RestartApplications=no



[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "contextmenu"; Description: "Add Arkiv to the right-click menu (Extract Here, Extract to folder, Compress)"; GroupDescription: "Windows integration:"
Name: "assoc"; Description: "Make Arkiv available as the program for archive files (ZIP, 7z, RAR, ...)"; GroupDescription: "Windows integration:"
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
Source: "LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "ATTRIBUTION.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
; Only what is needed at run time (7z engine + icons); the .icns file is for macOS and is skipped.
Source: "Assets\*"; DestDir: "{app}\Assets"; Excludes: "*.icns"; Flags: ignoreversion recursesubdirs createallsubdirs

; Windows 11 main-menu integration (sparse package): DLL + signed package + certificate
Source: "Arkiv.ShellExtension\ArkivShell.dll"; DestDir: "{app}"; Flags: ignoreversion restartreplace uninsrestartdelete; Tasks: contextmenu
Source: "Arkiv.ShellExtension\Arkiv.Shell.msix"; DestDir: "{app}"; Flags: ignoreversion; Tasks: contextmenu
Source: "Arkiv.ShellExtension\Arkiva.cer"; DestDir: "{app}"; Flags: ignoreversion; Tasks: contextmenu

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
; 1) remove any older registration of the package (upgrades / developer-mode leftovers)
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""Get-AppxPackage -Name Arkiva.ShellExtension | Remove-AppxPackage"""; Flags: runhidden waituntilterminated runasoriginaluser; Tasks: contextmenu; Check: IsWindows11
; 2) trust the package certificate (machine level, runs elevated)
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""Import-Certificate -FilePath '{app}\Arkiva.cer' -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null"""; Flags: runhidden waituntilterminated; Tasks: contextmenu; Check: IsWindows11
; 3) register the sparse package for the current user
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""Add-AppxPackage -Path '{app}\Arkiv.Shell.msix' -ExternalLocation '{app}'"""; Flags: runhidden waituntilterminated runasoriginaluser; Tasks: contextmenu; Check: IsWindows11
Filename: "{app}\{#AppExe}"; Description: "Launch Arkiv"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "powershell.exe"; Parameters: "-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command ""$p = Get-AppxPackage -Name Arkiva.ShellExtension; if ($p) {{ $p | Remove-AppxPackage }; Get-ChildItem Cert:\LocalMachine\TrustedPeople | Where-Object Subject -eq 'CN=Arkiva' | Remove-Item -ErrorAction SilentlyContinue"""; Flags: runhidden waituntilterminated; RunOnceId: "RemoveShellPackageAndCert"; Check: IsWindows11

[Code]
const
  { Keep in sync with ArkivFormats.h }
  ArchiveExts = '.zip,.7z,.rar,.iso,.tar,.gz,.xz,.bz2,.tgz,.tbz,.tbz2,.txz,.cab,.arj,.wim,.lzh,.lha,.z,.cpio,.rpm,.deb,.zst,.lzma,.vhd,.vhdx,.dmg,.img,.udf,.squashfs,.001';
  ProgId = 'Arkiv.Archive';

function IsWindows11: Boolean;
var
  V: TWindowsVersion;
begin
  GetWindowsVersionEx(V);
  Result := (V.Major >= 10) and (V.Build >= 22000);
end;


function NextToken(var S: String): String;
var
  P: Integer;
begin
  P := Pos(',', S);
  if P = 0 then
  begin
    Result := S;
    S := '';
  end
  else
  begin
    Result := Copy(S, 1, P - 1);
    Delete(S, 1, P);
  end;
end;


procedure WriteVerb(const KeyPath, MenuText, Arg, Placeholder: String);
var
  Exe, Icon: String;
begin
  Exe := ExpandConstant('{app}\{#AppExe}');
  Icon := '"' + Exe + '",-101';
  RegWriteStringValue(HKLM, KeyPath, 'MUIVerb', MenuText);
  RegWriteStringValue(HKLM, KeyPath, 'Icon', Icon);
  RegWriteStringValue(HKLM, KeyPath + '\command', '',
    '"' + Exe + '" ' + Arg + ' ' + Placeholder);
end;


procedure RegisterContextMenu;
var
  Exts, Ext, Base: String;
begin
  WriteVerb('Software\Classes\Directory\shell\ArkivCompress',
    'Compress with Arkiv', '--compress', '"%1"');
  WriteVerb('Software\Classes\Directory\Background\shell\ArkivCompress',
    'Compress this folder with Arkiv', '--compress', '"%V"');
  WriteVerb('Software\Classes\*\shell\ArkivCompress',
    'Compress with Arkiv', '--compress', '"%1"');

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    Base := 'Software\Classes\SystemFileAssociations\' + Ext + '\shell\';
    WriteVerb(Base + 'ArkivExtractHere',
      'Extract Here with Arkiv', '--extract-here', '"%1"');
    WriteVerb(Base + 'ArkivExtractToFolder',
      'Extract to folder with Arkiv', '--extract', '"%1"');
  end;
end;

procedure SHChangeNotify(wEventId: Longint; uFlags: Longint; dwItem1, dwItem2: Longint);
  external 'SHChangeNotify@shell32.dll stdcall';

procedure NotifyAssociationsChanged;
begin
  { SHCNE_ASSOCCHANGED = $08000000, SHCNF_IDLIST | SHCNF_FLUSH = $1000 }
  SHChangeNotify($08000000, $1000, 0, 0);
end;

function IconRefForId(IconId: String): String;
var Exe: String;
begin
  Exe := ExpandConstant('{app}\{#AppExe}');
  Result := '"' + Exe + '",' + IconId;
end;

function GetExtIconPath(Ext: String): String;
var E, IconId: String;
begin
  E := Lowercase(Ext);
  if E = '.zip' then IconId := '-102'
  else if E = '.7z' then IconId := '-103'
  else if E = '.rar' then IconId := '-104'
  else if E = '.tar' then IconId := '-105'
  else if E = '.gz' then IconId := '-106'
  else if E = '.xz' then IconId := '-107'
  else if E = '.bz2' then IconId := '-108'
  else if E = '.zst' then IconId := '-109'
  else if E = '.tgz' then IconId := '-110'
  else if E = '.iso' then IconId := '-111'
  else if E = '.cab' then IconId := '-112'
  else IconId := '-113';
  Result := IconRefForId(IconId);
end;

function GetAppIconPath: String;
begin
  Result := IconRefForId('-101');
end;

procedure WriteExtensionProgId(RootKey: Integer; const Ext, Exe, IconRef: String);
var ExtProgId: String;
begin
  ExtProgId := 'Arkiv' + Lowercase(Ext);
  RegWriteStringValue(RootKey, 'Software\Classes\' + ExtProgId, '',
    'Arkiv ' + Uppercase(Copy(Ext, 2, Length(Ext))) + ' Archive');
  RegWriteDWordValue(RootKey, 'Software\Classes\' + ExtProgId, 'EditFlags', $00010000);
  RegWriteStringValue(RootKey, 'Software\Classes\' + ExtProgId + '\DefaultIcon', '', IconRef);
  RegWriteStringValue(RootKey, 'Software\Classes\' + ExtProgId + '\shell\open\command', '',
    '"' + Exe + '" "%1"');
  RegWriteStringValue(RootKey, 'Software\Classes\' + Ext + '\OpenWithProgids',
    ExtProgId, '');
  RegWriteStringValue(RootKey, 'Software\Arkiv\Capabilities\FileAssociations',
    Ext, ExtProgId);
end;

procedure WriteCommonAssociations(RootKey: Integer; const Exe: String);
var
  AppIcon: String;
begin
  AppIcon := GetAppIconPath;

  RegWriteStringValue(RootKey, 'Software\Classes\' + ProgId, '', 'Arkiv Archive');
  RegWriteDWordValue(RootKey, 'Software\Classes\' + ProgId, 'EditFlags', $00010000);
  RegWriteStringValue(RootKey, 'Software\Classes\' + ProgId + '\DefaultIcon', '', AppIcon);
  RegWriteStringValue(RootKey, 'Software\Classes\' + ProgId + '\shell\open\command', '',
    '"' + Exe + '" "%1"');
  RegWriteStringValue(RootKey, 'Software\Classes\Applications\{#AppExe}', 'FriendlyAppName', 'Arkiv');
  RegWriteDWordValue(RootKey, 'Software\Classes\Applications\{#AppExe}', 'EditFlags', $00010000);
  RegWriteStringValue(RootKey, 'Software\Classes\Applications\{#AppExe}\DefaultIcon', '', AppIcon);
  RegWriteStringValue(RootKey, 'Software\Classes\Applications\{#AppExe}\shell\open\command', '',
    '"' + Exe + '" "%1"');

  RegWriteStringValue(RootKey, 'Software\Arkiv\Capabilities', 'ApplicationName', 'Arkiv');
  RegWriteStringValue(RootKey, 'Software\Arkiv\Capabilities', 'ApplicationDescription',
    'Archive manager for ZIP, 7z, RAR and more');
  RegWriteStringValue(RootKey, 'Software\Arkiv\Capabilities', 'ApplicationIcon', AppIcon);
  RegWriteStringValue(RootKey, 'Software\RegisteredApplications', 'Arkiv',
    'Software\Arkiv\Capabilities');
end;

procedure RegisterAssociations;
var
  Exts, Ext, Exe: String;
  Res: Integer;
begin
  Exe := ExpandConstant('{app}\{#AppExe}');

  { Write both machine and user hives so every per-extension ProgID and its
    DefaultIcon resolve identically for all accounts. }
  WriteCommonAssociations(HKLM, Exe);
  WriteCommonAssociations(HKCU, Exe);

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    WriteExtensionProgId(HKLM, Ext, Exe, GetExtIconPath(Ext));
    WriteExtensionProgId(HKCU, Ext, Exe, GetExtIconPath(Ext));
  end;

  NotifyAssociationsChanged;
  Exec('ie4uinit.exe', '-show', '', SW_HIDE, ewNoWait, Res);
end;



procedure RemoveUserLevelVerbs;
var
  Exts, Ext: String;
begin
  { Remove old HKCU registrations (e.g. from the in-app Settings toggle or Debug builds) so they
    do not override the installer's. }
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\Background\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\ArkivCompress');

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    RegDeleteKeyIncludingSubkeys(HKCU,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractHere');
    RegDeleteKeyIncludingSubkeys(HKCU,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractToFolder');
    RegDeleteKeyIncludingSubkeys(HKCU,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.Open');
    RegDeleteKeyIncludingSubkeys(HKCU,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.ExtractHere');
    RegDeleteKeyIncludingSubkeys(HKCU,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.ExtractTo');
  end;
end;


function IsArchiveExt(const Ext: String): Boolean;
var
  List, Item: String;
begin
  Result := False;
  List := ArchiveExts;
  while List <> '' do
  begin
    Item := NextToken(List);
    if Lowercase(Item) = Lowercase(Ext) then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

procedure RemoveExtensionsFromPolicy(RootKey: Integer; const ValueName: String);
var
  Cur, OutList, Token, Rest: String;
  P: Integer;
begin
  if not RegQueryStringValue(RootKey,
    'Software\Microsoft\Windows\CurrentVersion\Policies\Associations', ValueName, Cur) then
    Exit;

  OutList := '';
  Rest := Cur;
  while Rest <> '' do
  begin
    P := Pos(';', Rest);
    if P = 0 then
    begin
      Token := Rest;
      Rest := '';
    end
    else
    begin
      Token := Copy(Rest, 1, P - 1);
      Delete(Rest, 1, P);
    end;

    if (Token <> '') and (not IsArchiveExt(Token)) then
    begin
      if OutList <> '' then
        OutList := OutList + ';';
      OutList := OutList + Token;
    end;
  end;

  if OutList = '' then
    RegDeleteValue(RootKey,
      'Software\Microsoft\Windows\CurrentVersion\Policies\Associations', ValueName)
  else
    RegWriteStringValue(RootKey,
      'Software\Microsoft\Windows\CurrentVersion\Policies\Associations', ValueName, OutList + ';');
end;

procedure RemoveAssociationEntries(RootKey: Integer);
var
  Exts, Ext, ExtProgId, CurVal: String;
begin
  RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\Directory\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\Directory\Background\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\*\shell\ArkivCompress');

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    ExtProgId := 'Arkiv' + Lowercase(Ext);

    RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\' + ExtProgId);
    if RegQueryStringValue(RootKey, 'Software\Classes\' + Ext, '', CurVal) and
       (CurVal = ExtProgId) then
      RegDeleteValue(RootKey, 'Software\Classes\' + Ext, '');

    RegDeleteValue(RootKey, 'Software\Classes\' + Ext + '\OpenWithProgids', ExtProgId);

    if RegQueryStringValue(RootKey, 'Software\Classes\SystemFileAssociations\' + Ext + '\DefaultIcon', '', CurVal) and
       (Pos('Arkiv', CurVal) > 0) then
      RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\SystemFileAssociations\' + Ext + '\DefaultIcon');

    RegDeleteKeyIncludingSubkeys(RootKey,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractHere');
    RegDeleteKeyIncludingSubkeys(RootKey,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractToFolder');
    RegDeleteKeyIncludingSubkeys(RootKey,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.Open');
    RegDeleteKeyIncludingSubkeys(RootKey,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.ExtractHere');
    RegDeleteKeyIncludingSubkeys(RootKey,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\Arkiv.ExtractTo');
  end;

  RegDeleteKeyIncludingSubkeys(RootKey, 'Software\Classes\Applications\{#AppExe}');
  RemoveExtensionsFromPolicy(RootKey, 'ModRiskFileTypes');
  RemoveExtensionsFromPolicy(RootKey, 'LowRiskFileTypes');
end;

procedure RemoveMachineLevelEntries;
begin
  RemoveAssociationEntries(HKLM);
  RemoveAssociationEntries(HKCU);

  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\' + ProgId);
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Arkiv');
  RegDeleteValue(HKLM, 'Software\RegisteredApplications', 'Arkiv');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\' + ProgId);
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Arkiv');
  RegDeleteValue(HKCU, 'Software\RegisteredApplications', 'Arkiv');
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if CurStep = ssInstall then
  begin
    { Unregister the old package first so ArkivShell.dll is not locked when files are replaced. }
    if IsWindows11 then
      Exec('powershell.exe',
        '-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "$p = Get-AppxPackage -Name Arkiva.ShellExtension; if ($p) { $p | Remove-AppxPackage }"',
        '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;

  if CurStep = ssPostInstall then
  begin
    RemoveUserLevelVerbs;
    if WizardIsTaskSelected('contextmenu') then
      RegisterContextMenu;
    if WizardIsTaskSelected('assoc') then
      RegisterAssociations;
    if Pos('/RESTARTAPP', UpperCase(GetCmdTail)) > 0 then
      ShellExec('', ExpandConstant('{app}\Arkiv.exe'), '', '', SW_SHOWNORMAL, ewNoWait, ResultCode);
  end;
end;


procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    RemoveMachineLevelEntries;
    NotifyAssociationsChanged;
  end;
end;





