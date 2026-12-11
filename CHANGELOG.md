# Changelog

All notable changes to Stars Deluxe, one section per release
([Keep a Changelog](https://keepachangelog.com/en/1.1.0/) style; versions are
[SemVer](https://semver.org/) with pre-release tags).

## [Unreleased]

## [0.1.0-beta.17]

### Fixed

- Leaving the Town Map, the bottom-screen panel stayed over the field for about half a second; closing the Bag or the PC, it flashed up for about a second before the X menu came back. The panel now stays off between two screens. Found and fixed by goldn.
- After a Z-Move that did no damage (a type immunity), the battle text stayed hidden for the rest of the turn: the foe's move, "It doesn't affect…", and a failed SOS call's "Its help didn't appear!". The text now comes back with the first line after the Z-Move's cut-scene. Found and fixed by goldn.
- Windows: on some older PCs Stars Deluxe closed as soon as the game started (Daniel, Intel
  HD 4600 era PC). Such a graphics chip can list Vulkan without being able to run it, so the
  switch to OpenGL for PCs without Vulkan never happened. Now it also switches when the chip is
  too old for Vulkan 1.1, and if a start on Vulkan ever closes the app, the next start uses
  OpenGL and says so (change it back in Emulation > Configure > Graphics). (HXW / Waysel07)
- Windows: with a PS5 controller (DualSense) plugged in, Stars Deluxe sometimes never opened its
  window: it only showed up as a background process in Task Manager, with an empty log. The
  controller library waits without a time limit for each controller to answer while starting,
  and that controller never did. Controllers now start next to the game instead of before it: if
  one doesn't answer, the window still opens after 3 seconds, keyboard and mouse work, and the
  log says "Controllers are taking long to start". (HXW / Waysel07)

## [0.1.0-beta.16]

### Added

- Menu translations: Stars Deluxe's own menus (X menu, Options rows and descriptions, the Stars menu, notices) in Spanish, French, German, Italian and Brazilian Portuguese, by Duet. They follow the game's language; Brazilian Portuguese is picked with `language = pt-BR` in usum-onescreen.ini. Other languages stay in English for now; how to help: docs/TRANSLATING.md.

### Fixed

- Battles: on the "Confirm spread move" page (Razor Leaf, Dazzling Gleam, Earthquake…) only the Pokémon under the cursor lit up, though the move hits all of them. Every Pokémon it hits is highlighted now.

## [0.1.0-beta.15]

### Fixed

- Z-Moves: the HD fight menu could stall for a while after pressing the Z button and then give up, if it couldn't read the Pokémon's held Z-Crystal (reported with an Arcanine after a double battle). It now asks the game which moves have a Z-Move.
- Two-answer questions (e.g. the Team Skull grunt in Po Town, "Sounds good, yo / No thanks, yo") could show the game's placeholder text "あ２３４５６…" in the HD text box instead of the question. The full-width form of that placeholder is now skipped too, like the one fixed in beta.11.

## [0.1.0-beta.14]

### Fixed
- Battles: a move could be picked on its own the moment Fight was chosen (Kichou, PC with a
  controller). Since beta.12 a button pressed while the move list is still loading is kept until
  the list is ready, so it isn't lost on slower PCs. But a kept press was never thrown away when
  you left the battle menu, so it could carry into a later turn or the next battle. A kept press
  now only counts for the Fight press it came after.
- Title screen: the Continue card showed "Pokédex 999" on a new save that has no Pokédex yet
  (Dept Cenk). That was the game's placeholder from a row it hides; the card now hides it too.
  The card's labels now come from the game, so they're in the game's language ("Spielzeit" on a
  German game) instead of always English.
- Battles: after Transform, the HD move list kept showing only "Transform" instead of the moves
  your Pokémon copied (Kichou, Ditto into Furfrou). It now shows the moves the game offers in
  battle, so Transform, Imposter and Mimic show the copied moves with their 5 PP.

## [0.1.0-beta.13]

### Changed
- Windows: the texture filter now defaults to None (it was xBRZ). On a tester's PC xBRZ drew grass
  tiles over the floor inside houses; None fixed it. A filter chosen in Configure > Graphics is
  kept. Android and Mac keep xBRZ.

### Fixed
- The built-in shiny looks (Crystal Onix and Steelix, White Gengar, Blue Dragonite, Purple
  Garchomp, Lavender Slowpoke) were drawn at the game's own texture size with no upscaling or
  texture filter, so close up they looked blocky: White Gengar's eyes had stair-stepped edges and
  his grin broke up into faint dashes (owner). The recoloured texture now goes through the same
  upload as the game's own, so it is upscaled and filtered like everything else.
- White Gengar: the grey band round his teeth and the gaps between the teeth were lifted to
  grey-white and vanished into his white body. They are now a dark grey, so the grin reads.
- Android: with Stars Deluxe not running in the game (Ultra Moon, or Ultra Sun without the v1.2
  update), the game's bottom screen never showed, so the New Game name keyboard was invisible
  and the name came out as a blind "Q" (Zeo). If no Stars Deluxe shows up 30 s after the game
  starts, the app now puts the real bottom screen in a corner panel by itself.
- Android: on screens that are not 16:9 (most phones, 4:3 handhelds), the picture stretched to
  the whole screen whenever the bottom-screen window came up (X menu, Party, Summary, Pokédex,
  some cutscenes) and snapped back when it went (Dimendoru). The picture now keeps
  its own 16:9 shape with the window on it, as on Windows and Mac.
- Doors and camera cuts: the moment a door opened (after pressing A at a house, the Pokémon
  Center, the hotel), the picture jumped 14% wider and stayed that way until the circle wipe or
  fade (Thruma0212, on Windows; every platform had it). The game holds a copy of the last frame
  on screen there, and two of the widescreen rules both stretched it. It is no longer stretched.

### Added
- `tools/trailer/retime.swift`: smooths Android screen recordings. `adb screenrecord` stamps the
  game's steady 30 fps frames unevenly (7-35 ms apart), which plays back as judder. This lays
  each game frame on an even grid in a constant 60 fps file (`RETIME_FPS=60` for 60 fps menus).
- Desktop test hook for promo footage: `usum-rec.req` on the SD card records the game frame by
  frame with the HD layer on it (no dropped frames whatever the computer's speed), and
  `tools/frames2mp4.swift` turns the frames into a 60 fps MP4.

## [0.1.0-beta.12]

### Fixed
- Battle: pressing A on the move list before the game's own list was ready was lost, so a move
  took A twice. The press is now kept until the list is ready.
- Battle Royal: the corner HP bars showed empty. Only the message plate is hidden there now.
- Shops: clicking or tapping the HD shop list did nothing. A click on an item moves the cursor
  there, a click on the chosen item buys it, the counter's up / down marks change the amount, and
  the shop's Yes / No take clicks too.
- Shops: long item descriptions (a TM's) were cut off after three lines. Four lines now fit,
  and longer text is shortened with "...".
- Mantine Surf: the corner Move List covered the score card's total. It now steps aside while
  the score card is shown and comes back for the next ride.
- Crystal shiny Steelix: the big head and jaw plate stayed gold in battle and on the Summary
  page. The game loads that part from a second copy of the texture, which is now turned to
  crystal too.

## [0.1.0-beta.11]

Fixes for beta.10 reports from testers. Installs over beta.10; your saves stay.

### Fixed
- Bag: pressing L + R while the HD Bag was open switched to the game's own Bag, and L + R again
  didn't bring the HD Bag back until you closed the Bag. A second L + R now returns to the HD Bag
  at once.
- Battle Bag: the HD battle Bag showed only item names and counts, so there was no way to see what
  an item does there. The highlighted item's description now shows under the list (four rows
  are shown instead of five to make room).
- A restaurant counter's Yes/No question (Melemele's battle restaurant) showed the game's
  placeholder text ("あ234567890…") in the HD text box instead of the question. That hidden
  sample text is now skipped.

## [0.1.0-beta.10]

The first public beta since 0.1.0-beta.2, and the first with Windows. Since beta.2, testers
played through the story on Android, Mac and Windows, and we went through the game area by area
(battles, menus, the overworld, Festival Plaza, the Battle Tree and Agency, saving and updating)
fixing what we found. This build adds fixes for Double Battles in the Battle Tree, the Pokédex
search, the Ride Pager, Festival Plaza, the Photo Club camera and more. English is the supported
language; other game languages work but are at your own risk. Installs over any earlier beta;
your saves stay.

**Windows is here, as a community build.** HXW (Waysel07) ported Stars Deluxe to Windows on
their own and has improved it build after build: one window instead of two, full screen that
keeps the HD interface, window capture for streaming, and 21:9 ultrawide. It's newer and less
tested than Android and Mac, and it isn't perfect yet, so please report what you find. Huge
thanks to HXW for creating the Windows version and for all the help along the way.

### Fixed
- Double Battles: when the game asked for your second Pokémon's move, the HD battle screen still
  treated the first one as the one choosing: its outline, "You" on the target page, the
  effectiveness labels and the move list's basis. It now follows the Pokémon the game asks about.
- Double Battles: B on your second Pokémon's commands did nothing. It goes back to the first
  Pokémon's commands, as in the game, and the Run row reads "Back" there (the game's back arrow).
- Double Battles, target page: your own Pokémon showed their species ("Incineroar") instead of
  their nicknames, and a move aimed at or spread onto your partner showed no effectiveness. Both
  now read as on the game's own buttons ("Hobbes", "Not very effective").
- Battle Tree and the other facilities: the HD command menu offered Bag, which the game doesn't
  have there (choosing it ended in "No answer from the game"). Bag is left out, as in the game.
- Ride Pager: Lapras Paddle and Sharpedo Jet show the game's line ("This Lapras allows you to fish on the water."), and the Pokémon you ride on water says "You can't get down from this Pokémon here." instead of the call refusal.
- Pokédex search: after a search, the HD list still showed every entry by number instead of the
  search results (a Fire search sorted heaviest first showed Rowlet, not Turtonator). The HD
  list now shows the game's own results in the game's order, cursor included. The Sort value
  ("Heaviest→Lightest") on the search card is no longer cut short either.
- Pokédex search: pressing B after changing something asks "Do you want to exit without changing
  your settings?", but the question was hidden behind the HD search card, so B seemed to do
  nothing. The card now shows the question with Yes / No and the cursor, and says "B Back".
- Festival Plaza: SELECT ("Leave" on the bar at the bottom) did nothing; only tapping "Leave"
  worked. SELECT leaves the Plaza again.
- Photo Club camera: the large bottom-screen window covered most of the picture you were
  framing. The camera page now uses the corner window (its menus stay large), and L / R are left
  to the game there, as in the Poké Finder.
- X menu, Menu Size Small: short names like "Bag" and "Album" came out bigger than "Pokémon" and
  "Options" next to them. All the buttons' names are one size now.
- PC Marking: moving the cursor to Confirm or Cancel closed the HD marking card and showed the
  game's own screen in a window. The card stays now, with Confirm and Cancel under the marks, one
  above the other as the game has them.
- Ride Pager: the game's line about the highlighted ride ("This Stoutland can search for buried
  items.", "You can't call this Pokémon here.") was missing from the HD pager. It now shows at
  the top of the list.
- Trainer Passport: a 12-letter trainer name was cut short ("ABCDEFGH..."). The name column now
  starts right after its label, so the whole name shows.
- After blacking out (all your Pokémon fainted), the bottom-screen window with Rotom's map
  showed over the Pokémon Center while the nurse spoke. The blackout screen now keeps it closed.
- Poké Pelago: after tapping a Pokémon on an isle to see it, or in Mohn's menu ("Did you want
  to do something?"), nothing worked any more (Tiñin, Windows). The HD message box hid the game's
  back arrow there, and B does nothing on those pages. Now the arrow shows, B goes back ("B Back"
  above Mohn's name), and B picks No on his Yes/No questions. If you're stuck on beta.9 or older:
  click or tap the bottom-left corner of the bottom-screen panel, where the hidden arrow is.
- Typing a name felt slow (th4rk1e, Windows): each letter is typed into the game's own keyboard
  one at a time, about 0.2 s each, and the HD name only showed a letter once the game had it. Now
  the HD name shows each letter the moment you press it; the game catches up behind it.
- Several level-ups in a row (PuggyPup asked us to test many levels at once): after you kept or
  replaced a move, the HD result ("Rowlet did not learn Peck.") stayed up for 4 seconds, over
  the next level-ups. It now goes when the game moves on. Checked: Lv. 3 to 12 in one battle with
  three moves offered in a row (learn one, skip two).
- Android: the on-screen stick sat under the HD battle plate at the bottom left (Zadamuza). The
  default layout now has the stick higher, clear of the plate, and the D-pad above it. Already
  installed? The app keeps your saved layout: in the in-game menu, Overlay Options > Reset Overlay
  gives you the new one. Edit Layout, Adjust Scale and Adjust Opacity are there too.
- The "Caught!" card kept the species name after you gave the Pokémon a nickname ("Lillipup"
  after naming it "Pup"). It shows the new name.
- After a catch with a full party, "Add to your party" opened the game's old 3DS party screen
  ("Please select a Pokémon to swap from your party"). It now has the HD Party look: the list at the
  right, the highlighted Pokémon's card at the left, A or a tap on a card swaps it, B goes back to
  the question.
- Touch: a tap on the HD message box now moves on after a catch, in an evolution and in the
  intro, as it does in the field. Before, a touch-only player was stuck at "Please select a Pokémon
  to swap from your party."
- After a catch where one of your Pokémon evolved from the battle's experience, the catch's
  questions (nickname, and with a full party where to send it) and the "Caught!" card didn't show:
  the game runs the evolution first and only then the catch's Pokédex page, and the HD questions
  only looked for the Pokédex straight after a battle. They now also follow an evolution (one or
  more), once the question shows; an evolution's own Pokédex page is left alone. (HXW / Waysel07)
- Rotom's questions: the answers look like buttons but could only be picked with the D-pad and A,
  so a click (PC, Mac) or tap (phones) on them did nothing (PuggyPup, Windows: "cant click on rotom
  dialogue options"). A click or tap on an answer now picks it, and one on a Roto Loto box goes
  on, as A does. The game doesn't see the click, so it can't land on Rotom's face underneath.
  (HXW / Waysel07)
- A long answer to Rotom's question was cut short ("We've got a ways t..."): the answers are as
  wide as the longer one needs.
- Touch: the X menu's button hints ("A Open", "B Close") can be tapped, as on the HD Party, Bag
  and Options. Before, a tap on them did nothing.
- Necrozma's Ultra Burst can be used from the HD move list: R reads "Ultra Burst" and turns it on, as
  Mega Evolution does. Before, the HD move list said "Power button not confirmed" and only the
  game's own screen (L + R) could do it.
- The "Caught!" card after a catch still showed the battle's stat changes as badges (PuggyPup:
  Atk+3, Def+3 and Spe-3 on a caught Slowpoke). They end with the battle, so the card drops them;
  a status condition, which the caught Pokemon keeps, still shows.
- Rotom beside the text box was still the drawn Rotom, not the game's own Rotom Dex art, for
  players who had installed beta.4, 5 or 6 (PuggyPup, PC). Those builds wrote `rotom_style =
  vector` as the default in `usum-onescreen.ini`, and updating keeps that file. When the file
  still has that old default, the game's art is now used and the line is updated once; choosing
  Vector or Pixel in Options > Rotom afterwards stays.
- `usum-onescreen.log` is no longer lost when the game restarts: the last session's log is kept
  as `usum-onescreen.prev.log`. And lines now reach the file about 10 seconds after they happen
  (before, they could wait in memory for a long time, so a copied log could miss the minutes
  before a bug).
- HD text in a Japanese, Korean or Chinese game: the mod only had the Latin letters and kana of
  the game's font, so Korean and Chinese words in the HD screens were missing or blank and
  Japanese was partly missing. The HD screens now use the full font the game loads for its
  language, so names, moves and items show in every language, Chinese Pokémon names included.
- A battle message that needs three lines in the HD message box showed only two (HXW: Kukui's
  catching tip ended at "lobbing a Poké", without "Ball at it!"). The box was already sized for
  three lines; the third is now drawn.

## [0.1.0-beta.9]

Fixes from testers: Z-Moves and Mega Evolution in HD battles in every game language, full speed
again after a ledge hop at 60 fps, battle plates that keep Illusion's disguise, and an HD page for
the Z-Crystals pocket. Installs over 0.1.0-beta.8 and earlier; your saves stay.

### Fixed
- Battles in a game language other than English had no Z-Power or Mega Evolve on the HD Fight
  page, so neither could be used (Tinin, Spanish: "there is no option to use the z move"). The
  HD menu found the game's button by its "Z-POWER" / "MEGA EVOLUTION" lettering, which is
  "PODER Z" / "MEGAEVOLUCIÓN" in Spanish; it now looks at the button's plate and emblem, the same
  in every language. Checked in English and Spanish: R toggles the power, the Z-Move or Mega
  Evolution goes through.
- With the small bottom-screen panel on (Select menu or L + R), the game's own screen showed
  through the gaps of the HD battle menu. The small panel now stays hidden while an HD battle page
  is up; the full view (L + R again) still shows.
- At 60 fps, after hopping down a ledge the player kept walking and running at half speed until
  a conversation reset it (PuggyPup). beta.8's ledge-jump fix slowed the jump's forward motion
  for as long as the game kept the old jump on record, which outlasts the landing; it now
  applies only while the jump is under way.
- Battle plates: a Pokemon with Illusion (Zorua, Zoroark) showed its real name and icon on the
  HD plate while the game showed it disguised (PuggyPup: "Larp" and a Zorua icon over a
  Buneary). The plates, the info page and the target list now show the disguise, as the game
  does, until it breaks; a foe's Zoroark no longer gives itself away.
- Bag: the Z-Crystals pocket had no HD page. Once you own a Z-Crystal the game adds an eighth
  pocket, and the HD Bag knew only seven, so paging there dropped to the game's own bottom
  screen (Tinin). It now has its tab (a crystal icon) and page like the others: choose a
  crystal, Use it on a Pokemon or move it to Free Space.

## [0.1.0-beta.8]

Clothing shops in HD, a restyled PC box with clicks and taps, five new shiny looks with their own
toggles, and fixes from testers. Installs over 0.1.0-beta.7 and earlier; your saves stay.

### Added
- Shiny Steelix is crystal too, matching the crystal Onix: ice-blue plates and head, crystal-blue
  eye frames and grey-white eyes; its red eyes stay (owner: "yes!"). Same toggle, now Options >
  Crystal Onix & Steelix. Recipe by the Texture Claude (`tools/maps/steelix-crystal.json`); as with
  Onix, the emulator recolours the game's own textures in memory, nothing extra ships.
- White shiny Gengar, after hex's (6hex) look: grey-white skin, pink-lilac eyes with plum
  outlines; tongue, teeth and mouth as the game has them. Its own toggle, Options > White Gengar
  (on by default; `white_gengar` in the ini).
- Baby-blue shiny Dragonite: the green skin turns baby blue; the cream belly, claws, wings and the
  game's own eye colour stay (owner's pick). Its own toggle, Options > Blue Dragonite (on by
  default; `blue_dragonite` in the ini). Both are colour recipes the emulator applies to the
  game's own textures in memory (`tools/maps/gengar-white.json`, `tools/maps/dragonite-shiny.json`).
- Purple shiny Garchomp, after hex's (6hex) look with the purple a little deeper (owner): purple
  skin, magenta fins and belly; the white parts, yellow chest, claws, eyes and mouth as the game
  has them. Its own toggle, Options > Purple Garchomp (on by default; `purple_garchomp` in the
  ini). Recipe: `tools/maps/garchomp-purple.json`.
- Lavender shiny Slowpoke, after hex's (6hex) look: the game's pale-pink shiny skin turns
  lavender; the cream muzzle, white tail tip and claws, mouth and eyes stay as the game has them.
  Its own toggle, Options > Lavender Slowpoke (on by default; `lavender_slowpoke` in the ini).
  Recipe: `tools/maps/slowpoke-lavender.json`.
- Clothing shops and fitting rooms in HD: all five apparel shops (Hau'oli boutique, Hau'oli Mall,
  Heahea, Konikoni, Malie) show their list beside the try-on model instead of covering it: the
  category with its tabs, each piece with its colour and price (Owned / NEW), the piece you're on
  and the shop's question with Yes / No. The fitting room gets a shorter list with the worn ticks,
  Change clothes / Check mirror, and the mirror's help. An empty category shows the game's sign.
- PC boxes: clicks and taps work on the HD box (slots, party, arrows, the box name and Box List,
  the prompts at the bottom; the box picker too).
- Android: the picture can fill a phone wider than 16:9 (owner, 6 Dec). Options > Screen Shape:
  16:9 (default, bars at the sides of a wider phone) or Fill: the picture fills the screen and the
  3D view and the game's 2D layout widen to the phone's exact shape, as the Windows build does
  with `aspect = 21:9`. It is saved as `[display] aspect` in `usum-onescreen.ini` and applies at
  once; on a 16:9 screen (the AYN Thor) Fill changes nothing. The row shows only in the Android app.

### Changed
- PC boxes restyled to match the battle UI, X menu and Bag: the lagoon panel with Alola flowers,
  navy rows for slots, sunken wells for empty ones, the battle plates' glass for the Pokémon at the
  cursor, the box count in a gold pill, L / R to turn, a coral ring while carrying. Same layout.
- Eggs: no Poké Ball on eggs in the PC boxes, and an egg's summary shows how close it is to
  hatching instead of the Judge.

### Fixed
- Phones: tapping PRESS START on the title did nothing when the on-screen buttons weren't
  showing, so the game couldn't be started by touch (PuggyPup, Galaxy S23 Ultra). A tap there now
  starts the game, as Start or A does.
- PC boxes: the cursor jumped with the circle pad (Box List up onto the last slot, down past the
  party) and a held direction stopped at the edge (hex). The pad and held keys now follow the HD
  layout.
- PC boxes: boxing your last healthy Pokémon showed the game's raw screen in a corner and held A;
  its "You need to keep a healthy Pokémon!" now shows over the HD box.
- X menu in Spanish (and any language with a longer "Save"): the HD menu dropped and the next X
  showed the game's menu in a corner (Tiñin).
- Talking to people at 60 fps sometimes needed several A presses; one press now always counts
  (Tiñin).
- SOS battles: a move that targets its user (Growth) could not be chosen on the target page
  (Tiñin). The page now offers what the move can actually hit.
- The Z-Power lesson after the first trial (Kukui's picture) showed an empty text bubble; its
  text now shows in the HD text box (hex).
- Jumping down a ledge at 60 fps: the player covered the jump in half the time and then
  dropped to the ground in one frame, as if teleporting (Tiñin). Ledge jumps now play the
  whole arc at 60, as at 30.

## [0.1.0-beta.7]

Rotom in the game's own art, clickable battle prompts, a Crystal Onix toggle, the HD interface in
window capture (OBS, Discord) and fixes. Installs over 0.1.0-beta.6 and earlier; your saves stay.

### Added
- Battle, mouse and touch: every button prompt in the battle menus can be clicked or tapped
  ("B Back", "A Use", L / R...), the Fight menu has a "B Back" of its own beside the moves, and a
  click or tap closes the level-up stats (testers: there was no way to click back out, and the
  level-up panel needed a key).
- Select menu > "Bottom screen: off / small panel / full view (L + R)": shows the game's own
  bottom screen (the Rotom Dex map, Rotom's face when the game asks you to tap it) without having
  to know the L + R combo (testers).
- Options > Crystal Onix (On / Off): the crystal shiny Onix can be turned off for the game's own
  shiny colours (owner: "we will make it an optional toggle"). Saved as `crystal_onix` in
  usum-onescreen.ini; it applies from the next Onix you meet.
- Windows: 21:9 ultrawide. With `aspect = 21:9` in usum-onescreen.ini (`[display]`) the picture
  fills an ultrawide window (2560x1080, 3440x1440, 3840x1600: no bars) and the docked HD boxes sit
  at its edges; it switches live while the game runs. (HXW / Waysel07)

### Changed
- Rotom beside the text box is now the game's own Rotom Dex art (Rotom leaping out of the Pokédex,
  from the Pokédex's title screen), loaded from your game when it starts: nothing is shipped by us.
  It floats and hops as before. Options > Rotom: Game art (default), Vector or Pixel
  (`rotom_style = game | vector | pixel`); if the art can't be read, the drawn Rotom shows instead.

### Fixed
- Mac: window capture (OBS "Window Capture", Discord streams) now includes the HD interface. It was
  its own see-through window over the game, so captures showed the game's original screens; it is
  now drawn in a layer inside the game window (owner).
- Windows: window capture (Discord streams, OBS "Window Capture") now includes the HD interface.
  It was its own transparent window over the game, so captures showed the game's original screens;
  it is now drawn in a transparent child window inside the game window. This needed a valid
  Windows manifest: Azahar's was embedded where Windows never reads it, so the app ran in Windows 7
  compatibility. (HXW / Waysel07)
- Windows: "Use virtual SD card" is greyed in Configure > Storage (it always stays on).
- PC and Mac: the virtual SD card stays on. With "Use virtual SD card" turned off, a game installed
  as a CIA (it lives on the SD card) stopped with a fatal error at the title (tester, Windows).
- Android: after the app closes while starting, the log of that session is kept as
  `log/azahar_log.crash.txt` (and goes into Export logs); restarting used to push it out before a
  tester could send it.
- Android: phones with a Mali-G720 GPU (e.g. Poco X7 Pro) start on OpenGL ES instead of closing at
  start on Vulkan (Vulkan stays one setting away), like Mali-G615 and G68 phones.

## [0.1.0-beta.6]

A crystal shiny Onix. Installs over 0.1.0-beta.5 and earlier; your saves stay.

### Added
- Shiny Onix is crystal now: pale ice-blue faceted plates with deep cyan-blue edges and near-white
  highlights, crystal-blue eyelids and grey-white eyes with black pupils (owner's pick, from
  crystal Onix pictures). Only the shiny Onix changes; a normal Onix stays grey, and Steelix and
  every other Pokémon are untouched. Nothing extra to install, and "Use custom textures" doesn't
  need to be on: the emulator recolours the game's own Onix textures in memory as they load (the
  release carries only the colour recipe, no game files). A texture pack that replaces the same
  textures still wins.

## [0.1.0-beta.5]

Tester fixes: button presses that got lost, the X menu blinking when moving between buttons, the
"Caught!" card drawn as a black box, a click on the title, and Vulkan by default on Windows.
Installs over 0.1.0-beta.4 and earlier; your saves stay.

### Changed
- Windows: Vulkan is now the default graphics API (OpenGL before, Azahar's default). Testers on
  RTX cards ran at about 45 fps / 75% speed on OpenGL and full speed on Vulkan. A PC without a
  Vulkan device starts on OpenGL. A choice made in Configure > Graphics is kept.

### Fixed
- X menu: the buttons no longer blink when the cursor moves between them. The button the cursor
  left was drawn outside its group while selected, so the app took it for a new group and played
  the menu's opening slide-and-fade on it at every move.
- The "Caught!" card after naming a caught Pokémon (party not full, "... has been added to your
  party") showed as a black box on phones and PC. While the nickname keyboard was up the card
  stepped aside, and when it came back it wasn't drawn again: the empty card covered the screen.
  Any HD panel hidden and shown again is now drawn afresh.
- PC and Mac: a click on the title screen starts the game (it presses A, like a tap on the 3DS's
  bottom screen). The click only asked Rotom to talk there, so it did nothing.
- Button presses no longer get lost (testers had to "spam A", mostly on Windows with a keyboard). A
  quick tap could start and end between two of the emulator's input reads, or between two of the
  game's (it reads the pad once a frame, 30 times a second in menus and dialogue), so the game
  never saw it, more often while the emulator ran below full speed. A key pressed and released
  between two reads now still counts once, and every press of A, B, X, Y, the D-pad, L, R, Start or
  Select stays held for at least about 70 ms of game time. On the Mac, six instant taps of X
  (press and release within a few milliseconds) opened the menu 6 times out of 6; before, once.

## [0.1.0-beta.4]

Smoother on mid-range and older phones, quick reset for shiny hunting, Rotom beside the text box,
texture packs that work, and a Windows full-screen fix from the community. Installs over
0.1.0-beta.2 and earlier; your saves stay. It also carries every change from 0.1.0-beta.3 (a
tester build), listed in CHANGELOG.md.

### Added
- Quick reset for shiny hunting: a soft reset (L + R + Start) goes straight back to your save:
  the game's opening, title and Continue are pressed for you, under the "Starting..." cover (35 s
  back in the field on the Mac). Hold B to stop at the title. Select menu > "Quick reset now" does
  the soft reset for you; "Quick reset: on / off" (or `quick_reset`) turns it off.
- Rotom beside the text box whenever Rotom talks, in the story and in its random chats (its
  questions and Roto Loto): a small Rotom Dex that floats gently, hops when it starts a new line
  and blinks while the text prints. Options > Rotom picks the smooth vector art or a pixel
  sprite (`rotom_style`); the Options list now scrolls to fit the new row.

### Changed
- Summary: both pages' button to the game's own Summary now reads "Game page" (one said "Game").
- Faster: the plugin's own work each frame is about five times lighter (about 0.3 ms instead of
  1.6 ms of the game's 16.7 ms frame), which helps most on mid-range phones running the CPU at 100%.
  The current scene, the player's place and the game's code modules are now worked out once per
  frame and remembered, instead of being looked up again with slow checked reads many times a frame.
- Android: the weakest GPUs (Adreno under 610, Mali-G31 to G57, Mali-T, PowerVR) start at 1x
  resolution; other lighter GPUs (older flagships, mid-range) stay at 2x. The HD layer's drawing no
  longer creates new text and arrays every frame (less garbage collection, fewer small hitches).

### Fixed
- Android: short freezes when something new appears (a camera turn, a new dialogue line, an
  effect) on phones running OpenGL ES (most Mali phones): the shader cache was deleted at every
  launch, so every shader was built again each session. The cache file is opened for appending,
  and Android's C library starts such a file at its end, so the check found nothing and threw the
  cache away. Now the second session onwards starts with every shader already built.
- Android: with a second-screen layout turned on, the game now only uses real screens (a built-in
  second screen like the AYN Thor's, HDMI or wireless casting), never hidden displays other apps
  create (Xiaomi Game Turbo, screen recorders, floating windows).
- Android: lighter phones installed over an older build now get the lighter settings too, once: the
  overworld at the game's own 30 fps, the CPU clock at most 100% and the resolution at most 2x (a
  short note says so; anything changed afterwards is kept). Before, only fresh installs got them,
  so testers updating from beta.2 ran at 60 fps / 200% and at half speed.
- Android: phones with a Mali-G615 GPU (e.g. Poco X6 Pro) start on OpenGL ES instead of closing at
  start on Vulkan (Vulkan stays one setting away), like Mali-G68 phones already did.
- Windows: in full screen the HD interface could disappear (the game's own screens showed) until
  the window lost focus, on some GPUs and monitor setups. The full-screen window now keeps a
  one-pixel border so Windows keeps drawing the overlay over it. (HXW / Waysel07; tested by
  Howlitch.)
- Custom texture packs (Azahar's Load Custom Textures) no longer draw every replaced texture black
  on Vulkan while a texture filter is on (xBRZ is our default): the filtered copy the game draws
  from is now filled too.

## [0.1.0-beta.3]

A tester build: the UI overhaul (a modern Alola look for the menus, the X menu and battles), both
box legendaries and shiny hunting for the legendaries, and fixes from your reports. Installs over
0.1.0-beta.2 and beta.1; your saves stay.

### Changed
- Battles in the Alola style: Fight, Pokémon, Bag and Run are small glossy Alola buttons with an
  icon and their name, in a d-pad cross in the bottom-right corner, clear of the Pokémon. Moves
  are pills in their type's colour with the type's symbol as a motif, a badge for how well the
  move works on the target (a ring: effective; ring and dot: super effective; triangle: not very
  effective; cross: no effect) and the category beside the PP. The HP plates take the menus'
  lagoon blue with a round portrait and flower accents.
- Battle Size now has four choices: Medium, Small (80 %), Extra Small (65 %, new) and Minimal
  (slim bars, icon-only commands, one-line moves), all in the new style.
- Options, the Ride Pager and Battle Video sit on the same lagoon background as the other menus.
- Summary: each move's category (physical / special / status) is a crisp pill the size of its
  type plate, inside the move card; the game's own icon hung past the card's bottom edge.
- Lighter phones (a GPU below the AYN Thor's class) now start with the game's own 30 fps
  (`fps60 = off`) and the emulated CPU clock at 100%: the 60 fps overworld doubles the game's
  work, and mid-range phones ran it slowly. Settings you chose yourself stay.
- Menus in a modern Alola look: Party, the summary, the Bag and the other full menus sit on a
  bright lagoon blue with a few big, smooth Alola motifs in the corners (a hibiscus, a plumeria,
  monstera leaves), tone-on-tone and clipped to the panel's rounded edge; cards and pop-ups stay
  deep navy glass over it, the selection stays sun gold.
- X menu size: Options > Menu Size has Medium (buttons with icon and name), Small (compact
  buttons, short names) and Minimal (icon buttons, the chosen name in the footer).
- X menu: every entry is a glossy Alola button in its own colour, with a white icon, a monstera
  leaf and its name; the selected one has a gold ring that glides between them. Save's Y sits
  inside its button and long names take two lines, all inside their buttons.
- Phones and Mac: the HD screens can draw smooth shapes and round-cornered clipping (needed for
  the new menu art; the app and the plugin are updated together).
- Status conditions are one pill style everywhere (Party, summary, Bag, battle plates, the
  Info card, Minimal): the game's colour for each (PAR yellow, SLP grey, FRZ ice, BRN red,
  PSN purple, FNT red), at least as tall as a line of text, so the letters sit inside.

### Fixed
- Battle: mashing A after choosing a move (or a command) no longer shows the HD menu again for a
  moment just before the attack plays.
- Battle: after "Will you switch your Pokémon?" (when a foe faints), B goes back from the
  Pokémon list and you keep fighting with the one in battle; only "Use next Pokémon?" and your own
  Pokémon fainting make you pick.
- Without the v1.2 update the "Stars Deluxe is not active" card now shows on every platform (on
  Windows and with some copies it stayed hidden under the title screen).
- Android: the first key presses of each run go to the log (key, device, mapping), so a device
  whose buttons don't reach the game can be diagnosed from azahar_log.txt.
- Windows (community build): Stars Deluxe always runs in one window. With Azahar's Single Window
  Mode off, the game list stayed up as a second window beside the game; the setting is put back on
  at start and its View menu entry is removed (Waysel07, public PR #2).
- AYN Thor Lite: buttons and taps now reach the game. Its firmware reports a second display the
  one-screen Thor Lite doesn't have, and the app's bottom-screen window there blocked all input in
  game (until then: Settings > Layout > Enable Secondary Display off).
- Phones and Mac: more of the HD screens take taps (testers found them dead): every button
  prompt on the sub-screens ("B Back", "A Open", "L / R Page"...), the Trainer Passport's page
  arrows, Battle Video's "Open the Vs. Recorder", the Pokédex's dex list and species list (a tap
  walks the cursor to the row, a tap on the chosen row opens it), and the Bag's pocket icons,
  L / R and its A / B prompts, and the Party and summary prompts ("B Close", "B Back",
  "X Judge", "Y Game").

- Ultra Sun copies that report a different version number but carry v1.2's code (the update
  merged into the ROM) are now accepted: the plugin checks the code itself instead of refusing
  with "needs the v1.2 update" (testers with v1.2 shown in the game list).
- Festival Plaza: leaving is now Select (or a tap on its prompt), not B: B is also run, and
  players running across the plaza left it by accident.
- Phones and Mac: long choice lists (hairstyles, the Battle Tree's music...) take two taps, one
  to move the cursor and one to pick, and a tap on the scroll arrows steps the list; Yes / No
  questions still pick at once.
- Android: phones without a physical controller now show the on-screen buttons by default (a
  touch-only phone had none and couldn't confirm the language at a new game); with a gamepad
  (the Thor, a connected controller) they stay hidden; a choice you made stays.
- Android: the first-run setup now names the last step (install the v1.2 update), and once the
  update has installed the app says so and starts Ultra Sun at once (it sat on the home screen
  with no word until the app was reopened).

### Added
- No shiny lock on the legendaries and Ultra Beasts you battle (Necrozma, Solgaleo, the Tapus and
  the other fixed encounters): they roll the normal 1 in 4096 shiny odds, so you can soft-reset for
  a shiny, and gifts like Type: Null roll too. PKHeX may flag such a shiny as impossible; Bank /
  HOME aren't supported.
- With the Shiny Charm, the legendaries you battle (Solgaleo, Necrozma, the Tapus...) get its two
  extra rolls too, like wild Pokémon.
- Shiny odds setting (Select menu > Shiny odds, or `shiny_odds` in the settings file): 1 in 8192,
  4096 (the game's), 2048, 1365 (the Shiny Charm's), 1024 or 512 per roll, for wild Pokémon, gifts
  and the legendaries alike. The Shiny Charm and SOS chains still add their extra rolls on top.
- Both box legendaries in one save: in Ultra Sun, Cosmoem now evolves into **Lunala** (at level 53),
  so the postgame Cosmog becomes Lunala while your story Solgaleo stays. Note: save tools like PKHeX
  may flag that Lunala as not possible in Ultra Sun, and Pokémon Bank / HOME may not accept it (not
  supported by Stars Deluxe anyway). In the game it plays normally.
- Windows (64-bit, Windows 10/11), **community build for testers only** (a port by Waysel07; not on
  the release page, not yet tested in game by the team): a desktop build like the Mac one,
  from the same patches plus `emulator/stars-deluxe-windows.patch` (own data folder
  `%APPDATA%\Stars Deluxe`, version on the title). `tools/package-windows.ps1` makes a portable
  zip with Qt, the VC++ runtime, the plugin, the HD font and the title logo and theme. Build and
  install steps in `emulator/README.md` and `docs/PLAYING.md`.
- Speaker names in their own colours: the name tag over the message box takes each character's
  colour (Lillie's pale teal, Hau's orange, Kukui's green, Gladion's rose, Guzma's grey-violet, the
  kahunas in their islands' colours, 38 in all), a light tone with dark text so it always reads;
  everyone else gets a soft neutral tag. From a modern Alola palette (docs/design/).
- Pokérus: a pink "PKRS" pill while a Pokémon has it, and a small pink dot once it is cured,
  by the name on the Party screen and in the summary, and on your plates in battle.

### Known issues
- Performance: mid-range phones still run slower than the AYN Thor; this build has modest gains
  (lighter defaults on lighter GPUs). More is planned.
- The Caught! card can draw black on some phones; the evolution Pokédex page isn't in HD; after
  some totem battles the original layout can flash during the fade; the Export logs zip can be
  large (send log/azahar_log.txt and sdmc/usum-onescreen.log on their own).
- Gift Pokémon roll for shiny at your chosen odds; the Pokémon you battle in fixed encounters too.
  A shiny story legendary or the Lunala from Cosmoem can show as "illegal" in save tools.
- AYN Thor Lite: if A / Start still don't work in game, please send log/azahar_log.txt after
  pressing a few buttons.

## [0.1.0-beta.1]

The first public beta. Stars Deluxe plays your own copy of Pokémon Ultra Sun on one widescreen
HD screen, with redrawn menus, cinematic battles and a 60 fps overworld. It is a customized
Azahar emulator for Android and macOS plus a plugin that changes the game as it runs. No game
files are included and none are modified.

**What you need:** an Android device (Android 10 or newer) with buttons or a controller, or a Mac
with Apple silicon (M1 or newer, macOS 13.4+); your own decrypted copy of **Pokémon Ultra Sun
only**, with its **v1.2 update**. Setup, controls and troubleshooting are in PLAYING.md (in each zip).
Installs over the closed-test builds (0.1.0-alpha.x); your saves stay.

### Added
- One-screen play: everything the game did on its bottom (touch) screen works with buttons on
  the main screen, and with taps (phones) or clicks (Mac) on the HD screens.
- HD redraws of the menus: X menu dock, Party and Summary (with Judge), Bag (with TMs, Rare
  Candy level-up card and evolution items), Pokédex (lists, entries, habitat, search), PC boxes
  (box picker, box options, markings, details), Poké Mart buy and sell, Options, Trainer
  Passport, Battle Video, Ride Pager, move learning, nickname keyboard, dialogue and choices,
  evolution messages, Battle Tree and Battle Royal screens.
- Cinematic battles: compact plates with types and stat changes, a party strip, command and
  move "diamonds" on the d-pad, toasts for battle messages, a Caught! card, and the HUD stepping
  aside during attacks and Z-Moves. Battle Size (Medium / Small / Minimal) in the game's Options.
- A 60 fps overworld (on by default; `fps60 = off` in `usum-onescreen.ini` turns it off).
- An original title screen and title theme.
- Optional speed-ups: instant text, faster battle messages and HP/EXP bars.
- Quick save (R + Y in the overworld) and the PC from anywhere (optional shortcut).
- L + R (Mac: F9) shows the game's own bottom screen in a corner, large, or hides it.
- The app installs and updates the plugin itself; a plugin you replaced yourself is left alone.
- A plain message when Stars Deluxe can't run (missing v1.2 update, another game), and the
  game's bottom screen then shows so the plain game stays playable.
- Bring your own save: a Checkpoint or JKSM backup of Ultra Sun (`main`) loads as is.
- Graphics defaults per device: phones with a GPU below the AYN Thor's class start at 2x
  resolution with no texture filter; Samsung Exynos (Xclipse) GPUs start without a texture
  filter; Mali-G68 phones (Galaxy A16, A35 and others) start on OpenGL ES, since their Vulkan
  driver closed the game at start. A value you set yourself stays.

### Changed since the closed tests (0.1.0-alpha.11)
- Android: if the game closes while starting on Vulkan, the app switches to OpenGL ES once, says
  so, and starts the game again (Settings > Graphics > Graphics API switches back). Every start
  counts now, a tap on the game in the list too.
- The X menu stays in HD on slower phones: it stood aside for the game's own menu (shown in the
  corner) at every X, as if L+R had been pressed (tester, Galaxy A35).
- Phones and Mac: the title menu takes taps: a tap on Continue, Mystery Gift or Live Competition
  moves the cursor there, a second tap picks it (Continue is chosen first, so one tap goes into
  your save). Touch-only players couldn't get past it (tester, Galaxy S23 Ultra).

### Known issues
- Phones with mid-range GPUs (Galaxy A series and similar) run slower than the AYN Thor. Try
  1x resolution in Settings > Graphics; `fps60 = off` gives the game's own 30 fps everywhere.
- Photo Album, Pokémon Refresh, the maps and Festival Plaza show the game's own screen
  (HD versions are planned). So do the Pokédex search's Shape picker, Poké Pelago, and the
  Pokédex page after an evolution (press A to continue).
- The Caught! card can draw black on some phones (seen on a Galaxy S23 Ultra); the catch works.
- After some totem battles the original layout can flash for a moment during the fade to black.
- No cutscene skip yet. No online play (Festival Plaza's Battle / Trade, Quick Link, QR Scanner).
- Only Pokémon Ultra Sun (with the v1.2 update) works. Other games won't switch Stars Deluxe on.
- Taps on phones and clicks on Mac are newer than button play: tell us where one doesn't work.

## [0.1.0-alpha.11]

Eleventh closed test build. Installs over alpha.10; your saves stay. Two fixes from your reports.

### Fixed
- Move learning names the right Pokémon: when the Pokémon learning a move wasn't first in the
  party (switched in, or learning through Exp. Share), the HD page could show the first Pokémon's
  name and moves, while the game applied the choice to the learner. It now finds the learner the
  way the page already did after an evolution.
- Without the v1.2 update (Stars Deluxe not active), the plain game now shows its bottom screen
  in a corner after the "not active" notice, so the name keyboard at New Game and the touch menus
  can be seen. Installing v1.2 is still what turns Stars Deluxe on.

## [0.1.0-alpha.10]

Tenth closed test build. Installs over alpha.9; your saves stay. One fix from your reports.

### Fixed
- After a catch with a full party, looking at a summary ("See ...'s summary" or "Check summary
  of your party Pokémon") and going back no longer loses the HD screen: the "Where do you want to
  send ...?" choices and the Caught! card come back as before.

## [0.1.0-alpha.9]

Ninth closed test build. Installs over alpha.8; your saves stay. Fixes from your reports since
alpha.8, and taps on more screens. Real phone taps and real Mac clicks are still worth a word.

### Changed
- Experimental, opt-in: `edge_blur = off` in usum-onescreen.ini skips the game's soft blur along
  the screen edges (upscaled by the emulator it shows as a ghosted border). Off by default for
  the beta while more players try it.
- The title screen shows the app's version at the bottom right (also on the Continue menu).
- Rotom's questions: no "D-pad: choose" / "A Answer" hints under the answers (the gold row is
  the choice, as in the other lists).
- Learning a fifth move in battle: a card at the left shows the Pokémon (name and level) and the
  highlighted move's description, as outside battle (it showed only the list and power).

### Fixed
- Battle: the foe's HP bar shows again while a move hits, also on a one-hit knockout (the plates
  only came back at "fainted"; a foe's plate left before its bar had drained). Your own Pokémon's
  bar drops when the hit lands, not after the turn.
- Battle: picking the Pokémon already in battle showed an empty card and a dark panel behind the
  list along with the note; the note now shows alone.
- Battle: switching while trapped (Wrap, Bind, Mean Look...) says the Pokémon can't be switched
  out, instead of retrying and then "The game didn't answer". Running while trapped taps Run once
  (it was three times, audibly) and says "You can't escape!" as the game does.
- Phones and Mac: the questions after a catch (give a nickname?) and in an evolution take taps.
- Battle: a chosen command or move turns teal while it goes to the game (it gained "...").
- Text in pills and chips stays inside its shape: type names (GRASS, PSYCHIC, FIGHTING...) on
  the Party, summary, Bag, battle and Pokédex plates, the status chips (PAR, SLP...), the stat
  stage chips (Atk+1) and the HA marks. Their letters were taller than the pill and ran over its
  rim.
- The X menu no longer shows every entry, locked ones too, for a moment the first time it opens.
- Android: on a phone with a camera cutout, the HD layer sat half the cutout off the game's
  picture (the game's own screens in their panel, such as Pokémon Refresh's help, were cut off at
  one side and ran past the frame at the other; taps landed off by as much).
- Android: on a nearly square screen (an unfolded Galaxy Z Fold) the HD text and menus ran off the
  left edge; they now fit the game's picture, which has bars above and below there.
- Rotom's answer box was cut off at its top and right edge.
- Phones and Mac: learning a fifth move takes taps (a move or "Don't learn", then "Forget it" or
  Back), in battle and with a TM.
- Phones and Mac: the Ride Pager takes taps: a tap on a ride calls it. So do the Options: a tap
  on a row picks it, on the left / right half of its value turns the value.
- Phones and Mac: in the Party, Move's second step takes taps too (the Pokémon to swap with).
- Bag: closing an item's menu (Cancel, B) no longer flashes a column of "Use" rows on the way out.
- Phones and Mac: the Bag takes taps: a tap picks an item, a second tap on it opens its menu, a
  tap on the menu chooses, and the pocket name's left / right half turns the pocket.
- Phones and Mac: in battle, the Pokémon list takes taps: a tap on a Pokémon opens Switch /
  Cancel, and a tap there chooses. So does the battle Bag: a tap picks an item, a second tap
  uses it, a tap chooses the Pokémon it is for, and the ends of the pocket name turn the pocket.
  In double battles and SOS battles a tap on a target card aims the move there.

## [0.1.0-alpha.8]

Eighth closed test build. Installs over alpha.7; your saves stay. Real phone taps and real Mac
clicks are new and not tried on a device yet: please tell us how they work for you.

### Changed
- Phones with a GPU below the AYN Thor's class (Adreno under 730, older Mali, PowerVR, software
  renderers) start at 2x resolution with no texture filter, instead of 4x with xBRZ. Settings you
  changed yourself are kept.
- Long choice lists (the Battle Tree's music, hairstyles) show small arrows on the list's top
  and bottom edges while more choices are above or below; so does the Poké Mart's list.

### Fixed
- Phones and Mac: a tap (or click) no longer presses the game's hidden bottom screen while it is
  hidden (tapping our "Pokémon" ran from the battle; in the field it could open the Pokédex, and
  on the HD Bag, Party or PC it hit whatever game button lay underneath). Only the HD screens that
  take taps get them; with the bottom screen shown (L+R), taps work on it as before. On the Mac,
  clicks now reach the HD screens that take them (they were all held back while the bottom screen
  was hidden).
- Phones and Mac: a tap (or click) on the HD name keyboard types the key you touched. It used to
  reach the game's own key under it, a little lower and narrower, so you had to touch below a key.
- Phones and Mac: the overworld's choice lists (Yes / No, the Battle Tree's music and so on) take
  a tap (or click) on a choice.
- Phones and Mac: a tap (or click) on the overworld's message box moves the text on, as A does,
  a tap on an X menu entry opens it, and in the Party a tap on a Pokémon opens its options and a
  tap on an option chooses it.
- Phones and Mac: in battle, a tap (or click) on Fight, Bag, Pokémon or Run, or on a move,
  chooses it. Other battle screens still take the buttons.
- Android: if the game closed while starting, the app no longer restarts it straight away on the
  next launch (an endless loop on some setups); it stays on the home screen with a hint so you can
  change the settings first.
- Phones: the game now always plays in landscape (either way up). In portrait it showed the
  original two-screen layout with our HD layer misplaced over it.

## [0.1.0-alpha.7]

Seventh closed test build. Installs over alpha.6; your saves stay.

### Fixed
- Rotom: "Rotom wants to talk" now names its key (D-pad Up); on Mac a click on the game also
  starts the talk. When Rotom asks something, the answers are picked with the D-pad (any
  direction) and A, shown on the box.
- HD text now types at the game's Text Speed (Slow / Normal / Fast, or instantly with
  `instant_text = on`) instead of one fixed speed that lagged behind Fast.
- Battles: your Pokémon's HP no longer drops before the attack lands, and the foe's bar now
  drains smoothly instead of jumping.
- Long choice lists (hairstyles at the salon and the like) no longer jumble their rows while
  scrolling.
- 60 fps: turning around quickly while running no longer shows a frame of your character lying
  on their side. Only the moment of the turn is corrected, so running stays smooth.
- Mac: clicking on the game window no longer opens the Pokédex or other menus. Clicks only act on
  the bottom screen when it is shown (for example in Pokémon Refresh).
- Poké Finder (and Mantine Surf, the Photo Club camera): L+R no longer also resizes the bottom
  screen window, since L/R are the game's own controls there (the shutter).

### Added
- Mac: F9 shows, enlarges or hides the bottom-screen window (like L+R on a controller), in every
  scene, including the Poké Finder.

### Changed
- 60 fps: the people around you now animate at 60 too (they were kept at 30 to hide an arm
  flicker, which is now fixed at its source), so towns and routes look smoother.

## [0.1.0-alpha.6]

Sixth closed test build: the 60 fps arm glitch. Installs over alpha.5; your saves stay.

### Fixed
- 60 fps: your character's right forearm (and other joints) no longer jumps for a single frame
  while running (quick 180° turns showing a sideways frame had the same cause and should be gone
  too: tell us if you still see it). The 60 fps smoothing
  sometimes bent a joint up to 22.5° away from where the animation actually goes; it now follows
  the animation's path. Smooth 60 fps movement stays as before.

## [0.1.0-alpha.5]

Fifth closed test build. Installs over alpha.4; your saves stay.

### Added
- `fps60_player = steady` in usum-onescreen.ini: your character's limbs at the game's own 30 while
  60 fps is on, for anyone who sees the rare forearm or turn glitch (default stays `smooth`).

### Fixed
- Battles: after a knockout, the messages (EXP, level up, "wants to learn a move… forget a move?")
  could all be hidden while the game waited for a button, so learning a move was nearly
  impossible. They now always show; only Z-Move cut-scenes clear the screen.
- Battles: the HP bars now really come back when a Pokémon takes damage (in alpha.4 they never
  did: the damage check looked for the wrong part of the game's screen), and "... fainted!"
  shows during the faint animation instead of after it.
- Android: if the v1.2 update didn't install completely, the app no longer starts the game by
  itself (it closed at load); it stays on the home screen so you can install the update again.
- Mac: a v1.2 update that didn't install completely now gets a clear message ("install it again")
  instead of the game closing at load.
- 60 fps: the setting that keeps the people around you from flicking an arm now leaves your own
  character's attached parts alone (it may have made your arm jitter in alpha.4).
- Guide: Mac update steps, the "encrypted" error messages, and what to send if the app closes.

### Known issues
- At 60 fps your own character can still show a one-frame glitch of the right forearm, or a
  sideways frame on a quick 180° turn while running. We're working on it; until then
  `fps60_player = steady` avoids it (your character's limbs at 30, everything else at 60).

## [0.1.0-alpha.4]

Fourth closed test build (fixes from the alpha.3 reports). Installs over alpha.3; your saves stay.

### Fixed
- Mac: in full screen the HD text boxes and menus could go missing or show up seconds late
  (until a screenshot or switching apps), and trailed behind when the window was moved.
- The X menu could close by itself right after opening, when the game missed the X press: it
  now presses X again for you. Also no more brief menu flash just after a quick save.
- Battles: the HP bars now come back long enough to see the damage, and the EXP bar shows while
  it fills at the end (the HUD still steps aside during attack animations).
- People standing around (for example on Route 1 near the Iki Town gate) no longer flick an arm
  forward and back for a moment while you walk (a 60 fps side effect).
- Samsung phones with an Exynos (Xclipse) GPU, such as the Galaxy S24 outside the US: large
  black and blue holes in the ground. The texture filter now defaults to none there (it broke the
  ground textures); a filter you picked yourself stays.

### Changed
- The logs from **Export logs** (and the Mac log) now name the Stars Deluxe version.
- The guide (PLAYING.md) is now in the Mac zip too, and explains: which Macs are supported (M1
  or newer, macOS 13.4+), what to send if the Mac app won't open, the "encrypted" error messages,
  and how to evolve Inkay on the Mac (right-drag up about 160 px and hold).
- The Android zip's README links now point to files that are in the zip; no hidden `._` files
  in the zips.

## [0.1.0-alpha.3]

### Fixed
- Opening Pokémon, Options or Trainer Passport from the menu no longer flashes the game's own
  screen for a moment before the HD screen appears.

## [0.1.0-alpha.2]

Second closed test build. Installs over alpha.1 (no uninstall needed); your saves stay.

### Fixed
- The title shows "STARTING…" while the game boots (15-30 s), so it no longer looks stuck.
- Rotating the phone no longer brings the title screen back over the game.
- Without the v1.2 update, a clear card now says Stars Deluxe is not active and why, at once
  (before, the title waited a full minute with no explanation).
- Mac: the game's Properties window no longer draws pages on top of each other.
- Kukui's opening video call fills the whole width (the scene showed at the edges).
- Changing the order of moves (Summary, A on a move) works: the game's own move list now shows
  large instead of opening hidden behind the HD summary.

## [0.1.0-alpha.1]

A closed test for the Discord testers on Android, ahead of the public beta. It has everything
listed under 0.1.0-beta.1 above, with the same known issues. Release-signed with the same key as
the public builds, so 0.1.0-beta.1 and later install over it without uninstalling.

Please report bugs in the Discord's bug channel: one bug per post, with the version, what you
did, where in the game, what you saw, and the zip from **Export logs** in the in-game menu.

[Unreleased]: https://github.com/bigslayerrr/stars-deluxe/compare/v0.1.0-beta.3...HEAD
[0.1.0-beta.3]: https://github.com/bigslayerrr/stars-deluxe/compare/v0.1.0-beta.2...v0.1.0-beta.3
[0.1.0-beta.1]: https://github.com/bigslayerrr/stars-deluxe/releases/tag/v0.1.0-beta.1
