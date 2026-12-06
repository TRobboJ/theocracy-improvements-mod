[CmdletBinding()]
param(
    [string]$Zig = 'zig',
    [string]$StockExe,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'build')
)

$ErrorActionPreference = 'Stop'
$version = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'VERSION') -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'VERSION must contain major.minor.patch.' }
$changelog = Join-Path $PSScriptRoot 'CHANGELOG.md'
if (!(Select-String -LiteralPath $changelog -Pattern "^## $([regex]::Escape($version))$" -Quiet)) {
    throw "Add a changelog entry for $version before packaging."
}
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[IO.Directory]::CreateDirectory($output) | Out-Null
$archive = Join-Path $output "Theocracy-Improvements-Mod-v$version.zip"
if (Test-Path -LiteralPath $archive) { throw "Package already exists: $archive" }

$stage = Join-Path $output ('.nexus-' + [guid]::NewGuid().ToString('N'))
$mod = Join-Path $stage 'Theocracy Improvements Mod'
[IO.Directory]::CreateDirectory($mod) | Out-Null
try {
    $dll = Join-Path $stage 'TheocracyOptions.dll'
    & $Zig cc -target x86-windows-gnu -O2 -Wall -DTHEOCRACY_CAMPAIGN_PREVIEW -shared (Join-Path $PSScriptRoot 'TheocracyOptions.c') `
        -o $dll -luser32 -lbcrypt
    if ($LASTEXITCODE -ne 0) { throw "Zig failed with exit code $LASTEXITCODE." }
    Copy-Item -LiteralPath $dll -Destination $mod

    $files = @('ProphecyMap.ini', 'keybinds.example.cfg')
    if (!$StockExe) {
        $files += 'Install-OptionsMod.ps1', 'Build-OptionsMod.ps1', 'New-ControlsBackground.ps1'
    }
    foreach ($file in $files) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $mod
    }
    if ($StockExe) {
        & (Join-Path $PSScriptRoot 'Build-WindowsInstaller.ps1') -StockExe $StockExe `
            -ModDll (Join-Path $mod 'TheocracyOptions.dll') -Stage $stage -Zig $Zig
    }
    Copy-Item -LiteralPath $changelog -Destination $stage
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'VERSION') -Destination $stage
    $instructions = if ($StockExe) {
        @"
Theocracy Improvements Mod v$version

Requires the supported Steam Windows release of Theocracy.

1. Close Theocracy. In Steam, open Properties > Installed Files > Browse.
2. Extract the Theocracy Improvements Mod folder beside theocracy-0.6.85.exe.
   If upgrading, merge the folders so your settings and stock backup are kept.
3. Open that mod folder and double-click Setup.exe. Follow the prompt.
4. Launch Theocracy normally through Steam.

Setup verifies and backs up the Steam executable, then patches it locally.
To uninstall, close the game, run Setup.exe again, and choose No when
prompted to restore the stock executable. Your settings and saves are kept.

Enable the optional Prophecy resource overlay in Game Settings.
See CHANGELOG.md for the changes in this release.
"@
    } else {
        @"
Theocracy Improvements Mod v$version

Requires the Steam Windows release of Theocracy and PowerShell 7.
The mod DLL is included. You do not need Zig to install this package.

1. Close the game. In Steam, open Properties > Installed Files > Browse.
2. If upgrading, uninstall your existing mod first using the command below.
3. Extract the Theocracy Improvements Mod folder beside theocracy-0.6.85.exe.
   If upgrading, keep your Options.ini, customized keybinds.cfg, and ProphecyMapOffsets.ini.
4. Open a PowerShell terminal in the game folder and run:

   pwsh -NoProfile -ExecutionPolicy Bypass -File '.\Theocracy Improvements Mod\Install-OptionsMod.ps1'

5. Launch Theocracy. The installer builds the patch from your verified Steam
   executable, backs up the original, and generates the Controls background.

To uninstall, close the game and run this from the game folder:

   pwsh -NoProfile -ExecutionPolicy Bypass -File '.\Theocracy Improvements Mod\Install-OptionsMod.ps1' -Uninstall

The Prophecy campaign map shows resource and generic mission markers. Hover
over an owned province or its marker for details. Edit ProphecyMapOffsets.ini to adjust positions
relative to the native map markers, then restart the game.
See CHANGELOG.md for the changes in this release.
"@
    }
    $instructions | Set-Content -LiteralPath (Join-Path $stage 'README.txt') -Encoding utf8

    $stagedArchive = Join-Path $stage 'package.zip'
    Compress-Archive -LiteralPath @($mod, (Join-Path $stage 'README.txt'),
        (Join-Path $stage 'CHANGELOG.md'), (Join-Path $stage 'VERSION')) -DestinationPath $stagedArchive
    [IO.File]::Move($stagedArchive, $archive)
    Get-Item -LiteralPath $archive
} finally {
    # This directory was created beneath the resolved output path above.
    if ((Split-Path -Parent $stage) -eq [IO.Path]::TrimEndingDirectorySeparator($output)) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
