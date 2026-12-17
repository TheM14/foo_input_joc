# Packages the component the way foobar2000 expects to install it.
#
#   pwsh -File tools/package.ps1                 # both architectures
#   pwsh -File tools/package.ps1 -Platform x64
#
# A ".fb2k-component" file is a plain ZIP archive holding the component DLL; the
# user drags it onto foobar2000 (or uses Preferences -> Components -> Install) and
# the installer unpacks it into a subfolder of the profile's user-components.  The
# archive must therefore contain the DLL at its root, and the architecture matters:
# foobar2000 1.6 is 32-bit, 2.x ships both, and a wrong-architecture DLL is
# silently ignored -- so x86 and x64 get separate packages.
#
# Include the installation guides and notices with the single statically linked DLL.
[CmdletBinding()]
param(
    [ValidateSet('Win32', 'x64', 'both')][string]$Platform = 'both',
    [string]$Configuration = 'Release-Static'
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$distDir = Join-Path $projectRoot 'dist'

# The version the component reports comes from main.cpp; read it from the source so
# the package name cannot drift from what foobar2000 shows.
$main = Get-Content (Join-Path $projectRoot 'src\main.cpp') -Raw
if ($main -match '#define\s+JOC_VERSION\s+"([0-9][0-9A-Za-z.+-]*)"') {
    $version = $Matches[1]
} else {
    throw 'Cannot read JOC_VERSION from src/main.cpp'
}

$targets = if ($Platform -eq 'both') { @('Win32', 'x64') } else { @($Platform) }
New-Item -ItemType Directory -Force -Path $distDir | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
$docs = 'README.md', 'README.en.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md'

foreach ($target in $targets) {
    $architecture = if ($target -eq 'Win32') { 'x86' } else { 'x64' }
    Write-Host "building $target ($architecture)..." -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot 'build.ps1') -Platform $target -Configuration $Configuration | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "build failed for $target" }

    $dll = Join-Path $projectRoot "build\$target\foo_input_joc.dll"
    if (-not (Test-Path -LiteralPath $dll)) { throw "missing $dll" }

    $archive = Join-Path $distDir "foo_input_joc-$version-$architecture.fb2k-component"
    $temp = Join-Path $distDir ([IO.Path]::GetRandomFileName())
    try {
        $zip = [IO.Compression.ZipFile]::Open($temp, 'Create')
        try {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $dll, 'foo_input_joc.dll')
            foreach ($name in $docs) {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $projectRoot $name), $name)
            }
        } finally {
            $zip.Dispose()
        }
        Move-Item -LiteralPath $temp -Destination $archive -Force
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
    }
    Write-Host ("  {0}  ({1:N0} bytes)" -f $archive, (Get-Item -LiteralPath $archive).Length) -ForegroundColor Green
    Write-Host ("  sha256={0}" -f (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLower())
}
