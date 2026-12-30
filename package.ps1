# Puts the committed files, the built DLL and the licences of the code inside it
# in dist\DeckTracker.zip. Run build.ps1 first.
$ErrorActionPreference = 'Stop'
$dist = "$PSScriptRoot\dist"
$folder = "$dist\DeckTracker"
$dll = "$PSScriptRoot\build\Release\msimg32.dll"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory "$folder\build\Release", "$folder\licenses" | Out-Null

git -C $PSScriptRoot archive --format=zip -o "$dist\source.zip" HEAD
if ($LASTEXITCODE) { throw 'git archive failed' }
Expand-Archive "$dist\source.zip" $folder
Remove-Item "$dist\source.zip"

Copy-Item $dll "$folder\build\Release"
$deps = "$PSScriptRoot\build\_deps"
Copy-Item "$deps\imgui-src\LICENSE.txt" "$folder\licenses\imgui.txt"
Copy-Item "$deps\minhook-src\LICENSE.txt" "$folder\licenses\minhook.txt"
Copy-Item "$deps\luau-src\LICENSE.txt" "$folder\licenses\luau.txt"
Copy-Item "$deps\luau-src\lua_LICENSE.txt" "$folder\licenses\lua.txt"

Compress-Archive $folder "$dist\DeckTracker.zip"
Remove-Item $folder -Recurse -Force
Copy-Item $dll $dist
Get-ChildItem $dist -File | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash.ToLower())  $(Split-Path $_.Path -Leaf)" } |
    Set-Content "$dist\SHA256SUMS.txt"
Get-Content "$dist\SHA256SUMS.txt"
