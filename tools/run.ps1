# Runs a portable test bed unattended: start it, let it work, exit cleanly, dump the log.
#
#   pwsh -File tools/run.ps1 -TestBed ..\fb2k-test -Play ..\sample.eac3
#   pwsh -File tools/run.ps1 -TestBed D:\fb2k -Platform x64 -Play D:\x.eac3 -WaitSeconds 25
#
# The test bed is an existing portable foobar2000 installation with the component
# deployed into it (tools/deploy.ps1).  Two things this script exists to get right:
#
#   * foobar2000 is closed with /exit, never force-killed.  A force-killed instance
#     leaves <profile>\running behind, and every later start then reports "another
#     foobar2000 instance appears to be running with the same configuration data"
#     and idles without loading any user component.
#   * the component's log is written next to the DLL, so it is read from wherever
#     the component was deployed.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$TestBed,
    [ValidateSet('Win32', 'x64')][string]$Platform = 'Win32',
    [string[]]$Play,
    [int]$WaitSeconds = 15,
    [switch]$KeepRunning
)

$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'portable_host.ps1')
$exe = Get-PortableHostExecutable $TestBed $Platform
$TestBed = Split-Path -Parent $exe

# A leftover "running" marker makes the next start refuse to load components.
$running = Join-Path $TestBed 'profile\running'
if (Test-Path -LiteralPath $running) {
    throw "Check the existing test profile lock before starting: $running"
}

$arguments = @()
# Start-Process joins the array with spaces and quotes nothing itself, so a path with
# a space in it would reach foobar2000 as several arguments and nothing would play --
# silently, which is the worst way for a test bed to fail.
if ($Play) { $arguments += ($Play | ForEach-Object { '"' + $_ + '"' }) }
$start = @{ FilePath = $exe; WorkingDirectory = $TestBed; WindowStyle = 'Hidden' }
if ($arguments.Count) { $start.ArgumentList = $arguments }
$process = Start-Process @start -PassThru
Write-Host "started pid=$($process.Id) $($Play -join ', ')"
Start-Sleep -Seconds $WaitSeconds

if (-not $KeepRunning -and -not $process.HasExited) {
    Start-Process -FilePath $exe -WorkingDirectory $TestBed -ArgumentList '/exit' -WindowStyle Hidden
    if (-not $process.WaitForExit(15000)) {
        throw "Test player did not exit (pid=$($process.Id)). Inspect the test profile and component log."
    }
}

Write-Host '--- component log ---' -ForegroundColor Cyan
$logs = Get-ChildItem $TestBed -Recurse -Filter 'joc_decoder.log' -ErrorAction SilentlyContinue
if (-not $logs) {
    Write-Host 'no joc_decoder.log found: the component never ran' -ForegroundColor Yellow
}
foreach ($log in $logs) {
    Write-Host "# $($log.FullName)"
    Get-Content -LiteralPath $log.FullName
}
