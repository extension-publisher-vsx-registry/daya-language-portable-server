; Daya setup for Windows (per user, no administrator rights needed).
; Build from the project root after ./build-all.sh:   makensis installer/daya.nsi
Unicode true
!include "MUI2.nsh"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Daya"
Name "Daya 3.0"
OutFile "..\dist\daya-setup-win64.exe"
InstallDir "$LOCALAPPDATA\Programs\Daya"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "..\icon\icon.ico"
!insertmacro MUI_PAGE_LICENSE "..\LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Indonesian"

Section "Daya"
  SetOutPath "$INSTDIR"
  File /oname=daya.exe "..\runtimes\daya-windows-x64.exe"
  File "..\LICENSE.txt"
  File "..\icon\icon.ico"
  File /r "..\package"
  SetOutPath "$INSTDIR\runtimes"
  File "..\runtimes\daya-*"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateDirectory "$SMPROGRAMS\Daya"
  CreateShortcut "$SMPROGRAMS\Daya\Daya REPL.lnk" "$INSTDIR\daya.exe" "repl" "$INSTDIR\icon.ico"
  CreateShortcut "$SMPROGRAMS\Daya\Uninstall Daya.lnk" "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\Classes\.dya" "" "DayaScript"
  WriteRegStr HKCU "Software\Classes\DayaScript\DefaultIcon" "" "$INSTDIR\icon.ico"
  WriteRegStr HKCU "Software\Classes\DayaScript\shell\open\command" "" '"$INSTDIR\daya.exe" "%1"'
  WriteRegStr HKCU "${KEY}" "DisplayName" "Daya Programming Language"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "3.0"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  ; Append to the user PATH through .NET (NSIS strings would truncate a long PATH).
  System::Call 'kernel32::SetEnvironmentVariable(t "DAYA_DIR", t "$INSTDIR")'
  nsExec::Exec `powershell -NoProfile -Command "$$p=[Environment]::GetEnvironmentVariable('Path','User'); if (($$p -split ';') -notcontains $$env:DAYA_DIR) { [Environment]::SetEnvironmentVariable('Path', (($$p.TrimEnd(';') + ';' + $$env:DAYA_DIR).TrimStart(';')), 'User') }"`
SectionEnd

Section "Uninstall"
  System::Call 'kernel32::SetEnvironmentVariable(t "DAYA_DIR", t "$INSTDIR")'
  nsExec::Exec `powershell -NoProfile -Command "$$p=[Environment]::GetEnvironmentVariable('Path','User'); [Environment]::SetEnvironmentVariable('Path', (($$p -split ';' | Where-Object { $$_ -ne $$env:DAYA_DIR }) -join ';'), 'User')"`
  Delete "$INSTDIR\daya.exe"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\icon.ico"
  Delete "$INSTDIR\uninstall.exe"
  RMDir /r "$INSTDIR\runtimes"
  RMDir /r "$INSTDIR\package"
  RMDir "$INSTDIR"
  RMDir /r "$SMPROGRAMS\Daya"
  DeleteRegKey HKCU "Software\Classes\.dya"
  DeleteRegKey HKCU "Software\Classes\DayaScript"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
