# Stars Deluxe: modern Alola palette (4 Dec 2026)

Files: `alola-palette.json` (tokens and speakers), `alola-palette-swatches.png` (swatch sheet), `alola-palette-gen.py` (regenerates both; run with `.local/buildtools/bin/python3`), `refs/` (the frames used).

## Logic
- **The structure stays.** Navy glass, thin white edge, white text, sun-gold selection. Changes are small: the surface moves a hair bluer (`#0E1C31`), coral softens to hibiscus `#F2575E`, and six tropical accents are added (plumeria, palm, sunset, sand, volcanic, ultra violet).
- **Speaker pills use one tonal family.** Every fill is a light "sorbet" tone set in OKLCH: lightness 0.72 to 0.94, chroma 0.015 to 0.14, with only the hue changing per character. The text is the same hue, very dark, rather than black. This is hex's idea (tinted pill, tinted text) made readable. hex's own pairs fail WCAG: Lillie `#73D1D6` on `#DFFCFF` is about 1.7:1, and Hau `#FF7900` on `#FFB100` about 1.4:1.
- **Contrast.** Every pill text is at least 7.05:1, stricter than the 4.5:1 required, because the tag is drawn at the Small size. Every fill is at least 6.6:1 against the `#0E1B2E` box. A dark pill with white text is not possible here: a fill needs relative luminance of 0.13 or more to reach 3:1 on the navy, and 0.18 or less for 4.5:1 with white text, which leaves almost no room. So every pill is light.
- **Island colours.** The four island names are Hawaiian colour words: Melemele is yellow, Akala pink, Ula'ula red, Poni purple ([to-hawaii.com dictionary](https://www.to-hawaii.com/language/hawaiian-dictionary/)). This is why Hala is honey gold, Olivia Akala pink, and Nanu a muted rosewood red. Hapu is the exception: she is clay (Ground type) because purple was already crowded.
- **Default and player.** `default` is a neutral cloud pill, so a coloured tag always means a named character. `player` keeps today's sun gold.

## Swatches (UI)
surface `#0E1C31` a E0 · surfaceDialogue a C8 · surfaceRaised `#1B2E4A` · edge white a 2E · edgeLagoon `#5ED6D2` a 55 · text `#FFFFFF` · textMuted `#A9B9CE` (8.6:1) · textMutedOnBright `#DCEAF0` · card `#F4F7FB` · sunGold `#FFC93C` · sunGoldDeep `#F2A93B` · lagoon `#34C6C0` · lagoonBright `#6FE0DA` · hibiscus `#F2575E` · plumeria `#F7A8C8` · palm `#4DB878` · sunset `#FF8A4C` · sand `#F1DDB0` · volcanic `#2B2628` · ultraViolet `#7A5CF0`. The battle command colours are unchanged.

## What drove which colour
Frames were taken from `.local/trailer/clips/` with `frames.swift`, reduced to six colours each by median-cut, and copied to `refs/`. Contact sheets: `refs/contact-1.png`, `refs/contact-2.png`.
- Lagoon, lagoonBright and the lagoon gradient come from `refs/29-sea-bg.png` (`#0CBEDF`, `#49E1DE`, `#1870D5`), `refs/17-league-crystals.png` (`#58C1D6`) and `refs/11-lana-sea.png`.
- melemeleSky and palm come from `refs/37-field-sky.png` (`#0733A0`, `#1BB06A`) and `refs/51-route.png` (`#5D9F49`, `#86AD59`).
- Volcanic, sand and sunset come from `refs/17-league-kukui.png` (`#2D2C30`, `#403937`, `#DFD2B0`) and `refs/18-olivia-arena.png` (`#F2BE86`, `#A47D62`).
- Ultra violet and the bottom of the sunset gradient come from `refs/50-title.png` (`#2F1C50`, `#211541`), `refs/16-ultra-warp.png` (`#253066`) and `refs/12-ultra-space.png`. Logo gold `#F9DC78` confirmed sunGold.
- Lillie's ice and teal and Hau's marigold follow hex's mockups (`~/.claude/stars-growth/ui-ideas/2026-12-01_6hex_109096_1.png`, `_121873_1.png`). The game's own "Rotom wants to talk" pill (teal edge on navy, clips 01 and 06) is where edgeLagoon comes from.
- Speaker hues come from each character's official design (see `why` in the JSON). Lana's blue and Kukui's look were also checked in clips 11 and 17.

## Brighter menus (Party, Bag, PC)
Three top-to-bottom gradients, alpha EC (nearly opaque, so the scene does not hurt legibility):
- **lagoonToDeepSea** `#106C80` > `#0D4A72` > `#0B2747`. The default.
- **melemeleSky** `#1C66A8` > `#174E92` > `#10284F`. For the Map, Pokédex and Options.
- **alolaSunset** `#A3425C` > `#7A3270` > `#2E1F5C`. For the Summary, Trainer Card and Ultra moments.

White text is at least 5.97:1 at every stop, and textMutedOnBright at least 4.86:1. Keep `#A9B9CE` for navy only, because it drops to 2.5:1 on the lagoon. Rows stay as cards or raised navy, and the selection stays sun gold. An optional white wave or palm-leaf line pattern at 6% or less adds texture without costing contrast.

## Caveats
- The tag shows the short name: the clips show "Kukui" and "Lana", not "Professor Kukui". "Professor Kukui" and "Captain Ilima" are in `speakerPill.alternatives` in case they appear. Other languages need their own keys.
- **Hobbes** is left out: in clip 29 it is a party Pokémon's nickname, not a speaker.
- These design details came from memory and are lower confidence: Hapu, Mina, Wicke, Molayne, Kahili, Grimsley, and the Ultra Recon Squad (Dulse, Zossie, Phyco, Soliera). Check them against official art before shipping.
- Some lilac and blue pills are close to each other (Wicke, Soliera, Burnet, Dulse, Anabel). These characters rarely share a scene.
- Contrast is measured on opaque colours. The pill should be drawn opaque.
- Web sources on art direction: [Siliconera, the inspiration behind Alola](https://www.siliconera.com/pokmon-sun-moon-devs-inspiration-behind-alolan-region-z-moves/), [TIME interview](https://time.com/4536438/pokemon-sun-moon-interview), [Nintendo UK interview](https://www.nintendo.co.uk/News/2016/October/Learn-all-about-Pokemon-Sun-and-Pokemon-Moon-in-our-in-depth-interview-1149779.html). They cover Hawaii, sun and life, and islands with their own biomes. No official palette was found.
