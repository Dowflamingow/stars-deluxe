# Stars Deluxe: roadmap from prototype to product

Written 2026-11-20. "It works" is not the finish line; the target is a game that feels
designed for one 16:9 screen and a controller. Status of what exists is in
[PROTOTYPE.md](PROTOTYPE.md); the architecture is in [ARCHITECTURE.md](ARCHITECTURE.md).

## Where the prototype stands

- The Stars Deluxe app boots straight into Ultra Sun on the Thor: one screen, real 16:9,
  5x resolution, 29.9 FPS.
- Every plugin menu (X menu, Party, summary, Bag, Pokédex, PC boxes, battle) is replayed at
  the panel's resolution from display lists. One mechanism, no per-screen host code.
- Screens with no native version show the real bottom screen in an HD window with a cursor.
- Saving, Poké Pelago, catching (including the full-boxes case), Z-Moves and Mega Evolution
  were verified on the device with scripted input. Nobody has hand-played it.
- Broken or unknown: Pokémon Refresh on the post-game save, Festival Plaza submenus,
  trainer and double battles, long sessions, Windows.

What is wrong with it as a product: the menus are the 3DS designs redrawn sharply. Each
screen has its own colours (yellow X menu, green party, orange bag, red Pokédex), heavy
black outlines, bevelled 2012-style plates, a system font, no motion, and everything sits
in the centre 5:3 of a 16:9 screen. It reads as a good emulator plugin, not as a game.

## Visual direction (from the Legends: Z-A references)

What those screens do that is worth adapting, and why it helps:

| Idea | What it is | Why it is better for the player |
|---|---|---|
| The world stays the picture | HUD lives at the edges; no full-screen panels in battle | You keep seeing the fight; less mode-switching |
| Buttons are the menu | Four moves sit on a diamond that mirrors the face buttons | One press per move instead of cursor travel then confirm |
| Flat, translucent surfaces | Dark glass panels, thin light strokes, no bevels or black outlines | Text contrast comes from the surface, so it stays readable over any scene |
| One accent, used sparingly | A single highlight colour marks selection and focus | You always know where the cursor is |
| Clear type hierarchy | Small caps labels, large values, one family, two weights | Faster scanning; fewer competing sizes |
| Persistent party strip | Small portraits with HP along the bottom | Team state without opening a menu |
| Event toasts | "X used Y" slides in at the side and leaves | Battle text stops blocking the screen |
| Motion with purpose | Short slides and fades on open, close and selection | Feels responsive; shows where things came from |

What must stay Alolan, so it is not a copy: the palette comes from Ultra Sun itself (deep
ocean navy surfaces, sun gold as the single accent, hibiscus coral for danger, lagoon teal
for secondary), rounded "sea glass" corners instead of Z-A's angular cuts, the game's own
type icons, item sprites and Pokémon icons, and Rotom as the frame for field tools.

## Design system (the rules every screen follows)

- **Surface**: `#0E1B2E` at 86% opacity, 1.5 px inner stroke `#FFFFFF` at 14%, radius 14.
- **Raised row**: `#1B2C47`; selected row: sun gold `#FFC93C` fill with navy text.
- **Accent**: gold `#FFC93C`. **Danger**: coral `#FF5A5F`. **Good**: `#3DDC84`.
  **Secondary**: lagoon `#34C6C0`.
- **Type**: one rounded sans family bundled with the app; labels 60% white, values 100%.
- **Prompts**: button glyph + verb, bottom edge, same order everywhere (confirm, back, extra).
- **Motion**: 140 ms ease-out slide + fade on open, 90 ms on close, 80 ms cursor glide,
  rendered at the display's refresh rate regardless of the game's 30.
- **Layout**: 16:9 safe area with 48 px margins; menus dock to an edge, they do not sit in
  a centred 5:3 box.

## Cleaner 3D models

- **Edge lines off (done 2026-11-20)**: `[display] outlines = off`, default. See PROTOTYPE.md.
- Check every place models appear: cutscenes, summary, Pokédex, Pelago, Festival Plaza.
- Follow-ups for a modern look: texture filtering on model textures, anti-aliasing at
  the renderer level, and the field's low-resolution shadow map.

## Immediate bug fixes

1. ~~Pokémon Refresh dead end on the post-game save.~~ Fixed 2026-11-21: a day counter
   picked a back-turned state; cleared on entry (OVERNIGHT.md section 7).
2. ~~Move descriptions and system-font text: wrong font and line breaks in the HD path.~~
   Fixed 2026-11-21 (OVERNIGHT.md section 25).
3. ~~Battle message box draws over the player's HP bar.~~ Gone with the toasts (section 13).
4. First-run setup asks for a folder and a permission; default both. Camera, microphone
   and notification prompts removed 2026-11-21; the folder and file access remain.
5. ~~Bag in battle drops an input while a pocket is changing.~~ Fixed 2026-11-21 (section 26).

## Status at 2026-11-21 (see PROTOTYPE.md and OVERNIGHT.md for evidence)

Done and verified on the Thor: design system in code (surfaces, cards, gold selection,
Nunito, gauges, pointer); open/close transitions at display rate; battle HUD (command
chips, d-pad move diamond, HD plates with types, status, gender and caught marks, HD
messages); X menu, Party, summary, Bag (field and battle), Pokédex, PC boxes restyled;
HD field dialogue, signs and place-name tag; model edge lines removed; automated regression loop.
Open: native replacements for the remaining bottom-screen fallbacks (table below).
Not needed: "Party/Bag/PC using the full width": the overlay's 400 x 240 space already
fills about 94% of the Thor's 16:9 panel (it was planned when menus sat in a 5:3 box).
Done 2026-11-21 (day): X menu dock, battle toasts, SOS plates, shop and choice lists,
loading card and pause menu.

## Status at 2026-11-21 evening

Alpha. Done and verified on the Thor since the morning: battle as the full-quality example
(portrait plate and party strip, draining and recolouring HP with counting numbers, EXP
line, stacked toasts with icons, 2 x 2 commands, gliding selection, side panels sliding in),
the motion foundation (tagged elements, counting numbers, page cross-fades, fade-in of new
elements), pixel portraits in Party, Bag, summary and battle lists, the game's own font
drawn in HD everywhere, HD shop / selling / choices / catch questions / PC details and
options / Pokédex entries, startup card and pause menu. Remaining on the bottom-screen
window: Pokédex habitat and search, Pelago's isle picture, PC box list, Festival Plaza's
online menus. Not yet seen with the new HUD: trainer and double battles, cutscenes.

## Status at 2026-11-22 morning

Done and verified on the Thor since last night: the battle HUD enters with the first
message (no plates over the encounter flash, no blank toasts) and the party strip
staggers in; the X menu dock is the same 180 px frame as the other docks, packed, without
Quick Link and QR Scanner, and the game's field dim behind it is gone; the field Party
shows a focus card for the highlighted Pokémon and the docks move one row per press;
selections glide in every list (frame, pointer, gold fill); groups that appear in an open
layer enter on their own; gradients are drawn smooth and anti-aliased by the host;
Options, Ride Pager and Vs. Recorder use the navy surface. Still open: the remaining
bottom-screen fallbacks (Pokédex habitat and search, Pelago's isle picture, PC box list,
Festival Plaza's menus), trainer and double battles with the new HUD, Rotom's prompt on
the device. Later the same morning: summary, Bag and PC details in the navy rows; TM rows
and the Bag header name the TM's move (from the game's TM table); HD notices replace the
pixel OSD; quick save keeps the field in view; stat changes as chips. Next ideas: item
icons in the Bag rows (the icon archive a/0/6/1 is known to map item ID - 1 only up to
Potion; the rest needs checking on the device and an async icon cache).

## Status at 2026-11-22 evening

Since the morning, all verified on the Thor: navy rows everywhere (Options, Bag menus,
Party item lists, Pokédex entry plate); quick save with an HD notice and the time; TM use
with a full-size teaching screen; the Trainer Passport's data shows; the Caught! card
after a catch; foe types and stat changes as coloured chips; gliding selections and
staggered rows in every list, summary pages included; smooth host gradients. Motion
safety: duplicate tag ids fail the host tests and are logged (and fail the soak) on the
device. Soaks 22 to 31: all passed, 29.6 to 30.1 fps. Open: Marking (window), Pokédex
habitat and search, Pelago's isle picture, Festival Plaza menus, trainer / double
battles not seen on the device (Rotom's prompt now seen and compact), item icons in the Bag.

## Status at 2026-11-23, early morning

Since the evening, all on the Thor: the Pokédex search form in HD (rows, values, gliding
cursor; the game's pickers still in a window), the Ride Pager as a right-side dock with
the game's prompt and dim hidden, Rotom's prompt compact (bottom box, answers in a column),
Pelago and Festival Plaza prompts on a centred pill, the battle move info and Pokédex
entry text no longer cut off, summary pages staggering in. Every HD screen opened over
the field now leaves the field in view. Soaks 31 to 38 passed (one random encounter
timeout in 32).

## Status at 2026-11-25, past midnight

Since the 23rd (OVERNIGHT 39 to 77). On the Thor: a natural SOS shiny hunt as a long soak
(10 h+ in one battle, ~30 fps, no crash; still running), battle status tags read from the
battle record (paralysis was missing), the Rare Candy level card, the field forget page,
Refresh (Pokémon Refresh) driven from buttons, PC box turning that repeats while L/R is held.
Built but not yet installed (would restart the hunt): the HD font's glyph cache bound and
navy-and-gold Android dialogs. New: the HD overlay on a self-built **macOS Azahar** (Qt port of
the Android overlay; X menu, Bag, Party, Town Map panel and a whole battle checked), so menus
can be checked on the Mac while the Thor is busy. Story check on the Mac through Hala's grand
trial. Ultra Warp Ride: panel off during the ride, an in-plugin autopilot, and batches that
save in front of a legendary or Ultra Beast world. Open: install and check the built APK after
the hunt; 2x/3x speed at a lower resolution on the Thor; motion on the Mac in a live window;
a wormhole detector that tells white holes and ringed (legendary) holes apart.

## Status at 2026-12-01 (closed alpha)

Six closed test builds for the Discord testers (alpha.1 to alpha.6, 29 Nov to 1 Dec; alpha.5:
battle text after a knockout, so moves can be learned again, HP bars, half-installed updates;
alpha.6: the 60 fps joint bulge behind the player's forearm and the NPC arm flick), Android and
Apple-silicon Mac, release-signed (one key since alpha.2, so each installs over the last). Fixed
from tester reports: the start label and rotation cover, the unsupported-game card, Mac
Properties, the move-order page, the X menu flash and its dropped-press close, Mac full screen
(overlay as a child window), battle HP/EXP visibility, the 60 fps NPC arm flick (NPC skeletons at
whole steps), and Samsung Xclipse ground holes (no texture filter there). Logs now name the
version. Open: LenaCat's Galaxy A53 (Mali) closing at the intro (waiting for logs); heavy
defaults (4x, xBRZ) on mid-range phones; the x86 JIT port of the encounter fix (Windows/Linux);
an official plugin-only path. Next big item when the owner says go: the modern + Alola battle UI.
Public beta: Friday 4 December.

## Status at 2026-12-02 (alpha.7, two days before the public beta)

alpha.7 (2 Dec) went to the testers: Rotom's key named on its badge (D-pad Up; a Mac click also
starts the talk), the battle text following the game's Text Speed, HP bars draining when the
game's own bar does, long choice lists (up to 10 rows, in screen order), F9 on the Mac for the
bottom-screen panel, L+R off in the Poké Finder and Mantine Surf, and the 180-degree turn's
sideways frame held without slowing the rest of the 60 fps animation. Since then, pushed for the
next build: phones no longer pass taps to the game's hidden bottom screen in battle and the field,
landscape only, no auto-start loop after a crash at boot, and lighter defaults (2x, no texture
filter) on GPUs below the Thor's class. Tester slowdowns traced to settings: a Thor Max on OpenGL
at 6x (Vulkan at 4x holds 60). Thor regression: 23/23 at 60 fps on every plugin today.
Open before the beta: confirmation from testers of the turn fix and the long hairstyle list; the
Android tap block and landscape lock not yet run on a phone. After the beta: the x86 JIT port
(Windows/Linux), a plugin-only path, and the modern + Alola battle UI when the owner says go.

Later on 2 Dec (all pushed for the next build, checked on the Mac with injected taps; real phone
taps and real Mac clicks not tried yet): **tap targets on phones and the Mac**. The host says when
its touch screen spans the picture (flag 8: phones without a second screen, the Mac); the plugin
then maps taps onto its own HD layers (undoing the widescreen squeeze) and keeps them from the game.
Taps work on the battle commands and moves, the X menu, the Party list and options, the field's
message box (as A) and choice lists (also the long ones, and the Poké Mart's scroll arrows), and
the name keyboard. Everywhere else with the bottom screen hidden, taps are held back (they hit the
game's invisible buttons). Still on buttons only: the Bag, the PC, the Pokédex, the battle Bag,
party and targets. Also new: lighter defaults (2x, no filter) on GPUs below the Thor's class.

## Status at 2026-12-03, early morning (alpha.8 out, next build on the branch)

alpha.8 went to the testers late on 2 Dec (taps on phones / clicks on the Mac for the battle
commands and moves, the X menu, the Party, the field's lists and messages and the name keyboard;
taps held back elsewhere; landscape only; no crash-loop at start; lighter defaults on weaker GPUs;
scroll arrows). Testers' reports since, all fixed on the branch for the next build:
- the foe's HP bar never showed during a move (a one-hit KO above all), and the player's bar
  drained only after the turn: the gauge check could never fire, and a fainted foe's plate left
  before its bar drained;
- switching / running while trapped (Wrap): "The game didn't answer" after retries, Run tapped
  three times: now one try and the game's own answer ("can't be switched out", "You can't
  escape!");
- the battle move-learn page lacked the Pokémon and the move descriptions (a card now);
- Rotom's answer box cut off at the top and right, its hints read as clutter;
- an unfolded Galaxy Z Fold (nearly square): the HD layer ran off the left edge;
- the version on the title screen (the owner agreed).
Also new on the branch: taps for the Bag, the battle Pokémon list, Bag and targets, the Ride
Pager, the Options and move learning (all checked on the Mac with injected taps). Still on
buttons only: the PC, the Pokédex, the summary pages. Open: real phone taps and real Mac clicks
(no device here), a trapped switch / run seen live, hex's list for the move-learn page. Owner
calls noted, no change: a Rotom portrait / robot font by its text box, a minimal corner map on
its own button, hover-to-select on the Mac (needs the Mac app to pass mouse moves).

## UI polish tasks (in order)

1. **Design system in code**: bundled font; the palette and flat surfaces above applied in
   the plugin's theme when the host draws; consistent prompts. Touches every screen at once.
2. **Motion**: open/close and cursor transitions in the overlay at display refresh rate.
3. **Battle HUD**: moves on a face-button diamond with type colour and PP; commands on the
   bumpers and d-pad; foe and player plates restyled; party strip. Biggest feel change.
4. **16:9 layouts**: X menu as a side dock, Party/Bag/PC using the full width.
5. **Battle toasts** instead of the full-width message box (needs the game's message text).
6. App identity: splash, in-game pause menu in the same style, no Android dialogs.

## Replacing fallback screens (each ends the need for the HD window somewhere)

| Screen | Today | Proper replacement |
|---|---|---|
| Save question | quick save with an HD notice and the time (done 2026-11-22) | - |
| Post-catch "send to" | HD message and choices (done 2026-11-21); Caught! card with the new Pokémon's plate (done 2026-11-22) | - |
| Pokédex entry text, habitat, search | entry card and search form in HD (2026-11-21, 2026-11-23); habitat map shown large and centred, the search's pickers in HD (2026-11-23); the Shape picker (pictures only) is the game's own in the window (2026-11-27: drawn as HD rows it was blank) | HD shape icons |
| PC: release, markings, held item, box list, box options | details page in HD on Y; Release and Held Item questions in HD (checked 2026-11-22); Marking as an HD card over the boxes (2026-11-23); box list replaced by the HD box picker with names and fill (2026-11-27); box options (A on the box name: switch, wallpaper, name) as HD lists, the HD keyboard for box names (2026-11-27) | - |
| Bag "Use" for TMs, key items, evolution items | TMs: HD target picker (2026-11-22) and the HD forget page outside battle, with a Pokémon and move-description card (2026-11-27, Mac; on the Thor the same day, with the page kept dimmed behind its question and no flash of the old Bag on the way back); evolution items: HD picker with the game's Able / Unable (2026-11-24); Rare Candy: HD level-up card, evolution question in HD (2026-11-24); key items checked (2026-11-24) | - |
| Double / SOS targeting | HD target cards with the move's effectiveness per foe (Battle Tree doubles, 2026-11-24); SOS: two foe plates, the newest ally always target 0; ~60 SOS knockouts aimed through them in the 2026-11-24 hunt without a miss-target | a target ring drawn around the battlers themselves |
| Festival Plaza submenus | HD window | not planned: its touch screen is Battle, Trade, internet and local wireless (online, of no use here); its facilities are walked into on the top screen (checked 2026-11-24) |
| Poké Pelago isles | HD window (the isle picture) | keep the picture, add button-driven actions per isle |
| Pokémon Refresh | works with the cursor (fixed 2026-11-21); petting = ZL held while the C-stick moves the hand cursor; Y bean tray, Left / Right and A feed a bean, X switch Pokémon (Left / Right, A), B shuts the tray or leaves (2026-11-24, checked on the Mac) | care tools: they come only with the after-battle Refresh (not from the X menu, even with a status); the hand during a feed checked on the Thor (2026-11-28) |
| Quick Link, QR Scanner | left out of the X menu dock (2026-11-22, edd3fc9); still on the game's own menu | - |

## Planned features (requested)

| Feature | State | Notes |
|---|---|---|
| Cutscene skip | planned, not started (owner's decision, 2026-11-28) | Said publicly: "Cutscene skip is planned but not ready yet." Needs a safe way to end a scripted event without skipping the flags and items it sets. |
| Skip or speed through the opening / tutorial | planned for after the public beta (owner, 2026-11-28) | A viewer asked to "skip the 3 hr long tutorial". Options to weigh: a faster-text / auto-advance mode for scripted scenes, or a start from a point after the first trial for a new save; must keep the flags and items the opening gives. |
| Following Pokémon (walking partner) | fan idea kept on file, no promise | A viewer's suggestion; the owner likes it but it may not be added. Nothing was promised publicly. |

## Performance investigation

Questions, and how each is answered by measurement rather than guesswork:

1. **Where does 30 come from?** Measured 2026-11-20: 29.9 at normal speed, 52 with the
   limit off at 5x. The cap is the game's 30 Hz logic; the Thor has headroom but not 2x
   at 5x resolution.
2. **Frame pacing at 30**: frame-time distribution from SurfaceFlinger on the Thor; target
   is every frame at 33.3 ms on a 60/120 Hz panel with no 16/50 ms alternation.
3. **What a real 60 needs** (measured 2026-11-20): the Thor renders 81 fps at 4x, so the
   hardware is not the obstacle below 5x. The game's own frame-interval flag gives 60
   frames but doubles game speed, so the remaining work is the timestep. Two candidate
   routes, to be tried in this order: (a) find the engine's animation and movement step
   (one or a few values the systems share) and halve them while the flag is 0, checking
   walking, battle animations, cutscenes, timers and audio; (b) in-between frames in the
   emulator, rendering twice per logic step with interpolated transforms.
   Status 2026-11-23: route (a) works for free roaming in the overworld (`fps60 = field`):
   59.6 fps; the player's pace and cadence and the NPC and Pokémon idle animations all
   run at the 30 fps real-time speed (OVERNIGHT.md section 44). On by default since
   2026-11-27 (with the app's CPU clock at 200%). Measured 2026-11-28 from the field's model
   positions: cars in Hau'oli and Heahea drive at the same speed at 60 and 30; the birds that
   circle overhead (move code kind 10) fly the same loop in 11.2 s at 60 against 14.7 s at 30
   (1.3x fast; their own move code's update is empty, the flight is driven elsewhere). Fixed
   2026-11-29: they fly on a rail (FieldRo 0x6FE418 advances it by a per-frame distance), now
   halved while the engine is in its 60 mode; per frame 4.00 units at 60 against 7.99 at 30. No
   people or Pokémon walk about freely in the six areas sampled. Particles, water and 2D
   animations are still unmeasured.
4. **Partial wins regardless**: overlay UI and transitions at display rate (already
   possible), input latency (measure button-to-photon; try the emulator's frame-delay
   settings), shader cache warm-up to remove first-use stutter, thermal behaviour over
   30 minutes.

Every change is measured before and after and written into PROTOTYPE.md.
