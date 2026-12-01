; ============================================================
;  Arkiv installer (Inno Setup 6.3 or newer)  -  port of Arkiva.iss for the C++/CMake build.
;  Put this file in the project folder (next to CMakeLists.txt).
;  Before compiling:
;    1) Build the x64-release preset in Visual Studio  (output: out\build\x64-release)
;    2) .\Build-ShellPackage.ps1    (creates + signs Arkiv.ShellExtension\Arkiv.Shell.msix)
; ============================================================

#define AppName "Arkiv"
#define AppVersion "1.5.2"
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
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""Get-AppxPackage -AllUsers -Name Arkiva.ShellExtension | Remove-AppxPackage -AllUsers"""; Flags: runhidden waituntilterminated; RunOnceId: "RemoveShellPackage"
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""Get-ChildItem Cert:\LocalMachine\TrustedPeople | Where-Object Subject -eq 'CN=Arkiva' | Remove-Item"""; Flags: runhidden waituntilterminated; RunOnceId: "RemoveShellCert"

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

{ Icon used for archive files: Assets\windows\zip_file.ico if you add one, otherwise the app icon. }
function ArchiveIconPath: String;
begin
  Result := ExpandConstant('{app}\Assets\windows\zip_file.ico');
  if not FileExists(Result) then
    Result := ExpandConstant('{app}\Assets\windows\arkiv.ico');
end;

procedure WriteVerb(const KeyPath, MenuText, Arg, Placeholder: String);
var
  Exe, Icon: String;
begin
  Exe := ExpandConstant('{app}\{#AppExe}');
  Icon := ExpandConstant('{app}\Assets\windows\arkiv.ico');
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

function SendMessageTimeout(hWnd: HWND; Msg: UINT; wParam: LongInt; lParam: String;
  fuFlags: UINT; uTimeout: UINT; var lpdwResult: DWORD): LongInt;
  external 'SendMessageTimeoutW@user32.dll stdcall';

procedure RegisterAssociations;
var
  Exts, Ext, Exe, RiskList: String;
  Res: Integer;
  MsgRes: DWORD;
begin
  Exe := ExpandConstant('{app}\{#AppExe}');

  RegWriteStringValue(HKLM, 'Software\Classes\' + ProgId, '', 'Arkiv Archive');
  RegWriteDWordValue(HKLM, 'Software\Classes\' + ProgId, 'EditFlags', $00010000);
  RegWriteStringValue(HKLM, 'Software\Classes\' + ProgId + '\DefaultIcon', '',
    ArchiveIconPath + ',0');
  RegWriteStringValue(HKLM, 'Software\Classes\' + ProgId + '\shell\open\command', '',
    '"' + Exe + '" "%1"');

  RegWriteStringValue(HKLM, 'Software\Classes\Applications\{#AppExe}', 'FriendlyAppName', 'Arkiv');
  RegWriteDWordValue(HKLM, 'Software\Classes\Applications\{#AppExe}', 'EditFlags', $00010000);
  RegWriteStringValue(HKLM, 'Software\Classes\Applications\{#AppExe}\DefaultIcon', '',
    ArchiveIconPath + ',0');
  RegWriteStringValue(HKLM, 'Software\Classes\Applications\{#AppExe}\shell\open\command', '',
    '"' + Exe + '" "%1"');

  RegWriteStringValue(HKLM, 'Software\Arkiv\Capabilities', 'ApplicationName', 'Arkiv');
  RegWriteStringValue(HKLM, 'Software\Arkiv\Capabilities', 'ApplicationDescription',
    'Archive manager for ZIP, 7z, RAR and more');
  RegWriteStringValue(HKLM, 'Software\RegisteredApplications', 'Arkiv',
    'Software\Arkiv\Capabilities');

  RiskList := '';
  RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Policies\Associations',
    'ModRiskFileTypes', RiskList);
  if (RiskList <> '') and (Copy(RiskList, Length(RiskList), 1) <> ';') then
    RiskList := RiskList + ';';

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    RegWriteStringValue(HKLM, 'Software\Arkiv\Capabilities\FileAssociations', Ext, ProgId);
    RegWriteStringValue(HKLM, 'Software\Classes\' + Ext + '\OpenWithProgids', ProgId, '');
    if Pos(Lowercase(Ext) + ';', Lowercase(RiskList)) = 0 then
      RiskList := RiskList + Lowercase(Ext) + ';';
  end;


  RegWriteStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Policies\Associations',
    'ModRiskFileTypes', RiskList);
  RegWriteStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Policies\Associations',
    'LowRiskFileTypes', RiskList);
  RegWriteStringValue(HKLM, 'Software\Microsoft\Windows\CurrentVersion\Policies\Associations',
    'ModRiskFileTypes', RiskList);
  RegWriteStringValue(HKLM, 'Software\Microsoft\Windows\CurrentVersion\Policies\Associations',
    'LowRiskFileTypes', RiskList);

    SendMessageTimeout($FFFF, $001A, 0, 'Policy', $0002, 2000, MsgRes);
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


procedure RemoveMachineLevelEntries;
var
  Exts, Ext: String;
begin
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\Directory\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\Directory\Background\shell\ArkivCompress');
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\*\shell\ArkivCompress');

  Exts := ArchiveExts;
  while Exts <> '' do
  begin
    Ext := NextToken(Exts);
    RegDeleteKeyIncludingSubkeys(HKLM,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractHere');
    RegDeleteKeyIncludingSubkeys(HKLM,
      'Software\Classes\SystemFileAssociations\' + Ext + '\shell\ArkivExtractToFolder');
    RegDeleteValue(HKLM, 'Software\Classes\' + Ext + '\OpenWithProgids', ProgId);
  end;

  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\' + ProgId);
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Classes\Applications\{#AppExe}');
  RegDeleteKeyIncludingSubkeys(HKLM, 'Software\Arkiv');
  RegDeleteValue(HKLM, 'Software\RegisteredApplications', 'Arkiv');
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if CurStep = ssInstall then
  begin
    { Unregister the old package first so ArkivShell.dll is not locked when files are replaced. }
    Exec('powershell.exe',
      '-NoProfile -ExecutionPolicy Bypass -Command "Get-AppxPackage -AllUsers -Name Arkiva.ShellExtension | Remove-AppxPackage -AllUsers"',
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
    RemoveUserLevelVerbs;
    RemoveMachineLevelEntries;
  end;
end;



