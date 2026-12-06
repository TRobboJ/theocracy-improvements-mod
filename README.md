# Theocracy Improvements Mod

Theocracy Improvements Mod extends the Steam Windows release of Theocracy.

## Improvements

- **Custom Campaigns.** Copy Prophecy or start fresh, set up the Realm and its provinces, and share editable campaign JSON. See the [Campaign Creator guide](CAMPAIGN-CREATOR.md).
- **Peaceful province visibility.** Fog lifts in player-owned provinces outside battle in Prophecy and custom campaigns.

- **Continue after defeating the Spanish.** After Prophecy's closing movie,
  choose **Continue** to return to Realm View and keep playing, or **Exit**
  to see the original credits. You can save and reload after continuing.

- **Hospital rebalance.** The medium hospital costs 72 stone and grants no birth-rate bonus.
  The large hospital retains its roughly 30% birth-rate bonus. Native
  engine checks passed. Gameplay verification was deferred.

- **Native Options menu.** Open the game's Game Settings dialog from the
  main menu to adjust mouse speed, CD music volume, and opening video playback.
- **Editable controls.** Change key bindings on the Controls page and
  restore the defaults from the same dialog.
- **Control-group camera focus.** Press a control-group number twice to
  move the camera to the group.
- **Mouse-wheel zoom.** Zoom the terrain and units between 70% and 150%
  of the original camera distance while keeping the HUD at its usual size.
- **Higher frame-rate options.** Choose Original, 30 FPS, 60 FPS, or
  144 FPS. Extra world draws run separately from simulation ticks.
- **Prophecy Realm map overlay.** Turn on **Prophecy Overlay** in Game
  Settings to show the legend, province icons, and hover details. It
  defaults to off. When enabled, see Gold, Jade, and Stone across the
  whole map. Generic badges identify mission provinces from the start. The
  Jade icon shows a local jade supply for jewelry production. Hover
  over a province you own for details and known remaining reserves.
  Mission names appear after the campaign reveals them.

- **Wide Viewport.** The optional setting widens both province gameplay
  and the Prophecy Realm map. Province View uses a floating HUD and
  anchors the Space menu at the far right. Realm View keeps the parchment
  and province markers at their original proportions and extends the
  stone background, top controls, and bottom status bar across the screen.

## Bugs fixed

- **Moving units briefly stop when given another move or attack order.**
  Units can now take the replacement order at the next stride boundary
  without an extra pause when the route is ready.

- **Fighting can pull the camera away from the player.** The camera now
  stays put. Click the Units Fighting button on the bottom bar to jump
  to the fight manually.

- **Grouped warriors walk back to their commander when ordered to attack.**
  The group now advances from its current positions. Warriors engage
  enemies within reach and stay linked to their commander.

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

## Install on Windows

### Standalone installer

1. Download the [Windows installer](https://github.com/TRobboJ/theocracy-improvements-mod/releases/latest),
   close Theocracy, and run the downloaded `Setup.exe` file.
2. Choose the Steam folder containing `theocracy-0.6.85.exe`. Steam can
   open it for you via **Properties → Installed Files → Browse**.
3. Confirm the install, then launch Theocracy normally through Steam.

The installer includes the mod files and preserves existing settings and
custom keybinds. To uninstall, run it again, select the same game folder,
and choose **No** at the prompt to restore the stock executable.

### ZIP package

1. Close Theocracy. In Steam, open **Properties → Installed Files → Browse**.
2. Extract the **Theocracy Improvements Mod** folder from the versioned ZIP
   beside `theocracy-0.6.85.exe`. If upgrading, merge it into the existing
   folder to keep your settings and stock backup.
3. Open the mod folder, double-click **Setup.exe**, and follow the prompt.
4. Launch Theocracy through Steam.

Setup verifies the supported Steam executable, backs it up, and patches it
locally. It creates default keybinds if needed and preserves custom bindings.

## Uninstall

Close Theocracy and run **Setup.exe** again. If it asks for a folder, choose
the same game folder. Choose **No** at the install or repair prompt to restore
the stock executable. The installer keeps your mod settings and saves.
For older packages without Setup.exe, follow the uninstall instructions
included in that package.

## Try the experimental Wide Viewport

To use Wide Viewport, turn it on under Game Settings, press OK, and
restart the game. Turn it off and restart to restore the stock 4:3 layout.

## Development

Build the standalone GitHub Release asset with Zig and a clean copy of the
supported Steam executable. Run this from the source checkout with PowerShell 7.

```powershell
pwsh -NoProfile -File ./Build-GitHubInstaller.ps1 -StockExe 'C:\path\to\clean\theocracy-0.6.85.exe'
```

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
pwsh -NoProfile -ExecutionPolicy Bypass -File ./Build-NexusPackage.ps1 -StockExe 'C:\path\to\clean\theocracy-0.6.85.exe'
```

The versioned ZIP in `build` includes the compiled DLL, installer, and
player instructions. Upload it as the main file for manual installation.

The separate Theocracy harness stages an isolated copy with
`--package <path-to-build>`. See [PACKAGING.md](PACKAGING.md) for the
distribution manifest and [NativeTrace.md](NativeTrace.md) for verified
game addresses.
