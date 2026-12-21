; NAM Evo Windows x64 Installer (Inno Setup 6)
; Built automatically by .github/workflows/release.yml or locally via:
;   iscc /DAppVersion=0.1.0 /DBuildDir=..\build installer\NAM-Evo.iss

#ifndef AppVersion
  #define AppVersion "0.2.7"
#endif

#ifndef BuildDir
  #define BuildDir "..\build"
#endif

#ifndef OutDir
  #define OutDir "..\dist"
#endif

[Setup]
AppId={{8E9D2C44-7F31-4B89-9C62-5A4C1E3F091A}
AppName=NAM Evo
AppVersion={#AppVersion}
AppPublisher=Mihir Shrivastava
AppPublisherURL=https://github.com/MihirShrivastav/nam-evo-plugin
AppSupportURL=https://github.com/MihirShrivastav/nam-evo-plugin/issues
DefaultDirName={autopf}\NAM Evo
DefaultGroupName=NAM Evo
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#OutDir}
OutputBaseFilename=NAM-Evo-v{#AppVersion}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=NAM Evo

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full installation (VST3 + CLAP + Standalone App)"
Name: "vst3"; Description: "VST3 Plugin only"
Name: "clap"; Description: "CLAP Plugin only"
Name: "standalone"; Description: "Standalone App only"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "NAM Evo VST3 Plugin (64-bit)"; Types: full vst3 custom
Name: "clap"; Description: "NAM Evo CLAP Plugin (64-bit)"; Types: full clap custom
Name: "standalone"; Description: "NAM Evo Standalone App (64-bit)"; Types: full standalone custom

[Tasks]
Name: "desktopicon"; Description: "Create a Desktop shortcut for NAM Evo Standalone"; Components: standalone; Flags: unchecked

[Files]
; VST3 bundle -> standard Windows Common Files\VST3 directory
Source: "{#BuildDir}\NAMEvo_artefacts\Release\VST3\NAM Evo.vst3\*"; DestDir: "{commoncf64}\VST3\NAM Evo.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

; CLAP plugin -> standard Windows Common Files\CLAP directory
Source: "{#BuildDir}\NAMEvo_artefacts\Release\CLAP\NAM Evo.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion

; Standalone executable -> Program Files\NAM Evo
Source: "{#BuildDir}\NAMEvo_artefacts\Release\Standalone\NAM Evo.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\NAM Evo"; Filename: "{app}\NAM Evo.exe"; Components: standalone
Name: "{autodesktop}\NAM Evo"; Filename: "{app}\NAM Evo.exe"; Components: standalone; Tasks: desktopicon

[Run]
Filename: "{app}\NAM Evo.exe"; Description: "Launch NAM Evo Standalone"; Components: standalone; Flags: nowait postinstall skipifsilent
