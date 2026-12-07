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

- **Population growth from unfinished hospitals.** Marked complete.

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

- **Continue after defeating the Spanish.** After the closing movie,
  Continue returns to the campaign and Exit opens the stock credits.
  The harness verified the clock, a native save and reload, and the
  transition from a staged one-unit battle to the victory sequence.

- **The Priest widescreen regressions.** The Emulate confirmation and battle
  results are centered, and the results screen clears the battlefield from
  its side margins. The floating HUD repaints when returning from Strategic
  View to Bird's Eye or Normal View. At non-default zoom, the selection
  outline uses the cursor's screen-space start and end positions.
  The Steam display wrapper uses a black fallback if its decorative border
  texture is missing. A forced texture loss reproduced the reported white
  bands before the fix and produced black margins afterward.

- **Selection at the widescreen edges.** The input bounds now use the
  visible viewport. Unit picking uses the already projected world point,
  and the drag endpoint is projected once from the actual cursor so both
  widened edges work when zoomed out.

- **Title-screen audio starts at maximum.** The title screen now loads the
  saved SoundFX and Ambient values before the player opens Options. The
  harness confirmed quiet settings at the title screen and through Chronicle
  entry, view changes, and in-game Options.

## TODO

### Fix audio volume resetting on screen changes

A player reports that the game resets its audio to maximum whenever they
switch screens. Identify the affected transitions, reproduce the reset
with SoundFX and Ambient set below maximum, and trace where the selected
levels are overwritten. Fix the affected paths and verify both settings
remain consistent before and after each transition.

The title-screen startup reset was fixed separately. Previous harness
checks found that Chronicle view changes, the side panel, and Game
Settings preserved both levels. The reported transition remains unknown.


### Add a priest auto-cast toggle

Priests other than Nature priests reportedly cast single-target offensive spells
as soon as they spot an enemy, spending mana the player may want to save. Verify
which priests and spells do this, then investigate a toggle on the priest's
command panel. With auto-cast off, priests should still accept manual spell
commands. Turning it back on should restore stock behavior.

### Fix priest spell effects persisting after leaving Province View

Beneficial priest spell effects reportedly become permanent if the player
leaves Province View while they are active. This can trivialize encounters.
Reproduce with a temporary buff, then check that it expires after returning
to the province and after saving and reloading. The affected spells and
the cause still need verification.

### Add diminishing returns to stacked spells

Spells are reported to stack at full strength. The Spirit school's
protective spell is one example. Verify stacking across all spells,
then apply diminishing returns to overlapping instances of the same
effect. As a starting point, the first application contributes 100%
of its normal effect and the second contributes 30%, with smaller
contributions for further stacks. Confirm that bonuses recalculate
correctly as individual applications expire or are removed.

### Add a campaign creator

The main Prophecy campaign appears to load a prebuilt world through
the game's save-loading code. Trace what the title-screen entry loads,
how it resolves province and mission references, and which checks the
loader applies. Those findings could guide a campaign editor that
opens and edits a copy of the starting world and exports a playable
campaign.

Make the Realm View resource and mission overlay reusable across stock,
generated, and edited campaigns. Read resource sources and mission
assignments from the loaded campaign, keyed by its native province IDs,
and rebuild the markers when a campaign starts or a save loads. Keep
using verified live state for depletion and mission visibility. Test
with a campaign that moves a resource deposit and reassigns a mission.
Confirm that the markers follow both changes after saving and reloading.

Use the [Linux starting-world research](https://github.com/agbogos/theocracy-rev/blob/main/docs/subsystems/starting-world.md)
and [Windows function map](https://github.com/TRobboJ/theocracy-test-harness/tree/main/reconstruction/function-maps)
to identify and test the separate native generator path. First generate
a world in an isolated harness copy, verify it opens and advances, and
save and reload it without overwriting the shipped Prophecy starting
world. Then determine which starting units, resources, and province
settings can be controlled through editable inputs. Reuse the mod's
native menu integration for a separate **Generate Campaign** item once
the Windows path is verified.

### Investigate the Proton `Lock failed: SURFACEBUSY` crash

A player reports that the Steam release reaches the main menu on Linux
under Proton, then shows `Lock failed: SURFACEBUSY` twice and exits to
the desktop. Record the exact Proton version, display mode, and
graphics-wrapper settings. Reproduce with the stock Steam build and
compare with the mod. Trace which DirectDraw surface lock fails and
whether a previous lock or pending graphics operation still owns the
surface. Verify any fix by repeating startup through the main menu and
checking that gameplay can open.
