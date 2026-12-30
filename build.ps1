# Builds build\Release\msimg32.dll and the test programs. Needs Visual Studio
# 2022 or 2026 with C++, and Git.
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -version '[17.0,19.0)' -products * -latest `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 or 2026 with the C++ tools was not found.' }
$major = (& $vswhere -path $vs -property installationVersion).Split('.')[0]
$generator = @{ '17' = 'Visual Studio 17 2022'; '18' = 'Visual Studio 18 2026' }[$major]
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S $PSScriptRoot -B "$PSScriptRoot\build" -G $generator -A x64 "-DCMAKE_GENERATOR_INSTANCE=$vs"
if ($LASTEXITCODE) { throw 'cmake configure failed' }
& $cmake --build "$PSScriptRoot\build" --config Release --target DeckTracker overlay_runner tracker_tests --parallel
if ($LASTEXITCODE) { throw 'build failed' }
Get-Item "$PSScriptRoot\build\Release\msimg32.dll" | Select-Object FullName, Length
