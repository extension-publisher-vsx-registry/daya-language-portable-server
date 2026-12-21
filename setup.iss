#ifndef MyAppVersion
  #define MyAppVersion "2.2.0"
#endif

#define MyAppExeName "daya-launcher.bat"
#define SourceRoot "C:\Users\User\Desktop\wsm"

[Setup]
AppName=Daya Programming Language & Portable Server
AppVersion={#MyAppVersion}
AppPublisher=dwidevelopes
DefaultDirName={autopf}\DayaLanguage
DefaultGroupName=Daya Language
OutputDir={#SourceRoot}\build
OutputBaseFilename=daya-setup-win64
SetupIconFile={#SourceRoot}\icon\icon.ico
UninstallDisplayIcon={app}\daya.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesEnvironment=yes

LicenseFile={#SourceRoot}\LICENSE.txt

WizardStyle=modern windows11
WizardResizable=no
WizardImageStretch=yes
WizardImageFile={#SourceRoot}\icon\wizard-large.bmp
WizardSmallImageFile={#SourceRoot}\icon\wizard-small.bmp

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#SourceRoot}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "build,build\*,dist,dist\*,*.iss"

[Registry]
Root: HKLM; Subkey: "SYSTEM\CurrentControlSet\Control\Session Manager\Environment"; ValueType: expandsz; ValueName: "Path"; ValueData: "{code:GetUpdatedPath}"; Check: NeedsAddPath(ExpandConstant('{app}'))

[Icons]
Name: "{group}\Daya Launcher"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\icon\icon.ico"
Name: "{commondesktop}\Daya Launcher"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\icon\icon.ico"
Name: "{group}\Uninstall Daya"; Filename: "{uninstallexe}"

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

function NeedsAddPath(Param: string): boolean;
var
  OrigPath: string;
begin
  if not RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SYSTEM\CurrentControlSet\Control\Session Manager\Environment',
    'Path', OrigPath)
  then begin
    Result := True;
    Exit;
  end;
  Result := not HasPathEntry(OrigPath, Param);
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