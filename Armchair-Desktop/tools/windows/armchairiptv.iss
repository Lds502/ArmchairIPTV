; Inno Setup script: a per-user installer (no administrator needed). Run by tools/build_windows.sh when Inno Setup is installed.
#ifndef AppVersion
  #define AppVersion "0.0"
#endif
[Setup]
AppName=ArmchairIPTV
AppVersion={#AppVersion}
AppVerName=ArmchairIPTV {#AppVersion}
UninstallDisplayName=ArmchairIPTV {#AppVersion}
DefaultDirName={autopf}\ArmchairIPTV
DefaultGroupName=ArmchairIPTV
PrivilegesRequired=lowest
OutputDir=..\..\dist
OutputBaseFilename=ArmchairIPTV-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\armchairiptv.exe
SetupIconFile=..\..\app\windows\armchairiptv.ico

[Files]
Source: "..\..\dist\ArmchairIPTV\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\ArmchairIPTV"; Filename: "{app}\armchairiptv.exe"
Name: "{autodesktop}\ArmchairIPTV"; Filename: "{app}\armchairiptv.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Put an icon on the desktop"; Flags: unchecked

[Run]
Filename: "{app}\armchairiptv.exe"; Description: "Start ArmchairIPTV"; Flags: nowait postinstall skipifsilent
; an update started from inside the app (it passes /RESTARTAPP=1) opens the new version when it is done
Filename: "{app}\armchairiptv.exe"; Flags: nowait skipifnotsilent; Check: RestartAfterUpdate

[Code]
function RestartAfterUpdate: Boolean;
begin
  Result := ExpandConstant('{param:RESTARTAPP|0}') = '1';
end;
