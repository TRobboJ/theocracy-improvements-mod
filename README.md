# Theocracy Improvements Mod

Theocracy Improvements Mod extends the Steam Windows release of Theocracy.

## Improvements

- **Hospital rebalance.** The medium hospital costs 72 stone and grants no birth-rate bonus.
  The large hospital retains its roughly 30% birth-rate bonus. Native
  engine checks passed. Gameplay verification was deferred.

- **Native Options menu.** Open the game's Game Settings dialog from the
  main menu to adjust mouse speed and choose whether to skip opening videos.
- **Editable controls.** Change key bindings on the Controls page and
  restore the defaults from the same dialog.
- **Control-group camera focus.** Press a control-group number twice to
  move the camera to the group.
- **Mouse-wheel zoom.** Zoom the terrain and units between 70% and 150%
  of the original camera distance while keeping the HUD at its usual size.
- **Higher frame-rate options.** Choose Original, 30 FPS, 60 FPS, or
  144 FPS. Extra world draws run separately from simulation ticks.

## Work in progress

- **Wide Viewport.** The optional setting widens the province view and
  moves the Space menu to the far right. The HUD can misalign in this
  mode. Leave Wide Viewport off if you want the stock HUD layout.

## Bugs fixed

- **Load Error 768 after repeated Prophecy saves.** The mod
  prevents the confirmed province list count overflow by removing
  verified duplicate groups after a successful save. A Windows harness
  run completed 54 consecutive native writes, reloaded the final save,
  and confirmed that the campaign calendar advanced. The fix prevents
  new overflows. An already corrupted save may still fail to load.

- **Fields of Life crashing after a failed scout.** Battle setup now
  assigns the defending province owner the AI slot in the confirmed
  two-tribe case. The Windows harness verified armed entry both before
  and after the failed scout and reproduced the stock follow-up crash.

- **Cursor flicker at higher frame rates.** Scheduled presents now draw
  and restore the software cursor as part of the frame. The harness
  confirmed stationary cursor visibility at 30, 60, and 144 FPS.
- **Building animations advancing too quickly at higher frame rates.**
  Extra draws no longer advance building overlay animation. The harness
  verified matching advancement cadence at Original and 60 FPS.
- **Clicks becoming drags when zoomed out.** Both ends of the selection
  box now use the same zoom transform. The harness verified that a
  stationary click stays a click and a deliberate drag still works.

See [IMPROVEMENTS.md](IMPROVEMENTS.md) for work in progress and reported
bugs still under investigation.

## Install on Windows

1. Install the Steam release of Theocracy and close the game. In Steam,
   open **Properties → Installed Files → Browse** to locate the game folder.
   If you already have the mod installed, uninstall that version first
   using the instructions below.
2. Download this repository and build the package from its root. Use
   PowerShell 7 and [Zig](https://ziglang.org/download/).

```powershell
New-Item -ItemType Directory -Force build | Out-Null
zig cc -target x86-windows-gnu -O2 -Wall -shared TheocracyOptions.c -o build/TheocracyOptions.dll -luser32
Copy-Item Build-OptionsMod.ps1, Install-OptionsMod.ps1, New-ControlsBackground.ps1 build
Copy-Item keybinds.example.cfg build/keybinds.cfg
```

3. Create a folder named `Theocracy Improvements Mod` alongside
   `theocracy-0.6.85.exe` in the Steam game folder. Copy the contents
   of `build` into it. When upgrading, keep your existing `Options.ini`
   and skip replacing `keybinds.cfg` if you want to keep your bindings.
4. Open a PowerShell terminal in the **game folder** and run the installer.
   The execution-policy option applies only to the PowerShell process
   running this command.

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File '.\Theocracy Improvements Mod\Install-OptionsMod.ps1'
```

5. Launch Theocracy through Steam. You can also run the patched
   `theocracy-0.6.85.exe` directly from the game folder while Steam is
   running. The installer generates it from your verified stock executable
   and keeps a stock backup. It uses the mod DLL and assets in that
   installation.

## Uninstall or upgrade

Close Theocracy and run this command from the game folder before
replacing the mod files. It restores the verified stock executable.

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File '.\Theocracy Improvements Mod\Install-OptionsMod.ps1' -Uninstall
```

## Try the experimental Wide Viewport

To use Wide Viewport, turn it on under Game Settings, press OK, and
restart the game. Province gameplay uses the wider canvas. The side
panel opened with Space anchors to its far-right edge.

## Development

The separate Theocracy harness stages an isolated copy with
`--package <path-to-build>`. See [PACKAGING.md](PACKAGING.md) for the
distribution manifest and [NativeTrace.md](NativeTrace.md) for verified
game addresses.
