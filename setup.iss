#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif

[Setup]
AppName=Daya Programming Language & Portable Server
AppVersion={#MyAppVersion}
AppPublisher=dwidevelopes
DefaultDirName={autopf}\DayaLanguage
DefaultGroupName=Daya Language
OutputDir=dist
OutputBaseFilename=daya-setup-win64
SetupIconFile=icon\icon.ico
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Files]
Source: "build\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Daya Launcher"; Filename: "{app}\daya-launcher.bat"
Name: "{commondesktop}\Daya Launcher"; Filename: "{app}\daya-launcher.bat"
