# Builds build\Release\msimg32.dll (needs Visual Studio 2022 or 2026 with C++) and the card
# renderer in build\cards, if you have its source (needs the .NET 10 SDK).
param([string]$CardRenderer = $env:CARD_RENDERER)
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -version '[17.0,19.0)' -products * -latest `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 or 2026 with the C++ tools was not found.' }
$major = (& $vswhere -path $vs -property installationVersion).Split('.')[0]
$generator = @{ '17' = 'Visual Studio 17 2022'; '18' = 'Visual Studio 18 2026' }[$major]
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S "$PSScriptRoot\midas" -B "$PSScriptRoot\build" -G $generator -A x64 "-DCMAKE_GENERATOR_INSTANCE=$vs"
if ($LASTEXITCODE) { throw 'cmake configure failed' }
& $cmake --build "$PSScriptRoot\build" --config Release --target Midas overlay_runner --parallel
if ($LASTEXITCODE) { throw 'build failed' }
Get-Item "$PSScriptRoot\build\Release\msimg32.dll" | Select-Object FullName, Length

if (-not $CardRenderer -or -not (Test-Path "$CardRenderer\src\Wiz.Render.Cli")) {
    Write-Warning 'No card renderer. The tracker works, but hovering shows no card.'
    return
}
Push-Location $CardRenderer # its global.json picks the SDK
try {
    # Everything is written here; the renderer's own folder is only read.
    dotnet publish src\Wiz.Render.Cli\Wiz.Render.Cli.csproj -c Release --nologo -v q `
        --artifacts-path "$PSScriptRoot\build\cards-obj" -o "$PSScriptRoot\build\cards"
    if ($LASTEXITCODE) { throw 'card renderer build failed' }
} finally { Pop-Location }
Get-Item "$PSScriptRoot\build\cards\wiz-render.exe" | Select-Object FullName, Length
