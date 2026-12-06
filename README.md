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
- **Clear visibility at home.** In Prophecy and custom campaigns, fog lifts
  in peaceful provinces you own. Attacking and defending use normal fog.
- **Prophecy Realm map overlay.** Turn on **Prophecy Overlay** in Game
  Settings to show the legend, province icons, and hover details. It
  defaults to off. When enabled, see Gold, Jewels, and Stone across the
  whole map. Generic badges identify mission provinces from the start. The
  Jewels icon shows a local jade supply for jewelry production. Hover
  over a province you own for details and known remaining reserves.
  Mission names appear after the campaign reveals them.

- **Wide Viewport.** The optional setting widens both province gameplay
  and the Prophecy Realm map. Province View uses a floating HUD and
  anchors the Space menu at the far right. Realm View keeps the parchment
  and province markers at their original proportions and extends the
  stone background, top controls, and bottom status bar across the screen.

## Bugs fixed

- **Jewelry workshops produce nothing without a jeweler.** Assigned slaves
  can now craft jewelry when the workshop has the required materials. Monthly
  Production uses the same staffing and material limits as the workshop.

- **Governor takes workers from production to fill training slots.**
  Automatic training now recruits eligible free slaves and waits when
  the free pool is empty. Staffed production buildings keep their
  workers while the governor fills training requests. The governor
  continues managing ordinary economic assignments.

- **Load Error 768 after repeated Prophecy saves.** The mod
  prevents the confirmed province list count overflow by removing
  verified duplicate groups after a successful save. A Windows harness
  run completed 54 consecutive native writes, reloaded the final save,
  and confirmed that the campaign calendar advanced.

- **Fields of Life crashing after a failed scout.** Battle setup now
  assigns the defending province owner the AI slot in the confirmed
  two-tribe case. The Windows harness verified armed entry both before
  and after the failed scout and reproduced the stock follow-up crash.

See [IMPROVEMENTS.md](IMPROVEMENTS.md) for verification results and the
remaining backlog.

See the [Campaign Creator preview guide](CAMPAIGN-CREATOR.md) for authoring
controls and the custom campaign save workflow.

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
Copy-Item Build-OptionsMod.ps1, Install-OptionsMod.ps1, New-ControlsBackground.ps1, ProphecyMap.ini build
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
restart the game. Turn it off and restart to restore the stock 4:3 layout.

## Development

The Prophecy Realm View overlay loads its stock data from `ProphecyMap.ini`.
For a personal layout adjustment, create `ProphecyMapOffsets.ini` beside
it with a `[ProvinceMarkerOffsets]` section and a line such as
`25=4,-36`. The two numbers are logical X and Y offsets relative to the
native province marker. Restart Theocracy after editing the file. The
province ID list is annotated in the bundled configuration.

To prepare a Nexus Mods upload, update [VERSION](VERSION) and
[CHANGELOG.md](CHANGELOG.md), then run from the repository root with Zig
on your PATH.

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File ./Build-NexusPackage.ps1
```

The versioned ZIP in `build` includes the compiled DLL, installer, and
player instructions. Upload it as the main file for manual installation.

The separate Theocracy harness stages an isolated copy with
`--package <path-to-build>`. See [PACKAGING.md](PACKAGING.md) for the
distribution manifest and [NativeTrace.md](NativeTrace.md) for verified
game addresses.

### Governor mode

In Game Settings, switch **Governor: Regular** to **Governor: Training Only** and select **OK**. Enable the governor in Province Info and enable training at the barracks or school. In single-player, Training Only sends eligible free slaves to those jobs and leaves economic assignments under your control. It waits when no eligible slaves are free. Switch back to **Governor: Regular** to resume automatic economic assignments. The selected mode is stored in the mod's `Options.ini`.
