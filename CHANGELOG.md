# Changelog

## Unreleased

- Added Gold, Jewels, Stone, and mission markers to the Prophecy Realm map. Province details are available on hover for owned provinces.
- Extended Wide Viewport to Prophecy Realm View and restored the floating HUD in Province View.
- Fixed a Wide Viewport regression in Bird's Eye View where the right edge flashed during Space-panel transitions.
- Kept the floating HUD visible after wide Bird's Eye terrain redraws.
- Improved high-FPS camera pacing when a frame misses its scheduled deadline.
- Fixed a crash entering provinces that use a building animation hook.
- The Nexus installer creates missing keybinds from defaults and preserves custom bindings on upgrade.

## 0.1.0

- Added native game settings for mouse speed, skipping opening videos, and editable controls.
- Grouped the Controls page by camera, unit commands, and menus.
- Added control-group camera focus, mouse-wheel zoom, and 30, 60, and 144 FPS options.
- Fixed zoomed-out clicks becoming drags, cursor flicker, and fast building animations.
- Fixed Load Error 768 after repeated Prophecy saves and the Fields of Life crash after a failed scout.
- Reduced the medium hospital to 72 stone and removed its birth bonus. The large hospital retains its roughly 30% bonus. Native checks passed and gameplay verification was deferred.
- Added experimental Wide Viewport. The HUD can misalign in this mode.
