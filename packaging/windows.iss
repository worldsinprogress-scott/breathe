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
MinVersion=10.0.22000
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
