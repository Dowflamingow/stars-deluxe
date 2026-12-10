# Translating Stars Deluxe's menus

Stars Deluxe adds its own menus to the game: the X menu buttons, the extra rows and descriptions
on the Options screen, the Stars menu (Select) and short notices like "Saved · 1:14 PM". This is
how to translate them. The game's own text is not touched: it already comes in each language.

## The table

[`plugin/lang/en.json`](../plugin/lang/en.json) lists every text, in English, with a note:

```json
"xmenu.name.photo_album": {
  "text": "Photo\nAlbum",
  "note": "X menu button, two lines split by \\n. Game's own word. Max 10 per line"
}
```

- **text**: what is shown. `\n` splits two lines (X menu buttons, Options descriptions).
- **note**: where it shows and the most characters that fit. Please keep within it.
- `{name}`-style words in braces (`{value}`, `{time}`, `{name}`, `{result}`) are filled in by
  the plugin. Keep them as they are; move them where your language needs them.
- "Game's own word" means the game already has this word in your language (Bag, Pokédex,
  Text Speed…): use the game's word so the menus match.

## A translation

Copy `en.json` to the language's code and change only the `text` values:
`es.json`, `fr.json`, `de.json`, `it.json`, `pt-BR.json`. Anything left out, or left empty,
shows in English, so a partial file works. The notes can stay or go; only `text` is read.
Save it as UTF-8.

## Trying it

Needs Stars Deluxe 0.1.0-beta.16 or later (the first build that reads these files).

Put the file in the plugin folder's `lang` folder on the emulator's SD card:

```
sdmc/luma/plugins/00040000001B5000/lang/es.json
```

The menus follow the game's language (a Spanish game picks `es.json`). To pick one yourself,
for example Brazilian Portuguese, set it in `sdmc/usum-onescreen.ini` under `[display]`:

```ini
language = pt-BR
```

`language = auto` goes back to the game's language. The plugin log
(`sdmc/usum-onescreen.log`) says which file it loaded, or why it couldn't
(`lang: es, 120 texts from ...`).

The app installs the translations that ship with it, but never over a file you changed, so you
can test your own copy safely.

## Not yet

Russian and other languages in Cyrillic need a font the game doesn't have; they come later.

## For developers

Texts are written in the code as `TR("key", "English", "note")` (`plugin/Includes/Lang.hpp`).
`tools/lang-extract.py` rebuilds `en.json` from them; `tools/release.sh` stops if it's out of
date.
