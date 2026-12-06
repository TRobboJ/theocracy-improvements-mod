# Campaign Creator

Open **Custom Campaigns** from the title screen. The catalog normally lives in `Saved Games\Theocracy\Custom Campaigns`. An isolated test can point `THEOCRACY_CAMPAIGN_CATALOG_ROOT` at a disposable folder.

## Build the preview

From the mod repository, use PowerShell 7 and Zig with an isolated copy of the supported Steam Windows game. Set `$game` to that isolated game folder and `$stock` to the verified stock executable used by the existing mod builder.

```powershell
$mod = Join-Path $game 'Theocracy Improvements Mod'
New-Item -ItemType Directory -Force $mod | Out-Null
zig cc -target x86-windows-gnu -O2 -Wall -DTHEOCRACY_CAMPAIGN_PREVIEW `
    -shared TheocracyOptions.c -o (Join-Path $mod 'TheocracyOptions.dll') -luser32 -lbcrypt
if ($LASTEXITCODE -ne 0) { throw 'Campaign Creator preview compilation failed.' }
Copy-Item ProphecyMap.ini $mod
./Build-OptionsMod.ps1 -SourceExe $stock -OutputExe (Join-Path $game 'theocracy-creator-preview.exe') `
    -ModDll (Join-Path $mod 'TheocracyOptions.dll')
```

Launch `theocracy-creator-preview.exe` with the isolated game folder as its working directory. The preview verifies the revision's snapshot and all 44 stock province map files before opening a campaign.

## Create, edit, and play a campaign

1. Open **Custom Campaigns** below **Load**. Choose **Copy Prophecy** for a copy of the stock scenario. **Start Fresh** keeps the existing map, infrastructure, and deposits, gives each major tribe one starting province, and makes the other provinces neutral. Starting provinces receive five slaves. Ordinary neutral provinces receive five slaves and three archers. Mission provinces retain their scripted rosters.
2. In **Edit campaigns**, select your campaign. Choose **Edit published version**, **Initialize Draft**, or one of the **Resume draft** rows.
3. In Realm View, left-click a province marker to select it, then use a tool shortcut. You can also point directly at the marker while pressing a shortcut. Right-click a marker or press **E** to edit the province. Buildings, units, and deposits can be placed in Normal View and Bird’s Eye View.
4. Apply your province edits, then return to Realm View. Click **Save draft** in the editor sidebar or press **G** to open the native save dialog. Choose a slot and confirm. The Realm editor shows whether the draft saved successfully.
5. To reopen a draft, go to **Custom Campaigns → Edit campaigns**, select your campaign, and choose the saved draft row. To publish it, choose **Publish a draft**, then choose the checkpoint.
6. In **Play campaigns**, select the published campaign. **New Game** starts from the published revision. Choose a save row to resume a playthrough.

Draft checkpoints normally live under `Saved Games\Theocracy\Custom Campaigns\<campaign ID>\drafts\<revision ID>\` as `save00.tsg` through `save09.tsg`. The game displays these as Draft 1 through Draft 10.

Publishing creates an immutable revision. An older progress save stays linked to the revision it was created from. Drafts and progress saves have separate slots. Stock Prophecy saves remain in the ordinary game catalog.

### Assign a mission province

Open **Missions** and turn off every mission listed for that province. Apply the changes, then use **Assign** over the province and choose its new owner. In a campaign JSON file, set those missions to `"enabled": false` and list the province under its new tribe. Disabled missions stay dormant in play. Nine Hills retains its neutral llama masters.

Full JSON imports also accept Llamas, Llama Masters, and Traders. Imported starting stock can exceed a building's normal capacity. Deliveries can resume as supplies are used and space becomes available.

### Share an editable campaign

1. Open **Custom Campaigns → Edit campaigns**, select your campaign, and choose **Export Campaign**.
2. Select the published revision or a saved draft. In Windows Save As, choose a folder and a filename for the JSON. The editor opens the selected campaign after exporting it.
3. Share that JSON file. To import, click **Import Campaign** and select the file in the Windows file picker. A successful import opens a new campaign with **Draft 1** saved.
4. To play an imported campaign, publish Draft 1 from **Edit campaigns**, then select it under **Play campaigns**.

The editor exports a full format 2 campaign using the chosen revision. It includes all 44 provinces, roads, diplomacy, missions, rules, and starting buildings and units. The receiving game uses its own Copy Prophecy or Start Fresh template for terrain and protected scenario state. Older format 1 edit files still import.

Use zero-based province and tribe IDs, native object type IDs, and one-based mission IDs. Keep an object's ID when moving it. Change its tile to the new position, or use an unused ID to add a unit or building. New units without a tile are placed on distinct free tiles near the province's birth location after explicitly positioned units. Invalid edits fail before the campaign is added to the catalog.

Authored road waypoints are consecutive Realm map points between the town anchors. Omit the waypoints to let the editor generate a route. Stock road geometry and scripted mission structures are protected.

Assign provinces through each tribe's `provinces` list. Move an ID from one tribe's list to another to transfer it. Removing an ordinary province from every list sets it to Neutral. Update explicit building owners and unit tribes to match the transfer, or omit those fields to inherit them from the transferred province. Set `start` to a province that tribe owns, or omit it to use the stock start rules. An enabled non-player tribe can have an empty list. Scripted ownership is protected, and the player needs at least one province.

For Spanish invasions, set the rules field to a date alone or to an explicit schedule.

~~~json
{
  "spanish": [
    {"date": [1520, 1, 3], "landfall": 15},
    {"date": [1520, 1, 3], "landfall": 25},
    {"date": [1520, 2, 6], "landfall": 32}
  ]
}
~~~

This sends armies to the first two provinces on the same day and sends the third on the later date. Each entry represents one army. The landing picker lists all 27 provinces on the shipped Realm coastline. The JSON accepts up to 64 entries and processes them in date order. A date alone, such as `"spanish": [1520, 1, 3]`, shifts the first arrival and keeps the stock coastal choices and follow-up waves. Use `"spanish": "stock"` for the original dates too. Older date, landfall, and count objects remain readable.

Use **Tab** or **Down** to move the keyboard focus, **Up** to move back, and **Space** to activate the highlighted button.

Starting a new custom playthrough tops up ordinary playable and neutral provinces to at least five slaves. Scripted mission rosters retain their original setup.

To remove a campaign, select it under **Edit campaigns**, click **Delete campaign**, then **Confirm delete**. It disappears from both campaign lists. The editor moves its revisions, drafts, and saves into a folder named `.deleted-<campaign ID>` inside the custom campaign folder. Restore it by closing the game and removing the `.deleted-` prefix from the folder name.

## Realm editor controls

These are the defaults. Change them in **Options → Controls → Editor Keys**. The editor panels show your current bindings.

| Key | Action |
| --- | --- |
| E or right-click | Edit a province owned by a playable tribe or Neutral. Active battles and scenario-reserved owners are protected. |
| T | Set the selected province as its owner's starting province. Press T on the same province again to restore that tribe's stock start. |
| V | Choose the victory condition. Enter 0 for stock rules or 1–44 for a province ownership target. |
| O | Choose a default for province assignments. On an unpublished Start Fresh draft, this dialog also offers removal of eligible tribes. |
| G or Save draft | Save a draft checkpoint. |
| L | Set the Spanish arrival date, choose one to three armies, and pick a separate coast for each army. Random coastal landfalls and the stock invasion are also available. |
| K | Open the tribe participation picker in a Start Fresh draft. Turning an eligible tribe off makes its territory and its own local units neutral. Visiting units keep their tribe. The player tribe stays enabled. Turn a tribe back on to assign new territory. |
| H | Edit the starting mana for the selected province's tribe. Choose a school and enter an amount within the game's limit. |
| J | Set jewels for the tribe that owns the province. |
| M | Open the campaign-wide mission checklist. Click any mission row to switch it **On** or **Off**, then choose Apply or Cancel. |
| D | Choose two participating tribes, review their current relationship, and set a new one. |
| R | Press over each endpoint, then confirm the named pair. Adds a route between neighboring provinces or edits their existing road. Silversand can also connect to Sword Ring, Tuap’s Dam, Spearhills, and Tlaloc’s Coast through intervening provinces. |
| X | Clear stored goods. Press twice to confirm. |
| P | Pick and confirm the player tribe. Save and reopen the draft to load that tribe into the editor. |
| Y | Open the selected province's owner picker. Choose a tribe or **Neutral**, then confirm the assignment. |
| C | Point at a province and confirm **Clear units** to empty all factions' rosters there. Save the draft to keep the change. |

Assigning a province transfers its existing roster to the new owner and tops
it up to at least five slaves. A transfer with units from a third tribe is
blocked until those units leave. To make a province neutral, choose **Neutral**
in the **Y** picker and confirm. Neutral assignments receive at
least five slaves and three archers. A province made neutral can no longer
serve as its former owner's custom start.

The **Player tribe** label identifies the selected player faction on the Realm map.

## Province editor controls

| Key | Action |
| --- | --- |
| B / left-click | Cycle the building template with **B**, then left-click a valid footprint to place the completed building. For a Small Barracks, pick Swordsman, Spearman, or Archer. **P** also places the selected building. |
| J | Edit the stockpile of the pointed building. Choose a resource, enter the amount, then select Apply once the total fits the building. |
| U / left-click | Select or cycle the starting-unit type with **U**, then left-click a free land tile to place it. **I** also places the selected unit. |
| R / left-click | Cycle Gold, Jade, and Stone deposits with **R**, then left-click a valid footprint. **T** also places the selected deposit. |
| X | Enter or leave Remove mode. Click an eligible building or deposit, then click it again to confirm. Apply the province edits when returning to Realm View. |
| G / N | Apply or cancel. In your own province, then use the normal Return to Realm control. |

The footprint preview uses native placement checks. The editor controls stay visible in neutral provinces and in Bird’s Eye View. The highlighted footprint follows the tile selected by the cursor in both supported views. The editor protects essential structures and declines removal of a building with workers or references. Return to Realm View to apply or cancel edits before saving the draft.

Inside a province, **C** queues the same unit removal. Press **G** to apply it on return to Realm View, or **N** to cancel. Scripted mission rosters are protected. New playthroughs still apply the usual starting-roster minimums.

**Prophecy Overlay** in Game Settings shows campaign resources and generic mission markers. An owned province can show quantities and revealed mission names. Custom revisions record starting sources and enabled missions. Live reserves take precedence where available.

Mission creation and relocation, arbitrary terrain editing, and deletion of individual units are outside the editor's tools.
