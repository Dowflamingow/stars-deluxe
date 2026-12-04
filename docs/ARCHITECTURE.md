# Pokémon Stars Deluxe: architecture assessment

Date: 2026-11-20. Scope: choose the route to a single-screen, 16:9, HD Pokémon Ultra Sun
for Android (AYN Thor Pro) with desktop builds for development.

Every claim below is tagged by how it is known:
**[tested]** = run in this project (see [PROTOTYPE.md](PROTOTYPE.md)),
**[code]** = read in the named repository's source,
**[docs]** = stated by that repository's own documentation, not checked by us.

## Recommendation

**Route B, reached through route A.** Run the unmodified game in Azahar, use the
USUM One Screen 3GX plugin as the game-logic and menu layer, and add a small Azahar
fork only for what a plugin cannot do: a true 1080p overlay, 16:9 presentation that is
fixed per game, a dedicated launcher, and per-game defaults.

Start with stock Azahar plus the stock plugin (route A), because that already runs on
both the Mac and the Thor today **[tested]**. Fork Azahar when the first thing that
needs it comes up (the HD overlay), not before.

Static recompilation (route C) is not viable for this project now. A full
decompilation is not required by any route.

## Comparison

| | A. Azahar + plugin | B. Azahar fork + plugin | C. Static recompilation (Bergamota) | D. Hybrid (emulator + recompiled parts) |
|---|---|---|---|---|
| What it is | Stock emulator, 3GX plugin draws menus on the top screen and presses the hidden bottom screen | A plus emulator changes: HD overlay, fixed layout, launcher | Game code recompiled to C, run on a replacement 3DS runtime | Emulator runtime with selected game code replaced |
| Maturity today | Plugin beta v0.1.1; ~15 native screens; boots and hooks on Mac and Thor **[tested]** | Same base; fork work not started | Intro to overworld on desktop only; battles, menus and saving untested **[docs]** | Nothing exists |
| Android state | Plugin loads with all hooks on the Thor (Azahar 2126.1.1) **[tested]** | Same, plus a custom APK build | One Mali-G52 phone, 16–20 FPS in 3D, intro only; no Adreno testing **[docs]** | n/a |
| UI control | Full control of menu logic; drawing limited to the 3DS framebuffer, at most a 2.5× raster **[docs]** | Complete: native-resolution overlay drawn by the emulator, fed by the plugin | Complete in principle (ImGui overlay + hooks), but every menu still needs the same reverse engineering | Same as B |
| Complexity | Low | Medium | Very high | Very high |
| Maintenance | Follow plugin upstream | Plus rebasing a small fork on Azahar | Own a 3DS runtime and renderer | Own both |
| Main weakness | UI cannot be true 1080p; widescreen depends on an emulator setting | Must keep a fork building for Android | Its Ultra Sun port (Solstice) is not publicly available; single author, public since 2026-11-09 | No advantage over B found |

### Why not C

- The Ultra Sun port the brief names, `Tsukimi-Labs/Solstice-recomp`, does not resolve:
  the organisation exists but has no public repositories (checked with the GitHub API).
  Bergamota references Solstice by name only, with no URL or submodule **[code]**.
- Without Solstice there is no widescreen hook, no scene layouts, no battle UI and no
  Android packaging path; all of that lives in the port **[code: `docs/porting.md`, `frontend/player.cpp:689`]**.
- Bergamota's own status: "Battles and later scenes still need checking"; Android was
  tried on one entry-level phone at 16–20 FPS where the game wants 30, with the renderer
  named as the bottleneck **[docs: `README.md:52-61`]**.
- Replacing a menu there means hand-writing an overlay plus native hooks per menu: the
  same reverse-engineering work as the plugin, starting from zero screens instead of fifteen.
- Recompilation does not buy performance we need: the Thor's Snapdragon 8 Gen 2 already
  runs this game in Azahar. Bergamota's 60 FPS is frame interpolation, not game logic **[docs]**.

Revisit C only if Solstice becomes public and demonstrates battles and saving on an Adreno device.

### Why not a decompilation

`UltraSunnyMoon` has two startup helper functions reconstructed, targets the base game
rather than v1.2, and keeps its symbol maps private **[docs]**. The plugin already
achieves its menus with about 88 fixed addresses, hooks on the input readers, and reads
of game memory **[code]**. Symbols for new hooks can come from the game's CRO module
export tables (thousands of named exports), not from a decompilation.

## Answers to the ten questions

1. **Easiest to build and maintain:** A, then B. Both reuse an emulator with 8,700 stars and daily commits and a plugin with a scripted test suite.
2. **Most complete UI control:** B. The plugin owns logic and input; the emulator draws the UI at display resolution.
3. **Fastest to playable Android:** A. It is running on the Thor now **[tested]**.
4. **Can the plugin be adapted to Android:** yes, and it needs no adaptation to load. The 3GX loader is platform-independent core code and is exposed in the Android settings **[code: `src/core/hle/service/plgldr/`, `SettingsFragmentPresenter.kt:603-621`]**. What is Windows-only is the launcher (`player/`, .NET) and the test tooling (`tools/instance.py`), which this repo replaces.
5. **Hardest interfaces to replace:** the ones built on touch play rather than buttons: Pokémon Refresh, Poké Pelago isle play, Festival Plaza, QR Scanner (Azahar hangs without a camera **[docs]**), Quick Link, and double/SOS battle targeting. After those, the deep sub-pages: PC box summary/markings/release, Pokédex habitat/search, Bag "Use" for non-medicine items.
6. **Keep bottom-screen logic invisibly:** yes. This is exactly how the plugin works: the game's own bottom screen keeps running, the plugin injects synthetic touches and button presses through hooks on the HID readers, and reads state from memory **[code: `Sources/Cursor.cpp`, `Sources/Buttons.cpp`]**. Azahar's Single Screen layout disables the bottom screen's drawing entirely **[code: `framebuffer_layout.cpp:122-130`]**.
7. **Source required:** Azahar (GPL), the plugin (GPL-3.0), CTRPluginFramework and libctru (zlib-style). No game source. No decompilation.
8. **Best performance outlook:** A/B. Azahar's Vulkan backend is the Android default and resolution scaling goes to 18×; 5× (2000×1200) covers 1080p **[code]**. On the Thor at 5× the overworld held 29.9 FPS, the game's native rate **[tested]**. C has no Adreno data at all.
9. **Widescreen without distortion:** three coordinated parts, all of which the plugin already attempts **[docs: `docs/WIDESCREEN.md`]**: (a) hook the game's perspective builder so 3D is rendered with a 16:9 field of view into the 400×240 buffer; (b) have the emulator stretch that buffer to 16:9, which undoes the squeeze; (c) patch the game's 2D layout bounds and counter-squeeze plugin UI so 2D is not stretched. Known gaps: cutscene cameras are untouched, culling can pop at the edges, and the stretch setting is desktop-only (`screen_top_stretch` is not wired on Android; Android has an `aspect_ratio` setting for Single Screen instead **[code]**). Making this one fixed per-game mode is fork work.
10. **Input and testing:** see "Input" and "Build and test" below.

## Existing UI inventory and gaps

Status is the plugin's own, from its changelog and docs; "verified" means its authors
ran a scripted scenario on Windows Azahar 2126.2. We have re-verified only the items
listed in PROTOTYPE.md.

| Screen | State | Gaps |
|---|---|---|
| Battle (Fight/Bag/Pokémon/Run, moves, switch, catch) | verified, singles | double/SOS targeting, in-battle Ether, trainer battles never played, Mega/Z controls unverified |
| Move learning, TM teaching | verified | |
| X menu | verified | QR greyed out |
| Party + summary | verified | Ether, stones, Rare Candy host-tested only |
| Bag | verified | "Use" native only for Medicine/Berries |
| Pokédex | verified | habitat, appearance, search, evaluation |
| PC boxes | verified | move/swap only; summary, held item, markings, release |
| Nickname keyboard | verified | other keyboards never reached |
| Map (ZR) | verified near Route 2 only | rest of Alola unchecked |
| Rotom prompts | verified | |
| Options, Trainer Passport, Battle Video | verified, shallow | |
| Ride Pager | unreleased, unverified | English labels hard-coded |
| Poké Pelago, Festival Plaza | bar only, unverified | all touch play |
| Save dialog, Quick Link, Refresh, QR | none | need the bottom-screen fallback; the save prompt is invisible on the top screen **[tested]** |

The fallback for everything without a native screen is L+R, which shows the bottom
screen on the top screen with a stick-driven cursor. It works, but it is the thing the
finished project must make unnecessary.

**The real limit on "beautiful":** the plugin draws inside the emulated 3DS. Its best
path rasterises menus at 2.5× (about 1000×600) and is marked unverified by its authors;
pixel sprites stay 1× art; the plugin has about 5 MiB of memory. Sharp 1080p UI cannot
come from the plugin alone. That is the reason for route B.

## Target design (route B)

```
┌──────────────────────── Android app (Azahar fork) ────────────────────────┐
│  Launcher activity: checks dump + update, starts the game directly         │
│  ┌─────────────── emulation ───────────────┐   ┌────── HD overlay ───────┐ │
│  │ Ultra Sun (unmodified, user's dump)     │   │ native-resolution UI     │ │
│  │   └ 3GX plugin: hooks, scene detection, │──▶│ drawn above the surface  │ │
│  │     menu models, hidden touch injection │   │ from plugin state        │ │
│  └─────────────────────────────────────────┘   └──────────────────────────┘ │
│  Fixed: Single Screen, 16:9, Vulkan, 5× scale, second display off           │
└─────────────────────────────────────────────────────────────────────────────┘
```

- The plugin stays the single owner of game logic: what menu is open, what the options
  are, which hidden button to press. It already has host-testable "menu models".
- The overlay is a renderer only. The plugin publishes its menu model each frame into a
  small shared block of emulated memory; the fork reads it and draws at display
  resolution. Azahar Android already layers Kotlin views above the game surface (touch
  controls, performance overlay), so the first overlay can be a view, with no renderer
  changes **[code: `EmulationFragment.kt:728-755`]**.
- Until a screen has an overlay renderer, the plugin's in-framebuffer drawing remains
  as the fallback, so coverage never regresses.

### How the game's own 2D is replaced (as built, 2026-11-21)

Besides the plugin's own menus, much of what is on screen is the game's 2D layout
(message windows, plates, banners, choice lists, the shop). These are replaced without
touching game logic, in three steps, all in the hook on `nw::lyt::Pane::CalculateMtx`
(`plugin/Sources/Widescreen.cpp`):

1. **Read**: a text box pane keeps its UTF-16 string at +0xA4. Known panes are matched by
   name and parent chain (for example `TextMsg_00` under `Pos_TalkWindow` is the dialogue,
   `label_0N` under `win_00` a choice list, `TextCounter_01` the sell amount) and copied
   every frame, with the plugin frame they were seen on and whether they are visible.
2. **Hide**: while the host draws, the same panes (or their parents) get alpha 0 in the
   same pass. The game keeps running them: input, cursors, timing and choices are the
   game's, so nothing has to be re-implemented and nothing can get out of step.
3. **Draw**: a small screen module turns what was read into a display list for the host
   (`Screens/Dialogue.cpp`, `PlaceBanner.cpp`, `FieldChoice.cpp`, `ShopScreen.cpp`,
   `BattleScreen.cpp`). Cursors are found from the game's own arrow position.

Finding pane names: the `panes` command lists every pane laid out in a frame, and
`panes text` only the text boxes with the start of their string.

### Motion and the display list (host side)

Screens record into a display list (`UI/Record.hpp`); the Android app
(`StarsOverlayView.kt`) replays it at display resolution and adds the motion:

- **Tags** name the next element across lists. When a new list puts the same id
  elsewhere, the host moves it there (ease-out) instead of jumping: cursors and selection
  frames glide, HP bars drain (with a pale trail), numbers count. Triangles (the pointer)
  move by their first corner. An element missing from one list is kept for 300 ms, so a
  momentary gap does not restart it.
- **An id must be unique within one list.** Two elements with one id get one target, and
  one of them vanishes while it moves (the Pokédex frame on 594 clashed with the
  pointer's second triangle). The selection ids in use are listed in `UI/Theme.cpp`;
  every screen test checks for duplicates (`tests/hires_screen_smoke.hpp`).
- **Groups** come in one after another when a layer opens (28 ms apart, 170 ms each); a
  group that first appears in a layer already open enters on its own.
- **Pages** cross-fade when a layer's page id changes.
- **Shadows** and **gradients** (`OpShadow`, `OpGradient`) are drawn by the host as single
  smooth shapes rather than per-pixel rows.

## Dependencies and required files

Supplied locally by the user, never committed (`game-files/`, ignored):

- Pokémon Ultra Sun (USA), decrypted `.3ds`, title `00040000001B5000`.
- Update v1.2, decrypted `.cia`, title version `0x0820`. Azahar refuses encrypted dumps **[code]**.

Tools and sources:

| Need | For | Notes |
|---|---|---|
| Azahar 2126.2 (macOS, Android) | running the game | releases exist for both; the plugin was developed against 2126.2 |
| `usum-onescreen.3gx` v0.1.1 | menus | prebuilt release; newer unreleased work needs a source build |
| devkitARM, libctru, libctrpf, 3gxtool | building the plugin | `tools/build-plugin.sh`: the `devkitpro/devkitarm` container in a Lima VM |
| Android SDK, NDK 27.3, CMake 3.25+, Java 17 | building the Azahar fork | NDK 27.2 is installed on this Mac; 27.3 is what Azahar pins |
| Python 3 | test driver (`tools/`) | standard library only |
| adb | deploying to and driving the Thor | |

## Input

Azahar's default Android gamepad table maps the Thor's pad positionally (A/B and X/Y
swapped for Xbox-style layouts, L1/R1 → L/R, L2/R2 → ZL/ZR, left stick → circle pad,
right stick → C-stick) **[code: `GamepadHelper.kt:65-112`]**. Plugin defaults fit that:

| Thor control | Action |
|---|---|
| Left stick / D-pad | move / menu cursor |
| A, B, X, Y | confirm, back, X menu, context |
| R2 (ZR) | map |
| L1+R1 | bottom-screen fallback (to be retired) |
| Right stick + L2 | fallback touch cursor and tap |
| R / L in battle | Mega or Z-Power / move description |

Rule for full accessibility: every touch target the game has must appear in the
plugin's tap-point table (`layouts/usum-v1.2.json`) and be reachable from a native
screen. The audit of that table against the game's screens is the coverage metric.

## Proposed source tree

```
usum-mod/
  docs/            ARCHITECTURE.md, PROTOTYPE.md, per-screen design notes
  tools/           psd.py (driver), boot.sh, scenario runner, thor.sh (adb deploy/drive)
  scenarios/       scripted end-to-end tests (text, one step per line)
  plugin/          git submodule: fork of usum-onescreen (GPL-3.0)
  emulator/        git submodule: fork of azahar (GPL), branch with the overlay + launcher
  overlay/         shared-memory schema between plugin and overlay, UI assets we author
  game-files/      user's dump and update            (ignored)
  .local/          emulator builds, instances, saves, screenshots (ignored)
```

Licensing: both forks stay GPL and public as forks when distributed; this repo's own
code is GPL-3.0-compatible. No game binaries, extracted assets or keys are committed or
shipped; the plugin reads fonts and icons from the user's copy at run time.

## Build and test

- **Three test levels.** (1) Host tests of menu models and drawing, no emulator (the
  plugin has about 40). (2) Scripted scenarios against a desktop instance through the
  plugin's file command channel: inject buttons, wait for a scene, assert on log lines,
  save screenshots. (3) The same scenarios on the Thor over adb, plus `screencap` for
  what the display really shows and `dumpsys gfxinfo`/frame stats for performance.
- **Start points instead of long walks.** A scenario restores a named save copy
  (bedroom, first route with a starter, a Pokémon Center PC) into an isolated instance,
  so each test starts in seconds and never touches a real save.
- **Coverage gate.** A screen counts as done when its scenario passes on desktop and on
  the Thor with the bottom-screen fallback disabled.
- Desktop development is on macOS here (the brief says Windows; the plugin and emulator
  behave the same and all hooks verified on the Mac build **[tested]**).

## Roadmap

Each milestone ends in something that can be checked.

| # | Milestone | Done when |
|---|---|---|
| M0 | Stock prototype | **Done 2026-11-20.** The vertical slice in PROTOTYPE.md passes on Mac and Thor |
| M1 | Reproducible setup | One command provisions a desktop instance and one deploys to the Thor from the user's dump; scenarios run unattended on both |
| M2 | Plugin from source | **Build done 2026-11-20** (Lima VM). Fork builds in the devkitARM container; unreleased widescreen/hi-res features evaluated on Mac and Thor with screenshots |
| M3 | Widescreen | 16:9 overworld and battle with correct 3D field of view and unstretched 2D on the Thor; list of scenes that still break |
| M4 | Azahar fork builds (**first APK running 2026-11-20**; wizard and launcher remain) | Custom APK installs alongside stock Azahar, boots the game straight from a launcher icon, second screen dark, layout fixed |
| M5 | HD overlay, battle (**done 2026-11-20 as a general display-list overlay; see PROTOTYPE.md**) | Battle command and move list drawn at 1080p by the overlay from plugin state; scenario passes with in-framebuffer drawing off |
| M6 | HD overlay, core menus | X menu, Party, Bag, Pokédex, PC boxes, Save on the overlay |
| M7 | Close the fallback | Native paths for double/SOS targeting, remaining Bag/PC/Pokédex sub-pages, all keyboards |
| M8 | Touch minigames | Button-driven designs for Refresh, Pelago, Festival Plaza; QR replaced or stubbed |
| M9 | Polish and release | 60 FPS study (see risks), launcher, settings, save import/export, full playthrough checklist |

## Risks and fallbacks

| Risk | Evidence | Fallback |
|---|---|---|
| Plugin is exact-build only (USA v1.2), ~88 fixed addresses, pixel probes tied to English colours | **[code]** | Accept as scope: one game, one version, English. Move probes to memory reads as screens are reworked |
| HD path inside the plugin is unverified and capped at 2.5× | **[docs]** | Route B overlay; this is the planned path, not a fallback |
| Widescreen is experimental; Android lacks the desktop stretch setting | **[docs]**, **[code]** | Ship 5:3 with designed side panels first (the plugin has party side panels); do true 16:9 in the fork |
| More than ~11–15 GX commands per frame from the plugin crashes the game | **[docs: `PERF.md`]** | Overlay moves drawing out of the emulated GPU entirely |
| 60 FPS: the game runs its logic at 30 | known behaviour | Treat as a study, not a promise: Azahar has no interpolation; a 60 FPS patch changes timing. Stable 30 at high resolution is the baseline |
| Thor's second screen shows the 3DS bottom screen | **[tested]**: it did by default; with `secondary_display_layout = 0` it shows the Thor's own launcher instead | Make that the fixed default in the fork (M4) |
| Azahar upstream changes the plugin loader (v3 plugins landed today) | **[code]** | Pin the fork to a release tag; rebase deliberately |
| Touch-only minigames resist button redesign | **[docs]** | Keep a clean, full-screen fallback view for those few screens only |
| Upstream plugin diverges or stalls | single author | Our fork is GPL and self-sufficient; contribute fixes upstream |
