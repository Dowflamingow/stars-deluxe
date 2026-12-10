#pragma once

#include <initializer_list>
#include <string>
#include <utility>

// Stars Deluxe: our own menu text in the player's language.
//
// Each piece of text sits in the code as TR("key", "English", "note"): the English is the
// fallback and the source of plugin/lang/en.json (tools/lang-extract.py collects every TR
// call, with its note, so the table never drifts from the code). The note is for translators
// (where it shows, how long it may be) and is dropped from the plugin itself.
//
// One language is in memory at a time: lang/<code>.json from the plugin's folder on the SD
// card (/luma/plugins/00040000001B5000/lang/), picked by the game's own language or by
// "language" in usum-onescreen.ini ([display]; auto, en, es, fr, de, it, pt-BR ...). A key a
// file doesn't have, or no file at all, shows the English.
//
// Placeholders are named, {count}, {name}: Lang::Fill puts the values in, so a translation can
// move them within the sentence.
#define TR(key, english, note) (::OneScreen::Lang::Get((key), (english)))

namespace OneScreen
{
namespace Lang
{
    // The text for `key` in the current language, or `english`. The pointer stays valid for
    // the plugin's lifetime (tables are never freed, only replaced).
    const char *Get(const char *key, const char *english);

    // Once per frame from the plugin thread: notices a change of the game's language or of
    // the ini override and loads that language's file (file reads stay out of drawing).
    void Update(void);

    // The ini override ("" or "auto": follow the game).
    void SetOverride(const std::string &code);

    // The language in use ("en" when no file is loaded) and a line for the log.
    std::string Code(void);
    std::string Status(void);

    // `text` with each {name} replaced by its value.
    std::string Fill(std::string text, std::initializer_list<std::pair<const char *, std::string>> values);
}
}
