# Stars Deluxe: public-beta release checklist

Written 2026-11-27 from the repo state (`prototype/azahar-onescreen`, `tools/package.sh`, the APK in
`.local/`, the Mac build in `.local/azahar-mac-build/`) and from how comparable projects ship
(sources at the end). Proposed first tag: **`v0.1.0-beta.1`**, a GitHub *pre-release*.

How comparable projects ship: GBA hacks (Radical Red, Unbound) ship only a UPS/BPS patch for one
exact ROM; Luminescent Platinum ships a mod zip (exefs IPS + romfs) for one exact version (BDSP
1.3.0) with per-platform install pages, a FAQ, a changelog and Discord. Stars Deluxe patches and
ships nothing of the game, like Luminescent, but adds a modified GPL emulator binary, which brings
source and signing duties of its own.

Found while writing this (all checked on 2026-11-27):

- The APK (`.local/stars-deluxe-20261126.apk`) is signed with the **Android Debug** key, has
  versionName `219d743-vanilla`, and still declares `CAMERA`, `RECORD_AUDIO` and `INTERNET`.
- The repo has **no LICENSE**; `package.sh` ships Azahar's GPLv2 and Nunito's OFL but not
  `plugin/LICENSE` (GPL-3.0) or `plugin/THIRD-PARTY.md`. The app "source" is tag + diff.
- The Mac `azahar.app` has **no `Frameworks/`** (Qt and MoltenVK by `@rpath`: runs only on this
  Mac), keeps id `azahar` and shares `~/Library/Application Support/Azahar` with stock Azahar.
- The bundled title logo is a yellow-and-blue "Pokémon" wordmark styled like the official one.
- The GitHub repo is **private**. Azahar master moved to GPLv3+ (2026-10-03); our 2126.2 is GPLv2+.

## 1. Must-do before release (blocking)

**Build and signing**
- [ ] Create a release keystore: the owner runs `tools/make-release-key.sh` in their own Terminal
      (key in ~/StarsDeluxe-keys, password in the Keychain; release.sh reads both). Or by hand: (`keytool -genkeypair -keystore stars-deluxe-release.jks -alias
      starsdeluxe -keyalg RSA -keysize 4096 -validity 10000`). Keep it outside the repo, back it
      up in two places and store the password in a password manager. A lost key means no update
      can ever install over the old app.
- [ ] Build `assembleVanillaRelease` with `ANDROID_KEYSTORE_FILE`, `ANDROID_KEYSTORE_PASS` and
      `ANDROID_KEY_ALIAS` set (Azahar's `build.gradle.kts` falls back to the debug key silently
      when they are missing). Check with `apksigner verify --print-certs` that the signer is not
      `Android Debug`. Add the same check to `tools/package.sh` so it refuses debug-signed APKs.
- [x] Set our own version in the patch: `versionName = "0.1.0-beta.1"` and an explicit,
      always-increasing `versionCode` (e.g. 1, 2, 3 per build, or keep `autoVersion` but
      never build on a machine with a wrong clock). Show the version on the title card / pause menu.
- [ ] Rebuild the APK from the **committed** patch so it has the soft-reset crash fix
      (`PLG_LDR::OnMemoryChanged`), the glyph-cache bound and the navy dialogs. Make
      `package.sh` record the patch's SHA-256 at build time and refuse an APK built from another one.
      (29 Nov: both patches, `stars-deluxe.patch` and the new `dynarmic.patch`, apply cleanly to
      tag 2126.2 and its pinned dynarmic e77b1ba, and the patched trees match the sources the
      current APK was built from; SOURCE.txt records both hashes.)
- [x] Bump `usum-onescreen.plgInfo` (Title "Stars Deluxe", version 0.1.0, author line keeping
      tylergraydev's credit) and the `PluginMenu` version string.

**Licences and source (GPL)**
- [x] Add `LICENSE` (GPL-3.0) at the repo root and a licence line in `README.md`
      (`plugin/docs/LICENSING.md` already recommends GPL-3.0 for the plugin).
- [ ] Ship complete corresponding source for the APK, not just the diff: either publish the
      patched Azahar as a public fork repo at tag `v0.1.0-beta.1`, or attach
      `stars-deluxe-app-source-0.1.0-beta.1.tar.xz` (= `azahar-unified-source-2126.2.tar.xz`
      with the patch applied, submodules included). The GPL FAQ says diffs alone don't do the job.
- [ ] Ship the plugin source at the same commit (already `source/plugin-source.tar.gz`), and
      make the GitHub repo public at release time, or keep the source tarballs on the release
      page for as long as the binaries are offered.
- [x] Put in `licenses/` (28 Nov: done, plus FFmpeg LGPL-2.1 and the APK's Apache/BSD libraries; both packagers copy it, `licenses/README.md` maps the files): Azahar `license.txt` (GPLv2), `plugin/LICENSE` (GPL-3.0),
      `plugin/THIRD-PARTY.md` (CTRPF's free-or-source licence, libctru zlib, Gen6 GPL-3.0),
      `Nunito-OFL.txt`; for the Mac app also Qt (LGPLv3) and MoltenVK (Apache-2.0).
- [x] Rewrite `plugin/THIRD-PARTY.md`'s Azahar row (done; 28 Nov also the bundled libraries' rows, the stale launcher row removed): it still describes the upstream Windows
      launcher that downloads stock Azahar; we ship a modified build.
- [x] (28 Nov: every new code and XML file has the header; `emulator/README.md` has a "Modified files" section) New files in the patch keep their `GPLv2 or any later version` headers; add a line to
      `emulator/README.md` saying which files were modified and when (GPLv2 §2a).

**No game data, anywhere**
- [ ] Run `package.sh` (name and NCSD/NCCH checks) and look through the zip and the APK by hand.
- [ ] Before making the repo public: scan the history (`git log --all --stat`, a large-blob
      scan) for dumps, saves, `.bin` memory dumps, screenshots of game content, and
      `plugin/analysis/private/` leaking in. `.local/` holds `.bin` slot dumps; keep it untracked.
      (29 Nov scan: 628 commits, 2,111 blobs: no game-file names, no 3DS formats by content
      (NCSD/NCCH/CRO/SARC/darc/CLIM/FLIM/CFNT/CGFX/BCH/GARC), no keys, keystores or passwords;
      largest blobs are the libctrpf build package and the emulator patch with the app's font,
      logo and theme. Re-run before the Dec 1 commit.)
- [ ] Review `plugin/tests/previews/*.png` and any docs images: plugin-drawn UI is fine,
      captures of the game's sprites/art are not.
- [ ] Nothing in the release, docs, issues or Discord links to ROM, key or firmware sites.
      Only link to guides for dumping your own cartridge or eShop copy.

**Name, logo and disclaimers** (see section 4)
- [ ] Decide the public name and record it in `README.md`. Recommended: "**Stars Deluxe**, an
      unofficial HD interface for Pokémon Ultra Sun". "Pokémon" stays in the description
      but not in the product name, the app name (already "Stars Deluxe") or the release title.
- [ ] Replace the bundled logo with a version that has no Pokémon-style wordmark
      (e.g. "STARS DELUXE" plus the star emblem). Keep the current one out of the APK and the
      Mac bundle.
- [x] (28 Nov: README "Disclaimer", release.sh appends it to the notes, Android welcome page and About, Mac About dialog) Disclaimer in `README.md`, the release notes and the app's first-run/about text (wording
      in section 4).

**Mac build** (blocking only if the Mac app is in this beta; otherwise mark it "source only")
- [x] Make the bundle self-contained (`macdeployqt azahar.app` or Azahar's own bundling step,
      MoltenVK into `Frameworks/`), then re-sign ad hoc (`codesign --force --deep -s -`).
- [x] Rename it `Stars Deluxe.app` with its own bundle id and data folder (27-28 Nov: `~/Library/Application Support/Stars Deluxe`, no Azahar migration prompt) (patch `EMU_APPLE_DATA_DIR`),
      and copy `stars-deluxe-logo.png` into `Resources/` during the build, not by hand.
- [ ] Test it on a second Mac (or a fresh user account) after downloading it from the release page.

**Privacy**
- [x] Remove `CAMERA` and `RECORD_AUDIO` from the manifest (QR Scanner and mic aren't
      supported anyway). Keep `INTERNET` only if needed and say why in the README.
- [x] (28 Nov: Android's update check, which looked for stock Azahar on GitHub, removed; no sockets on the Thor from cold start through a suite run; Mac: one unconnected local UDP port, no connections, update checker compiled out; README "Privacy") Confirm the app connects to nothing during play (Azahar removed Citra's telemetry in
      2106; check with PCAPdroid or the router log for a 30-minute session) and state "no
      telemetry, no analytics, no update checks" in the README.

**Release gate**
- [x] (28 Nov: passed after two fixes, OVERNIGHT) Clean-install test on the Thor with only the written guide: uninstall, delete the
      `StarsDeluxe` folder, install from the release zip, reach the title, start a new game
      and load an existing save.
- [ ] Update-in-place test: install beta.1, save, install a rebuilt beta.1 over it, and the save
      and settings are still there. (Any tester with the debug-signed build must uninstall first.)
- [ ] Known-issues list, install guide and bug template (sections 6 and 7) are on the release page.

## 2. Should-do

- [ ] A hand playthrough (not scripted) of the first three trials on the Thor; ROADMAP says
      "Nobody has hand-played it". Trainer and double battles with the new HUD, cutscenes, 2 h sessions.
- [x] `CHANGELOG.md` at the root (Keep a Changelog style), one section per tag; the plugin's
      upstream `plugin/CHANGELOG.md` stays as history.
- [x] (28 Nov: `release.sh` names the files and refuses a non-SemVer version) Versioning: SemVer with pre-release tags (`0.1.0-beta.1`, `-beta.2`), file names
      `StarsDeluxe-0.1.0-beta.1.apk`, `StarsDeluxe-0.1.0-beta.1-macos-arm64.zip`, `usum-onescreen-0.1.0-beta.1.3gx`.
- [x] (28 Nov, dry run passed; the real run waits for the release key) A local release script (`tools/release.sh`): build both, package, verify signer, write
      `SHA256SUMS`, then `gh release create v0.1.0-beta.1 --prerelease --draft` with the
      assets. Publish the draft by hand after checking it. (No Actions minutes needed.)
- [x] (28 Nov: `package.sh` writes it, versions read at packaging time where they can be) Record the toolchain in `source/SOURCE.txt`: JDK, NDK 27.3.13750724, CMake, devkitARM /
      libctru / libctrpf versions, Qt 6.10.3, Xcode, macOS version.
- [x] GitHub issue forms (`.github/ISSUE_TEMPLATE/bug_report.yml`, `config.yml` with blank
      issues off) using the template in section 7; labels `beta`, `android`, `macos`, `crash`, `ui`.
- [x] (28 Nov: README and PLAYING.md "Reporting bugs"; 29 Nov: the Android and Mac About text too, after the disclaimer) Tell testers not to report Stars Deluxe bugs to Azahar or the upstream plugin; say this
      in the README and in the app's about text.
- [ ] Community rules if there is a Discord: no ROMs, keys or "where do I get it" talk; one
      `#bug-reports` forum that is copied into GitHub Issues. One tracker is the source of truth.
- [x] Rewrite `docs/PLAYING.md` for players (no "built from `plugin/`"); keep dev notes out of
      the player zip. Decide whether `OVERNIGHT.md`, `MORNING.md`, `SOS-HUNT.md` and
      `LOGO-BRIEF.md` go public (they are internal logs; `LOGO-BRIEF.md` names reference logos).
- [x] 60 fps: decided **on by default** (27 Nov, OVERNIGHT §97: `fps60 = field` with the app's
      CPU clock at 200%, 59.5-60 fps on the Thor; NPC animation speed fixed by the JIT flush).
      `fps60 = off` is documented in PLAYING.md and the changelog for devices that struggle.
- [x] An in-app "plugin not found / wrong game version" message (wrong version or game: the plugin says so for a minute, 27 Nov) instead of a silent stock boot
      (the plugin already logs "hook check failed").

## 3. Nice-to-have

- [x] The APK carries the `.3gx` and installs it to `sdmc/luma/plugins/00040000001B5000/` on first run (`StarsPlugin.kt`, 27 Nov: missing → installed, same → kept, someone else's → left alone; `package.sh` checks the APK carries this exact build).
- [ ] A dump check like a patcher's checksum (title `00040000001B5000`, update `0x0820`) in setup.
      (29 Nov: covered at game start instead: the plugin checks the title and its v1.2 code and
      says "It needs the Pokemon Ultra Sun v1.2 update" / "It works with Pokemon Ultra Sun only";
      a checksum in setup would add little and would have to read the user's dump.)
- [x] (28 Nov, Android; the Mac paths are in PLAYING.md) "Export logs" in the pause menu: zips both logs and the ini to `StarsDeluxe/reports/`.
- [ ] Signed checksums (minisign/GPG); the APK certificate's SHA-256 published in the README.
- [ ] Stable asset names Obtainium can follow; a Windows build (overlay is plain Qt); an install video.

## 4. Legal and licensing notes (practical, not legal advice)

- **Game content**: Nintendo and The Pokémon Company enforce actively (Pokémon Uranium,
  Pokémon Essentials, 500+ Game Jolt fan games, Relic Castle in 2024, 400+ GitHub Switch emulator repos
  over keys). Projects that last ship no game data, sell nothing and never point at ROMs. Keep
  it free: no donations tied to the release, no paid early access (CTRPF's licence also
  requires free-or-with-source).
- **Trademark**: "Pokémon" in a product name and a logo that imitates the official wordmark
  are the most visible targets. Describing compatibility ("for Pokémon Ultra Sun") is a
  much weaker one. Apply the same rule to Azahar's name: we are a renamed fork,
  "based on Azahar", not "Azahar".
- **Disclaimer text** (README, release notes, app about screen): "Stars Deluxe is an unofficial,
  non-commercial fan project. It is not affiliated with or endorsed by Nintendo, The Pokémon
  Company, Creatures Inc., GAME FREAK inc. or the Azahar project. Pokémon and Pokémon Ultra Sun
  are trademarks of their owners. No game code, data or assets are included; you must use your
  own legally obtained copy."
- **GPL for the APK**: the source must match the binary, be complete (not just a diff), and
  stay available as long as the binary is offered. With GPLv2 + a download, putting the source on
  the same release page meets it. Include the licence text and keep upstream copyright notices.
  If we rebase on Azahar 2127.x, the app becomes GPLv3+ and `licenses/` must change.
- **Plugin**: GPL-3.0 (from Gen6CTRPF files) and CTRPF's own licence; a free download with
  source satisfies both. Keep tylergraydev's authorship and the upstream commit in `plugin/UPSTREAM`.
- **Fonts and art**: Nunito is OFL (licence file shipped, not sold alone). The game's own font
  is read from the user's dump at run time, which is fine; never cache the rendered glyph
  sheets to files that could end up in a bug report zip or repo.
- **If a takedown arrives**: GitHub forwards the notice and usually gives about one business day
  to change the named content. Have the logo-free build ready and don't argue in public.
  A counter-notice only makes sense if the notice is plainly wrong.

## 5. Release package contents

Ships (`StarsDeluxe-0.1.0-beta.1.zip` plus the same files as separate release assets):

- [ ] `StarsDeluxe-0.1.0-beta.1.apk` (release-signed, arm64-v8a)
- [ ] `usum-onescreen-0.1.0-beta.1.3gx`
- [ ] `StarsDeluxe-0.1.0-beta.1-macos-arm64.zip` (only if section 1's Mac items are done)
- [ ] `README.md` (what it is, disclaimer, requirements), `INSTALL.md`, `KNOWN-ISSUES.md`, `CHANGELOG.md`
- [ ] `licenses/` (section 1) and `source/` (app source tarball or fork URL + tag, plugin
      source, `SOURCE.txt` with build steps and toolchain)
- [ ] `SHA256SUMS`

Never ships, and never goes in the repo, an issue or a Discord attachment:

- Game images (`.3ds`, `.cia`, `.cci`, `.cxi`), RomFS/ExeFS, extracted assets (`.bcfnt`, `.bflyt`,
  `.garc`, `.bch`...), `aes_keys.txt`, `seeddb.bin`, firmware, NAND; saves, `.bin` memory dumps, `.local/`.
- The release keystore, its passwords, `keystore.properties`, adb keys; debug-signed APKs.
- Screenshots that are mostly game art (fine in bug reports, not as release assets).

## 6. Install guide outline

**Android (AYN Thor / Thor Pro; other Android 10+ arm64 devices untested)**
1. Requirements: your own decrypted dump of Pokémon Ultra Sun (USA, `00040000001B5000`) and the
   v1.2 update (`.cia`); encrypted dumps are refused. Link to a guide for dumping your own copy.
2. Download the APK from the GitHub release only; check `SHA256SUMS`.
3. Allow "Install unknown apps" for the file manager or browser, install, and turn it off again.
4. First run: pick a folder (default `StarsDeluxe`), grant file access. The controller
   is mapped once automatically.
5. Copy `usum-onescreen-*.3gx` to `StarsDeluxe/sdmc/luma/plugins/00040000001B5000/usum-onescreen.3gx`.
6. Install the v1.2 update into the app, add the game folder, start the game.
7. "Is it working?": the Stars Deluxe night-sky title appears; X opens the side dock.
8. Saves: where they are; back them up before every update.
9. Updating: install the new APK over the old one (same key), replace the `.3gx`, don't uninstall.
10. Troubleshooting: stock 3DS title (plugin missing / wrong version: check
    `sdmc/usum-onescreen.log`), black screen, controller not mapped, the
    "package conflicts" error (the debug-signed build is still installed).

**macOS (Apple Silicon only)**
1. Requirements as above; minimum macOS to be confirmed with the bundled Qt 6.10.
2. Unzip, move `Stars Deluxe.app` to Applications.
3. First open: macOS blocks it. System Settings > Privacy & Security > Open Anyway > Open
   (macOS 15+ removed the Control-click route). If it says the app "is damaged",
   run `xattr -dr com.apple.quarantine "/Applications/Stars Deluxe.app"`.
4. Plugin path inside the app's data folder (`~/Library/Application Support/<data dir>/sdmc/luma/plugins/00040000001B5000/`).
5. Install the update, add the game, start. Same "is it working?" check and troubleshooting.

## 7. Tester instructions and bug report template

For testers:

- [ ] Back up your save before installing each build. Play on a copy if you care about it.
- [ ] Report on GitHub Issues (one bug per issue). Search the known issues first.
- [ ] Never attach a game file, key or save that contains anything other than your own playthrough;
      never ask for or post ROM links (removed on sight).
- [ ] Logs to attach:
      Android: `StarsDeluxe/log/azahar_log.txt`, `StarsDeluxe/sdmc/usum-onescreen.log`,
      `StarsDeluxe/sdmc/usum-onescreen.ini`; for crashes, `adb logcat -d > logcat.txt` if possible.
      macOS: `~/Library/Application Support/<data dir>/log/azahar_log.txt` and the same two sdmc files.
      Logs are overwritten on the next start: copy them before reopening the app.
- [ ] A photo or screenshot of the screen; a short video for motion or input bugs.
- [ ] What to focus on in beta.1: whole story progress, trainer and double battles,
      menus listed in KNOWN-ISSUES as still using the game's window, long sessions (heat, fps).

Bug report template (`.github/ISSUE_TEMPLATE/bug_report.yml` fields):

```
Stars Deluxe version (pause menu / title card):     e.g. 0.1.0-beta.1
Plugin version (usum-onescreen.log first line):
Platform and device:                                 AYN Thor Pro, Android 13 / Mac M2, macOS 15.5
Game: Pokémon Ultra Sun USA with v1.2 update?        yes / no
Settings changed from default (resolution, ini lines):
Where in the game (place, story point, menu):
What happened:
What you expected:
Steps to reproduce (buttons pressed, in order):
How often:                                           always / sometimes / once
Crash, freeze, visual, input, performance, or save problem?
Logs attached (azahar_log.txt, usum-onescreen.log, logcat):
Screenshot or video:
[ ] I did not attach game files, keys or links to them
```

## 8. Sources

- Luminescent Platinum: https://luminescent.team/docs/faq , https://luminescent.team/docs/installation/android , https://www.nexusmods.com/pokemonbdsp/mods/1
- Radical Red (patch-only): https://www.gamebrew.org/wiki/Pokemon_Radical_Red_GBA , https://www.pokecommunity.com/threads/pok%C3%A9mon-radical-red-v4-1.437688/
- Patch formats: https://sneslab.net/wiki/Patch_Formats , https://datacrystal.tcrf.net/wiki/Patch
- 3GX plugins: https://itspizzatime1501.github.io/guides/plugins , https://github.com/PabloMK7/Luma3DS_3GX ; CTRPF licence: https://gitlab.com/thepixellizeross/ctrpluginframework/-/blob/develop/LICENSE.txt
- Azahar: https://github.com/azahar-emu/azahar , https://github.com/azahar-emu/azahar/releases/tag/2126.2 (unified source tarball), https://raw.githubusercontent.com/azahar-emu/azahar/2126.2/license.txt , telemetry removal: https://newreleases.io/project/github/azahar-emu/azahar/release/2106
- GPL FAQ: https://www.gnu.org/licenses/gpl-faq.html
- Android signing: https://developer.android.com/studio/publish/app-signing
- macOS: https://support.apple.com/en-us/102445 , https://developer.apple.com/news/?id=saqachfa
- GitHub DMCA: https://docs.github.com/en/site-policy/content-removal-policies/dmca-takedown-policy
- Enforcement: https://en.wikipedia.org/wiki/Nintendo_and_fan_games , https://80.lv/articles/website-hosting-pok-mon-fan-games-has-been-taken-down , https://www.tomshardware.com/video-games/nintendo/nintendo-takes-down-over-400-github-repositories-for-switch-emulators-in-one-go-relentless-dmca-strikes-tied-to-piracy-concerns-over-illegal-cryptographic-keys
- Forks and trademarks: https://NLnet.nl/NGI0/bestpractices/Forking_and_Trademarks.pdf
- Project files: `tools/package.sh`, `plugin/docs/LICENSING.md`, `plugin/docs/RELEASING.md`, `plugin/THIRD-PARTY.md`, `emulator/README.md`.
