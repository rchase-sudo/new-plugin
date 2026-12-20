; Apollo Trinity installer (Inno Setup 6). Built by CI: ISCC /DAppVersion=x.y.z installer\ApolloTrinity.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{8E3C6A52-4B7D-4E8B-9A0F-6C1D2E3F4A51}
AppName=Apollo Trinity
AppVersion={#AppVersion}
AppVerName=Apollo Trinity {#AppVersion}
AppPublisher=Apollo Development LLC
AppPublisherURL=https://apollodevelopment.io
DefaultDirName={autopf}\Apollo Trinity
DefaultGroupName=Apollo Trinity
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=..\dist-installer
OutputBaseFilename=ApolloTrinity-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
CloseApplications=yes
RestartApplications=yes
WizardStyle=modern
UninstallDisplayName=Apollo Trinity
UninstallDisplayIcon={app}\Apollo Trinity.exe

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "..\build\ApolloTrinity_artefacts\Release\Standalone\Apollo Trinity.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\ApolloTrinity_artefacts\Release\VST3\Apollo Trinity.vst3\*"; DestDir: "{commoncf64}\VST3\Apollo Trinity.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Apollo Trinity"; Filename: "{app}\Apollo Trinity.exe"
Name: "{autodesktop}\Apollo Trinity"; Filename: "{app}\Apollo Trinity.exe"; Tasks: desktopicon

[Run]
; let the iPad remote through Windows Firewall (private and public networks, so phone hotspots work too)
; first remove every rule for the app, including the BLOCK rules Windows creates if its "Allow access" prompt was cancelled
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Apollo Trinity.exe"""; Flags: runhidden; StatusMsg: "Allowing the iPad remote through the firewall..."
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Trinity Remote"""; Flags: runhidden
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Trinity Remote Ports"""; Flags: runhidden
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Apollo Trinity Remote"" dir=in action=allow program=""{app}\Apollo Trinity.exe"" enable=yes profile=any"; Flags: runhidden
; the remote's ports for any program, so it also works when Trinity runs as a plugin inside a DAW
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Apollo Trinity Remote Ports"" dir=in action=allow protocol=TCP localport=8320-8329 enable=yes profile=any"; Flags: runhidden
Filename: "{app}\Apollo Trinity.exe"; Description: "Launch Apollo Trinity"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Trinity Remote"""; Flags: runhidden; RunOnceId: "RemoveFirewallRule"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Trinity Remote Ports"""; Flags: runhidden; RunOnceId: "RemoveFirewallPorts"
