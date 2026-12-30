; The installer: finds the game, puts msimg32.dll in its Bin folder, and adds an
; entry to Windows' list of installed apps that takes it out again. It needs no
; administrator rights. package.ps1 compiles it.
#ifndef Version
  #define Version "0.0.0"
#endif

[Setup]
AppId=CIick.DeckTracker
AppName=Deck Tracker for Wizard101
AppVersion={#Version}
AppPublisher=CIick
AppPublisherURL=https://github.com/CIick/DeckTracker
VersionInfoVersion={#Version}
OutputDir=dist
OutputBaseFilename=DeckTrackerSetup
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
PrivilegesRequired=lowest
; {app} is the game's own folder, so the uninstaller is kept elsewhere
DefaultDirName={code:GameFolder}
AppendDefaultDirName=no
DirExistsWarning=no
DisableDirPage=no
DisableWelcomePage=yes
DisableProgramGroupPage=yes
UninstallFilesDir={localappdata}\Programs\DeckTracker
InfoBeforeFile=installer-notes.txt
; never offer to close somebody's game; PrepareToInstall asks them to instead
CloseApplications=no
RestartIfNeededByRun=no

[Messages]
SelectDirLabel3=Setup will add the deck tracker to the Wizard101 in this folder.
SelectDirBrowseLabel=If this is not where your Wizard101 is, click Browse and choose its folder.
FinishedLabelNoIcons=The deck tracker is installed. Start Wizard101 the way you normally do; it appears when a duel starts. If the game is open now, close it and start it again.
FinishedLabel=The deck tracker is installed. Start Wizard101 the way you normally do; it appears when a duel starts. If the game is open now, close it and start it again.

[Files]
Source: "dist\msimg32.dll"; DestDir: "{app}\Bin"; Flags: ignoreversion

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall';
  { a line of the tracker's own log, to tell its DLL from another mod's }
  OurText = 'could not hook Direct3D; no overlay';

function HasGame(Folder: String): Boolean;
begin
  Result := (Folder <> '') and FileExists(AddBackslash(Folder) + 'Bin\WizardGraphicalClient.exe');
end;

{ The folder of a Wizard101 that Windows lists as installed, from KingsIsle or Steam. }
function ListedGame(Root: Integer): String;
var
  Keys: TArrayOfString;
  I: Integer;
  Name, Folder: String;
begin
  Result := '';
  if RegGetSubkeyNames(Root, UninstallKey, Keys) then
    for I := 0 to GetArrayLength(Keys) - 1 do
      if RegQueryStringValue(Root, UninstallKey + '\' + Keys[I], 'DisplayName', Name) and
         (CompareText(Name, 'Wizard101') = 0) and
         RegQueryStringValue(Root, UninstallKey + '\' + Keys[I], 'InstallLocation', Folder) and
         HasGame(Folder) then
      begin
        Result := RemoveBackslashUnlessRoot(Folder);
        Exit;
      end;
end;

function GameFolder(Param: String): String;
begin
  Result := ListedGame(HKCU);
  if Result = '' then Result := ListedGame(HKLM64);
  if Result = '' then Result := ListedGame(HKLM32);
  if Result = '' then Result := ExpandConstant('{commonappdata}\KingsIsle Entertainment\Wizard101');
end;

function NextButtonClick(Page: Integer): Boolean;
var
  Folder: String;
begin
  Result := True;
  if Page <> wpSelectDir then Exit;
  Folder := RemoveBackslashUnlessRoot(WizardForm.DirEdit.Text);
  { choosing Bin itself is fine too }
  if FileExists(AddBackslash(Folder) + 'WizardGraphicalClient.exe') and HasGame(ExtractFileDir(Folder)) then
    WizardForm.DirEdit.Text := ExtractFileDir(Folder)
  else if not HasGame(Folder) then
  begin
    SuppressibleMsgBox('Wizard101 is not in this folder.' + #13#10#13#10 +
      'Choose the folder that has the game''s Bin folder in it. For the Steam version, right-click the game in ' +
      'Steam and choose Manage, then Browse local files.', mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

function CanWrite(Path: String): Boolean;
var
  Stream: TFileStream;
begin
  Result := True;
  try
    Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareDenyNone);
    Stream.Free;
  except
    Result := False;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Dll, Probe: String;
  Content: AnsiString;
begin
  Result := '';
  Dll := ExpandConstant('{app}\Bin\msimg32.dll');
  if FileExists(Dll) then
  begin
    if not LoadStringFromFile(Dll, Content) then
      Result := 'Setup could not read the msimg32.dll that is already in the game''s Bin folder.'
    else if Pos(OurText, Content) = 0 then
      Result := 'Another mod is already using the name msimg32.dll in the game''s Bin folder, and only one can. ' +
        'Nothing was changed. To use the deck tracker, remove the other mod first.'
    else if not CanWrite(Dll) then
      Result := 'The deck tracker is in use. Close every Wizard101 window, then try again.';
    Exit;
  end;
  Probe := ExpandConstant('{app}\Bin\deck-tracker-setup.tmp');
  if SaveStringToFile(Probe, '', False) then
    DeleteFile(Probe)
  else
    Result := 'Windows does not let Setup add files to the game''s Bin folder. You can download msimg32.dll from ' +
      'the same page as this installer and copy it there yourself.';
end;

function InitializeUninstall(): Boolean;
var
  Dll: String;
begin
  Dll := ExpandConstant('{app}\Bin\msimg32.dll');
  Result := not FileExists(Dll) or CanWrite(Dll);
  if not Result then
    SuppressibleMsgBox('The deck tracker is in use. Close every Wizard101 window, then try again.', mbError, MB_OK, IDOK);
end;
