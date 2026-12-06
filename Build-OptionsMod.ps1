[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$SourceExe,
    [Parameter(Mandatory)][string]$OutputExe,
    [string]$ModDll = (Join-Path $PSScriptRoot 'TheocracyOptions.dll')
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $SourceExe).ProviderPath
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputExe)
if (Test-Path -LiteralPath $output) { throw 'Choose a fresh output path.' }
$stockHash = 'D922D2F114B5EF33A1D2B10B5F1EBEBCE2BFC28D9EC933CD8DB4B7F20E1D78E2'
if ((Get-FileHash -LiteralPath $source).Hash -ne $stockHash) {
    throw 'Unsupported executable. Use the clean build described in SPIKE.md.'
}

[byte[]]$stock = [IO.File]::ReadAllBytes($source)
if (!(Test-Path -LiteralPath $ModDll -PathType Leaf)) { throw 'Missing TheocracyOptions.dll.' }

# The stock executable uses a fixed image base and has no relocation section.
# Discard its certificate overlay from the generated test executable.
$pe = [BitConverter]::ToInt32($stock, 60)
$optional = $pe + 24
$sectionCount = [BitConverter]::ToUInt16($stock, ($pe + 6))
$sections = $optional + [BitConverter]::ToUInt16($stock, ($pe + 20))
$newHeader = $sections + 40 * $sectionCount
$raw = [BitConverter]::ToInt32($stock, ($optional + 128))
$rva = [BitConverter]::ToInt32($stock, ($optional + 56))
$baseAddress = [BitConverter]::ToInt32($stock, ($optional + 28))
$rawSize = [BitConverter]::ToInt32($stock, ($optional + 36))
$virtualSize = [BitConverter]::ToInt32($stock, ($optional + 32))

$patched = [byte[]]::new($raw + $rawSize)
[Array]::Copy($stock, $patched, $raw)
function Set-Int32([int]$At, [int]$Value) {
    [BitConverter]::GetBytes($Value).CopyTo($patched, $At)
}
[BitConverter]::GetBytes([uint16]($sectionCount + 1)).CopyTo($patched, ($pe + 6))
Set-Int32 ($optional + 56) ($rva + $virtualSize)
Set-Int32 ($optional + 64) 0
Set-Int32 ($optional + 128) 0
Set-Int32 ($optional + 132) 0
[Text.Encoding]::ASCII.GetBytes('.topt').CopyTo($patched, $newHeader)
Set-Int32 ($newHeader + 8) $rawSize
Set-Int32 ($newHeader + 12) $rva
Set-Int32 ($newHeader + 16) $rawSize
Set-Int32 ($newHeader + 20) $raw
Set-Int32 ($newHeader + 36) 0xE0000060
$shared = $baseAddress + $rva + 0xf00
Set-Int32 ($raw + 0xf04) 100
Set-Int32 ($raw + 0xf08) 100

foreach ($axis in @(
    @{ Hook = 0x166442; Offset = 0; Position = 0x23 },
    @{ Hook = 0x166457; Offset = 64; Position = 0x27 }
)) {
    # .text uses identical raw and virtual offsets in this build.
    $hook = $axis.Hook
    $offset = $axis.Offset
    $remainderAddress = $shared + 12 + (4 * ($offset / 64))
    $code = [Collections.Generic.List[byte]]::new()
    # mov edx,[edi]; push eax; push ecx; mov eax,edx; imul eax,[mouse_percent]
    $code.AddRange([byte[]](0x8B,0x17,0x50,0x51,0x89,0xD0,0x0F,0xAF,0x05))
    $code.AddRange([BitConverter]::GetBytes([int]($shared + 4)))
    # add eax,[remainder]; cdq; mov ecx,100; idiv ecx
    $code.AddRange([byte[]](0x03,0x05))
    $code.AddRange([BitConverter]::GetBytes([int]$remainderAddress))
    $code.AddRange([byte[]](0x99,0xB9,100,0,0,0,0xF7,0xF9))
    # mov [remainder],edx; mov edx,eax; pop ecx; pop eax
    $code.AddRange([byte[]](0x89,0x15))
    $code.AddRange([BitConverter]::GetBytes([int]$remainderAddress))
    $code.AddRange([byte[]](0x89,0xC2,0x59,0x58))
    # Replay the original position load and resume at the next instruction.
    $code.AddRange([byte[]](0x8B,0x46,$axis.Position,0xE9))
    $code.AddRange([BitConverter]::GetBytes(
        [int](($hook + 5) - ($rva + $offset + $code.Count + 4))))
    $code.CopyTo($patched, ($raw + $offset))
    $patched[$hook] = 0xE9
    Set-Int32 ($hook + 1) (($rva + $offset) - ($hook + 5))
}




function Install-Hook([int]$Hook, [int]$Length, [int]$Offset,
                      [Collections.Generic.List[byte]]$Code) {
    $Code.Add(0xE9)
    $Code.AddRange([BitConverter]::GetBytes(
        [int](($Hook + $Length) - ($rva + $Offset + $Code.Count + 4))))
    $Code.CopyTo($patched, ($raw + $Offset))
    $patched[$Hook] = 0xE9
    Set-Int32 ($Hook + 1) (($rva + $Offset) - ($Hook + 5))
    for ($i = 5; $i -lt $Length; $i++) { $patched[$Hook + $i] = 0x90 }
}

# Preserve the stock imports and append the mod DLL to the loader's list.
$oldImportRva = [BitConverter]::ToInt32($stock, ($optional + 104))
# In this stock build the descriptors are in the last section (.rsrc).
$lastHeader = $newHeader - 40
$oldImports = $oldImportRva - [BitConverter]::ToInt32($stock, ($lastHeader + 12)) +
    [BitConverter]::ToInt32($stock, ($lastHeader + 20))
$importOffset = 0x500
$newImports = $raw + $importOffset
$at = 0
while ([BitConverter]::ToInt32($stock, ($oldImports + $at + 12)) -ne 0) {
    [Array]::Copy($stock, ($oldImports + $at), $patched, ($newImports + $at), 20)
    $at += 20
}
$moduleName = 0x800
$symbolName = 0x900
$lookupTable = 0xc00
$addressTable = 0xc50
$modulePath = 'Theocracy Improvements Mod\TheocracyOptions.dll'
[Text.Encoding]::ASCII.GetBytes($modulePath).CopyTo($patched, ($raw + $moduleName))
[Text.Encoding]::ASCII.GetBytes('TheocracyOptions').CopyTo($patched, ($raw + $symbolName + 2))
$cameraSymbol = 0x960
[Text.Encoding]::ASCII.GetBytes('TheocracyCameraHeld').CopyTo($patched, ($raw + $cameraSymbol + 2))
Set-Int32 ($raw + $lookupTable + 12) ($rva + $cameraSymbol)
Set-Int32 ($raw + $addressTable + 12) ($rva + $cameraSymbol)
$keySymbol = 0x940
[Text.Encoding]::ASCII.GetBytes('TheocracyKeyEvent').CopyTo($patched, ($raw + $keySymbol + 2))
Set-Int32 ($raw + $lookupTable + 8) ($rva + $keySymbol)
Set-Int32 ($raw + $addressTable + 8) ($rva + $keySymbol)
$menuSymbol = 0x920
[Text.Encoding]::ASCII.GetBytes('TheocracyMenuAction').CopyTo($patched, ($raw + $menuSymbol + 2))
Set-Int32 ($raw + $lookupTable + 4) ($rva + $menuSymbol)
Set-Int32 ($raw + $addressTable + 4) ($rva + $menuSymbol)
Set-Int32 ($raw + $lookupTable) ($rva + $symbolName)
Set-Int32 ($raw + $addressTable) ($rva + $symbolName)
Set-Int32 ($newImports + $at) ($rva + $lookupTable)
Set-Int32 ($newImports + $at + 12) ($rva + $moduleName)
Set-Int32 ($newImports + $at + 16) ($rva + $addressTable)
Set-Int32 ($optional + 104) ($rva + $importOffset)
Set-Int32 ($optional + 108) ($at + 40)

$code = [Collections.Generic.List[byte]]::new()
# Move Credits and Intro down one normal row before the stock registration.
foreach ($displacement in 0x380, 0x540) {
    $code.AddRange([byte[]](0x83,0x84,0x24))
    $code.AddRange([BitConverter]::GetBytes([int]$displacement))
    $code.Add(30)
}
$code.AddRange([byte[]]$stock[0x0adf7c..0x0adf82])
Install-Hook 0x0adf7c 7 0x420 $code

$menuIat = [BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + 4))
$code = [Collections.Generic.List[byte]]::new()
# pushfd; pushad; compute the three controls from the stock menu's stack.
$code.AddRange([byte[]](0x9C,0x60))
foreach ($displacement in 0x378,0x29c,0xc0) {
    $code.AddRange([byte[]](0x8D,0x84,0x24))
    $code.AddRange([BitConverter]::GetBytes([int]$displacement))
    $code.Add(0x50)
}
$code.AddRange([byte[]](0x6A,0,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x61,0x9D))
$code.AddRange([byte[]]$stock[0x0ae030..0x0ae035])
Install-Hook 0x0ae030 6 0x100 $code

$code = [Collections.Generic.List[byte]]::new()
# Commands 12 through 48 are reserved for mod title controls. Pass their
# original IDs to the DLL. A nonzero result is a stock menu selection
# returned through the normal title teardown, as when the player clicks Load.
$titleDispatchStub = 0x460
$titleLoadStub = 0x4b0
$code.AddRange([byte[]](0x66,0x83,0xF8,0x0C,0x72,0))
$belowModCommands = $code.Count - 1
$code.AddRange([byte[]](0x66,0x83,0xF8,0x30,0x77,0))
$aboveModCommands = $code.Count - 1
$code.AddRange([byte[]](0x9C,0x60,0x0F,0xB7,0xC0,
    0x6A,0,0x6A,0,0x6A,0,0x50,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x85,0xC0,0x74,0))
$keepTitleOpen = $code.Count - 1
# Replace pushad's saved EDI with the selection returned by the DLL.
$code.AddRange([byte[]](0x89,0x04,0x24,0x61,0x9D,0xE9))
$code.AddRange([BitConverter]::GetBytes([int](0x0ae19c - ($rva + $titleDispatchStub + $code.Count + 4))))
$code[$keepTitleOpen] = [byte]($code.Count - $keepTitleOpen - 1)
$code.AddRange([byte[]](0x61,0x9D,0xE9))
$code.AddRange([BitConverter]::GetBytes([int](0x0ae150 - ($rva + $titleDispatchStub + $code.Count + 4))))
# Replay the original compare and jump on above-or-equal.
$code[$belowModCommands] = [byte]($code.Count - $belowModCommands - 1)
$code[$aboveModCommands] = [byte]($code.Count - $aboveModCommands - 1)
$code.AddRange([byte[]](0x66,0x83,0xF8,0x0C,0x0F,0x83))
$code.AddRange([BitConverter]::GetBytes([int](0x0ae150 - ($rva + $titleDispatchStub + $code.Count + 4))))
if ($titleDispatchStub + $code.Count + 5 -gt $titleLoadStub) {
    throw 'Title dispatch exceeds its reserved space.'
}
Install-Hook 0x0ae13e 6 $titleDispatchStub $code

# Load consumes an optional catalog path once. With no selection, the same
# native loader receives its original null argument and opens the stock slots.
$titleLoadSite = 0x093f7d
if ([Convert]::ToHexString($stock[$titleLoadSite..($titleLoadSite + 8)]) -ne '6A006A00E8DAE6FFFF') {
    throw 'Unexpected stock title Load call.'
}
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x6A,0,0x6A,0,0x6A,0,0x6A,4,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x6A,0,0x50,0xE8))
$code.AddRange([BitConverter]::GetBytes([int](0x092660 - ($rva + $titleLoadStub + $code.Count + 4))))
# Once the loader has returned, initialize a new editor draft before
# the Realm starts handling input. Preserve the native result and arguments.
$code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x6A,0,0x6A,25,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x61,0x9D))
if ($titleLoadStub + $code.Count + 5 -gt $importOffset) {
    throw 'Title Load hook exceeds its reserved space.'
}
Install-Hook $titleLoadSite 9 $titleLoadStub $code

# Campaign rules gate both mission initialization and province entry.
foreach ($missionHook in @(
    @{Slot=1; Site=0x0b27e0; Stub=0x280; Stock='B0016A0088412D'; Skip=0},
    @{Slot=1; Site=0x0b030a; Stub=0x2c0; Stock='8B56048B4A04'; Skip=0x0b04d3},
    @{Slot=8; Site=0x0b0e5d; Stub=0x080; Stock='8B4E048B4920'; Skip=0x0b0e9c},
    @{Slot=8; Site=0x0b0426; Stub=0x0c0; Stock='8B46048B4820'; Skip=0x0b04d3}
)) {
    $original = [Convert]::FromHexString($missionHook.Stock)
    $last = $missionHook.Site + $original.Length - 1
    if ([Convert]::ToHexString($stock[$missionHook.Site..$last]) -ne $missionHook.Stock) {
        throw 'Unexpected stock mission instructions.'
    }
    $code = [Collections.Generic.List[byte]]::new()
    $code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x6A,$missionHook.Slot,0x6A,6,0xFF,0x15))
    $code.AddRange($menuIat)
    $code.AddRange([byte[]](0x83,0xC4,0x10,0x85,0xC0,0x74,0))
    $stockBranch = $code.Count - 1
    $code.AddRange([byte[]](0x61,0x9D))
    if ($missionHook.Skip) {
        $code.Add(0xE9)
        $code.AddRange([BitConverter]::GetBytes(
            [int]($missionHook.Skip - ($rva + $missionHook.Stub + $code.Count + 4))))
    } else {
        $code.Add(0xC3)
    }
    $code[$stockBranch] = [byte]($code.Count - $stockBranch - 1)
    $code.AddRange([byte[]](0x61,0x9D))
    $code.AddRange($original)
    if ($code.Count + 5 -gt 0x40) { throw 'Mission hook exceeds its reserved space.' }
    if (@($patched[($raw + $missionHook.Stub)..($raw + $missionHook.Stub + $code.Count + 4)] |
            Where-Object { $_ -ne 0 }).Count) { throw 'Mission hook overlaps existing mod data.' }
    Install-Hook $missionHook.Site $original.Length $missionHook.Stub $code
}

# Before allocating a replacement road, let a custom campaign preserve
# a deliberately closed native road slot. Stock loads take the original path.
$roadRebuildSite = 0x119df7
$roadRebuildStub = 0x240
if ([Convert]::ToHexString($stock[$roadRebuildSite..($roadRebuildSite + 6)]) -ne '6A44E812310500') {
    throw 'Unexpected stock replacement road allocation.'
}
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x56,0x6A,23,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x85,0xC0,0x74,0))
$stockRoad = $code.Count - 1
$code.AddRange([byte[]](0x61,0x9D,0x8B,0x0D,0x90,0xA7,0x6B,0,0xE9))
$code.AddRange([BitConverter]::GetBytes([int](0x119f29 - ($rva + $roadRebuildStub + $code.Count + 4))))
$code[$stockRoad] = [byte]($code.Count - $stockRoad - 1)
$code.AddRange([byte[]](0x61,0x9D,0x6A,0x44,0xE8))
$code.AddRange([BitConverter]::GetBytes([int](0x16cf10 - ($rva + $roadRebuildStub + $code.Count + 4))))
if ($code.Count + 5 -gt 0x40 -or @($patched[($raw + $roadRebuildStub)..($raw + $roadRebuildStub + $code.Count + 4)] |
        Where-Object { $_ -ne 0 }).Count) { throw 'Replacement road hook exceeds its reserved space.' }
Install-Hook $roadRebuildSite 7 $roadRebuildStub $code

# Skip cinema playback while the Start Fresh editor enters its first Realm.
# Ordinary Prophecy starts and later mission playback keep the native path.
$campaignMovieStub = 0x600
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x6A,0,0x6A,24,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x85,0xC0,0x74,0))
$playMovie = $code.Count - 1
$code.AddRange([byte[]](0x61,0x9D,0xB8,1,0,0,0,0xC3))
$code[$playMovie] = [byte]($code.Count - $playMovie - 1)
$campaignMovieSite = 0x07e980
if ([Convert]::ToHexString($stock[$campaignMovieSite..($campaignMovieSite + 5)]) -ne '83EC24535556') {
    throw 'Unexpected stock movie playback entry.'
}
$code.AddRange([byte[]](0x61,0x9D))
$code.AddRange([byte[]]$stock[$campaignMovieSite..($campaignMovieSite + 5)])
if ($code.Count + 5 -gt 0x40 -or @($patched[($raw + $campaignMovieStub)..($raw + $campaignMovieStub + $code.Count + 4)] |
        Where-Object { $_ -ne 0 }).Count) { throw 'Start Fresh movie hook overlaps existing mod data.' }
Install-Hook $campaignMovieSite 6 $campaignMovieStub $code

$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x6A,0,0x6A,2,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x61,0x9D))
$code.AddRange([byte[]]$stock[0x0ae19c..0x0ae1a1])
if (0x3c0 + $code.Count + 5 -gt 0x3e0) { throw 'Title teardown exceeds its reserved space.' }
Install-Hook 0x0ae19c 6 0x3c0 $code

# Move the stock CD Tracks label along with its gem.
Set-Int32 0x0c76c1 228

# Add mod controls at the end of the stock Game Settings constructor.
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0x6A,0,0x6A,0,0x56,0x6A,3,0xFF,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xC4,0x10,0x61,0x9D))
$code.AddRange([byte[]]$stock[0x0c6f6c..0x0c6f71])
Install-Hook 0x0c6f6c 6 0x180 $code

# Transform keyboard events before the game updates held state and dispatches them.
$keyIat = [BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + 8))
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0x56,0x57,0xFF,0x15))
$code.AddRange($keyIat)
$code.AddRange([byte[]](0x83,0xC4,0x08,0x61,0x9D))
$code.AddRange([byte[]]$stock[0x14fb65..0x14fb6a])
Install-Hook 0x14fb65 6 0x1c0 $code

# Reuse the stock held-key call ABI at the eight map panning queries.
$cameraOffset = 0x220
$cameraIat = $baseAddress + $rva + $addressTable + 12
$code = [Collections.Generic.List[byte]]::new()
# push ecx; push [esp+8]; call [camera IAT]; add esp,8; ret 4
$code.AddRange([byte[]](0x51,0xFF,0x74,0x24,8,0xFF,0x15))
$code.AddRange([BitConverter]::GetBytes([int]$cameraIat))
$code.AddRange([byte[]](0x83,0xC4,8,0xC2,4,0))
$code.CopyTo($patched, ($raw + $cameraOffset))
foreach ($site in 0x0dd23e,0x0dd27b,0x0dd2b7,0x0dd2fc,0x121864,0x121890,0x1218bb,0x1218e5) {
    $target = $site + 5 + [BitConverter]::ToInt32($stock, ($site + 1))
    if ($stock[$site] -ne 0xe8 -or $target -ne 0x04f330) {
        throw ('Unexpected held-key call at RVA 0x{0:X}' -f $site)
    }
    Set-Int32 ($site + 1) (($rva + $cameraOffset) - ($site + 5))
}

# Skip only the startup movie batch. The Intro menu command has a separate call.
# Its original caller cleans up the last movie's four arguments at 0x93DD9.
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9C,0x60,0xFF,0x15)) # pushfd; pushad; call [IAT]
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable)))
$code.AddRange([byte[]](0x85,0xC0,0x74,0x0A)) # test eax,eax; jz stock sequence
$code.AddRange([byte[]](0x61,0x9D,0x83,0xEC,0x10,0xE9))
$code.AddRange([BitConverter]::GetBytes([int](0x93DD2 - ($rva + 0x380 + $code.Count + 4))))
$code.AddRange([byte[]](0x61,0x9D))
$code.AddRange([byte[]]$stock[0x93D6C..0x93D73])
Install-Hook 0x93D6C 8 0x380 $code

# Route the province world pass and its local mouse coordinates through the mod.
$zoomImports = @(
    @{ Name = 'TheocracyZoomDraw'; Symbol = 0x9c0; Offset = 0xb00; Index = 16 },
    @{ Name = 'TheocracyZoomPoint'; Symbol = 0x9e0; Offset = 0xb40; Index = 20 },
    @{ Name = 'TheocracyZoomWheel'; Symbol = 0xa00; Offset = 0xb80; Index = 24 }
    @{ Name = 'TheocracyFocusLocation'; Symbol = 0xa20; Offset = 0xd00; Index = 28 }
    @{ Name = 'TheocracyRecallGroup'; Symbol = 0xa40; Offset = 0xd40; Index = 32 }
)
foreach ($entry in $zoomImports) {
    [Text.Encoding]::ASCII.GetBytes($entry.Name).CopyTo($patched, ($raw + $entry.Symbol + 2))
    Set-Int32 ($raw + $lookupTable + $entry.Index) ($rva + $entry.Symbol)
    Set-Int32 ($raw + $addressTable + $entry.Index) ($rva + $entry.Symbol)
}
function Install-CallRedirect([int]$Site, [int]$StockTarget, [int]$Offset) {
    if ($stock[$Site] -ne 0xe8 -or
        ($Site + 5 + [BitConverter]::ToInt32($stock, ($Site + 1))) -ne $StockTarget) {
        throw ('Unexpected call at RVA 0x{0:X}' -f $Site)
    }
    Set-Int32 ($Site + 1) (($rva + $Offset) - ($Site + 5))
}

# The stock slot formatter keeps its small relative-path buffer. Substitute
# a revision path when the stream is constructed, before it opens the file.
foreach ($route in @(
    @{ Action=20; Stub=0x300; Sites=@(0x09351b,0x093817,0x09388a) }
)) {
    $code = [Collections.Generic.List[byte]]::new()
    # Save the thiscall receiver, translate its path argument, then tail call.
    $code.AddRange([byte[]](0x51,0x6a,0,0x6a,0,0xff,0x74,0x24,0x10,0x6a,$route.Action,0xff,0x15))
    $code.AddRange($menuIat)
    $code.AddRange([byte[]](0x83,0xc4,0x10,0x59,0x89,0x44,0x24,4,0xe9))
    $code.AddRange([BitConverter]::GetBytes([int](0x0420e0 - ($rva + $route.Stub + $code.Count + 4))))
    if ($code.Count -gt 0x40) { throw 'Campaign save stream hook exceeds its reserved space.' }
    $code.CopyTo($patched, ($raw + $route.Stub))
    foreach ($site in $route.Sites) {
        Install-CallRedirect $site 0x0420e0 $route.Stub
    }
}

# Rewrite the writer's filename argument so both the stream and the stock
# error cleanup point at the staging file, never the committed slot.
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x9c,0x60,0x6a,0,0x6a,0,0xff,0xb4,0x24,0xd0,4,0,0,0x6a,21,0xff,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xc4,0x10,0x89,0x84,0x24,0xc8,4,0,0,0x61,0x9d))
$code.AddRange([byte[]]$stock[0x0928f0..0x0928f6])
Install-Hook 0x0928f0 7 0x340 $code

# The native writer has already destroyed the stream here. On publication
# failure return false through its epilogue, with no retry or slot removal.
$saveResultStub = 0x3e0
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x60,0x6a,0,0x6a,0,0xff,0xb4,0x24,0xcc,4,0,0,0x6a,22,0xff,0x15))
$code.AddRange($menuIat)
$code.AddRange([byte[]](0x83,0xc4,0x10,0x85,0xc0,0x74,0x09,0x31,0xc0,0x89,0x44,0x24,0x10,0x61,0xeb,0x05,
    0x61,0x84,0xdb,0x74,0x05,0xe9))
$code.AddRange([BitConverter]::GetBytes([int](0x092b51 - ($rva + $saveResultStub + $code.Count + 4))))
$code.Add(0xe9)
$code.AddRange([BitConverter]::GetBytes([int](0x0928f0 - ($rva + $saveResultStub + $code.Count + 4))))
if ($saveResultStub + $code.Count + 5 -gt 0x420) {
    throw 'Campaign save result hook exceeds its reserved space.'
}
Install-Hook 0x092b13 9 $saveResultStub $code

foreach ($index in 0,1) {
    $entry = $zoomImports[$index]
    $code = [Collections.Generic.List[byte]]::new()
    # Duplicate thiscall arguments in cdecl order and return with stock cleanup.
    if ($index -eq 0) { $code.AddRange([byte[]](0xff,0x74,0x24,8)) }
    $code.AddRange([byte[]](0xff,0x74,0x24,(4 + 4 * (1 - $index)),0x51,0xff,0x15))
    $code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $entry.Index)))
    $code.AddRange([byte[]](0x83,0xc4,(12 - 4 * $index),0xc2,(8 - 4 * $index),0))
    $code.CopyTo($patched, ($raw + $entry.Offset))
}
Install-CallRedirect 0xfa687 0xd5240 0xb00
# Suppress world-pointer input and queued gameplay commands in a draft province.
# The native queue still frees each record and handles its tick markers.
foreach ($hook in @(
    @{Site=0xfa7be; Target=0xd9670; Stub=0x140; Cleanup=12},
    @{Site=0x73246; Target=0xd7ed0; Stub=0x160; Cleanup=4},
    @{Site=0x73260; Target=0xd8f40; Stub=0x200; Cleanup=4}
)) {
    $code = [Collections.Generic.List[byte]]::new()
    $code.AddRange([byte[]](0x60,0x6A,0,0x6A,0,0x51,0x6A,26,0xFF,0x15))
    $code.AddRange($menuIat)
    $code.AddRange([byte[]](0x83,0xC4,0x10,0x85,0xC0,0x74,4,0x61,0xC2,$hook.Cleanup,0,0x61,0xE9))
    $code.AddRange([BitConverter]::GetBytes([int]($hook.Target - ($rva + $hook.Stub + $code.Count + 4))))
    $start = $raw + $hook.Stub
    if ($code.Count -gt 0x20 -or @($patched[$start..($start + $code.Count - 1)] |
            Where-Object { $_ -ne 0 }).Count) { throw 'Campaign input hook overlaps existing mod data.' }
    $code.CopyTo($patched, $start)
    Install-CallRedirect $hook.Site $hook.Target $hook.Stub
}
# Route hover/cursor updates through the same viewport transform as clicks.
foreach ($site in 0xfa573,0xfa772,0xfa7a7,0xfa851,0xfa881,0xfa8ad,0xfa94c) {
    Install-CallRedirect $site 0x14f160 0xb40
}
$code = [Collections.Generic.List[byte]]::new()
# DirectInput mouse Z offset is 8. Preserve the stock switch and event loop.
$code.AddRange([byte[]](0x8b,0x47,0xfc,0x83,0xf8,8,0x75,0x0d,0x9c,0x60,0xff,0x37,0xff,0x15))
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + 24)))
$code.AddRange([byte[]](0x83,0xc4,4,0x61,0x9d,0x83,0xf8,0x0e))
$code[7] = 15
Install-Hook 0x1663a7 6 0xb80 $code
foreach ($index in 3,4) {
    $entry = $zoomImports[$index]
    # Wrap a thiscall with two stack arguments in the matching cdecl export.
    $code = [Collections.Generic.List[byte]]::new()
    $code.AddRange([byte[]](0xff,0x74,0x24,8,0xff,0x74,0x24,8,0x51,0xff,0x15))
    $code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $entry.Index)))
    $code.AddRange([byte[]](0x83,0xc4,12,0xc2,8,0))
    $code.CopyTo($patched, ($raw + $entry.Offset))
}
Install-CallRedirect 0xfaa64 0xdd170 0xd00
Install-CallRedirect 0xd7f23 0xc8c70 0xd40
foreach ($hook in @(
    @{Name='TheocracyProbeWait'; Symbol=0xa60; Index=36; Site=0xd5cf3; Target=0x15b9e0; Stub=0xd80},
    @{Name='TheocracyProbePresent'; Symbol=0xa80; Index=40; Site=0xf90d9; Target=0x14f3e0; Stub=0xdc0},
    @{Name='TheocracyProbeFlip'; Symbol=0xaa0; Index=44; Site=0x150237; Target=0x14b4a0; Stub=0xe00},
    @{Name='TheocracyFrameDrawCursor'; Symbol=0xac0; Index=48; Site=0x15022b; Target=0x163590; Stub=0xe40},
    @{Name='TheocracyFrameRestoreCursor'; Symbol=0xae0; Index=52; Site=0x150266; Target=0x1635d0; Stub=0xe80},
    @{Name='TheocracyFrameRefreshCursor'; Symbol=0x980; Index=56; Site=0x14f6a1; Target=0x163670; Stub=0xec0}
)){
    [Text.Encoding]::ASCII.GetBytes($hook.Name).CopyTo($patched, ($raw+$hook.Symbol+2))
    Set-Int32 ($raw+$lookupTable+$hook.Index) ($rva+$hook.Symbol)
    Set-Int32 ($raw+$addressTable+$hook.Index) ($rva+$hook.Symbol)
    $iat=[BitConverter]::GetBytes([int]($baseAddress+$rva+$addressTable+$hook.Index))
    $code=[Collections.Generic.List[byte]]::new()
    if ($hook.Index -eq 36) {
        $code.AddRange([byte[]](0xff,0x25))
        $code.AddRange($iat)
    } else {
        $code.AddRange([byte[]](0x51,0xff,0x15))
        $code.AddRange($iat)
        $code.AddRange([byte[]](0x83,0xc4,4,0xc3))
    }
    $code.CopyTo($patched, ($raw+$hook.Stub))
    Install-CallRedirect $hook.Site $hook.Target $hook.Stub
}
$provinceModeSymbol = 0x840
$provinceModeIndex = 60
[Text.Encoding]::ASCII.GetBytes('TheocracyProvinceMode').CopyTo($patched, ($raw + $provinceModeSymbol + 2))
Set-Int32 ($raw + $lookupTable + $provinceModeIndex) ($rva + $provinceModeSymbol)
Set-Int32 ($raw + $addressTable + $provinceModeIndex) ($rva + $provinceModeSymbol)
$provinceModeStub = 0xbc0
$code = [Collections.Generic.List[byte]]::new()
for ($argument = 0; $argument -lt 3; ++$argument) {
    $code.AddRange([byte[]](0xff,0x74,0x24,12))
}
$code.AddRange([byte[]](0x51,0xff,0x15))
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $provinceModeIndex)))
$code.AddRange([byte[]](0x83,0xc4,16,0xc2,12,0))
$code.CopyTo($patched, ($raw + $provinceModeStub))
Install-CallRedirect 0x94454 0x94cf0 $provinceModeStub

# Keep rendering building overlays on interpolated frames, while leaving
# frame advancement and loop delays to the original province paint pass.
foreach ($animation in @(
    @{Site=0x6a7a4; Length=6; Stub=0xee0},
    @{Site=0x6a7ec; Length=6; Stub=0xcb8},
    @{Site=0x6a88f; Length=5; Stub=0xcd8}
)) {
    $code = [Collections.Generic.List[byte]]::new()
    $code.AddRange([byte[]](0x83,0x3d))
    $code.AddRange([BitConverter]::GetBytes([int]($shared + 20)))
    $code.AddRange([byte[]](0x00,0x0f,0x85))
    $code.AddRange([BitConverter]::GetBytes([int](0x6a8c2 - ($rva + $animation.Stub + 13))))
    $code.AddRange([byte[]]$stock[$animation.Site..($animation.Site + $animation.Length - 1)])
    # The import address table, including its terminator, ends before 0xca4.
    if ($animation.Stub -lt 0xca4 -or $animation.Stub + $code.Count + 5 -gt 0xf00) {
        throw 'Animation stub overlaps reserved mod data.'
    }
    Install-Hook $animation.Site $animation.Length $animation.Stub $code
}
# The tick-driven drag endpoint starts in viewport coordinates, just like
# the button event. Map both into the same world sample before comparing.
$dragSite = 0xdd6d1
$dragStub = 0x880
$dragSymbol = 0x860
$dragIndex = 64
[Text.Encoding]::ASCII.GetBytes('TheocracyDragPoint').CopyTo($patched, ($raw + $dragSymbol + 2))
Set-Int32 ($raw + $lookupTable + $dragIndex) ($rva + $dragSymbol)
Set-Int32 ($raw + $addressTable + $dragIndex) ($rva + $dragSymbol)
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0x60,0x51,0x57,0x56,0xff,0x15)) # Save registers; push y, x, province.
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $dragIndex)))
$code.AddRange([byte[]](0x83,0xc4,12,0x89,0x04,0x24,0x89,0x54,0x24,24,0x61))
$code.AddRange([byte[]]$stock[$dragSite..($dragSite + 4)])
Install-Hook $dragSite 5 $dragStub $code

# Compact only after the campaign writer and its explicit stream close succeed.
$saveCloseStub = 0x8c0
$saveCompactSymbol = 0x8a0
$saveCompactIndex = 68
[Text.Encoding]::ASCII.GetBytes('TheocracyCompactSave').CopyTo($patched, ($raw + $saveCompactSymbol + 2))
Set-Int32 ($raw + $lookupTable + $saveCompactIndex) ($rva + $saveCompactSymbol)
Set-Int32 ($raw + $addressTable + $saveCompactIndex) ($rva + $saveCompactSymbol)
$code = [Collections.Generic.List[byte]]::new()
$code.Add(0xe8)
$code.AddRange([BitConverter]::GetBytes([int](0x14a260 - ($rva + $saveCloseStub + 5))))
$code.AddRange([byte[]](0x9c,0x84,0xc0,0x74,22,0x84,0xdb,0x74,18,0x60))
$code.AddRange([byte[]](0xff,0xb4,0x24,0xc8,0x04,0,0,0xff,0x15))
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $saveCompactIndex)))
$code.AddRange([byte[]](0x83,0xc4,4,0x61,0x9d))
Install-Hook 0x92afa 5 $saveCloseStub $code

# Hospital tier 2 uses the ordinary birth threshold in both province paths.
# Tier 3 keeps the stock 5476 threshold (7120 / 5476 is approximately 1.30).
Set-Int32 0x0D69E7 0x005D8698
Set-Int32 0x0D6D6B 0x005D8698

# Both medium-hospital cost initializers read the same stock stone setting.
# Keep the six-byte instruction footprint and load 72 stone into the same
# registers instead of reading the stock value of 120 from selap.txt.
([byte[]]@(0xBA, 72, 0, 0, 0, 0x90)).CopyTo($patched, 0x01C4F4)
([byte[]]@(0xB9, 72, 0, 0, 0, 0x90)).CopyTo($patched, 0x01C616)

# Fields of Life can retain faction 6 alongside its faction-7 owner
# after the scripted mission. The battle engine has one AI slot.
# Leave both rosters intact and defer that slot to the live owner.
$fieldsBattleSite = 0x0486A6
$fieldsBattleStub = 0x720
$fieldsNextRoster = 0x0486FF
$fieldsStockCheck = 0x0486AF
$fieldsCode = [Collections.Generic.List[byte]]::new()
function Add-FieldsBranch([byte[]]$Opcode, [int]$Target) {
    $fieldsCode.AddRange($Opcode)
    $fieldsCode.AddRange([BitConverter]::GetBytes(
        [int]($Target - ($rva + $fieldsBattleStub + $fieldsCode.Count + 4))))
}

$fieldsCode.AddRange([byte[]](0x85,0xc0)) # test the stock live count
Add-FieldsBranch @(0x0f,0x84) $fieldsNextRoster
$fieldsCode.AddRange([byte[]](
    0x83,0xff,6,0x75,0x2d,                    # cmp edi,6; jne stock check
    0x80,0xbd,0x96,0x0a,4,0,7,0x75,0x24,    # cmp province owner,7; jne stock check
    0x60,0x89,0xe9))                        # pushad; mov ecx,ebp
Add-FieldsBranch @(0xe8) 0x0CD790              # native Realm province index
$fieldsCode.AddRange([byte[]](
    0x83,0xf8,11,0x75,0x16,                 # cmp index,11; jne restore stock
    0x8d,0x8d,0xcf,0x0c,4,0))               # lea ecx,[ebp+0x40B7F+7*0x30]
Add-FieldsBranch @(0xe8) 0x0A52D0              # native count of live owner units
$fieldsCode.AddRange([byte[]](0x85,0xc0,0x61)) # test count; popad
Add-FieldsBranch @(0x0f,0x85) $fieldsNextRoster
$fieldsCode.AddRange([byte[]](0xeb,1,0x61,0xa1,0x64,0x7c,0x5f,0)) # stock AI pointer load
if ([BitConverter]::ToString($stock, $fieldsBattleSite, 9) -ne '85-C0-74-55-A1-64-7C-5F-00') {
    throw 'Unexpected stock battle roster instructions.'
}
if ($fieldsBattleStub + $fieldsCode.Count + 5 -gt $moduleName) {
    throw 'Fields of Life battle stub overlaps the mod import name.'
}
if (@($patched[($raw + $fieldsBattleStub)..($raw + $fieldsBattleStub + $fieldsCode.Count + 4)] |
        Where-Object { $_ -ne 0 }).Count) {
    throw 'Fields of Life battle stub overlaps existing mod data.'
}
# Install-Hook resumes at FieldsStockCheck after replaying the pointer load.
Install-Hook $fieldsBattleSite ($fieldsStockCheck - $fieldsBattleSite) $fieldsBattleStub $fieldsCode

$governorSymbol = 0x7c0
$governorIndex = 72
[Text.Encoding]::ASCII.GetBytes('TheocracyGovernorTraining').CopyTo($patched, ($raw + $governorSymbol + 2))
Set-Int32 ($raw + $lookupTable + $governorIndex) ($rva + $governorSymbol)
Set-Int32 ($raw + $addressTable + $governorIndex) ($rva + $governorSymbol)
$governorIat = [BitConverter]::GetBytes([int]($baseAddress + $rva + $addressTable + $governorIndex))

# Record the free pool before native worker release. Protect staffed
# producers in both release passes while Palace training has demand.
$releaseStub = [Collections.Generic.List[byte]]::new()
$releaseStub.AddRange([byte[]](0x6a,0,0x6a,0,0x51,0xff,0x15))
$releaseStub.AddRange($governorIat)
$releaseStub.AddRange([byte[]](0x83,0xc4,12,0xc3))
$releaseStub.CopyTo($patched, ($raw + 0x780))
Install-CallRedirect 0x90e1b 0x8fae0 0x780

$eligibilityStub = [Collections.Generic.List[byte]]::new()
$eligibilityStub.AddRange([byte[]](0xff,0x74,0x24,8,0xff,0x74,0x24,8,0x51,0xff,0x15))
$eligibilityStub.AddRange($governorIat)
$eligibilityStub.AddRange([byte[]](0x83,0xc4,12,0xc2,8,0))
$eligibilityStub.CopyTo($patched, ($raw + 0x7a0))
Install-CallRedirect 0x90ba5 0x8f9b0 0x7a0
Install-CallRedirect 0x8fb49 0x8f9b0 0x7a0
Install-CallRedirect 0x8fd01 0x8f9b0 0x7a0

$trainingOnlySite = 0x090cf0
$trainingOnlyStub = 0x6e0
if ([BitConverter]::ToString($stock, $trainingOnlySite, 6) -ne '81-EC-DC-00-00-00') {
    throw 'Unexpected stock governor job handler entry.'
}
$code = [Collections.Generic.List[byte]]::new()
# ECX supplies the receiver. A null unit and operation 2 select the mode probe.
$code.AddRange([byte[]](0x9c,0x60,0x6a,2,0x6a,0,0x51,0xff,0x15))
$code.AddRange($governorIat)
# The thiscall entry has no stack arguments. A false result resumes stock.
$code.AddRange([byte[]](0x83,0xc4,12,0x84,0xc0,0x74,3,0x61,0x9d,0xc3,0x61,0x9d))
$code.AddRange([byte[]]$stock[$trainingOnlySite..($trainingOnlySite + 5)])
if (@($patched[($raw + $trainingOnlyStub)..($raw + $trainingOnlyStub + $code.Count + 4)] |
        Where-Object { $_ -ne 0 }).Count) {
    throw 'Governor Training Only stub overlaps existing mod data.'
}
Install-Hook $trainingOnlySite 6 $trainingOnlyStub $code

# Wide mode extends the world to y=0. Reverse the two child registrations
# so the top HUD draws above the world while both retain native input.
foreach ($child in @(
    @{Site=0xf994e; Stub=0x660; Offset=0x11277},
    @{Site=0xf996c; Stub=0x680; Offset=0x1103b}
)) {
    $code = [Collections.Generic.List[byte]]::new()
    $code.AddRange([byte[]](0x80,0x3d))
    $code.AddRange([BitConverter]::GetBytes([int]($baseAddress + 0xf9537)))
    $code.AddRange([byte[]](0,0x75,0x0a,0x8d,0x81))
    $code.AddRange([BitConverter]::GetBytes([int]$child.Offset))
    $code.AddRange([byte[]](0x89,0x44,0x24,4,0xe9))
    $code.AddRange([BitConverter]::GetBytes([int](0x4bed0 - ($rva + $child.Stub + $code.Count + 4))))
    $code.CopyTo($patched, ($raw + $child.Stub))
    Install-CallRedirect $child.Site 0x4bed0 $child.Stub
}

# Derive the wide province message clip from its child width. The Realm
# message renderer shares this routine and retains the stock clip.
$clipSite = 0x11de02
if ([BitConverter]::ToString($stock, $clipSite, 5) -ne 'BF-E0-01-00-00') {
    throw 'Unexpected stock message clip instruction.'
}
$code = [Collections.Generic.List[byte]]::new()
$code.AddRange([byte[]](0xbf,0xe0,1,0,0,0x9c,0x80,0x3d))
$code.AddRange([BitConverter]::GetBytes([int]($baseAddress + 0xf9537)))
$code.AddRange([byte[]](0,0x75,17,0x81,0x3b,0xac,0x7c,0x58,0,0x75,9))
$code.AddRange([byte[]](0x8b,0x7b,0x30,0x81,0xef,0x44,1,0,0,0x9d))
Install-Hook $clipSite 5 0x6a0 $code

[IO.File]::WriteAllBytes($output, $patched)
