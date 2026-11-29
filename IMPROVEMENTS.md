# Theocracy Improvements Mod status

## Done

- **Repeated-save overflow prevention.** Successful Prophecy saves
  discard verified duplicate province groups before the byte count can
  wrap. An isolated session completed 54 native writes to a disposable
  file, and the final save reloaded and advanced the calendar.

- **Hospital rebalance.** The medium hospital costs 72 stone and uses
  the ordinary birth threshold. The large hospital keeps its roughly
  30% birth bonus. Native engine checks passed for both cost fields and
  both threshold paths. Gameplay verification was deferred.

- **Fields of Life battle crash.** The mod gives the defending province
  owner the AI slot when both scripted tribes are present. In the harness,
  an armed expedition entered battle both directly and after the failed
  scout. Stock crashed when loading the same armed follow-up battle.

- Added a native **Options** item to the main menu and extended the
  shared **Game Settings** dialog with mouse speed and an opening-video toggle.
- Added a **Controls** page with editable key bindings and a reset to defaults.
- Added camera focus when a control-group number is pressed twice.
- Added capped mouse-wheel zoom for terrain and units while keeping the HUD fixed.
- Added **Original**, **30 FPS**, **60 FPS**, and **144 FPS** options.
  Stationary software cursor visibility passed at 30, 60, and 144 FPS.
  The harness checked a busy barracks at Original and 60 FPS. The tested
  animation phase, simulation cadence, and recruit completion stayed in step.
- **Governor training poaching.** The automatic fix keeps staffed
  production sites intact while an enabled training job is waiting for
  recruits. A disposable Prophecy test confirmed farmer and soldier
  graduation with free slaves, unchanged assignments without them, and
  continued farm and quarry production. Ordinary economic reassignment
  matched stock when there was no automatic training demand.

- **Wide Viewport.** Prophecy Realm View now fills the wider canvas
  with an extended stone frame and repositions the HUD while preserving
  the parchment at its original proportions. Province View uses a floating
  top HUD and a tiled bottom bar. Its Space menu anchors to the right edge.
  The harness checked HUD layout, menu placement, and representative
  button clicks from 720p through 4K. A separate check verified the
  caravan button alignment and the stock 4:3 positions.

## TODO

### Investigate the Proton `Lock failed: SURFACEBUSY` crash

A player reports that the Steam release reaches the main menu on Linux
under Proton, then shows `Lock failed: SURFACEBUSY` twice and exits to
the desktop. Record the exact Proton version, display mode, and
graphics-wrapper settings. Reproduce with the stock Steam build and
compare with the mod. Trace which DirectDraw surface lock fails and
whether a previous lock or pending graphics operation still owns the
surface. Verify any fix by repeating startup through the main menu and
checking that gameplay can open.

### Investigate the Spirit school's protective spell

Identify the affected spell and reproduce the reported issue. Compare
the protection applied in combat with the spell's description and check
how the effect is applied and removed before deciding what to change.

### Allow continued play after defeating the Spanish

Add an option to continue playing Prophecy after defeating the Spanish.
Trace the victory flow and verify that a player who chooses to continue
can return to Realm View, advance time, and save and reload the campaign.

### Add a campaign creator

Use the [Linux starting-world research](https://github.com/agbogos/theocracy-rev/blob/main/docs/subsystems/starting-world.md)
and [Windows function map](https://github.com/TRobboJ/theocracy-test-harness/tree/main/reconstruction/function-maps)
to identify and test the separate native generator path. First generate
a world in an isolated harness copy, verify it opens and advances, and
save and reload it without overwriting the shipped Prophecy starting
world. Then determine which starting units, resources, and province
settings can be controlled through editable inputs. Reuse the mod's
native menu integration for a separate **Generate Campaign** item once
the Windows path is verified.
