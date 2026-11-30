[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$StockExe,
    [Parameter(Mandatory)][string]$ModDll,
    [Parameter(Mandatory)][string]$Stage,
    [string]$StandaloneOutput,
    [string]$Zig = 'zig'
)

$ErrorActionPreference = 'Stop'
$patchedPath = Join-Path $Stage 'installer-build.tmp'
$headerPath = Join-Path $Stage 'InstallerPatch.generated.h'
$resourcePath = Join-Path $Stage 'InstallerPayload.generated.rc'
try {
    & (Join-Path $PSScriptRoot 'Build-OptionsMod.ps1') -SourceExe $StockExe -OutputExe $patchedPath -ModDll $ModDll
    $stock = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $StockExe).Path)
    $patched = [IO.File]::ReadAllBytes($patchedPath)
    $prefix = [BitConverter]::ToInt32($stock, ([BitConverter]::ToInt32($stock, 60) + 24 + 128))
    $stockHash = (Get-FileHash -LiteralPath $StockExe).Hash
    $patchedHash = (Get-FileHash -LiteralPath $patchedPath).Hash
    $lines = [Collections.Generic.List[string]]::new()
    $lines.Add("static const char stock_hash[] = `"$stockHash`";")
    $lines.Add("static const char patched_hash[] = `"$patchedHash`";")
    $lines.Add("enum { stock_prefix_size = $prefix, patched_size = $($patched.Length) };")
    $lines.Add('static const struct { size_t offset; unsigned char value; } patch_bytes[] = {')
    for ($index = 0; $index -lt $patched.Length; ++$index) {
        $original = if ($index -lt $prefix) { $stock[$index] } else { 0 }
        if ($patched[$index] -ne $original) {
            $lines.Add("    {$index, $($patched[$index])},")
        }
    }
    $lines.Add('};')
    [IO.File]::WriteAllLines($headerPath, $lines)
    $resource = Join-Path $PSScriptRoot 'WindowsInstaller.rc'
    $output = Join-Path (Split-Path -Parent $ModDll) 'Setup.exe'
    $extra = @()
    if ($StandaloneOutput) {
        $output = $StandaloneOutput
        $items = @((Join-Path $PSScriptRoot 'WindowsInstaller.manifest'),
            $ModDll, (Join-Path $PSScriptRoot 'ProphecyMap.ini'),
            (Join-Path $PSScriptRoot 'keybinds.example.cfg'))
        $ids = '1 24', '101 10', '102 10', '103 10'
        $resources = for ($i = 0; $i -lt $items.Count; ++$i) {
            $resourceFile = Split-Path -Leaf $items[$i]
            $destination = Join-Path $Stage $resourceFile
            if ((Resolve-Path -LiteralPath $items[$i]).Path -ne $destination) {
                Copy-Item -LiteralPath $items[$i] -Destination $destination
            }
            "$($ids[$i]) `"$resourceFile`""
        }
        Set-Content -LiteralPath $resourcePath -Value $resources -Encoding utf8
        $resource = $resourcePath
        $extra = '-DSTANDALONE_INSTALLER', '-lshell32', '-lole32'
    }
    & $Zig cc -target x86-windows-gnu -O2 -Wall -s -municode '-Wl,--subsystem,windows' -I $Stage `
        (Join-Path $PSScriptRoot 'WindowsInstaller.c') $resource -o $output -lbcrypt -luser32 @extra
    if ($LASTEXITCODE -ne 0) { throw "Installer compilation failed with exit code $LASTEXITCODE." }
} finally {
    foreach ($file in $headerPath, $patchedPath, $resourcePath) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}
