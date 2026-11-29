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
  The harness checked a busy barracks at Original and 60 FPS. The tested
  animation phase, simulation cadence, and recruit completion stayed in step.
- **Governor training poaching.** The automatic fix keeps staffed
  production sites intact while an enabled training job is waiting for
  recruits. A disposable Prophecy test confirmed farmer and soldier
  graduation with free slaves, unchanged assignments without them, and
  continued farm and quarry production. Ordinary economic reassignment
  matched stock when there was no automatic training demand.

## In progress

- **Wide Viewport.** The optional province view uses a floating top
  HUD and a tiled bottom bar. The Space menu anchors to the right edge.
  Broader edge-scrolling and selection coverage remains open.
- **Higher-FPS coverage.** Check cursor presentation and 144 FPS behavior.
  Extend building animation coverage where a mod change or regression calls
  for it.

## TODO

### Investigate recovery of already-overflowed saves

The prevention hook handles intact saves. Once a province count wraps,
its value no longer describes the full run. Investigate whether a
damaged save can be recovered from an independent record boundary.
Verify any recovery on a copy through the native loader.

### Investigate the Proton `Lock failed: SURFACEBUSY` crash

A player reports that the Steam release reaches the main menu on Linux
under Proton, then shows `Lock failed: SURFACEBUSY` twice and exits to
the desktop. Record the exact Proton version, display mode, and
graphics-wrapper settings. Reproduce with the stock Steam build and
compare with the mod. Trace which DirectDraw surface lock fails and
whether a previous lock or pending graphics operation still owns the
surface. Verify any fix by repeating startup through the main menu and
checking that gameplay can open.

### Investigate Regular governor labor assignment

Players report that the governor can assign roughly twice as many
farmers to meat production as needed, leave farms with workers but no
slave and zero output, and pull slaves from active quarries or farms for
training when the pool of free slaves runs out. In one lumberyard
example, seven lumberjacks and one slave produced nine wood before the
governor was enabled. It then moved two lumberjacks to each of two
unstaffed yards that produced nothing, leaving only three lumberjacks
with the slave at the productive yard.

Reproduce these specific cases in disposable provinces and trace the
Regular governor's worker assignment decisions. Check how it accounts
for slave requirements and production losses before moving workers.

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

### Governor Training Only

The optional single-player mode limits the local governor to enabled barracks and school jobs. It checks for current and incoming trainees and uses the native assignment and training routines. The existing Regular path remains the default.
