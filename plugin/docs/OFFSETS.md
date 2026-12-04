# Offsets: Pokémon Ultra Sun / Ultra Moon (USA) v1.2

**Ultra Moon v1.2 (`00040000001B5100`, update version `0x0820`) uses every address on this page unchanged.** Checked statically on 2026-11-03: `tools/sigscan.py` finds each hook target, `sceneManager` and the Party/Bag vtables at the Ultra Sun address with the same prologue words. A `code.bin` diff shows the same rodata/data layout (only code pointers and a few constants differ, none the plugin reads), and the CROs the plugin reads are byte-identical apart from header hashes and a few immediates. See `docs/PORTING.md`. Booted on Moon the same day: `hooks: all ok`, with the native X menu, Party and Bag working.

Title `00040000001B5000`, update title version `0x0820` (2080) for genuine v1.2. The decrypted copy this page was first measured on says `0x0800` (2048), and its `code.bin` is byte-identical. Code layout from the update's exheader: text `0x100000` (size `0x4BB818`), rodata `0x5BC000`, data `0x669000`, bss `0x301BC`. The code is not compressed.

Found by static analysis of the local `code.bin` (`tools/extract_code.py`, `tools/find_refs.py`, `tools/find_calls.py`, `tools/ghidra/decompile.sh`). The plugin checks the first four instruction words of each hook target at boot and writes the result to `usum-onescreen.log`. `tools/sigscan.py` with `signatures/usum.json` finds the hook targets, `sceneManager` and the Party/Bag vtables again in another build (see `docs/PORTING.md`).

## Hook targets (verified in Azahar 2026-11-02)

| Name | Address | What it is |
|---|---|---|
| `gspSetFramebuffer` | `0x279BB4` | gx library "set framebuffer" `(screen 0=top/1=bottom, left, right, stride, format, select, attribute)`. Writes the 0x1C-byte framebuffer info into GSP shared memory and sets the screen's update flag. At runtime its first word is already a branch to a `ldr pc,[pc,#-4]` stub at `0x01E80000` (an existing hook, consistent with CTRPF's OSD; owner not yet confirmed). |
| `hidTouchRead` | `0x2826F0` | Touch sample reader used by both `TouchPanelReader::Read` (`0x1790B0`) and `ReadLatest` (`0x17902C`): `(touch shm, status* out, count, int* outCount, ...)`. Each status is 8 bytes: `u16 x, u16 y, u8 touching`. |
| `hidPadRead` | `0x282548` | Pad sample reader used by both `PadReader::Read` (`0x17A108`) and `ReadLatest` (`0x179FD8`): `(pad shm, status* out, count, int* outCount, ...)`. Each status is 16 bytes: `u32 held, u32 pressed, u32 released, s16 stick x, s16 stick y`. `ReadLatest` derives pressed/released from `held` itself; `Read` uses the sample's own edge bits. |
| `sceneManager` | `0x6A599C` | Global pointer to the scene manager (`0x34021048` at runtime). Manager `+0` points to the current scene object; that object's vtable names the scene (see "Scene detection"). |
| `gxDisplayTransfer` | `0x27A5BC` | Called, not hooked (panel, P1-6). gx DisplayTransfer: `(in, in width, in height, out, out width, out height, flags)`; builds GX command 3 and pushes it with `0x279A2C` onto the game's queue (shared `+0x800`; lock-free `ldrex`/`strex`, triggers `TriggerCmdReqQueue` when the queue was empty). Verified: decompiled (Ghidra), prologue checked at boot, and bottom-to-top copies at 1x scale and 2x2 down drawn correctly in Azahar (screenshots, readback check). |
| `gxTextureCopy` | `0x279E28` | Called, not hooked (panel). gx TextureCopy: `(in, out, size, in width, in gap, out width, out gap, flags)`, widths and gaps in 16-byte units; GX command 4, same queue push. Verified the same way. |

## Scene detection (runtime, 2026-11-02)

**Current scene** = `*(*(0x6A599C) + 0)` → its vtable. Many scenes are separate CRO modules loaded at runtime (at `0x6DF000` and up); a loaded CRO has `FIXD` at `+0x80` and an absolute name pointer at `+0x84` (`+0x88` next module, `+0x8C` previous). `Sources/Scene.cpp` walks back from the vtable to the module header and returns its name, or `main:<vtable>` when the class is in the main image. The plugin logs every change as `scene: …`.

| Scene | ID | Verified |
|---|---|---|
| Title screen | `TitleMenu` | boot |
| Overworld (incl. X menu, which is an overlay) | `FieldRo` | Pokémon Center, Route 2 |
| Pokédex (top level, lists, entry pages) | `Zukan` | via Rotom tap and X menu |
| Party | `main:00647FCC` | via X menu |
| Bag | `main:006488C8` | via X menu |
| Battle | `Battle` | wild Ekans on Route 2 |
| Pokémon summary | `Status` | X menu → Pokémon → slot → Summary |
| PC boxes | `Box` | A at the Pokémon Center PC (start point `pc`) |
| Town Map | `TownMap` | tap the map on Rotom's screen |
| Trainer Passport | `TrainerPass` | X menu → Trainer Passport |
| Options | `Config` | X menu page 2 → Options |
| Pokémon Refresh | `Kawaigari` | X menu page 2 → Pokémon Refresh |
| Battle Video (Vs. Recorder) | `BattleVideoPlayer` | X menu page 2 → Battle Video |
| QR Scanner | `QRReader` | X menu page 2 → QR Scanner; logged, then Azahar hung (no camera), no screenshot |
| Quick Link, save dialog | `FieldRo` (field state 4) | X menu → Quick Link; X menu → Y |
| Festival Plaza | `FieldRo` (field state 4) | X menu → Festival Plaza; a second FieldRo scene object, `JoinFesta` CRO loaded |
| Poké Mart (Buy list), talking to people | `FieldRo` (field state 0x11) | the clerk in the Route 2 Pokémon Center; `Shop` CRO loaded |
| Nickname question and keyboard after a catch | `Zukan` (no scene change; the keyboard is the `StrInput` CRO, loaded with Zukan) | wild catches on Route 2; see "Keyboard" below |
| Loading / transition | (none) | between every scene |

Found by: `vtscan` (plugin: every global heap pointer → first 64 words → objects with a rodata vtable), diffed with `tools/vtdiff.py` across scenes, then `peek` on the manager showed vtables outside the main image, and Azahar's log (`CRO "…" loaded at …`) named the modules.

Default views (`Includes/Settings.hpp`): full where the bottom screen is the whole scene and the top shows little (Party, Box, TownMap, Config, Kawaigari); panel where the top still says something (Status: stats on top, moves below; TrainerPass; BattleVideoPlayer; Zukan; Bag; Battle) and for the X menu; off where the bottom screen is unused (TitleMenu, FieldRo walking, talking, shopping).

Not reached on this save: other uses of the keyboard (Box names, Name Rater, the player's name), trainer and double battles, the QR Scanner's screen (Azahar hangs).

**Field state** (`Sources/Scene.cpp` `FieldState()`): the FieldRo scene object (`*(*(0x6A599C))`, vtable `0x7B4F44`) holds an object whose vtable is FieldRo `+0xD735C` (`0x7B635C` with FieldRo at `0x6DF000`). Its offset depends on the map: `+0x618` in the Route 2 Pokémon Center, `+0x3DC` on Route 2 (same scene class; the members before it differ), so the plugin finds it by that vtable in the scene object's first `0x800` bytes (one match in both dumps). Its word at `+4` is 0 while walking, 4 while a bottom-screen menu is up (X menu, Quick Link, save dialog, Festival Plaza's menu; also for a moment while an app Rotom opened starts or closes) and 0x11 while talking or in a shop. Found with `dump` of the scene object, X menu open ×3 vs closed ×3 (only `+0x61C` and `+0x720` differed; `+0x720` stayed 0 after returning from Party with the menu open); checked with the menu closed by B and by touch, after Party/Summary/Options/Pokémon Refresh, in Festival Plaza and after leaving it, at the Poké Mart, and at the PC. Auto panel uses it for `FieldRo.xmenu` and falls back to X/B presses only if it never reads (scenarios `xmenu-touch-close`, and `wild-battle-run` for Route 2). After entering the field it waits until the state holds for 60 frames (`Includes/FieldSettle.hpp`), counting from the first read in the new field: coming back from the Town Map it reads 4 for 22 to 30 frames from the first FieldRo read before 0 (logged per frame, W6-4), and tapping the map on Rotom's screen reads 4 in the field just before, so a count that kept the old value let a 30-frame 4 through. If the state stops reading, it waits at most 60 frames before falling back to keys. During a wild encounter the state is 30 (0x1E).

Earlier, weaker signals (kept for reference):

| Address | Field | X menu | Festival Plaza | Pokédex | Bag | Party |
|---|---|---|---|---|---|---|
| `0x6A5DFC` | 0 | 0 | 0 | ptr | ptr | ptr |
| `0x69EB2C` | ptr | ptr | ? | 0 | ptr | ptr |

- `0x6A5DFC`: non-null while a full-screen app (Pokédex, Bag, Party) is open. It is slot 1 of an 8-slot font registry at `0x6A5DF8` (names at `+0x68 + slot*0x40`, set by `0x35BB0C`): `num_font.bffnt`. A side effect of opening an app, not a scene ID.
- `0x69EB2C`: object with vtable `0x646A5C` in field, Bag and Party (a different instance per scene), null in the Pokédex. Not a scene ID.
- `0x6A1D04`: changes per scene, but its target starts with a heap address, not a vtable.
- Ruled out as scene IDs: `0x66EB54` (Bag and Party both 1), `0x66EA24` and `0x670D68` (drift like counters), `0x6B67D4` (non-zero in some X-menu snapshots, 0 in others).
- `0x6A60xx`-`0x6A63xx` is a block of graphics floats/matrices that changes with anything on screen; ignore it when diffing.

## Related addresses

GSP (display):
- `0x27A118`: GSP client init. Calls `RegisterInterruptRelayQueue`, and stores the top/bottom framebuffer-info pointers (shared `+0x200 + thread*0x80`, `+0x40` for bottom) at manager `+0x5C` / `+0x60`.
- `0x66FC40`: GSP manager object. `0x69EA68`: its parent (`+0x1C` -> manager).
- `0x279A2C`: GX command queue push (shared `+0x800`).
- GX commands: `0x279C48` MemoryFill, `0x27A5BC` DisplayTransfer, `0x279E28` TextureCopy, `0x279D5C` FlushCacheRegions + ProcessCommandList.
- `0x279D5C` (entered at `0x279D58`, a `mov r0,r0`): gx ProcessCommandList `(list, size in bytes, flush, flags)`. With `flush` it first pushes GX command 5 (FlushCacheRegions) for the list; then GX command 1 with `flags` in word 3. Only caller: `0x5614F4` in nngx's request runner `0x561440` (18 callers), which walks 0x1C-byte requests (type 0 DMA `0x54A5FC`, 1 command list, 2 MemoryFill `0x54A650`, 3 DisplayTransfer `0x54A630`, 4 TextureCopy `0x54A670`). Same prologue on Ultra Moon. Hooked by the `gpuquad` spike (docs/GPUQUAD.md): in the field the game submits ~20 lists, ~67k words and ~1340 CMDBUF jumps per top frame.
- IPC wrappers: `0x27A7F4` AcquireRight, `0x27A860` FlushDataCache, `0x27AA80` RegisterInterruptRelayQueue.

HID (input):
- `0x179D88`: `HID::GetIPCHandles`. `0x1775A0`: HID init (maps shared memory).
- `0x6BB2E0`: HID object. `+0x04` pad section (shm `+0x00`), `+0x0C` touch section (shm `+0xA8`), `+0x14` accelerometer (`+0x108`), `+0x20` gyro (`+0x158`).
- `0x6BB2E8`: touch device `{event handle, touch shm}`; getter `0x177894`.
- `0x34FDD4`: the game's input device constructor; `0x34FB44`: its per-frame update (reads pad, then touch into object `+0x110`/`+0x118`).
- `0x4B6790`: game accessor that copies the latest `{x, y, touching}`.

## Battle state (runtime, 2026-11-02)

Full write-up: [RE1-battle.md](RE1-battle.md). Read by the `battle` command (`Sources/Battle.cpp`). Battle CRO offsets are relative to the module header found from the scene's vtable.

- Path: scene `*(*(0x6A599C)+0)` → `+0x94` view (vtable Battle+`0x10A528`) → `+0xD0` poke container → `+0x04 + client*0x1C`: 6 battler record pointers + u8 count at `+0x18`; record 0 is the active battler (client 0 player, 1 opponent in wild battles).
- Record: species u16 `+0x0C`, max HP `+0x0E`, HP `+0x10`, ability `+0x16`, level u8 `+0x18`, 4 moves at `+0x1FC` (stride `0xE`: u16 move, u8 PP, u8 max PP).
- Menu: top of the scene manager's stack (`mgr+0..+0x1C`). Command Battle+`0x10B598` (cursor u8 `+0x278`), moves Battle+`0x10B724` (cursor `+0x114`, entries `+0xB0` stride `0x18`), Pokémon list main `0x648394`, Bag Bag+`0x16E24`, none Battle+`0x10B43C`.
- Verified against screenshots in 6 wild battles (Drowzee, Smeargle, 2× Yungoos, Makuhita), a PP drop for both sides, a faint and a switch.

Added for the native battle menu (P2-1, `Sources/Battle.cpp`), runtime 2026-11-02, instance `p21`, wild Growlithe, Ekans, Drowzee, Makuhita on Route 2:

- **Move names.** The busy object (stack entry with vtable Battle+`0x10B43C`, always on the stack in battle) `+0x94` → the battle's WordSet; WordSet `+0x14` → its loader; loader `+0x0C` u32 count (2), `+0x10` → entries of `0x10` bytes `{buffer, size, u32 dat, MsgData*}`. The entry with dat `118` (`0x76`) holds the move-name file (a full-load MsgData, vtable `0x64B104`, its own dat field `+0x0C` = 0 because it was loaded from the loader's buffer; 729 lines); the other is dat `101` (abilities). Found by searching a full heap dump taken in battle for MsgData objects with 729 lines and section size `0x5970` (RE2's move-file size), decoding lines 10/424/24/122 to Scratch/Fire Fang/Double Kick/Lick, and following pointers back to the busy object (command menu `+0x244` and two other battle objects hold the same WordSet). Checked live: the `battle` log line prints `player move names: Scratch, Fire Fang, Double Kick, Lick`, matching the game's move list, in every battle since. The Bag CRO keeps a second copy (heap `0x30F0BC00`), not used.
- **Bag item page.** Bag frame (Bag+`0x16E24`) `+0x6E` u8: 1 while the item list shows, 0 on an item's page (the one with Use). Found by diffing the frame and its child in both states (child `+0x72` flips the same way); checked on the Poké Balls and Status Restore tabs, list → page → list.
- **Battle party.** `party[0].record[0..count-1]` (same container as above) is the battle's party in battle order, which is what the battle Pokémon list shows; its cursor (`p+0x52`) indexes it.
- Seen, not an address: the battle Bag's Poké Balls tab lists the Items pocket's balls in pocket order, skipping count-0 slots (Poké Ball, Great Ball, Heal Ball with Premier Ball ×0 left out). The menu names the highlighted ball from that only when the counts agree.

## Battle Pokémon list, Bag and questions (W7-1, runtime, 2026-11-02)

Read by `Sources/Battle.cpp` for the native battle Pokémon list and Bag (`docs/BATTLE-UI.md`). Found in instance `w71` (start point `grass`, wild Rattata and Drowzee on Route 2) with `peek`, heap dumps (`dump 30000000 4184000`) diffed across taps and D-pad presses, and screenshots at each step; Bag offsets are relative to the Bag CRO's module header (`0x82A000` in these runs; the frame's vtable read `0x840E24` = Bag+`0x16E24`).

- **The Pokémon page** (after a tap on a slot of the battle Pokémon list: name, moves, *Switch* / *Restore* / *Summary*): top of the scene stack, vtable Battle+`0x10BCD0`. The list (main `0x648394`) is gone then; between the two the stack shows no screen and then the command menu for a few frames. *Switch* (182,194) switches at once (also from the forced list after a faint, which has no back button and says *Which Pokémon will you battle with?*).
- **The two-choice question** (Battle+`0x10B3B0`, u32 cursor `+0xA8`, u32 count `+0xB0` = 2) serves *Use next Pokémon?* (Use Next Pokémon / Run, after the player's Pokémon faints in a wild battle) as well as learning a move. Battle view (scene `+0x94`) `+0x230` → message work: u16 message ID `+0x104` (`0x4E` *Use next Pokémon?*, `0x2F` *Should an old move be forgotten...*; read live while each was up: `00000003 1118004E`).
- **Battler record `+0x19`** (party index, W6-1) maps battle order to the party: after a switch, battle slot 0 read party index 1 (Zorua) and slot 1 index 0 (Torracat). The battle Pokémon list and the Bag's *Which Pokémon...?* column are in battle order (fainted Pokémon moved to the end).
- **Bag child frame** (Bag+`0x16EB0`, the frame's `+0x40` link − 4; `+0xD8` u8 pocket as before): `+0xA4` → the pockets' item lists: `+0x10 + pocket·8` = {u32 *items, u32 count} for the five battle pockets. Each list is the Bag's own copy of the matching MyItem words (`DecodeBagSlot`: item, count), in screen order: HP/PP Restore read Potion ×9, Super Potion ×2, Fresh Water ×1, Oran Berry ×7 (Medicine and Berries mixed, as on screen); Status Restore held Revive; Poké Balls Poké, Great, Heal Ball. Found by searching the heap for those four items as MyItem words and following the two pointers to them back. The count matched the list's `+0x10` count in every pocket. The count is the low byte only: when the Bag closes on an item's page the game keeps that pocket's place in the bytes above it (`+6` u8 first row shown, `+7` cursor row << 4) and opens there next time, for the rest of the session. Balls after leaving on the 2nd / 4th / 18th ball read `0x10000016` / `0x30000016` / `0x600B0016` (22 items; 18th = row 11 + 6, and the reopened list had cursor 6, scroll 11.0). Read as a u32 it no longer matched the list and the native Bag showed *No items in this pocket* (2026-11-20).
- **No room for a catch** (2026-11-20, start point `route4-grass`: party of six, 959 of 960 box slots used): after one catch filled the last slot, Use on any ball's page did nothing in the next battles, by tap or A, with the native UI off as well, and no message; Use on an Antidote still asked *Which Pokémon...?*. The native Bag now checks this when it opens (`BoxesFull`, `Sources/Box.cpp`) and answers A on a ball with *Your party and PC Boxes are full!*.
- **Bag child `+0xDD`** u8: 1 while the Bag asks *Which Pokémon do you want to use this item on?* (after Use on an HP/PP or status item), 0 on the list and item page (diff of the child across the two; `+0xE5` changes the same way).
- **Bag work object**: child `+0xBC` (vtable Bag+`0x16FF0`). `+0x64` the party column (Bag+`0x16D98`, u8 cursor `+0x1C6`: 2 → 1 with Up, as in the field Bag); a tap on a slot off the cursor only moves it, a tap on the cursor's slot uses the item (Potion on Pikipek and on Zorua). `+0x240` u8: the item the item page shows, index in the pocket (0 → 1 → 2 with ▶, back with ◀; the list's own cursor `+0x18` stays put).
- **The target screen** (static only; never seen at runtime): the battle's bottom-screen layouts are in RomFS `a/0/6/7` (one SARC per entry); entry 10 holds `Battle_TRG_LOW_000.bflyt` with `Battle_PLT_LOW_001` and `Battle_ICN_LOW_002`. Its panes: four parts `BtnTrgt_00..03`, 150x78, at (-77,42), (76,42), (-77,-42), (76,-42) from the screen centre (y up), each with a name plate `Br_Base_0N` (128x24) and a ball part `Globe_0N`; `BG_Back` 54x38 at (-138,-104). On screen: top left 8,39-158,117, top right 161,39-311,117, bottom left 8,123-158,201, bottom right 161,123-311,201, back 0,205-49,239 (`layouts/usum-v1.2.json` `battle_target`, measured). Its screen object and vtable are not known: no double battle is reachable in this save and an SOS call never came (W7-1 ran an automated hunt on Route 2: wild battles with no-damage moves, the call logged if the foe side ever had a second battler or a move tap opened an unknown screen).
- Seen: Use on a Potion with a Pokémon at full HP closed the Bag and the turn went on (the opponent attacked) while the Potion count stayed 9. The native Bag refuses HP-only items on a full or fainted Pokémon for that reason.

## Keyboard (StrInput, runtime, 2026-11-02)

Full write-up: [KEYBOARD.md](KEYBOARD.md). Read by `Sources/Screens/Keyboard.cpp` (native keyboard) and the `keyboard read` command. StrInput offsets are relative to its module header (loaded at `0x73A000` in these runs, after Zukan `0x6DF000` and TownMapParts `0x72F000`).

- Path after a catch: scene manager stack (`*(0x6A599C) + 0..0x1C`) entry 4 or 5 (Zukan+`0x35114` / Zukan+`0x34E34`) → `+0xB0` Zukan object (Zukan+`0x351F4`) → `+0xB4` keyboard object (StrInput+`0xBFE4`; 0 at the Yes/No question) → `+0x1C` text object (StrInput+`0xBFC0`). The plugin finds it by scanning two levels from the stack entries, not by these offsets.
- Text object: u16[16] text `+0x30` (♂ `U+E08E`, ♀ `U+E08F`), page `+0x54` (1 QWERTY, 0 grid), shift `+0x5C`, length `+0x60`, limit `+0x64` (12), active `+0x90` (1 up, 0 after OK).
- Found by searching a heap dump for typed text (UTF-16) and walking pointers back; fields by `peek` after typing, Delete, Shift, the page arrow and OK; the path checked on two catches (the same heap addresses both times). Every QWERTY key tapped with shift off and on and the typed character read back.
- CRO module links checked: header `+0x88` next, `+0x8C` previous (Zukan → TownMapParts → StrInput; the head's previous is the tail, the tail's next is 0).

## Party and bag (runtime, 2026-11-02)

Full write-up: [RE3-party-bag.md](RE3-party-bag.md). Read by the `party` and `bag` commands (`Sources/Party.cpp`). Verified against the Party and Bag screens before and after battle damage, a Potion, two party reorders and giving a held item.

- Path: GameManager `*(0x6A59C4)` → `+0x24` GameData → `+0x04` Savedata::SaveData (vtable `0x64F4A0`) and `+0x0C` pml::PokeParty (6 PokemonParam pointers, u8 count `+0x18`).
- PokemonParam (vtable `0x649374`): `+4` core (`0xE8`, PK7 format, encrypted + shuffled in RAM), `+8` party stats (`0x1C`, encrypted with the same EC). Game crypt `0x320BBC`; accessor decrypt `0x322CB0`, re-encrypt `0x322BE0`.
- Bag: MyItem = SaveData `+8` (vtable `0x64F3C4`); pocket pointer table at MyItem `+0xE2C`: Medicine `+0xB78` (60), Items `+0x4` (427), TMs `+0x9C8` (108), Berries `+0xC68` (67), Key Items `+0x6B0` (198), Z-Crystals `+0xD74` (35), Rotom Powers `+0xE00` (11). Slot u32: item bits 0-9, count 10-19, Free Space 20-29, NEW bit 30.
- Party screen order while it is open: scene (vtable `0x647FCC`) `+0xA8` StaticWork (vtable `0x647F9C`) `+0x53` u8[6]; the party itself is reordered when the screen closes.
- **Party screen cursor** (P2-3): StaticWork `+0x52` u8, the screen position the game's cursor is on (0-5). `peek` read 0, then 5 after tapping slot 6 (Buneary), still 5 after closing its slot menu (instance p23, 2026-11-02). `ReadParty` fills `PartyState::screenCursor`; the native Party screen starts on it, and the swap action skips the cursor tap when it is already on the first Pokémon.
- **PK7 ability and nature** (P2-3): core `+0x14` u8 ability, `+0x1C` u8 nature (PK7 layout). Checked by name against the game's summary: Pikipek Skill Link / Timid (the memo page says Timid), Zorua Illusion, Pichu Static, Ledyba Early Bird, Buneary Klutz, Torracat Blaze (abilities on the summary's bottom page; only Pikipek's nature was seen on screen).
- **Status condition** (P2-3): party stats `+0` is a number, not the older bit field. Seen: 5 while the game's Party screen showed POISONED (Pichu after a wild Ekans, scenario `native-party` run 1). 1 paralysis, 2 sleep, 3 freeze, 4 burn are the usual Gen 7 values, **not seen**; `PartyStatusName` shows anything else as `?`.
- **Bag item list** (P2-3): Bag scene (vtable `0x6488C8`, the field Bag and the Party screen's Restore) `+0x88` → its list: `+0x0C` u32 items listed (the shown pocket's non-zero slots), `+0x14` u32 rows shown (7), `+0x18` u32 cursor row within the shown rows, `+0x1C` float first shown index (scroll; whole numbers once the list settles). The cursor index is scroll + row. Found by diffing three heap dumps (`dump 30000000 4184000`) in the Restore bag's Medicine pocket with the cursor on Revive / Ice Heal / Potion (row 4 / 3 / 0, scroll 2.0 / 2.0 / 0.0), then a pointer search back to the scene object. The Bag keeps cursor and scroll per pocket, also across tab taps. Read by `ReadBagList`; used live by the native Party screen's Use item (Fresh Water, 9th of 9: four Down steps, then a tap on row 7, `party-ui: bag scroll 2 row 4, tapping row 7`).
- **Summary names** (P2-3): the summary (scene `Status`, a CRO; vtable Status-module `0x6FE0A4` in the dump) `+0x58` → a WordSet loader: `+0x10` → entries of `0x10` bytes `{buffer, size, u32 dat, MsgData*}` (as the battle's, above): dat 118 moves (729 lines), 101 abilities (234), 92 natures (26). The MsgData's own dat field is 0 (loaded from the loader's buffer). Found by searching a heap dump taken in the summary for MsgData objects (vtable `0x64B104`) with 729 lines and following pointers back from the current scene. Read by `SummaryWordLoader` / `LoaderText`; the names printed (`party-ui: summary ...`) matched the game's move list for all six Pokémon.
- **PK7 gender** (W7-2): core `+0x1D` bits 1-2 (0 male, 1 female, 2 genderless; PK7 layout). The native list's signs matched the game's Party screen for all six (Pikipek and Ledyba female, the others male; screenshot `w72-take3`).
- **Held Item bag** (W7-2): Party slot menu → Held Item → Use/Give opens the same Bag scene (vtable `0x6488C8`) for that Pokémon with every pocket. There the list object at scene `+0x88` kept `+0x0C` = 9 while the Items pocket listed 10 (9 is the Medicine pocket's count, the pocket the Bag opened on; not looked into further), so the Party screen now finds the item through the native Bag's reader (`ReadBagGame`, "Field Bag screen" below: the frame's item pointer array), which listed all 10 (instance `w72`, `bagui read`).
- **The Party screen's Bag menu** (W7-2): its item menu has its own command bytes (param `+0x84`): Use this item `0x06`, Give to Pokémon `0x07`, Cancel `0x11`; Escape Rope `06 07 11`, TM01 `06 11`, Quick Claw `07 11` (`bagui read`, instance `w72`). Give over a held item asks Yes / No (`12 13`) as the field Bag does.
- **Teaching a TM from the Party's Bag** (W7-2): Use this item on TM01 for Torracat (four moves known): three messages, then the scene changes to `WazaOshie` (the CRO's own scene, not a battle) with the same object as the battle's forget screen (vtable WazaOshie+`0x76D0` on the scene stack): param `+0x08` new move (526, Work Up), param `+0x01` the party index (read 0 with Torracat in slot 1, 5 after the scenario moved it to slot 6), `+0xB5` 1 on a move's page. Its rows and buttons are at the battle's positions (`learn_moves`, `learn_confirm`). "Forget this move" leaves for the Bag with "1, 2, and... ... Poof!" messages; the party then had Work Up in Lick's slot and TM01 stayed x1. Read by `ReadTeachScreen`.

## Field Bag screen (runtime, 2026-11-02)

Full write-up: [BAG.md](BAG.md). Read by the native Bag (`Sources/Screens/Bag.cpp`, `bagui read`). Found in instance `p24` with heap dumps diffed across pocket taps, cursor moves, the item menu, a Use and two Gives; then checked live with `bagui read` against screenshots and through `scenarios/native-bag.txt`. Bag CRO offsets are module-relative (the module's name is `Bag`; it loaded at `0x6DF000` in the field).

- Scene: top of the scene stack, vtable `0x6488C8` (main). `+0x88` item list window: `+0x14` rows shown (7, fewer for short pockets), `+0x18` cursor row, `+0x1C` first row as a float (animates while it scrolls; the item under the cursor is first row + cursor row). `+0x90` the Bag frame.
- Frame (vtable Bag+`0x16F9C`): `+0x24` the open pocket as an array of pointers to MyItem slots, in screen order, `+0x28` their count; `+0x2C` the Bag param; `+0x4C` u8[4], byte 3 = 0 while a message waits; `+0x54` byte 0 = a menu or message is up, byte 1 = the party pick ("Which Pokémon...?").
- Param (`+0x24` = MyItem, checked by its vtable): `+0x4C` item the menu / pick is about, `+0x54` u8 tab (0 Rotom Powers, 1 Medicine, 2 Items, 3 TMs, 4 Berries, 5 Key Items, 6 Free Space: left to right), `+0x64` party column (vtable Bag+`0x16D98`, u8 cursor `+0x1C6`, 6 = none), `+0x80` menu object (vtable `0x6487C0`, u16 entry count `+0x158`), `+0x84` u8 entries (Use 0x00, Give 0x03, Move to Free Space 0x04, Cancel 0x11, Yes 0x12, No 0x13), `+0xEC` u8 state (0 in the list; 2 Use, 3 Give while they run).

## PC boxes (runtime, 2026-11-02)

Full write-up: [RE6-boxes.md](RE6-boxes.md). Read by the `box [N]` command (`Sources/Box.cpp`) and the native boxes (`Sources/Screens/Boxes.cpp`). Verified against the Box screen (screenshots) through cursor moves over every slot, box changes, picking up, dropping, swapping, party ↔ box and box → box moves, in instance `p26` (start point `pc`).

- Box data: SaveData (RE3) `+0x3B98` Savedata::BOX (vtable `0x64F364`; data at +4 = the save's block `0x4C00`: names `0x22` × 32, unlocked count u8 at data `+0x5E1`), `+0x4184` Savedata::BoxPokemon (vtable `0x64F044`; data at +4 = the save's block `0x5200`: 32 × 30 PK7 cores of `0xE8`, stored format). Compared byte for byte with the save file; a drop writes it at once.
- Box screen (Box CRO; offsets from its load address): `App::Box::BoxLowBgDraw` (vtable Box+`0x2F4D8`) is one of the scene manager's first eight words. `+0x8C` listener: Box+`0x2F6F0` idle, Box+`0x2F6B0` slot menu / message, Box+`0x2FA80` holding a Pokémon. `+0xDC` u32 cursor (0-29 slots, 30-35 party, 36 box name, 38 box list). `+0xC0` → parameter block (`+0` BOX*, `+4` BoxPokemon*, `+0x60` u32 box on screen). `+0xC4` → → work: `+0x1C` 6 PokemonParam* = the screen's own copy of the party (the real party changes when the PC closes).

## Events: PC anywhere (static + runtime, 2026-11-07)

Full write-up: [PC-ANYWHERE.md](PC-ANYWHERE.md). Used by `Sources/PcAnywhere.cpp`.

- `GameEventManager` = `*(*(0x6A59C4) + 0x20)`: `+0` top event, `+8` queued event, `+0xC` event active. `Main(manager)` `0x404350` (Ultra Moon `0x404354`), once per frame from `0x402B44`; push `0x4044A8`.
- `Field::EventAppCall` (vtable `0x64BCD0`): start `0x37F54C(gm, type, flag)`; `+0x30` callback between field close and reopen, `+0x2C` after reopen, argument `ev + 0x34`. Field close / open events: vtables `0x64BFFC` / `0x64BF80`.
- `App::Event::BoxEvent` (vtable `0x647F58`): start `0x2DE91C(gm)`; `+0x54` u8 mode (0 = the PC), `+0xB4` listener. The PC script's command is `0x384DC4`.
- Game ExpHeap at `gm + 0x104` (magic `EXPH` at `+0x18`), its mutex at `gm + 0x15C` (1 = free): the one CTRPF's LoadCRO-hook run of `PanelEntry` overwrote (PC-ANYWHERE.md, "The battle freeze").

## Pokémon box icons (static, checked at runtime 2026-11-07)

Read by the native Boxes (`Sources/UI/PokeIcons.cpp`, [GAME-ASSETS.md](GAME-ASSETS.md) "Pokémon box icons"). Same bytes on Ultra Moon v1.2.

- `0x30CC1C`: the icon lookup (species, form, sex, egg, facing right) → index in `a/0/6/2`; first words `E92D41F0 E3500FCA E1A04001 E59D6018`, checked before use. Literal pool `0x30CCE8` = 1153 (egg icon), `0x30CCEC` = `0x5BFD50`.
- `0x5BFD50` (rodata): 808 × 16 bytes, species 0-807: u16 icon, u16 female icon, u32 → u16 form icons, u32 → u16 right-facing form icons, u16 form count.
- Callers: `0x30CD44` (unpacks a SimpleParam: u16 species, u8 form +2, u8 sex +3, s8 egg +5), from `App::Tool::PokeIconTexPool` (`0x2D490C`; ARC ID `0x3E` set in its constructor `0x2D4E40`).

## Player location (runtime, 2026-11-02)

Full write-up: [RE4-map.md](RE4-map.md). Read by the `where` command (`Sources/Where.cpp`).

- `0x6A59C4`: global → game manager (`+0x1C` = the scene manager, checked). `gm+0x24` field object → `+0xCC` move model manager (vtable `0x64C628`) → `+0x0C` player model (vtable `0x64C538`): position floats `+0x3B0` (x east, y up, z south), yaw quaternion `+0x424`.
- Zone: `*(*(gm+0x2C)+0x88)+0x1C` (u32; 0 in battle). Zone data: `field+0x54` loader (vtable `0x64BDD0`) → `+0x14` table of 0x54-byte entries (`+0x18` size): `+0x1C` place-name line in message file 72, `+0x44/+0x48` fixed map point (interiors only).
- Rotom map view (vtable `0x64786C`): FieldMenu frame (FieldMenu+`0x183A0`) on the scene stack → `+0xD0`; `+0x170` map index, `+0x174/+0x178` centre (world x/z), scales `0x2CF230`/`0x2CF234` (0.0270139, 0.0270536 map px per unit).
- Verified walking the Route 2 Pokémon Center (zone 79), Route 2 (7) and Hau'oli City (13) against screenshots and the Rotom map.
- Rotom map layout (squeezed for widescreen, `Sources/Screens/Map.cpp`): map view `+0x20` → `+4` → `+0x10` (nw::lyt layout) → `+0x10` root pane `RootPane` → first child (child list node `+0x14`, node = pane `+4`) `All`, parent of the 16 tiles `Map_00`..`Map_33` (168 × 84), `IconRange`, `PlayerIcon_00`, `EventIcon_00` (goal flag) and `EncountIcon_02`. Both panes vtable `0x646B28` (identical on Ultra Moon). nw::lyt::Pane fields used: translate `+0x1C`, scale x/y `+0x34/+0x38`, size `+0x3C/+0x40`, flags `+0x44` (`0x10` = matrix dirty, as the game's own `0x2CF0D8` sets after moving the flag pane), global matrix `+0x48` (m03 `+0x54`), name `+0x80`. The game rewrites `All`'s scale to 1 every frame. Pane index table lookups in the game's layout wrapper: `0x4B7FB8` (cache at `+0x104`, else name table `+0xF4` and `FindPaneByName` from the root).

## Pokédex (runtime, 2026-11-02)

Full write-up: [RE7-pokedex.md](RE7-pokedex.md). Read by the native Pokédex (`Sources/Screens/Pokedex.cpp`, `pokedex rows`). Zukan offsets are from the CRO's module header (loaded at `0x6DF000` here).

- Flags: SaveData `+0x23DC` Savedata::ZukanData (vtable `0x64F550`, `+4` magic `0x2F120F17`): caught bits `+0x8C` (bit species-1), seen `+0xF4` / `+0x180` / `+0x20C` / `+0x298` (male, female, shiny male, shiny female; 0x8C each). Extra forms' bits follow bit 806 in the order of the form table `0x5D63DC` (123 × {u16 species, u16 forms}). Game functions: caught `0x4C7A7C`, seen `0x4C7B7C` (form count `0x4C7664`, form bit `0x4C7FD0`, test `0x4C76C8`). Verified: 22 caught / 38 seen, as the game's top level shows; Alolan Rattata / Meowth / Grimer seen through form bits 813 / 830 / 837.
- Open dexes: event flags (SaveData `+0x15D8` event work, bits at `+0x7D4`; `0x4BCEE0`): `0x101F` + island - 1 (Melemele .. Poni), `0xFE7` Evaluation. Verified: Melemele and Evaluation set, the three later islands clear, as on screen.
- App frame: scene manager `+0x08`; vtable Zukan `+0x34CD4` top level (`+0x134` u32 cursor row 0-5, `+0x19D` u8 state, 7 = menu), `+0x34DD8` Alola list, `+0x34F68` island grid, `+0x34C24` entry page. Verified on each screen, by screenshot.
- App data: frame `+0xA4` (vtable Zukan `+0x34C14`): `+0x11` u8 dex (0 Alola, 1 Melemele), `+0xA0` u16 record count (403), `+0xA4` records (0x1F0 each: u16 species, u16 Alola / Melemele / Akala / Ula'ula / Poni number), `+0xAC` u32 Alola list rows (126), `+0xB4` u32 cursor index (list, grid, entry). Verified by heap dump diffs at several cursor positions and live against screenshots (`scenarios/native-pokedex.txt`).

## Options, Trainer Passport, Battle Video (runtime, 2026-11-02)

Read by the native screens (`Sources/Screens/SubScreens.cpp`, [NATIVE-SCREENS.md](NATIVE-SCREENS.md)). RTTI vtables found by the `N8Savedata…E` type names in `code.bin` (typeinfo → vtable), objects found by searching a heap dump (`dump 30000000 4184000`) for them.

- **ConfigSave** (`Savedata::ConfigSave`, vtable `0x64F064`) = SaveData `+0x3B30` (SaveData `0x33011928`, ConfigSave `0x33015458` in the dump). Its word at `+4` holds the Options: text speed bits 0-1 (0 Slow, 1 Normal, 2 Fast), battle effects bit 2 (0 On, 1 Off), battle style bit 3 (0 Switch, 1 Set), button mode bits 13-14 (0 Default, 1 L=A), Party/Box bit 15 (0 Manual, 1 Automatic). Verified: this save reads `0x0002A026` (Fast, Off, Switch, L=A, Automatic, as the screen showed); all five changed on the Options screen and confirmed gave `0x00020028`. The word only changes on Confirm (or Yes to "make these changes?"); while the screen is open it keeps a working copy that was not found as a clean value (only in its layout animation data), so the native screen reads the values from the bottom screen instead. Bit 5 (set) and bit 17 (set) were not identified.
- **Trainer Passport** (scene `TrainerPass`): scene object `*(*(0x6A599C))` (`*(*sceneManager)`) `+0x14` = the passport's work object (vtable in its CRO), which holds: `+0x10` the stamp book (its `+0x1C` is the scene object, `+0x20` the page, 0-based: 2, 3, 4 on pages 3/15, 4/15, 5/15 in three dumps; the game remembers it between visits), `+0x14` MyStatus, `+0x20` play time (vtable `0x64F480`: u16 hours `+4`, u8 minutes `+6`, u8 seconds `+7`; read 14:44:30 while the card showed 14:44), `+0x24` Misc (`Savedata::Misc`, vtable `0x64F384`: money u32 `+8`, read 27068 = ₽27,068 on the card), `+0x2C` a full-load MsgData of the passport's message file (52 lines, file 107 of `a/0/3/2`: labels on lines 0-21, stamp n's name and text on lines 22+2n and 23+2n; `+0x0C` dat ID reads 0, loaded from memory). The objects are filled in a few frames after the scene shows.
- **MyStatus** (`Savedata::MyStatus`, vtable `0x64F460`) = SaveData `+0xEE8`: `+8` u32 TID | SID << 16 (`0x2C422D1C`; the card's ID No. is it mod 1000000, 534428), `+0x40` the name, UTF-16, 12 characters and a 0.
- Battle Video (scene `BattleVideoPlayer`): nothing read from memory; its states come from bottom-screen pixels (NATIVE-SCREENS.md). The save has no Battle Videos, so a list was never seen.

## Native map (runtime, 2026-11-02)

Full write-up: [MAP.md](MAP.md). Used by `Sources/Screens/Map.cpp`.

- `0x671A10` (u8): current text language, 0-9 (RE2, static). Read 2 in the field (instance p25); the map then read `a/0/3/2` from the game's RomFS and its file 72 line 12 / 20 / 21 decoded to "Route 2" / "Hau’oli City" / "Shopping District", the in-game banners (RE4). Picks the place-name GARC `a/0/3/<lang>`.
- Not an address but relied on: `ARCHIVE_ROMFS` (`FSUSER_OpenFileDirectly`, binary path {0, 0, 0}) opens the running title's RomFS at IVFC level 3 from the plugin in Azahar 2126.2 (`map: place names: 234 lines from a/0/3/2 file 72 (17 ms)`).
- Field work zone (`*(*(gm+0x2C)+0x88)+0x1C`) right after a door: reads 0 for ~3 readings (4 frames apart) with the old position while the entry zone (`location+0x0A`) already has the new zone (79 → 0 → 7, logged); settled readings had zone == entry zone.
- Zone data `+0x4E` (u8): the zone's map, Rotom map index + 1 (1-4 the islands, 5 Aether Paradise, 6-21 small maps). From a runtime dump of all 380 entries read against the place names; zones 7, 13, 79 = 1 with Rotom map index 0. Only the 56 outdoor island zones have no fixed map point (`+0x44/+0x48`). docs/RE4-map.md.
- Bottom screen in the field: Rotom's eyes reach y 97 at the sides of the map window (29,84 – 290,231); the map copies (30,104) 260 × 128.

## Move learning (runtime, 2026-11-02)

Full write-up: [MOVE-LEARN.md](MOVE-LEARN.md). Read by `Sources/Screens/MoveLearn.cpp`. Found in instance `w61` (start point `grass`, wild battles on Route 2) when Buneary reached Lv 13 through Exp. Share and wanted Baby-Doll Eyes (move 608) with four moves known; checked live with `peek`, heap dumps (`dump 30000000 4184000`) and screenshots at each step, then through `scenarios/native-move-learn.txt`. Battle CRO offsets are module-relative (Battle loaded at `0x6DF000`, WazaOshie at `0x84C000` in these runs).

- **The question** ("Forget an old move" / "Keep old moves!"): top of the scene stack, vtable Battle+`0x10B3B0`, a two-entry list: u32 cursor `+0xA8` (0 → 1 with Down, back with Up; diffed in 3 dumps), u32 entry count `+0xB0` (2). The same class presumably serves other battle questions, so the plugin also checks the message below.
- **What it asks about**: battle view (scene `+0x94`, vtable Battle+`0x10A528`) `+0x230` → message work; its `+0x100`: `u32 3, u16 message 0x2F, u16 0x2100, u32 0x5, u32 0x260`: message 0x2F ("Should an old move be forgotten and replaced with X?") with the party index (5 = Buneary, the sixth) and the new move (0x260 = 608). Found by searching the heap dump for u16 608 near the battle records and following pointers back to the view (`view+0x22C` holds the active battler's record next to it). Read live with `peek` along the path while the question was up.
- **Battler record `+0x19`** (u8): the party index the record came from (Torracat 0, Buneary 5 in the dump, next to the level at `+0x18`). Used to find the learner's moves and PP in `party[0].record[*]` (RE1). Only these two values seen.
- **The forget screen** (WazaOshie CRO, loaded at the battle's start): after "Forget an old move" the stack holds an object with vtable WazaOshie+`0x76D0` under a main-image frame (vtable `0x648E38`, the new top). Object `+0xB0` → param: u8 party index `+0x01` (5), u16 new move `+0x08` (0x260), `+0x18` → the battle party's PokemonParams; object `+0xD4` the learner's PokemonParam (vtable `0x649374`). `+0xB4` byte 1 = 1 while one move's page is up ("Forget this move" / "Give up on learning the move" and "Return to the move-selection screen") and 0 on the list; `+0xB8` the row that page is about (0-3, 4 = the new move); `+0xE4` byte 0 the list cursor (0 → 1 → 2 with Down; a tap opens the page without moving it, and the cursor is on that row when the page closes), byte 1 the page's cursor (0 first button, 1 Return). Diffed across Down presses, a tap on Splash, B back and a tap on the new move.
- **Move data**: RomFS `a/0/1/1` (base game; the v1.2 update has none), one GARC entry: a `WD` pack of 729 records of `0x28` bytes: u8 type `+0`, category `+2` (0 status, 1 physical, 2 special), power `+3`, accuracy `+4` (101 = never misses), PP `+5`. Checked against Scratch, Fire Fang, Double Kick, Lick (battle move list), Splash and Baby-Doll Eyes (the forget screen's pages), Thunder Shock and Nasty Plot. Read once from the running title's RomFS (`ARCHIVE_ROMFS`, as the map).

## X menu layout (runtime and save, 2026-11-03)

Read by `Sources/Screens/XMenu.cpp` so the native X menu follows the game's real layout (`docs/XMENU.md`). The same addresses hold on Ultra Moon.

- **FieldMenu** (`Savedata::FieldMenu`, RTTI; vtable `0x64F510`) = SaveData `+0x3AE0` (`0x33015408` in the Moon dump, SaveData `0x33011928`). Its data is the save's block at `0x4600`, size `0x4C` (vtable `GetDataSize` `0x45CB00` returns 76).
- `+0x0C` u8 `[2][6]`: the X menu, page-major, `table[page*6 + slot]` = entry id; slots are row-major in 2 columns × 3 rows. Save offset `0x4608`.
- Entry ids: 0 Pokémon, 1 Pokédex, 2 Bag, 3 Photo Album, 4 Quick Link, 5 Festival Plaza, 6 Trainer Passport, 7 Poké Pelago, 8 Pokémon Refresh, 9 QR Scanner, 10 Battle Video, 11 Options.
- `+0x30` u32: bits 15-26 = unlocked, bit `15 + id`. A locked entry keeps its place in the table, but its slot shows empty. Bits 1-2 are per-page flags set when an entry unlocks on that page (not used).
- Game code (Ultra Sun v1.2 addresses): `0x45CBD0` unlocks an entry (sets its bit, then moves unlocked entries ahead of locked ones), `0x45CE40` moves an entry to a page/slot (swaps the two slots; refuses a locked entry), `0x45D000` finds an entry's slot.
- Found by diffing two heap dumps (`dump 30000000 4184000`) across one drag on the Moon postgame save. Dragging Trainer Passport onto Poké Pelago's slot swapped `06 07` → `07 06` at `0x3301541A`. The same table is at save offset `0x4608`, and the object around it is identified by its RTTI vtable. Then the disassembly of those functions was read.
- Verified on both saves (files and memory):
  - **Ultra Sun `pokecenter`:** table `00 01 02 04 05 06 08 09 0A 0B 03 07`, word `0x47BB8EC6`, so unlocked is everything but 3 and 7. On screen: page 1 Pokémon, Pokédex, Bag, Quick Link, Festival Plaza, Trainer Passport; page 2 Pokémon Refresh, QR Scanner, Battle Video, Options, and two empty slots.
  - **Ultra Moon `umoon-postgame`:** table `00`–`0B` in order, word `0x4FFFBFD6` (all unlocked). On screen: page 1 Pokémon, Pokédex, Bag, Photo Album, Quick Link, Festival Plaza; page 2 Trainer Passport, Poké Pelago, Pokémon Refresh, QR Scanner, Battle Video, Options.
- What the new entries open: Photo Album opens scene `MyAlbum` (bottom screen; its back button 16,224 returns to the X menu). Poké Pelago opens the main-image scene `main:0064787C` (the first visit starts with Mohn's dialogue and a tutorial that wants taps).

## Rotom's field prompts (runtime, 2026-11-02)

Full write-up: [ROTOM-FIELD.md](ROTOM-FIELD.md). Used by `Sources/Screens/RotomPrompt.cpp`. FieldMenu offsets are from the CRO's module header (loaded at `0x7F1000` here; decompiled from a `dump 7F1000 23000` with Ghidra at that base). Checked in instance w62 against screenshots of two chats and one Roto Loto.

- Rotom's applet: the scene-stack entry (scene manager `*(0x6A599C)`, first eight words) with vtable FieldMenu `+0x18284` (module name checked). `+0xA0` MyStatus (`0x64F460`), `+0xA4` Rotom's data (vtable `0x648698`), `+0xC4` MsgData of message file 89 (full load, 1488 lines; found by its line count in a heap dump, the only pointers to it were the applet's `+0xC4` and `+0x78` of an object with vtable FieldMenu `+0x1837C`), `+0xC8` u32 2 while two answers are on screen (then 1, 0 after the tap), `+0xD0` talk kind (6 chat, 8 idle), `+0xF0` u32 animation: `0x5C` while Rotom wants to talk, `+0xF8` pointer to the chat table entry (0 none), `+0x100` u8 Roto Loto state (3 intro, 5 spinning, 6/7 result, 8 fading, 9 the power's description, 0 none), `+0x104` pointer to the Roto Loto power entry. Each value was read at the state it names (`peek`) with a bottom-screen screenshot.
- Chat table: FieldMenu `+0x164DC`, `0x9A` × 16 bytes: u16 question, answer 1, answer 2, reply 1, reply 2 (`0xFFFF` none), lines of file 89. Entry 0 is question 961 (checked by the plugin). Found by searching the module for answer lines 1001/1002; its walkers are FieldMenu `0x7F80C8` / `0x7F8A98` (store `+0xF8`), `0x7F8754` writes the answers. Seen: entry 20 (`0x80761C`, "Heya, Tyler, how're you doing? Zzrt!" / "I'm doing fine!" / "A bit tired...").
- Roto Loto power table: FieldMenu `+0x1645C`, 11 × 8 bytes, `+4` the description line (1471-1481). Seen: entry 3, line 1473 (Roto Prize Money), as the screen said.
- Random chat questions: FieldMenu `+0x16EE8` (`0x807EE8`), 26 u32 first lines (`0x7F7F6C` picks one, adds the name variant).
- Rotom's data (main image, vtable `0x648698`; `0x33F81310`, SaveData `+0xF6F9E8` here): `+0x5A` bit 0 = a chat is ready, bits 1-7 count to 10 (`0x2ED50C`, called from `0x3A67E0`); `+0x5B` bits 0-6 affection (≤ 60, `0x2ED66C`); `+0x08` eight request slots (u32 line, u32 extra; empty `0x7FFFFFFF`, `-1`; `0x2ED650`, `0x2ED628`) for chats the field starts. Both counters read 0 after Continue and rose about once per 30-60 s; ready came ~5 min after boot and after a chat.
- Message file 89 of `a/0/3/<lang>` (`a/0/3/2` English, 1488 lines): Rotom's lines. `[VAR 0100]` the player's name, `[VAR 0189]` what Rotom calls the player (the name on this save), `[VAR BE00]`/`[VAR BE01]` line/page breaks.
- Touch on Rotom (FieldMenu `0x7F7C74`, applet vtable slot 21): the face (`field.rotom_face`) opens the Pokédex; the left eye (86,48) starts a chat or the Roto Loto while `+0x5A` bit 0 is set, else does nothing visible. During the Roto Loto any touch goes on (`0x7F72C0`).

## Battle descriptions / Pokemon identity and markers (#2 / #13)

| Location | Meaning | Verification |
|---|---|---|
| RomFS `a/0/3/<lang>`, dat 117, line = move ID | Move description (names dat 118); English 730 lines | **Verified offline** by decoding local update GARC; runtime display pending |
| `0x671A10` u8 | Current language 0..9 for asset loader | Existing RE2 path, unchanged |
| Battle scene +0x94 -> view +0xD0 -> container +4 + client*0x1C | Six record pointers; count +0x18; record[0] active | Existing live RE1/research path; observed container 0x30000400 is NOT hardcoded |
| Battler record +0x00 u32 | Candidate battle-owned PokemonParam pointer | **Static inference, runtime unverified**: Battle+0x7DEF4 loads it, +0x7DEFC passes it to imported accessor +0x1810; +0x7DF00..+0x7DF14 passes it to +0x7DF18 (battle HP/ability refresh) |
| PokemonParam vtable `0x649374`, +4 core pointer, +8 calc pointer | Reuse `ReadPokemonParam` / `DecodePk7` | Existing field-party layout verified in RE3; battle use **unverified**, guarded by vtable/readability/checksum/species |
| Unshuffled PK7 core +0x0C u16, +0x0E u16, +0x18 u32 | TID, SID, PID; shiny XOR <16 | Existing Party/Boxes decoder; synthetic tests across encrypted/decrypted forms and all shuffles |
| Unshuffled PK7 core +0x15 low 3 bits | Ability slot 4 = HA (1/2 = ordinary slots) | Existing Party/Boxes decoder, host-tested; battler ability ID +0x16 is insufficient |
| GameManager `*(0x6A59C4)` +0x24 -> GameData +0x0C -> PokeParty | Field-party metadata fallback, six Param pointers, count +0x18 | Existing RE3; now matched by PID+species when known or unique species otherwise; **never battle-team index** |

No new absolute game addresses. The PokemonParam candidate is followed on
both sides, but the foe never falls back to the player's field party.
Unreadable/ambiguous data suppresses markers; P/F mean client 0/client 1
record 0, not all active battlers. Runtime validation and test recipes:
[BATTLE-UI.md](BATTLE-UI.md#review--emulator-checks).

## Battle foe info and rules (#3/#4, 2026-11-09)

Evidence: private research `foe-info.md` and `trainer-double.md` (2026-11-07),
plus read-only disassembly of `research/battle_rel1.bin` and decoding the user's
English base text GARC. No emulator validation occurred in this worktree.

| Address/path | Meaning | Evidence status |
|---|---|---|
| scene `+0x94` -> view `+0xD0` -> container (observed `0x30000400`) | clients 0..3; client at `+4+c*0x1C`, six pointers and u8 count `+0x18` | research live verified SOS/Royal |
| record `+0x1E4/5/6` u8 | current three types; 18 absent, duplicate mono-type bytes collapsed | research live initial types, static ChangeType `Battle+0x8DE48`; changed types not live tested |
| record `+0x1EA..0x1F0` u8 | Atk/Def/SpA/SpD/Spe/Acc/Eva, stage=byte-6; reject >12 | research live Def/SpD/Acc, static getter `Battle+0x92A00` for all seven |
| `*0x6A59C4` -> `+0x24` -> `+4` | SaveData (vtable `0x64F4A0`) | existing Pokedex and research live |
| save `+0x23DC` | ZukanData, vtable `0x64F550`, magic `+4 = 0x2F120F17` | research live |
| zukan `+0x8C+((species-1)>>3)` | caught bit `1<<((species-1)&7)`, species 1..807 | research live; same native Pokedex function `0x4C7A7C` |
| Battle CRO `+0x10B848` | target screen vtable | research live SOS/Royal |
| view `+4` -> context `+0x0C` -> setup | battle setup used by rule getters | statically traced here; NOT live verified |
| setup u8 `+0` | battle type: 0 wild, 1 trainer; Run classifier also refuses types>=4 | static Run-refusal path; NOT live verified |
| setup u8 `+1` -> context u8 `+0xA68` | battle format; format2 treated as Royal | copy verified statically; Royal meaning inferred, NOT live verified |

New static trace (offsets relative to CRO, binary relocated at 0x100000):
view constructor `+0x3E0FC` copies parameter word0 into view+4 and word2 into
view+D0. `+0x93D98` reads context+C then setup byte0. `+0xF440/+0xF444`
copies setup byte1 into context+A68. `+0x92C84` returns 1 for context format2,
otherwise returns setup type0/1/2 unchanged, converts3 to2, defaults to1.
Caller `+0x3578..+0x358C` sends result1 to `+0x3768`, which requests message
`0x56` through `+0x938C4`. English message file17 line86 is the trainer Run
refusal. This uses the classifier inputs, never the stale view+230 message ID.
Result2/link/surrender behavior is outside this task; unrecognized types retain
existing action behavior except the statically refused >=4 cases. Wild trial
flags (`setup+0x324` masks0x4000/0x8000 at `+0x3598..+0x35C8`) separately
produce trial refusal 0x118; this change does not implement trial-specific Run.

Royal format2 is supported by the classifier's special refusal and four-client
position arithmetic (`+0x5EEBC` format2 branch). Its exact semantic identity is
still inferred, so verify raw log values in Royal and true doubles. Never infer
trainer status from party size, OT, or message0x4E. `battle` prints raw rules.
SOS TL=c1/r1, TR=c1/r0, BL=c0/r0, BR=c0/r1; Royal TL=c3/r0, TR=c2/r0,
BL=c0/r0, BR=c1/r0 are research-live mappings. True doubles reuse the SOS
mapping by inference; true multi-client team battles remain unsupported.
Target rectangles including the dangerous empty ally tap are tap-verified in
JSON/generated header, but the native selection rules prohibit empty/self/ally.

## Quick save observer (static analysis, emulator verification pending)

`Sources/QuickSave.cpp` reads FieldMenu's `ReportDraw`; it never calls the
save functions directly. These offsets were derived from local Ultra Sun and
Ultra Moon v1.2 `FieldMenu.cro` files under `analysis/private/umoon-v1.2/`.
Relevant code words agree between the two files. Runtime reads fail closed;
no confirmation is authorized by field state 4 or elapsed time alone.

- `FieldMenuFrame` vtable FieldMenu+`0x1814C`, `+0x78` ? `ReportDraw`;
  `ReportDraw` vtable FieldMenu+`0x180B4`. Search the first eight scene-stack
  responders for ReportDraw directly (as for RotomDraw), or its owning frame.
  **Stack membership/path remains an in-game verification requirement.**
- `ReportDraw` u8 `+0xE8`: answer, initially `0xFF`, callback at `+0x11CC`
  writes 0 for Yes or 1 for No. u8 `+0xE9`: state. Main at `+0x1C5C`.
  State 3 waits for the answer (`+0x1DC4`); 4 waits for the saving message;
  5 polls `GameData::SaveMain`; 6/7 display success and wait to close;
  8/9 display failure. State 10 finishes (`+0xF0 = 1`).
- `+0x1EEC` calls the import thunk for `GameData::SaveStart`; `+0x1F24`
  calls the `SaveMain` thunk. The branch at `+0x1F28` waits on result 1;
  `+0x1F44` distinguishes 0 (success, message 13, state 6) from an error
  (message 14, state 8). Success message closes itself after state 7's wait.
- Runtime signature checks: `+0x1CB0 = E5D400E9`, `+0x1F28 = E3500001`,
  `+0x1F44 = E3550000`, `+0x222C = E5803000`, and the relocated main
  vtable slot at `+0x180E8 = module + 0x1C5C`.
- Existing PC guards supply scene, field state, Festival Plaza module and
  running/queued event checks through `ReadPcWorld`. Saving restrictions
  specific to the game are delegated to its X/Y handlers: without ReportDraw
  state 3 and unanswered choice, no A is injected. No unverified "can save"
  address is added and restrictions are never bypassed.

The observer latches success only after observing this request's unanswered
confirmation and writing state 5. It then waits for the game's X menu, closes
that identified menu with B, and waits for idle field/no events. Unknown states,
missing objects, cancellation and timeouts cannot produce `save: saved`.

## Battle widescreen implementation (#27)

USA Sun/Moon v1.2; statically checked against both local games, emulator
verification pending. Offsets are from the loaded CRO header, never a fixed
runtime Battle base.

| Location | Checked words / purpose |
| --- | --- |
| Battle +0x736D0, +0x736D4 | `E92D4030 E1A05001`: second perspective MITM entry, shared callback with main-image 0x3631CC |
| Battle +0x73774 | `EEC01AA9`: aspect divide signature, checked before hooking |
| code.bin 0x17376C..0x1737AC | Entire 17-word SDK unload wrapper checked; prologue `E92D4070`, IPC command literal `000500C2` at 0x1737A8, handle address literal `0069EB28` at 0x1737AC |
| code.bin 0x1732C0 / 0x1732C8 | `mov r1,r4` / call unload wrapper: r1 holds the CRO base; pre-unload hook forwards r0-r3 and Result |
| SequencePlayer +0xE860 | Separate perspective copy; intentionally unpatched |

The unload signature includes all instructions/literals (`UnloadWords` in
`Includes/BattleWidescreen.hpp`). The adjacent wrapper at 0x1737B0 has a
similar prologue but command `000100C2`; it is not our unload target.
Battle +0x7434C rebuilds the three projections, +0x4211C initializes them,
and +0x3F410 updates the camera. Only +0x736D0 is hooked inside Battle.
Lifetime, slot capacity and verification: [WIDESCREEN.md](WIDESCREEN.md#cro-lifetime).

## Battle Mega / Z availability (2026-11-09; corrected 2026-11-10)

No new memory offsets. RE1 and `foe-info.md` provide no verified ring ownership
or per-battle Mega/Z-use flags; held items alone do not establish eligibility.
`Sources/Actions.cpp` uses eight static lettering/plate pixels per button from
all 10 Mega and 12 Z animated frames (`Includes/BattleRules.hpp`), RGB tolerance 16,
three matching callbacks and two-plugin-frame expiry. The first-input guard uses
the same flags. `WorldBattleMega` is bit 4 (old bit 21 collided with SaveIdle);
Z is bit 5, Z-list bit 6, row-mask bits 12-15. These are pixel flags, not engine
state. Consumers require the verified Battle Moves menu.

Gold Z rows are now screenshot-mapped: Decidueye's slot 3 (zero-based) and Pikachu's
slot 1 retain their original row centres. Two of three gold samples per row
(x220/260/300, y53+50*row) authorize only that row; multiple eligible bits are
supported. A single Back leaves the Z list for normal moves, not Command.
Both layout bounds stay [0,15,126,209], tap (55,118); the user manually confirmed
this tap for Mega/Z in Azahar. Layout verification remains conservatively marked
measured for the native guarded step pending repaired-flow emulator validation.
See [BATTLE-UI.md](BATTLE-UI.md#emulator-follow-up-verification-2026-11-10) for
samples, gold thresholds, evidence, commands and remaining live checks.
