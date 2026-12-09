# Changelog

## 0.3.3

- Jewel Maker forecasts now use the same configured worker category as the production tick.
- The Monthly Production tooltip explains that the estimate uses the current gold and jade stocks.

## 0.3.2

- The Realm resource overlay hides an individual mission marker after the mission succeeds or fails. Unresolved missions and available resource markers stay visible.

The Custom Campaigns editor remains a work in progress and needs more testing.

## 0.3.1

- Campaign import opens a single Windows file picker on the game window's UI thread. Cancel returns to the campaign browser, and failed imports report the problem without leaving the editor stuck.
- Campaign export uses Windows Save As so authors can choose the folder and filename.
- Mission provinces can be reassigned after disabling their missions. Nine Hills keeps its neutral llama masters.
- Full campaign imports preserve authored rosters, support Llamas, Llama Masters, and Traders, and allow starting stock above normal storage capacity. Fixed a missing AI formation template crash when preparing an imported province.
- Centered the Realm quit confirmation in 4:3 and Wide Viewport.

The Custom Campaigns editor remains a work in progress and needs more testing.

## 0.3.0

- Added the Custom Campaigns editor. Copy Prophecy or start fresh, edit Realm and Province settings, and publish campaigns with separate saves.
- Import and export editable campaign JSON, including roads, diplomacy, starting rosters, buildings, stockpiles, missions, and Spanish landfalls.
- Added province roster clearing, improved tribe removal, and refreshed Realm colors immediately after ownership changes.
- Added Silversand road connections and stabilized the Spanish invasion settings dialogs.
- Peaceful player-owned provinces are fully visible in Prophecy and custom campaigns. Battles use normal fog of war.
- Added selectable Governor Training Only mode and fixed jewelry workshop production.

## 0.2.7

- Fixed a dead zone in widescreen Prophecy Realm View that blocked province entry and caravan clicks on the left side of the map.
- Fixed the “Too small map” crash when switching to Bird’s Eye View in The Hero with Wide Viewport enabled.
- Units that reach their assigned tiles early on a single-player group move temporarily hold position while the others finish. They can fire at targets in range, and new orders still take precedence.

## 0.2.6

- Added a dedicated Music Volume slider below SoundFX. It adjusts CD track volume immediately and remembers the setting independently of the CD Tracks toggle.
- Apply saved SoundFX and Ambient levels when the title screen starts, so opening the game no longer starts those channels at maximum volume.
- Fixed remapped keys being intercepted in native text fields such as save names. Gameplay shortcuts still use the configured bindings.

## 0.2.5

- Moving units and commander formations hand off replacement move and attack orders at the next stride when the new route is ready.
- Fighting no longer moves the camera automatically in The Commander. The Units Fighting button still jumps to the fight.
- Fixed a frozen display after minimizing and restoring during high-FPS gameplay in widescreen.

## 0.2.4

- Fixed a crash when switching to Bird's Eye View in The Revolt.
- Fixed remapped camera keys firing their original unit commands, including S issuing Stop when bound to Move Camera Down.

## 0.2.3

- Fixed dead spots for single-click and drag selection at both edges of wide Province View, including when zoomed out with the Space sidebar open.

## 0.2.2

- Fall back to black side margins if the Steam display wrapper loses its decorative border texture.
- Center the Emulate confirmation and battle results in widescreen. Clear the battlefield from the results screen margins.
- Restore the floating HUD when switching from Strategic View to Bird's Eye or Normal View.
- Keep the drag-selection outline aligned with the cursor at non-default zoom levels.

## 0.2.1

- Added a double-click Windows installer and uninstaller for the Steam release. Players can install without PowerShell.
- Renamed the Prophecy overlay's Jewels label to Jade.
- Improved ultrawide viewport sizing and caravan HUD button alignment.

## 0.2.0

- Added Gold, Jewels, Stone, and mission markers to the Prophecy Realm map. Province details are available on hover for owned provinces.
- Extended Wide Viewport to Prophecy Realm View and restored the floating HUD in Province View.
- Fixed a Wide Viewport regression in Bird's Eye View where the right edge flashed during Space-panel transitions.
- Kept the floating HUD visible after wide Bird's Eye terrain redraws.
- Improved high-FPS camera pacing when a frame misses its scheduled deadline.
- Fixed a crash entering provinces that use a building animation hook.
- The Nexus installer creates missing keybinds from defaults and preserves custom bindings on upgrade.
- Added the option to continue playing after defeating the Spanish in Prophecy.
- Fixed governor training that pulled workers from production, commander attack orders that caused troops to regroup first, and the missing attack cursor at reduced zoom.
- Centered Realm Diplomacy and Exit, kept Save and Province Information on the wide canvas, and fixed the Teamhandler black transition.

## 0.1.0

- Added native game settings for mouse speed, skipping opening videos, and editable controls.
- Grouped the Controls page by camera, unit commands, and menus.
- Added control-group camera focus, mouse-wheel zoom, and 30, 60, and 144 FPS options.
- Fixed zoomed-out clicks becoming drags, cursor flicker, and fast building animations.
- Fixed Load Error 768 after repeated Prophecy saves and the Fields of Life crash after a failed scout.
- Reduced the medium hospital to 72 stone and removed its birth bonus. The large hospital retains its roughly 30% bonus. Native checks passed and gameplay verification was deferred.
- Added experimental Wide Viewport. The HUD can misalign in this mode.
