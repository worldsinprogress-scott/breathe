[Setup]
AppId=org.breathe.desktop
AppName=Breathe
AppVersion={#Version}
DefaultDirName={localappdata}\Programs\Breathe
DefaultGroupName=Breathe
UninstallDisplayIcon={app}\Breathe.exe
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Server 2022 is the CI install target. Workstations still require Windows 11.
MinVersion=10.0.20348
OutputDir={#Destination}
OutputBaseFilename=Breathe-{#Version}-windows-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
[Icons]
Name: "{group}\Breathe"; Filename: "{app}\Breathe.exe"
[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "BreatheDesktop"; Flags: dontcreatekey uninsdeletevalue

[Code]
function InitializeSetup(): Boolean;
var
  V: TWindowsVersion;
begin
  GetWindowsVersionEx(V);
  Result := (V.Major > 10) or (V.Build >= 22000) or
            ((V.ProductType = VER_NT_SERVER) and (V.Build = 20348));
  if not Result then
    SuppressibleMsgBox('Breathe requires Windows 11 or later.', mbError, MB_OK, IDOK);
end;
