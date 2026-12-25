#ifndef MyAppVersion
  #define MyAppVersion "3.0.0"
#endif

#define MyAppExeName "daya-launcher.bat"
#define SourceRoot RemoveBackslash(SourcePath)

[Setup]
AppName=Daya Programming Language & Portable Server
AppVersion={#MyAppVersion}
AppPublisher=dwidevelopes
DefaultDirName={autopf}\DayaLanguage
DefaultGroupName=Daya Language
OutputDir={#SourceRoot}\dist
OutputBaseFilename=daya-setup-win64
SetupIconFile={#SourceRoot}\icon\icon.ico
UninstallDisplayIcon={app}\daya.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
ChangesEnvironment=yes
ChangesAssociations=yes

LicenseFile={#SourceRoot}\LICENSE.txt

WizardStyle=modern windows11
WizardResizable=no
WizardImageStretch=yes
WizardImageFile={#SourceRoot}\icon\wizard-large.bmp
WizardSmallImageFile={#SourceRoot}\icon\wizard-small.bmp

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#SourceRoot}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: ".git,.git\*,build,build\*,dist,dist\*,apt-repo,apt-repo\*,*.iss,*.tar.gz,daya-setup-win64.exe"

[Registry]
Root: HKLM; Subkey: "SYSTEM\CurrentControlSet\Control\Session Manager\Environment"; ValueType: expandsz; ValueName: "Path"; ValueData: "{code:GetUpdatedPath}"; Check: NeedsAddPath
Root: HKLM; Subkey: "Software\Classes\.dya"; ValueType: string; ValueName: ""; ValueData: "DayaScript"; Flags: uninsdeletevalue
Root: HKLM; Subkey: "Software\Classes\DayaScript"; ValueType: string; ValueName: ""; ValueData: "Daya Script"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\DayaScript\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\icon\icon.ico"
Root: HKLM; Subkey: "Software\Classes\DayaScript\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\daya.exe"" ""%1"""

[Icons]
Name: "{group}\Daya Launcher"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\icon\icon.ico"
Name: "{commondesktop}\Daya Launcher"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\icon\icon.ico"
Name: "{group}\Uninstall Daya"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,Daya}"; Flags: nowait postinstall skipifsilent shellexec

[Code]
function NormalizePath(const P: string): string;
begin
  Result := Trim(P);
  Result := RemoveBackslashUnlessRoot(Result);
  Result := Uppercase(Result);
end;

function HasPathEntry(const PathList, Target: string): boolean;
var
  Remaining, Item, NormTarget: string;
  SemiPos: Integer;
begin
  Result := False;
  NormTarget := NormalizePath(Target);
  Remaining := PathList;

  while Remaining <> '' do
  begin
    SemiPos := Pos(';', Remaining);
    if SemiPos > 0 then
    begin
      Item := Copy(Remaining, 1, SemiPos - 1);
      Delete(Remaining, 1, SemiPos);
    end
    else
    begin
      Item := Remaining;
      Remaining := '';
    end;

    if NormalizePath(Item) = NormTarget then
    begin
      Result := True;
      Exit;
    end;
  end;
end;

function NeedsAddPath(): boolean;
var
  OrigPath, AppDir: string;
begin
  AppDir := RemoveBackslashUnlessRoot(ExpandConstant('{app}'));
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', OrigPath)
  then begin
    Result := True;
    Exit;
  end;
  Result := not HasPathEntry(OrigPath, AppDir);
end;

function GetUpdatedPath(Param: string): string;
var
  OrigPath, AppDir: string;
begin
  AppDir := RemoveBackslashUnlessRoot(ExpandConstant('{app}'));
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', OrigPath)
  then begin
    Result := AppDir;
    Exit;
  end;
  if HasPathEntry(OrigPath, AppDir) then
  begin
    Result := OrigPath;
    Exit;
  end;
  if (OrigPath <> '') and (OrigPath[Length(OrigPath)] <> ';') then
    Result := OrigPath + ';' + AppDir
  else
    Result := OrigPath + AppDir;
end;

procedure RemoveAppFromPath();
var
  OrigPath, NewPath, Remaining, Item, NormApp: string;
  SemiPos: Integer;
begin
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', OrigPath)
  then
    Exit;

  NormApp := NormalizePath(ExpandConstant('{app}'));
  NewPath := '';
  Remaining := OrigPath;

  while Remaining <> '' do
  begin
    SemiPos := Pos(';', Remaining);
    if SemiPos > 0 then
    begin
      Item := Copy(Remaining, 1, SemiPos - 1);
      Delete(Remaining, 1, SemiPos);
    end
    else
    begin
      Item := Remaining;
      Remaining := '';
    end;

    if (Trim(Item) <> '') and (NormalizePath(Item) <> NormApp) then
    begin
      if NewPath <> '' then
        NewPath := NewPath + ';' + Item
      else
        NewPath := Item;
    end;
  end;

  RegWriteExpandStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', NewPath);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
    RemoveAppFromPath();
end;


procedure RemoveAppFromPath();
var
  OrigPath, NewPath, Remaining, Item, NormApp: string;
  SemiPos: Integer;
begin
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', OrigPath)
  then
    Exit;

  NormApp := NormalizePath(ExpandConstant('{app}'));
  NewPath := '';
  Remaining := OrigPath;

  while Remaining <> '' do
  begin
    SemiPos := Pos(';', Remaining);
    if SemiPos > 0 then
    begin
      Item := Copy(Remaining, 1, SemiPos - 1);
      Delete(Remaining, 1, SemiPos);
    end
    else
    begin
      Item := Remaining;
      Remaining := '';
    end;

    if (Trim(Item) <> '') and (NormalizePath(Item) <> NormApp) then
    begin
      if NewPath <> '' then
        NewPath := NewPath + ';' + Item
      else
        NewPath := Item;
    end;
  end;

  RegWriteExpandStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', NewPath);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
    RemoveAppFromPath();
end;