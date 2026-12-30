# Runs dist\DeckTrackerSetup.exe on a pretend game folder: install, update,
# refuse what it should refuse, uninstall. Run package.ps1 first.
$ErrorActionPreference = 'Stop'
$setup = "$PSScriptRoot\..\dist\DeckTrackerSetup.exe"
$built = "$PSScriptRoot\..\dist\msimg32.dll"
$entry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\CIick.DeckTracker_is1'
if (Test-Path $entry) { throw 'The deck tracker is installed on this PC. Uninstall it first, so that the test does not.' }

$root = Join-Path ([IO.Path]::GetTempPath()) "deck tracker test $PID"
$game = "$root\Wizard101"
$dll = "$game\Bin\msimg32.dll"
New-Item -ItemType Directory "$game\Bin", "$root\empty" | Out-Null
Set-Content "$game\Bin\WizardGraphicalClient.exe" 'pretend'
$quiet = '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'

function Invoke-Setup($folder) {
    (Start-Process $setup -Wait -PassThru -ArgumentList ($quiet + "/DIR=`"$folder`"")).ExitCode
}
function Invoke-Uninstall {
    $program = (Get-ItemProperty $entry).UninstallString.Trim('"')
    (Start-Process $program -Wait -PassThru -ArgumentList $quiet).ExitCode
}
function Assert($what, $condition) {
    if (-not $condition) { throw "FAILED: $what" }
    "ok     $what"
}
function Test-Ours { (Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $built).Hash }

try {
    Assert 'refuses a folder without the game' ((Invoke-Setup "$root\empty") -ne 0 -and -not (Test-Path "$root\empty\*"))

    Set-Content $dll 'another mod'
    Assert 'leaves another mod alone' ((Invoke-Setup $game) -ne 0 -and (Get-Content $dll) -eq 'another mod')
    Remove-Item $dll

    Assert 'installs' ((Invoke-Setup $game) -eq 0 -and (Test-Ours))
    Assert 'is listed in Windows' (Test-Path $entry)
    Assert 'adds only the DLL to the game' ((Get-ChildItem $game -Recurse -File).Count -eq 2)

    # an older version: the same DLL with something after its end
    [IO.File]::AppendAllText($dll, 'older')
    Assert 'updates' ((Invoke-Setup $game) -eq 0 -and (Test-Ours))

    # a loaded DLL is what a running game looks like
    Add-Type -Namespace Win -Name Library -MemberDefinition @'
[DllImport("kernel32", CharSet = CharSet.Unicode)] public static extern IntPtr LoadLibraryW(string path);
[DllImport("kernel32")] public static extern bool FreeLibrary(IntPtr library);
'@
    $loaded = [Win.Library]::LoadLibraryW($dll)
    Assert 'the DLL loads' ($loaded -ne [IntPtr]::Zero)
    Assert 'refuses to update while the game is open' ((Invoke-Setup $game) -ne 0)
    Assert 'refuses to uninstall while the game is open' ((Invoke-Uninstall) -ne 0 -and (Test-Path $entry) -and (Test-Ours))
    [Win.Library]::FreeLibrary($loaded) | Out-Null

    Assert 'uninstalls' ((Invoke-Uninstall) -eq 0 -and -not (Test-Path $dll) -and -not (Test-Path $entry))
    Assert 'leaves the game' (Test-Path "$game\Bin\WizardGraphicalClient.exe")
}
finally {
    if ((Test-Path $entry) -and (Get-ItemProperty $entry).InstallLocation -like "$root*") { Invoke-Uninstall | Out-Null }
    Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue
}
