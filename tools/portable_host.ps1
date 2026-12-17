# Shared by deploy.ps1 and run.ps1. A portable test never changes the
# installation mode of an existing player or operates on a running instance.
function Get-PortableHostExecutable {
    param([string]$TestBed, [string]$Platform)

    $exe = (Get-Item -LiteralPath (Join-Path $TestBed 'foobar2000.exe')).FullName
    if (-not (Test-Path -LiteralPath (Join-Path $TestBed 'portable_mode_enabled') -PathType Leaf)) {
        throw "Expected an existing portable foobar2000 test installation in $TestBed"
    }
    if (Get-Process -Name foobar2000 -ErrorAction SilentlyContinue | Where-Object Path -eq $exe) {
        throw "The test player is running: $exe"
    }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($exe))
    try {
        $reader.BaseStream.Position = 0x3c
        $reader.BaseStream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550) { throw "Invalid PE header in $exe" }
        $machine = $reader.ReadUInt16()
    } finally {
        $reader.Dispose()
    }
    $expected = if ($Platform -eq 'x64') { 0x8664 } else { 0x14c }
    if ($machine -ne $expected) { throw "The player does not match -Platform $Platform in $TestBed" }
    return $exe
}
