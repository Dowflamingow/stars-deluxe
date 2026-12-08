# Pokémon Stars Deluxe

A single-screen, 16:9, HD modernization of Pokémon Ultra Sun for Android phones and handhelds
(built on the AYN Thor Pro; phones play with the on-screen buttons) and Apple-silicon Macs,
with a Windows community build. Unofficial fan project.

**Windows (community build).** The Windows version is made by HXW (Waysel07 on GitHub), a
member of our community who ported Stars Deluxe to Windows on their own and has kept improving
it since. It isn't a port we planned or built ourselves, and it has had less testing than
Android and Mac, so expect rough edges and tell us (and HXW) in #bug-reports with "Windows" in
the title. Thank you, HXW: without you there would be no Windows version.

- [docs/PLAYING.md](docs/PLAYING.md): install, controls, settings and known limits (for players).
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): feasibility assessment, chosen route, roadmap, risks.
- [docs/PROTOTYPE.md](docs/PROTOTYPE.md): what has actually been run and what it showed.
- `tools/`: scripts that start the game and drive it without touching the screen.

**No game files are in this repository.** You need your own decrypted dump of Pokémon
Ultra Sun (USA) and its v1.2 update in `game-files/`, which is ignored by git. Game
binaries, extracted assets and keys must never be committed.

Found a bug? Use this repository's Issues (the bug report form), not Azahar's or the
upstream plugin's trackers: they don't support this modified build.

## Thank you, beta testers

A huge thank-you to the beta testers in the Stars Deluxe Discord. You played the tester builds,
found the bugs, sent clips, screenshots and logs, and told us what felt off. Many of the fixes and
much of the polish in every release started with one of your reports. Stars Deluxe is better
because of you.

## Licence

The plugin and the tools are under the GNU GPL v3 (`LICENSE`; the plugin builds on USUM One
Screen by tylergraydev, see `plugin/THIRD-PARTY.md` for CTRPluginFramework, libctru and other
parts). The emulator changes in `emulator/stars-deluxe.patch` apply to Azahar, which is GPL v2
or later; files added by the patch carry that licence. Nunito is under the SIL Open Font
Licence.

## Privacy

No telemetry, no analytics, no update checks: the apps make no network connections on
their own (Azahar's update check is compiled out of the macOS app and switched off in the
Android app). The Android app still lists Azahar's `INTERNET` and network-state
permissions, which only the emulated 3DS network would use if the game itself tried to go
online (its online features aren't supported, and the multiplayer menu is hidden); during
play the app holds no network socket at all.

## Disclaimer

Stars Deluxe is an unofficial, non-commercial fan project. It is not affiliated with or endorsed by
Nintendo, The Pokémon Company, Creatures Inc., GAME FREAK inc. or the Azahar project. Pokémon and
Pokémon Ultra Sun are trademarks of their owners. No game code, data or assets are included; you
must use your own legally obtained copy.
