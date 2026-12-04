# Prototype M0: stock Azahar + USUM One Screen

Run on 2026-11-20. Everything here was executed, not inferred. Inputs were injected
through the plugin's test channel (file commands on the emulated SD card), which feeds
the game's own pad reader, so the game sees them as button presses. **No physical
controller was pressed during these tests.**

## Setup under test

| | Mac (development) | AYN Thor |
|---|---|---|
| Emulator | Azahar 2126.2, macOS arm64, official release | Azahar 2126.1.1-vanilla, as already installed |
| Plugin | `usum-onescreen.3gx` v0.1.1, official release | same file |
| Game | user's Ultra Sun (USA) dump + v1.2 update (`0x0820`) | same |
| Layout | Single Screen | Single Screen, aspect 16:9, second-display output off, 5× resolution |

Plugin boot log on both: `USUM One Screen: Pokemon Ultra Sun 00040000001B5000 v2080 (0x0820)`,
five hooks reported, `hooks: all ok`.

## Vertical slice results

| # | Step | Mac | Thor | Evidence |
|---|---|---|---|---|
| 1 | Full-screen overworld | pass (5:3) | pass, fills the 1920×1080 display | `t-field.png`, `t-hd.png` |
| 2 | Enter a wild battle | pass | pass (walked into tall grass, scene → `Battle`) | plugin log |
| 3 | Single-screen battle menu | pass | pass: Fight / Bag / Pokémon / Run on the top screen | `s-battle-menu-top.png`, `t-battle.png` |
| 4 | Select and execute a move | pass | pass: A, A used Tackle; PP 32 → 29 over the battle | `t-moves.png`, `party` output |
| 5 | Return to exploration | pass | pass (scene → `FieldRo`) | plugin log |
| 6 | Party and Bag, no lower screen | pass | pass; panel mode stayed `off` throughout | `t-party.png`, `t-bag.png` |
| 7 | Save and load | pass | pass: save file hash changed on save; after a full app restart the party showed the post-battle PP | `stat`/`sha256sum`, `party` output |

Screenshots are in `.local/shots/` (not committed: they contain game imagery).

Frame rate on the Thor at 5× resolution, measured by the plugin's frame counter while
walking: 698 frames in 23.33 s = **29.9 FPS**, the game's native rate. Same result at 1×.

The Thor's second display showed the device's own launcher, not the 3DS bottom screen,
once `secondary_display_layout` was set to 0 (`t-bag-second.png`).

## What the prototype shows is not good enough yet

1. **16:9 is a stretch, not widescreen.** The released plugin build has no widescreen
   hook, so Azahar stretches the 5:3 image by about 7% horizontally. Characters and UI
   are visibly wider. Real widescreen needs the plugin's unreleased widescreen code
   built from source (M2/M3).
2. **UI is 400×240 scaled up.** At 5× the 3D geometry is sharp, but the plugin's menus
   and the game's 2D are soft and blocky on a 1080p panel. This is the limit route B's
   overlay exists to remove.
3. **Save confirmation is invisible.** X then Y opens "Would you like to save?" on the
   hidden bottom screen only; the top screen shows the plain overworld. Pressing A
   saves, but the player gets no prompt. First native screen to add.
4. **Touch controls overlay is still drawn** on the Thor (faint START/A/B/X/Y). It can
   be hidden in Azahar's in-game menu; not automated yet.
5. **Textures are low resolution** regardless of scale (expected; texture packs crash
   Ultra Sun at boot per the plugin's docs, not tested here).
6. The starter-choice and nickname keyboards were passed through but not inspected.

## Second round: newer plugin build, widescreen, controller

Run later the same day on the Thor with the post-game save (Heahea City, six level-100
Pokémon).

**Plugin build.** The v0.1.1 release has no `[display]` settings at all. Upstream's CI
artifact from `main` (run 43242182837, commit `dce33de`, 2026-11-12) does. It was
installed on the Thor in place of v0.1.1; all hooks reported OK, including the three
widescreen hooks. v0.1.1 is kept in `.local/dl/`.

**Real widescreen works on the Thor.** With the plugin's `aspect = 16:9` and Azahar's
`aspect_ratio = 1`, the overworld renders with a wider field of view and correct
proportions (round Poké Ball sign, normal-width character) across the full 1920×1080
display: `w-field.png`. Menus are drawn at 5:3 in the centre with tinted side bands and
are visibly sharper than in v0.1.1: `w-xmenu.png`, `w-party.png`. Frame rate while
walking: 512 frames in 17.11 s = 29.9 FPS. Not yet checked in widescreen: battles,
cutscenes, the edges of maps.

**The Thor's built-in controller is mapped.** Events were injected at the controller's
kernel device (`/dev/input/event9`, "Odin Controller"), which is the same path a real
press takes, and the plugin reported what the game received:

| Thor control | Game received |
|---|---|
| A (south), B (east), X (north), Y (west) | A, B, X, Y |
| L1, R1 | L, R |
| Start | Start |
| D-pad | D-pad |
| Left stick | circle pad |
| R2 | ZR: opened the plugin's map |
| L1+R1 | cycled the bottom-screen fallback panel |
| Right stick, L2 | moved the fallback cursor, tapped |
| Select | not observed (the plugin framework takes Select for its own menu) |

A person has still not played it by hand; feel, dead zones and latency are unjudged.

**Save prompt can be made visible by configuration.** With `[panel] auto = on` the
plugin shows the game's "Would you like to save?" dialog in a corner panel on the top
screen (`v-saveprompt.png`), so saving is no longer blind. Cost: while any panel is up in
widescreen the whole picture drops to 1x resolution, because the plugin composites on
the CPU. `save_key = R+Y` (quick save with a small notice) is also set but not yet tried.

**New defect seen.** With the map open (R2) while Rotom had a chat pending, the map's
picture area showed a fragment of Rotom's dialogue instead of the map: `w-map.png`.

## Third round: our own builds on the Thor

**Stars Deluxe app.** Azahar 2126.2 with `emulator/stars-deluxe.patch`,
built on the Mac (`assembleVanillaRelease`, arm64 only, 29 MB APK) and installed as
`io.github.starsdeluxe.emu` beside stock Azahar. Its data folder is `/sdcard/StarsDeluxe`.
With an empty config it booted Ultra Sun single-screen at 16:9 and 5x, loaded the
plugin, hid the touch overlay and left the second display on the Thor's launcher:
`sd-game.png`, `sd-game-second.png`. 321 frames in 10.73 s = 29.9 FPS. The setup wizard
still asks for the all-files permission and the two folders; removing that is M4 work.

**Plugin from source.** `tools/build-plugin.sh` builds `plugin/` in the devkitARM
container inside a Lima VM on the Mac (devkitPro's installer needs admin rights and its
package server refuses scripted downloads; GitHub Actions is not available on this
account). The source build hooks cleanly on the Thor. First change of ours: 16:9 and the
automatic fallback panel are now the defaults, verified by booting with no settings file
(`aspect 1.777778`, `auto on` in the plugin log). The plugin's host tests do not compile
on macOS (`malloc.h`); they need to run in the VM.

**Menu sweep on the Thor (stock Azahar, upstream main build, widescreen).** Opened from
the plugin's X menu:

| Entry | Result |
|---|---|
| Pokédex, Trainer Passport, Options, Battle Video | native top-screen screen, no fallback; B returned to the field |
| Pokémon Refresh | opened in the full fallback view; B did nothing, three taps on likely back-button spots did nothing, and the bottom screen showed the Pokémon with no buttons. Had to restart. **Blocking defect for a no-bottom-screen build.** |
| Photo Album, Quick Link | not reached (the sweep was stuck in Refresh) |

## Fourth round: battle in widescreen on the Thor, and our first UI change

Wild battles on Route 4 in the Stars Deluxe app (post-game party), all with the fallback
panel off and buttons only:

| Step | Result | Defects seen |
|---|---|---|
| Command menu | works; 3D correctly proportioned at 16:9 | info box and menu covered the middle of the scene (addressed below) |
| Move list, L for description | works | description uses a different font with awkward line breaks |
| Z-Move (R to arm) | executes (Inferno Overdrive, Decidueye's Z) | Z list shows usable rows as "Unavailable" for several seconds and logs "No Z-Power in this slot" for a move that then fires; plugin cursor and game cursor disagree; B needs 2-3 presses to leave |
| Switch, then Mega Evolution | works (Salamence Mega Evolved) | "Mega Evolve OFF" label lags after R; first A on the target page dropped; Switch/Cancel popup late |
| Bag in battle | opens, R cycles pockets | D-pad moves a tab highlight that does nothing; unlabeled L hint; HUD fragments in two corners |
| SOS ally called | targeting page worked | |
| Run / win | returns to the overworld | text box draws over the player HP bar during messages |

No crashes. Overworld stills at 16:9 looked correct; pop-in at the screen edges while
moving was not examined.

**Our first UI change** (`plugin/`, built with `tools/build-plugin.sh`, tests pass in the VM):
the default battle layout is now `bar` (a compact command strip, bottom right) and the
foe-info window is only as tall as its text instead of a fixed 154x112 box. Verified on
the Thor: `n-menu.png`. A `reload` test command re-reads the settings file without a
restart.

A third start point, `route4-grass` (standing in tall grass on Route 4), is kept in
`.local/startpoints/`. Scripted walking is not repeatable enough to rely on: the same
stick sequence ended in different places on two runs, so tests should start from saves.

**Pokémon Refresh, second look.** Opened from the X menu in the Stars Deluxe app, the
game's own bottom screen (captured through the plugin, `rf1-bottom.png`) shows the lead
Pokémon from behind with none of Refresh's buttons, and stays that way: A, B, a tap on
the Pokémon and taps where the back button should be all do nothing, with widescreen on
or off. So this is not a missing native screen; Refresh itself is not reaching its
usable state here. Not yet separated: plugin interference versus an emulation problem
(next test: the same save in stock Azahar with the plugin loader off, by hand).
Until solved, the X menu entry must be disabled, because entering it forces a restart.

## Fifth round: fixes found by testing on the Thor

- **Controller did nothing in the Stars Deluxe app.** A fresh install has no bindings
  (stock Azahar on this Thor had the user's). The app now auto-maps once on first run
  (face buttons by label, d-pad as hat axes). Re-tested through the controller's device
  node: A, B, X, Y, L1, R1, Start, left stick, d-pad all reach the game; R2 opens the map.
- **Automatic fallback panel reverted to off.** As a default it made the game's low-res
  bottom-screen X menu flash in a corner for a second or more before the plugin's native
  X menu appeared (`x-new3.png`).
- **Saving is no longer blind.** Quick save is bound to **R+Y** by default: it drives the
  game's own save through its menu and shows "Saving..." then "Saved" on the top screen.
  Verified with the real controller: the save file's timestamp changed and the log
  reports `save: saved`. X then Y still opens the invisible prompt; that path needs a
  native confirm.
- **Pokémon Refresh is greyed out** in the plugin's X menu and can no longer be opened,
  because entering it needs a restart to leave (`x-new2.png`).

**Pokémon Refresh, cause narrowed (desktop emulator).** On the clean early-game save
Refresh works: first a four-page tutorial (pages turn only by touching the arrow, B
closes it), then the Pokémon faces the player with the usual buttons, and **B leaves**
(`rfm-rowlet7-bottom.png`). The dead-end happens only with the post-game save, with the
plugin's v0.1.1 release as well as our build, widescreen on or off. So it is not the
plugin's drawing and not widescreen; it is something about that save's lead Pokémon or
state. The entry stays greyed out for now because the user's real save is the one
affected. Still to do: try another lead Pokémon from that save.

## Sixth round: the HD overlay, and catching / PC boxes / Pelago on the Thor

### HD overlay (route B's core) works on the Thor

Mechanism (see `plugin/Includes/UI/Record.hpp`, `emulator/README.md`): while the Stars
Deluxe app is the host, the plugin's `Canvas` and `Layer` record what every native screen
draws (rectangles, strip runs, lines, triangles, text as strings, images by address) into
display-list slots instead of rasterising at 400x240. The app finds the block, sets the
host flag and replays the lists with vector graphics at the panel's resolution.
One mechanism covers every plugin screen; there is no per-screen code in the app.

Verified on the Thor with screenshots of the real display:

| Screen | List size | Result |
|---|---|---|
| X menu | 2.6 KB | sharp shapes and outlined text at 1080p: `hd-x4.png` |
| Party (6 Pokémon) | 7.8 KB | `hd-party.png` |
| Summary | 4.0 KB | `hd-summary.png`; fragments of the game's own top-screen summary show around the layer |
| Bag | 6.5 KB | item list, description, party strip, pocket icons: `hd-bag.png` |
| Battle command strip + foe box | 0.6 KB | `hd-battle.png` |
| Battle move grid | 2.4 KB | `hd-moves.png` |

Frame rate with the HD X menu open: 422 frames in 14.11 s = 29.9 FPS; the app's UI thread
drew its frames in 7 ms (median). Because the plugin no longer writes to the framebuffer,
the 3D scene behind a menu stays at 5x instead of dropping to 1x.

Things that had to be found on the device:
- Writing the host flag before the plugin started made the 3GX loader refuse the plugin
  ("Checksum failed"). The plugin now announces the block when it starts and the host
  waits for that.
- The app's input overlay is a SurfaceView, and a SurfaceView clears everything drawn
  before it in the window, so the overlay view must come after it.
- Backgrounds and HP bars arrive as hundreds of one-pixel strips; a run-length command
  halved the lists. Slots are 16 KB, and the plugin now asks for a 10 MiB memory block
  (the game still boots and plays with it).

Not yet done: text uses Android's sans-serif, not the game's font; the lists assume the
plugin's 16:9 layout (centre 5:3); screens that draw into the 3DS framebuffer directly
(fallback panel, map picture, side bands) are not recorded.

Also new: the app opens Ultra Sun directly on a cold start (it is a launcher for one
game), and its audio is muted in its own config (`volume = 0`) at the user's request.

### Catching, PC boxes, Poké Pelago (plugin's own drawing, before the overlay)

| Item | Usable with buttons, top screen only | Defects |
|---|---|---|
| Catch, first of a session | partly | works to "Gotcha!"; a ball far down the list sat on "Throwing..." ~15 s; the "Where do you want to send it?" choice is only on the bottom screen |
| Catch, later in the same session | **no** | every throw ends in "The game didn't answer, try again" (2 of 2 sessions; a restart clears it) |
| Nickname keyboard | yes | typed a name, START then A accepted it |
| Party full, sent to Box | yes | |
| Pokémon Center heal | yes | "Rotom wants to talk" banner stays over the dialogue |
| PC boxes | yes | names clipped and overlapping icons; carried Pokémon has no sprite; box turns take 3 s or more; search, judge and multi-select missing |
| Poké Pelago | **no** | isle view is bottom-only; the leave prompt's Yes/No is bottom-only and A is ignored: a dead end |
| Festival Plaza, Pokédex lists, trainer battle | not tested | |

Ranked gaps from this round: (1) no second catch in a session, (2) Pelago cannot be left,
(3) Pelago's isle view is never on top, (4) the "send to" choice after a catch is blind,
(5) Bag input dropped while the list is busy.

## Seventh round: closing dead ends with the HD panel (all on the Thor)

- **HD fallback panel.** While the app is the host, the plugin no longer copies the bottom
  screen into the top one at 400x240. It publishes the wanted mode (off / corner / large)
  and its touch cursor; the app switches the renderer to a custom layout that shows the
  real bottom screen at the renderer's resolution, and draws a frame and the cursor.
  `pn-1.png`, `pn-2.png`.
- **Poké Pelago is usable and can be left.** Two causes: the "leave?" probe sampled the top
  screen at 5:3 positions, which miss at 16:9 (fixed: positions follow the widescreen
  squeeze), and the isle view only existed on the bottom screen (now kept up as a large HD
  window above the L / R / START / B bar). B leaves in 219 frames. `pg-1.png`.
- **Festival Plaza**: opens with its bar (L Party, R Bag, START Profile, B Leave); walking
  works; B leaves. Its hub submenus were not exercised.
- **After a catch**, the "Where do you want to send it?" choices appear in the HD corner
  window instead of being answered blind. `c1-send.png`. Any battle page the native menu
  has no screen for gets the same window.
- **Automatic fallback is the default again** (`auto = on`): Quick Link and the game's own
  dialogs show in the HD window (`df-ql.png`). The X menu's fallback waits 15 frames, so it
  no longer flashes when X is pressed.
- **PC boxes in HD**: opened from the field with the plugin's PC-anywhere; icons only (the
  header names the Pokémon under the cursor), shiny marks, pick up / move / details all
  work. `bx-2.png`, `bx-3.png`. A full box is a 14.5 KB list, so lists are now 32 KB.
- **Dim backdrop** behind menus that cover the screen, so leftovers of the game's own top
  screen do not show around them. `sc-sum.png`.
- **Summary PP**: the maximum ignored PP Ups ("PP 24/15"); now "PP 24/24".

**Second catch in a session, reproduced on the Thor.** The first catch works end to end
through the HD Bag. In the next battle the plugin reads the Bag correctly and opens the
ball's page, but the game itself ignores "Use": a manual touch on the button and a plain A
press (native battle menu off) do nothing either; B backs out and Run works. So this is not
a wrong tap or a stale read in the plugin. Cause not yet established; the leading theory
is that this 100% save has no free PC box slot left after one catch (party full), and the
game refuses to throw a ball it has nowhere to put. Under investigation in the desktop
emulator.

## Eighth round (Thor)

- **Pokédex in HD**: the island list, a species list and an entry page (the 3D model at 5x
  behind the info card) all render through the overlay; B backs out. `dx-1.png`,
  `dx-2.png`, `dx-3.png`. The entry's description text is on the bottom screen only.
- **Z-Moves**: R arms Z-Power; the Z list correctly marks only the move the held crystal
  converts ("Z: Spirit Shackle" for Decidium Z) and greys the rest; choosing it played the
  full Z-Move sequence. The earlier "usable rows shown as Unavailable" report was the list
  being right about a crystal that fits one move. `z-3.png`, `z-5.png`.
- **Move grid navigation**: the bar layout shows moves 2x2 but Up/Down walked the list, so
  Down from the top right went to the bottom left. Up/Down now stay in the column.
- **Launcher icon**: the app has its own icon (original star artwork), so it no longer
  looks like Azahar in the Thor's app list.
- A field NPC's dialogue (the game's own top-screen text box) is correctly proportioned
  at 16:9. No trainer who still battles was found near the save's position, so trainer
  battles remain untested.

**Second catch, resolved.** The post-game save holds 959 of 960 box Pokémon and a full
party (counted with the plugin's `box` command on the Thor), so exactly one catch fits.
After that the game ignores "Use" on a ball without any message; that is the game's rule,
not a plugin fault. The Bag now says "Your party and PC Boxes are full!" instead of
"The game didn't answer" (`k2.png`, verified on the Thor: catch 1 works, catch 2 shows the
notice). The same investigation fixed a real misread: a pocket's item count is one byte,
and the bytes above it are the pocket's remembered scroll position, which made a reopened
pocket look empty.

## Ninth round: performance baseline and model outlines (Thor)

**Frame rate, measured.** Game frames are counted by the plugin; real time by the host.

| Condition (5x resolution, Route 4) | Game frames per real second |
|---|---|
| Normal (100% speed limit) | 29.7 to 29.9 |
| Speed limit raised to 400%, standing | 51.6 |
| Speed limit raised to 400%, walking | 51.5 |

The display is fed 59.5 frames per second (each game frame shown twice), worst gap 25 ms,
so pacing at 30 is already even. Two conclusions: the 30 is the game's own logic rate (the
emulator is not the limit at normal speed), and at 5x the Thor cannot produce 60 game
frames even uncapped (52), so a real 60 needs both a game-side patch and either a lower
internal resolution or a cheaper renderer path. Next measurements: the same test at 3x and
4x, and where the time goes (CPU emulation vs GPU).

**Model outlines removed.** The game enables its edge pass through one setter in the main
image (`add r0,r0,r1,lsl #2; str r2,[r0,#4]; bx lr`, at 0x0042FBA0 in Ultra Sun v1.2, one
match). The plugin finds it by its bytes, checks it, and replaces the store with a no-op:
`[display] outlines = off` (the default; `on` restores it, and `reload` applies either
live). Technique: the Sun/Moon "no outlines" patch by Kaphotics. On the Thor the trainer
and Pokémon models in battle draw without edge lines and keep their shading
(`ol-battle-off.png`). Models already on screen keep their state until they are set up
again. Not yet checked: cutscenes, the summary and Pokédex models, Poké Pelago.

## Tenth round: new HUD and the 60 FPS investigation (Thor)

**Design system applied** (host HD only; the plugin's 400x240 drawing is unchanged):
navy glass surfaces, flat cards, sun-gold selection, Nunito, 150 ms open / 90 ms close
transitions. Screens converted: X menu (glass tiles with a colour bar, `nx-1.png`), Party
(`ds-party.png`), Bag (`nb-bag.png`), summary, Pokédex and PC box backgrounds, battle.

**Battle HUD** (`hud-cmd.png`, `hud-moves-z.png`): no window behind the choices; commands
are four chips; moves sit on a diamond matching the d-pad, so a direction selects that
move and A confirms. Each chip shows type, PP and an effectiveness mark; a strip shows
category, power, accuracy and the Mega/Z state. Defect seen: the game's own message box
can still draw under the command chips at the start of a battle (`nx-battle.png`).

**60 FPS: what was measured.**

| Internal resolution | Game frames per second, speed limit lifted |
|---|---|
| 1x | 120 (the 400% ceiling) |
| 3x | 109 |
| 4x | 81 |
| 5x | 52 |

So the Thor can render 60 at 4x (1600x960) and below, not at 5x.

The game has a frame-interval flag (byte at 0x33F67FE9 in v1.2: 1 = 30, 0 = 60; the
community "60FPS" code by Reshiban writes it). Tested live:

| Setting | Game frames per second | Distance walked in 30 game frames |
|---|---|---|
| Stock | 30.1 | 400 units |
| Flag = 0 | 59.4 | 448 units |
| Flag = 0 and the float beside it set to 0.5 | 59.4 | 448 units |

The distance per frame does not halve, so the flag makes the whole game run at about
twice its speed: it is a frame-interval switch, not a 60 FPS mode, and the neighbouring
float is not a time scale. **A true 60 is therefore not a setting.** It needs either the
game's per-frame steps halved system by system (movement, animation playback, timers,
battle scripts, audio sync), or the emulator generating in-between frames from two logic
steps. Neither exists yet; both are research. What is real today: overlay menus and
transitions already run at the display's rate, and 30 is evenly paced.

## Eleventh round: the game's own on-screen text and plates, in HD (Thor)

The game's top-screen 2D (HP plates, message windows, dialogue) was the last 400x240
element. It is now replaced without touching game logic: the game's windows keep running
and are only hidden; what they say is read and redrawn by the host.

**Mechanism.** The plugin already hooks the game's 2D layout pass (`nw::lyt::Pane`
`CalculateMtx`). Added there: a list of pane-name prefixes to hide (a pane, or any ancestor,
matching one gets alpha 0), in two groups (battle, field); and a copy of the UTF-16 string
of chosen text panes each frame (`TextBox` keeps it at +0xA4), with control tags stripped.
Debug commands: `panes` lists every pane (name, position, size, alpha), `hide WORD` hides
by prefix, `textpanes` dumps the message panes' fields.

| Replaced | Game panes hidden | New drawing | Evidence |
|---|---|---|---|
| Battle HP plates, ball rows, exp gauge | `HP_`, `BG_HP_`, `Ball_`, `StarPlate_`, `Gauge_0`, `Gauge_Exp` | glass plates: name, level, HP bar, HP numbers for the player | `pl-2.png`, `pl-3.png` |
| Battle message window | `Plt_Msg` | glass strip, one or two centred lines; not shown while the command menu is up | `ms-intro.png`, `ms-move.png` |
| Field dialogue window | `Pos_TalkWindow` | glass box with a gold "continue" arrow and a gold speaker tag when the game names one | `dg-t1.png` |
| Rotom's field speech (plugin screen) | n/a | light card with a lagoon edge, distinct from people's dialogue | `dg-1.png` |

Also restyled this round: summary rows and move cards, PC box plates, Bag party strip and
pocket tab, HP/PP gauges (rounded, no black frame), a near-opaque navy backdrop behind
full-screen menus.

Added after: the plates show the caught mark, gender (checked against the game's own
plate), shiny mark, a status-condition chip and the player's nickname (`pm-1.png`). Signs
and system messages use the same window as dialogue and get the same HD box (`sg-1.png`).
An overlay bug was found and fixed here: in one build the block's 8-byte marker straddled a
memory page, the app's page-by-page scan missed it, and the game silently fell back to
400x240 drawing. The block is now aligned and the scan overlaps pages.

Known gaps: the HD plates show no Mega mark yet;
messages appear whole instead of letter by letter; double battles draw only the first
battler on each side; the money window, location banners and cutscene subtitles are still
the game's own; text with unusual control codes (coloured words, button icons) is shown
with the codes removed.

## Not tested

- Hand play on the Thor's controls (mapping is verified above; feel is not).
- Trainer battles, double battles, catching, items in battle, Pokédex, PC boxes, map.
- Audio quality, long-session stability, battery and heat.
- Windows.

## Changes made to the Thor

Also installed: the Stars Deluxe app (granted all-files access by the user) with its own
folder `/sdcard/StarsDeluxe` holding copies of the update, save and plugin.

All inside Azahar's user folder `/sdcard/roms/3ds`. Originals of the ROM and update were
only read.

- Added `sdmc/luma/plugins/00040000001B5000/usum-onescreen.3gx` (now the `main` CI build).
- Added the installed v1.2 update under `sdmc/Nintendo 3DS/…/title/0004000e/001b5000`
  and its ticket under `nand/dbs/ticket.db/`.
- Added an Ultra Sun save under `…/title/00040000/001b5000`: first the Route 1 test save,
  now the user's post-game save. There was no Azahar save for this game before today.
- `sdmc/usum-onescreen.ini`: `aspect = 16:9`.
- `config/config.ini`: `plugin_loader = true`, `allow_plugin_loader = true`,
  `aspect_ratio = 1`, `secondary_display_layout = 0` (was 2), `resolution_factor = 5`.
  The original is saved at `.local/thor-backup/config.ini.orig`; push it back to undo.

## Reproducing

```sh
tools/boot.sh                       # Mac: start the isolated instance with the local dump
tools/psd.py send "press a" scene   # inject input, read state
tools/psd.py shot name              # both 3DS screens as PNG

tools/thor.sh start                 # Thor: launch the game directly in Azahar
tools/thor.sh send "press x" scene
tools/thor.sh shot name             # the Thor's real display
```

Useful plugin commands: `press KEY [FRAMES]`, `stick X Y [FRAMES]`, `scene`, `where`,
`party`, `bag`, `battle`, `xmenu open pokemon|bag`, `perf on`, `perf`.

Known harness problems: Azahar on macOS ignores SIGTERM (the scripts use SIGKILL), two
instances sharing one SD folder steal each other's commands, and at 5× emulation speed
menu inputs need longer waits than the plugin's own scenarios assume.
