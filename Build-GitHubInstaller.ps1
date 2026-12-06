[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$StockExe,
    [string]$Zig = 'zig',
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'build')
)

$ErrorActionPreference = 'Stop'
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'VERSION') -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'VERSION must contain major.minor.patch.' }
$directory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[IO.Directory]::CreateDirectory($directory) | Out-Null
$output = Join-Path $directory "Theocracy-Improvements-Mod-v$version-Setup.exe"
if (Test-Path -LiteralPath $output) { throw "Installer already exists: $output" }

$stage = Join-Path $directory ('.installer-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
try {
    $dll = Join-Path $stage 'TheocracyOptions.dll'
    $setup = Join-Path $stage 'Setup.exe'
    & $Zig cc -target x86-windows-gnu -O2 -Wall -DTHEOCRACY_CAMPAIGN_PREVIEW -shared (Join-Path $PSScriptRoot 'TheocracyOptions.c') -o $dll -luser32 -lbcrypt
    if ($LASTEXITCODE -ne 0) { throw "Mod compilation failed with exit code $LASTEXITCODE." }
    & (Join-Path $PSScriptRoot 'Build-WindowsInstaller.ps1') -StockExe $StockExe `
        -ModDll $dll -Stage $stage -Zig $Zig -StandaloneOutput $setup
    [IO.File]::Move($setup, $output)
    Get-Item -LiteralPath $output
} finally {
    if ((Split-Path -Parent $stage) -eq [IO.Path]::TrimEndingDirectorySeparator($directory)) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
