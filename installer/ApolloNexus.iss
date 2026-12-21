; Apollo Nexus installer (Inno Setup 6). Built by CI: ISCC /DAppVersion=x.y.z installer\ApolloNexus.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{3B7F2C10-9D4E-4A61-8C2B-5E6F7A8B9C0D}
AppName=Apollo Nexus
AppVersion={#AppVersion}
AppVerName=Apollo Nexus {#AppVersion}
AppPublisher=Apollo Development LLC
AppPublisherURL=https://apollodevelopment.io
DefaultDirName={autopf}\Apollo Nexus
DefaultGroupName=Apollo Nexus
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=..\dist-installer
OutputBaseFilename=ApolloNexus-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
CloseApplications=yes
RestartApplications=yes
WizardStyle=modern
UninstallDisplayName=Apollo Nexus
UninstallDisplayIcon={app}\Apollo Nexus.exe

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "..\build\ApolloNexus_artefacts\Release\Standalone\Apollo Nexus.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\ApolloNexus_artefacts\Release\VST3\Apollo Nexus.vst3\*"; DestDir: "{commoncf64}\VST3\Apollo Nexus.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Apollo Nexus"; Filename: "{app}\Apollo Nexus.exe"
Name: "{autodesktop}\Apollo Nexus"; Filename: "{app}\Apollo Nexus.exe"; Tasks: desktopicon

[Run]
; let the iPad remote through Windows Firewall (private and public networks, so phone hotspots work too)
; first remove every rule for the app, including the BLOCK rules Windows creates if its "Allow access" prompt was cancelled
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=all program=""{app}\Apollo Nexus.exe"""; Flags: runhidden; StatusMsg: "Allowing the iPad remote through the firewall..."
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Nexus Remote"""; Flags: runhidden
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Nexus Remote Ports"""; Flags: runhidden
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Apollo Nexus Remote"" dir=in action=allow program=""{app}\Apollo Nexus.exe"" enable=yes profile=any"; Flags: runhidden
; the remote's ports for any program, so it also works when Trinity runs as a plugin inside a DAW
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""Apollo Nexus Remote Ports"" dir=in action=allow protocol=TCP localport=8320-8329 enable=yes profile=any"; Flags: runhidden
Filename: "{app}\Apollo Nexus.exe"; Description: "Launch Apollo Nexus"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Nexus Remote"""; Flags: runhidden; RunOnceId: "RemoveFirewallRule"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""Apollo Nexus Remote Ports"""; Flags: runhidden; RunOnceId: "RemoveFirewallPorts"
