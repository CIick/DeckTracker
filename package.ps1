# Puts what a release consists of in dist: the DLL, the licences of the code
# inside it, and checksums. Run build.ps1 first.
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

$sums = Get-ChildItem $dist -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash.ToLower())  $(Split-Path $_.Path -Leaf)" }
Set-Content "$dist\SHA256SUMS.txt" $sums
$sums
