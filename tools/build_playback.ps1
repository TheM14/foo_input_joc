# Standalone engine build. Does not build, deploy or replace the foobar2000 component.
#
#   pwsh -File tools/build_playback.ps1 -Platform x64 -Test
#   pwsh -File tools/build_playback.ps1 -Platform Win32 -DekophonySource D:\src\Dekophony
[CmdletBinding()]
param(
    [ValidateSet('Win32', 'x64')][string]$Platform = 'Win32',
    [string]$DekophonySource,
    [switch]$ComponentTests,
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build\playback-$Platform"
if ($DekophonySource) {
    $DekophonySource = (Resolve-Path -LiteralPath $DekophonySource).Path
    # Never reuse a developer checkout or its CMake cache in a release build.
    $build += '-local'
}

$cmake = (Get-Command cmake.exe -CommandType Application -ErrorAction SilentlyContinue |
    Select-Object -First 1).Source
if (-not $cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $cmake = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.CMake.Project `
            -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' |
            Select-Object -First 1
    }
}
if (-not $cmake) { throw 'Install the Visual Studio C++ CMake tools or put CMake 3.21+ on PATH.' }

& $cmake -S $root -B $build -G 'Visual Studio 17 2022' -A $Platform `
    '-UJOC_AC4IMS_SOURCE_DIR' '-UJOC_AC4AJOC_SOURCE_DIR' `
    "-DJOC_DEKOPHONY_SOURCE_DIR:PATH=$DekophonySource" '-DCMAKE_CONFIGURATION_TYPES=Release' `
    "-DJOC_COMPONENT_TESTS:BOOL=$($ComponentTests.IsPresent)"
if ($LASTEXITCODE) { throw "Playback configuration failed ($LASTEXITCODE)" }

$target = if ($ComponentTests) { 'component_tests' } elseif ($Test) { 'playback_link_test' } else { 'joc_playback' }
& $cmake --build $build --config Release --target $target --parallel
if ($LASTEXITCODE) { throw "Playback build failed ($LASTEXITCODE)" }

if ($Test) {
    $ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
    & $ctest --test-dir $build -C Release --no-tests=error --output-on-failure
    if ($LASTEXITCODE) { throw "Playback test failed ($LASTEXITCODE)" }
}

Write-Host "MSBuild property sheet: $build\lib\Release\DekophonyPlayback.props"
