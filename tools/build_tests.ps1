# Build the headless tools. With -Test, build the component first for the
# Preferences resource test (tools/build.ps1 -Platform x64 or Win32).
[CmdletBinding()]
param(
    [ValidateSet('Win32', 'x64')][string]$Platform = 'x64',
    [string]$DekophonySource,
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'build_playback.ps1') -ComponentTests -Platform $Platform `
    -DekophonySource $DekophonySource -Test:$Test
