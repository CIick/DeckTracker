# Puts what a release consists of in dist: the installer, the DLL by itself, the
# licences of the code inside it, and checksums. Run build.ps1 first.
param([string]$Version = '0.0.0')
$ErrorActionPreference = 'Stop'
$dist = "$PSScriptRoot\dist"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory $dist | Out-Null
Copy-Item "$PSScriptRoot\build\Release\msimg32.dll" $dist

$deps = "$PSScriptRoot\build\_deps"
$licences = [ordered]@{
    'Deck tracker (GNU GPL, version 3 or later)' = "$PSScriptRoot\LICENSE"
    'Dear ImGui'   = "$deps\imgui-src\LICENSE.txt"
    'Luau'         = "$deps\luau-src\LICENSE.txt"
    'Lua'          = "$deps\luau-src\lua_LICENSE.txt"
    'MinHook'      = "$deps\minhook-src\LICENSE.txt"
    'stb_image'    = "$deps\stb-src\LICENSE"
}
$text = foreach ($name in $licences.Keys) {
    '=' * 78; $name; '=' * 78; ''; Get-Content $licences[$name]; ''
}
Set-Content "$dist\LICENSES.txt" $text

# Inno Setup makes the installer. This exact version is fetched once and kept in
# build; it is not installed on the PC.
$inno = "$PSScriptRoot\build\inno-7.1.1"
if (-not (Test-Path "$inno\ISCC.exe")) {
    $setup = "$PSScriptRoot\build\innosetup.exe"
    Invoke-WebRequest 'https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe' -OutFile $setup
    if ((Get-FileHash $setup).Hash -ne '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0') {
        throw 'The Inno Setup download is not the expected file.'
    }
    $run = Start-Process $setup -Wait -PassThru -ArgumentList '/PORTABLE=1', '/CURRENTUSER', '/VERYSILENT',
        '/SUPPRESSMSGBOXES', '/NORESTART', "/DIR=`"$inno`""
    if ($run.ExitCode) { throw "Inno Setup could not be unpacked ($($run.ExitCode))." }
}
& "$inno\ISCC.exe" /Qp "/DVersion=$Version" "$PSScriptRoot\installer.iss"
if ($LASTEXITCODE) { throw 'The installer could not be made.' }

$sums = Get-ChildItem $dist -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash.ToLower())  $(Split-Path $_.Path -Leaf)" }
Set-Content "$dist\SHA256SUMS.txt" $sums
$sums
