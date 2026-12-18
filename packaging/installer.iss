; Overlay for Gamer (Streamlabs) - Windows installer (Inno Setup 6)
; Copyright (C) 2026 Overlay for Gamer Contributors
; SPDX-License-Identifier: GPL-2.0-or-later
;
; packaging/package.ps1 から呼ばれる。単体で使うときは /D で
; AppVersion・StagingDir・OutputDir を渡すこと。

#define AppExe "OverlayForGamerStreamlabs.exe"
#define AppURL "https://github.com/Bansho0000/OverlayforGamer-Streamlabs_Release"

[Setup]
; 同じアプリと判定するための ID。変更しないこと。
AppId={{B7C2E0A4-93D5-4C1F-8E67-2D5A9F41C380}
AppName={cm:AppTitle}
AppVerName={cm:AppTitle} {#AppVersion}
AppVersion={#AppVersion}
AppPublisher=Overlay for Gamer
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
VersionInfoVersion={#AppVersion}
; アプリが起動中なら、終了するよう案内が出る（src/main.cpp の kSingleInstance と同じ名前）
AppMutex=OverlayForGamerStreamlabs-running

; 管理者権限なしで、今のユーザーだけに入れる
PrivilegesRequired=lowest
DefaultDirName={autopf}\OverlayForGamerStreamlabs
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
UninstallDisplayName={cm:AppTitle}
UninstallDisplayIcon={app}\{#AppExe}
SetupIconFile=..\data\app.ico

OutputDir={#OutputDir}
OutputBaseFilename=overlay-for-gamer-streamlabs-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage

[Languages]
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
; アプリの画面に出る名前と同じ（src/strings.hpp の kAppTitle）
japanese.AppTitle=Overlay for Gamer（Streamlabs用）
english.AppTitle=Overlay for Gamer for Streamlabs

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[InstallDelete]
; 前の版にだけあったファイルを残さない。設定と追加スキンは %APPDATA% にあるので消えない。
Type: filesandordirs; Name: "{app}\data"
Type: filesandordirs; Name: "{app}\plugin"
Type: filesandordirs; Name: "{app}\licenses"
Type: files; Name: "{app}\*.dll"

[Files]
Source: "{#StagingDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{cm:AppTitle}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{cm:AppTitle}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{cm:AppTitle}}"; Flags: nowait postinstall skipifsilent
; 自動アップデートのとき（src/updater.cpp の launch_pending_update が /RELAUNCH=1 を渡す）
Filename: "{app}\{#AppExe}"; Parameters: "--updated"; Flags: nowait skipifnotsilent; Check: ShouldRelaunch

[Code]
const
  SYNCHRONIZE = $00100000;

function OpenProcess(dwDesiredAccess: DWORD; bInheritHandle: BOOL; dwProcessId: DWORD): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function WaitForSingleObject(hHandle: THandle; dwMilliseconds: DWORD): DWORD;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(hObject: THandle): BOOL;
  external 'CloseHandle@kernel32.dll stdcall';

// /WAITPID=<pid> のアプリが終わるのを待つ。AppMutex の確認はこの後に行われるので、
// 15 秒で終わらなくても、動いているアプリには上書きしない。
function InitializeSetup(): Boolean;
var
  Pid: Integer;
  Proc: THandle;
begin
  Pid := StrToIntDef(ExpandConstant('{param:WAITPID|0}'), 0);
  if Pid > 0 then
  begin
    Proc := OpenProcess(SYNCHRONIZE, False, Pid);
    if Proc <> 0 then
    begin
      WaitForSingleObject(Proc, 15000);
      CloseHandle(Proc);
    end;
  end;
  Result := True;
end;

function ShouldRelaunch(): Boolean;
begin
  Result := ExpandConstant('{param:RELAUNCH|0}') = '1';
end;
