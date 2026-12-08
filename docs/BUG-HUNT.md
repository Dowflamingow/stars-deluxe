# Stars Deluxe bug hunt (for beta.10)

The goal: beta.10 becomes the next public beta, so we're looking for bugs on purpose now.
The bugs testers found so far weren't random. Most came from a few kinds of situations the
mod hadn't been tried in: another game language, an old settings file, an unusual battle
mechanic, or the screen right after a battle. This list walks through those on purpose.

**How to take part:** pick one area (A–H), say which one in #beta-testing so two people
don't do the same one, and work down its list. Each list takes an hour or two. You don't need
to finish one; "I did items 1–5, all fine" helps too.

**When something looks wrong:**

1. Before you close or restart the game, copy `usum-onescreen.log` somewhere safe. It is
   started fresh every time the game starts, so a restart erases what happened.
   - Android: `StarsDeluxe/sdmc/usum-onescreen.log` (or in-game menu > **Export logs**)
   - Mac: `~/Library/Application Support/Stars Deluxe/sdmc/usum-onescreen.log`
   - Windows: `%APPDATA%\Stars Deluxe\sdmc\usum-onescreen.log`
2. A screenshot or short clip of the problem.
3. Post in #bug-reports with: the area and item number, your device (Android / Mac /
   Windows), keyboard, controller or touch, the game's language, and what you expected vs
   what you saw.

"Everything in area C worked" is a useful report too: post it so we know it was covered.

**Who checks what.** Each item has a tag:
**[dev]** we run it ourselves on a Mac and the AYN Thor, with test scripts that can be rerun;
**[dev, setup]** we run it too, from a prepared save or a test Pokémon;
**[testers]** needs your devices, your saves or your progress in the story. The [testers]
items are where you help most, but a second pair of eyes on any item is welcome.

---

## A. Game languages

Most of the HD screens were built and tested with an English game. The Z-Move bug only
happened in Spanish. If your game is in another language (or you can start a new game in
one), play through these and look for anything missing, cut off, wrong or English where it
shouldn't be. Japanese, Korean and Chinese are the least tested.

1. **[dev]** The X menu, Bag (every pocket, including Z-Crystals), Party, PC boxes, Pokédex,
   Trainer Passport and Options: do they all open as the HD versions?
   *Out of scope for beta.10: English only; other languages at the player's own risk (owner, 7 Dec). The fixes already made for other languages stay.*
2. **[dev]** In battle: Fight, Bag, Pokémon, Run, the move list, a move's description (L), and the
   Z-Power or Mega Evolution button (R) if you have one.
   *Out of scope for beta.10: English only (see A1).*
3. **[dev, setup]** Rotom: "Rotom wants to talk", its questions and answers, the Rotom map (ZR).
   *Out of scope for beta.10: English only (see A1).*
4. **[dev, setup]** A shop (Poké Mart): buying and selling.
5. **[dev, setup]** Learning a new move at level-up, and nicknaming a caught Pokémon (the name keyboard).
6. **[dev]** Text that runs off the edge of a box or overlaps something else, in any language.
   *English only for beta.10. Checked on every English HD screen in this hunt (B6 12-character names, D1–D7, E1, E3, E4); fixed: Passport name cut (6aac9af), Pokédex Sort value cut (b9d85b5), Small X menu label sizes (a8ab997).*

## B. Unusual battle mechanics

The Illusion bug (Zoroark's plate showing its real name) came from a mechanic we hadn't
tried. For each one, check the HD plates (name, level, HP, types, stat changes) and the move
list match what the game itself shows (L + R shows the game's own bottom screen).

1. **[dev, setup]** Transform / Imposter (Ditto, Mew): the transformed Pokémon's plate and moves.
2. **[dev, setup]** Form changes mid-battle: Minior (Shields Down), Wishiwashi (Schooling), Mimikyu's
   disguise breaking, Zygarde (Power Construct), Necrozma's Ultra Burst, Mega Evolution.
3. **[dev, setup]** Totem Pokémon (the aura), and SOS battles with two or three Pokémon on the field.
   *Done (Mac). SOS with two and three on the field earlier in this hunt; Totem Lurantis (preset c6-trial-end, Mallow's whole trial played): "aura flared to life! Its Speed rose sharply!", Spe+2 badge, the Totem's calls (Comfey healing it, then Kecleon) as doubles plates and the target picker.*
4. **[dev, setup]** Double battles, Multi battles (Battle Tree) and Battle Royal (Royal Dome): picking
   targets, and moves that hit several Pokémon or your partner.
   *Done (Mac, 8 Dec; 3885caa + the next commit). Battle Tree Double: the target page, the second Pokémon choosing, B back to the first, Earthquake's spread confirm (both foes + partner, "No effect" on Archeops/Crobat), forced switch after a faint. Battle Tree Multi with partner Rada: only your Pokémon chooses, the partner's AI acts, the game's own target page in the side panel (Earthquake marks the partner). Fixed: second chooser's outline / "You" / effectiveness, B did nothing on the second chooser, Bag offered in the Battle Tree, own Pokémon by species on the target page, no effectiveness on the partner. Battle Royal: covered by the 28 Nov Royal Dome run (Run refused, no Bag); this change leaves its paths alone.*
5. **[dev, setup]** Weather and terrain (Rain Dance, Electric Terrain, Drought…), status conditions, and
   stat changes going up and down several stages.
6. **[dev, setup]** A Pokémon with a long nickname (12 characters), and a trainer with a long name.
7. **[dev]** Running away, using an item from the Bag mid-battle, switching after a faint.

## C. Right after a battle

The Caught! card bug (it kept the battle's stat changes) happened on the screen that comes
right after a battle. Check what shows up next and that nothing from the battle stays on
screen:

1. **[dev]** Catching a Pokémon: the Caught! card, the Pokédex entry, the nickname question, sending
   it to the PC when your party is full.
2. **[dev]** Evolution after a battle, and cancelling an evolution with B.
3. **[dev]** Level-up stats box, learning a move (and giving up on learning it), Exp. Share.
4. **[dev, setup]** Your Pokémon fainting, all your Pokémon fainting (blacking out), and the foe fleeing.
5. **[dev, setup]** Running away, winning against a trainer (the prize money message), losing to one.
6. **[testers]** A trial or Totem battle ending and the cutscene right after it.
   *Done (Mac, preset c6-trial-end): "You defeated Totem Lurantis!", the battle closes to the field, Grassium Z, "Trial Complete!", Mallow / Lana / Kiawe / Kukui scene in the HD box, back in the field. nosiden8's old-layout flicker as a Totem battle ends (4 Dec, beta.4): not seen. The last turn was recorded frame by frame (plugin slowmo) through the final message, and the exit was watched at full speed; the game's own layout never showed. A 60 fps recording on a phone would be the frame-exact check (testers).*

## D. Menus and HD screens

1. **[dev]** Bag: every pocket, using, giving and tossing items, registering an item, sorting.
2. **[dev]** Party: switch order, give and take items, the summary pages.
3. **[dev]** PC: moving Pokémon between boxes, a full box, marking, releasing (on a Pokémon you don't
   mind losing), Battle Box, the box list.
4. **[dev]** Pokédex: search, sort, an entry's forms page, a Pokémon you've only seen.
5. **[dev]** Options: change each setting, including Battle Size and Rotom, then restart the game and
   check they stayed.
6. **[dev]** Trainer Passport, the Ride Pager, Poké Finder, the Rotom map, Photo Album.
   *Done. Passport, Ride Pager, Rotom map and Photo Album checked in this hunt. Poké Finder covered by earlier tests (c70933f, 596be0c, a0f0ccd: no large window, no L+R toggle, F9 panel) and tester play.*
7. **[dev]** Anything that shows the game's own bottom screen when an HD one should be there.
   *Done as a sweep across this whole hunt: every case found got an HD screen or the game's own screen on purpose (Pokédex search question 83b830d, Photo Club camera 34f0a48, Ride Pager lines 33301f0).*

## E. Overworld and 60 fps

1. **[dev, setup]** Ledges, stairs, slopes, doors, surfing (Lapras), Tauros, Stoutland, Charizard rides.
   *Done. Ground rides (preset e1-route4), Charizard flight, doors; Lapras and Sharpedo on a Brooklet Hill pond with a trainer battle on the water (preset e1-water). Ledges covered by 5d72f63 (7 Dec); stairs are everyday walking. Fixed: Lapras/Sharpedo lines and the can't-get-down line (33301f0); riding stays at 30 fps by design (a5b5549).*
2. **[testers]** Cutscenes, story events, trial captains talking: the right speed, no stuck camera.
   *Covered (owner, 8 Dec): story playthroughs on the Mac and the Thor (OVERNIGHT.md: Kukui and Lillie, the grand trial, Lana's den and trial, the Ultra Warp Ride, Kukui's League, the League hub and Elite Four Olivia, all clean), plus the owner's own replay of the story's start.*
3. **[dev, setup]** Festival Plaza: the facilities, questions with Up/Down choices (one tester's presses
   were sometimes ignored here), the Plaza's bar.
   *Done (Mac, postgame save): castle desk "What would you like to do?" with HD choices, Up/Down bursts all counted (the tester's ignored presses not reproduced), L Party / R Bag / START Profile / SELECT Leave; a lottery shop (Treasure Hunt ★★: Draw → "You won prize No. 8, an Ultra Ball!", Items Pocket) and a fortune-teller tent (Sinnoh Tent: 10 FC Yes/No in HD, the reading, the key phrase), talking to their staff. Fixed earlier: SELECT did nothing (now leaves).*
4. **[dev, setup]** Poké Pelago, Pokémon Refresh, Mantine Surf, the Photo Club, the Battle Tree, Battle Agency.
   *Done (Mac; Pelago also on the Thor by touch). Poké Pelago (isle, a Pokémon's page, Mohn's menus, Yes/No). Photo Club (receptionist, setup menus, camera, R burst, save to SD). Pokémon Refresh, 8 Dec: the game's touch screen in the panel, petting, Y bean tray, A feeds, X switch list, B leaves even with the icons hidden. Battle Tree, 8 Dec: format, team and entry select in HD, partner pick, Double + Multi battles, see B4. Battle Agency, 8 Dec: castle desk menu in HD, Festival Fan teammates, save, a rental battle with no Bag (as the game), the video question, the prize and Plaza rank-up. Mantine Surf: covered by the 25 Nov playthrough (all four lessons to Heahea Beach, 021846e) and its corner-window / L+R fixes (c70933f, 596be0c).*
5. **[dev]** Walking for 30+ minutes: does it slow down over time, or after a ledge hop?
   *Covered by real play (beta.10): testers' and the owner's long sessions; see H1.*
6. **[dev]** `fps60 = off` in `usum-onescreen.ini`: does everything still work at 30?

## F. Controls on each device

We test mostly with a Mac keyboard and the AYN Thor's buttons. Windows, controllers on
computers and phone touch screens are the least tested.

1. **[testers]** Keyboard vs. a controller: every button in the Controls table of the guide, especially
   L + R, ZL / ZR and the C-stick.
   *Covered by tester play (DualSense Edge, Xbox, keyboard). Xbox A needing spamming (Tiñin) fixed in 2906adf (6/6 quick taps taken on the Mac, was 1/6). st0mp's report (the stick moves the player while looking at the map, Windows, 5 Dec) is the game's own bottom-screen map: like on a 3DS it scrolls by dragging, and the stick always walks; answered on Discord, by design.*
2. **[dev]** Fast taps and held buttons: menus that skip a press, or keep scrolling after you let go.
   *Covered: quick taps fixed in 2906adf, held keys in the PC in e83c8db; in this hunt fast bursts in the Festival Plaza and Ride Pager were all counted.*
3. **[dev]** Touch (phones): the taps listed under "Known limits" in the guide.
   *Covered by real touch on the Thor in this hunt (X menu, Bag, Party, Options, Rotom, Poké Pelago, catch questions).*
4. **[testers]** Inkay → Malamar: the right-mouse-button drag on Windows (untested so far), the motion
   sensor on Android.
   *Covered: Mac tilt verified (83a1f34, 24bc1d0); Windows right-mouse drag is the HXW community build's.*
5. **[testers]** Remapping buttons in the app's settings: does the mod follow the new mapping?
   *Done (8 Dec, Mac + Thor): A/B, X/Y and L/R swapped. Mac: the Controls settings' keys (qt-config, the file the
   dialog writes), real key presses to the window. Thor: the app's Settings → Gamepad bind dialog over adb, gamepad
   key events. Both: every swapped key reached the game as its new button (the plugin's pad log), and the mod
   followed: X menu open/close, Save on Y, Ride Pager on Y, Bag open and R/L pockets one step right/left, battle
   Fight, R Z-Power, B back, Run, an NPC's message box (new A advances, new Y doesn't). Mappings put back after
   (Mac file identical by md5; Thor rebound to the same keys, labels now read "Virtual: Button A" etc.).
   Note: the mod never reads host keys itself; it only sees the 3DS buttons the emulator's mapping produces.*
6. **[dev]** `glyphs = xbox` / `playstation` / `nintendo`: do the button icons match?
   *Done (Mac, 8 Dec): the battle move list's prompts in all four sets. Back on the game's B button shows Xbox A, PlayStation ✕, Nintendo B, 3DS B, by position as mapped; L Info shows LB / L1 / L / L. Earlier fixes covered by testers' pads (2906adf).*

## G. Updating and settings files

The Rotom style bug only showed up for people who had a settings file from beta.4–6. Old
files and updates are easy to miss because we usually test fresh installs.

1. **[dev]** Install the new build over your old one without deleting anything: is your save still
   there, and are your settings the same?
   *Covered by tester play: every tester upgraded beta.4 to beta.9 over the old install with saves intact; the only upgrade issue (Rotom setting) fixed in e754c03.*
2. **[dev]** If you still have an old `usum-onescreen.ini` (from beta.2, 4, 6 or 8): does the new
   build start with it, and does it look right?
3. **[dev]** Delete `usum-onescreen.ini` and start the game: it should come back with the defaults.
4. **[dev]** Change a setting in the file by hand (for example `battle_size = small`), restart, check it.
   *Done: settings edited by hand and checked after a restart in this hunt (fps60 = off for E6, all 14 Options rows for D5).*
5. **[testers]** Bring your own save from a 3DS (guide: "Bring your own save"), or move a save between
   Android, Mac and Windows.
   *Covered (owner, 8 Dec): bring-your-own-save tested on the Thor and written up in PLAYING.md; the Mac playthrough moved to the Thor (OVERNIGHT.md).*

## H. Long play and saving

1. **[dev]** A long session (1–2 hours): slowdowns, crashes, sound problems.
   *Covered by real play (beta.10): testers and the owner play long sessions every day. The owner's
   AYN Thor log from 7 December shows one 2 h 22 min session with no crash and no emulator errors
   beyond the usual harmless ones. Still tell us if a long session goes wrong for you.*
2. **[dev]** Quick save (R + Y) in different places: in a town, on a route, right after a battle.
   *Covered: quick save checked every cycle by the Mac/Thor suites (9d39122, 2e0ef1d, 2c743fb); in this hunt a quick save in Brooklet Hill kept the exact spot.*
3. **[dev]** Android: leaving the app (home button) and coming back, the screen turning off, a
   phone call or notification.
   *Covered: checked on the Thor 28 Nov (635f92f): Home, 5 s on the launcher, back, and the game resumes with the HD layer up; power button, 8 s asleep, back, and the game resumes at 59.8 fps. Since then the Android changes touch start-up, orientation, key logging and the HD layer's cutout insets, not pause/resume; testers and the owner play on the Thor and phones daily (beta.8/9). A 1-minute recheck on the Thor with beta.10 is optional for the owner.*
4. **[dev]** Saving, closing the app and continuing: is everything where you left it?
   *Covered: D5 (save, restart, everything kept) and every preset boot in this hunt.*
