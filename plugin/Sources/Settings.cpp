#include "Settings.hpp"
#include "SettingsFile.hpp"

#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cmath>
#include <atomic>

namespace OneScreen
{
    static Settings s_current;
    static std::atomic<ScreenFilter> s_filter{ScreenFilter::Off};

    struct KeyName
    {
        const char *name;
        uint32_t    bits;
    };

    // Names accepted in key settings. Up/Down/Left/Right are the D-pad.
    static const KeyName KeyNames[] = {
        { "A", KeyBits::A }, { "B", KeyBits::B }, { "X", KeyBits::X }, { "Y", KeyBits::Y },
        { "L", KeyBits::L }, { "R", KeyBits::R }, { "ZL", KeyBits::ZL }, { "ZR", KeyBits::ZR },
        { "Start", KeyBits::Start }, { "Select", KeyBits::Select },
        { "Up", KeyBits::DUp }, { "Down", KeyBits::DDown }, { "Left", KeyBits::DLeft }, { "Right", KeyBits::DRight },
    };

    static std::string Lower(std::string s)
    {
        for (char &c : s)
            if (c >= 'A' && c <= 'Z')
                c = (char)(c - 'A' + 'a');
        return s;
    }

    static std::string Trim(const std::string &s)
    {
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
            a++;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
            b--;
        return s.substr(a, b - a);
    }

    // Lower case without '-', '_' and spaces, so "Bottom-Right", "bottom_right"
    // and "bottomright" are the same value.
    static std::string Squash(const std::string &s)
    {
        std::string out;
        for (char c : Lower(s))
            if (c != '-' && c != '_' && c != ' ' && c != '\t')
                out += c;
        return out;
    }

    bool ParseScreenFilter(const std::string &value, ScreenFilter &out)
    {
        const std::string v = Lower(Trim(value));
        if (v == "off") out = ScreenFilter::Off;
        else if (v == "warm") out = ScreenFilter::Warm;
        else if (v == "cool") out = ScreenFilter::Cool;
        else if (v == "vignette") out = ScreenFilter::Vignette;
        else return false;
        return true;
    }

    const char *ScreenFilterName(ScreenFilter filter)
    {
        switch (filter)
        {
        case ScreenFilter::Warm: return "warm";
        case ScreenFilter::Cool: return "cool";
        case ScreenFilter::Vignette: return "vignette";
        default: return "off";
        }
    }

    ScreenFilter GetScreenFilter(void) { return s_filter.load(); }

    uint32_t ScreenFilterQuadCount(ScreenFilter filter)
    {
        switch (filter)
        {
        case ScreenFilter::Warm: case ScreenFilter::Cool: return 1;
        case ScreenFilter::Vignette: return 20;
        default: return 0;
        }
    }

    FilterQuad ScreenFilterQuad(ScreenFilter filter, uint32_t index)
    {
        if (index >= ScreenFilterQuadCount(filter)) return {0, 0, 0, 0, 0};
        // Source-over at 24/255: gentle amber or blue wash, not saturation grading.
        if (filter == ScreenFilter::Warm) return {0, 0, 400, 240, 0x1860B4FF};
        if (filter == ScreenFilter::Cool) return {0, 0, 400, 240, 0x18FFD080};
        // Five disjoint rectangular rings, with an untouched centre. Shared
        // edges have no overlap, so the corners are not darkened twice.
        const int ring = (int)(index / 4), x = ring * 10, y = ring * 6;
        const uint32_t colour = (uint32_t)(25 - ring * 5) << 24;
        switch (index % 4)
        {
        case 0: return {x, y, 400 - 2*x, 6, colour};
        case 1: return {x, 234 - y, 400 - 2*x, 6, colour};
        case 2: return {x, y + 6, 10, 228 - 2*y, colour};
        default: return {390 - x, y + 6, 10, 228 - 2*y, colour};
        }
    }

    bool ParseGlyphFamily(const std::string &value, GlyphFamily &out)
    {
        const std::string v = Lower(Trim(value));
        if (v == "3ds" || v == "auto") out = GlyphFamily::ThreeDS;
        else if (v == "xbox") out = GlyphFamily::Xbox;
        else if (v == "playstation") out = GlyphFamily::PlayStation;
        else if (v == "nintendo") out = GlyphFamily::Nintendo;
        else return false;
        return true;
    }

    const char *GlyphFamilyName(GlyphFamily family)
    {
        switch (family)
        {
        case GlyphFamily::Xbox: return "xbox";
        case GlyphFamily::PlayStation: return "playstation";
        case GlyphFamily::Nintendo: return "nintendo";
        default: return "3ds";
        }
    }

    bool ParseSidePanelMode(const std::string &value, SidePanelMode &out)
    {
        const std::string v = Lower(Trim(value));
        if (v == "off") out = SidePanelMode::Off;
        else if (v == "battle") out = SidePanelMode::Battle;
        else if (v == "field") out = SidePanelMode::Field;
        else if (v == "both") out = SidePanelMode::Both;
        else return false;
        return true;
    }

    const char *SidePanelModeName(SidePanelMode mode)
    {
        switch (mode)
        {
        case SidePanelMode::Battle: return "battle";
        case SidePanelMode::Field: return "field";
        case SidePanelMode::Both: return "both";
        default: return "off";
        }
    }

    bool ParseFieldFov(const std::string &value, float &out)
    {
        const std::string v = Trim(value);
        char *end = nullptr;
        errno = 0;
        const float scale = std::strtof(v.c_str(), &end);
        if (v.empty() || *end != '\0' || errno == ERANGE
            || !std::isfinite(scale) || scale < 0.8f || scale > 1.5f)
            return false;
        out = scale;
        return true;
    }

    bool ParseAspect(const std::string &value, float &out)
    {
        const std::string v = Lower(Trim(value));
        float aspect;
        if (v == "off") aspect = 0.0f;
        else if (v == "16:9") aspect = 16.0f / 9.0f;
        else if (v == "21:9") aspect = 21.0f / 9.0f;
        else
        {
            char *end = nullptr;
            errno = 0;
            aspect = std::strtof(v.c_str(), &end);
            if (v.empty() || *end != '\0' || errno == ERANGE
                || !std::isfinite(aspect) || aspect < 0.0f)
                return false;
        }
        out = aspect;
        return true;
    }

    bool ParseBattleSpeed(const std::string &value, BattleSpeed &out)
    {
        const std::string v = Lower(Trim(value));
        if (v == "normal") out = BattleSpeed::Normal;
        else if (v == "fast") out = BattleSpeed::Fast;
        else if (v == "instant") out = BattleSpeed::Instant;
        else return false;
        return true;
    }

    const char *BattleSpeedName(BattleSpeed speed)
    {
        switch (speed)
        {
        case BattleSpeed::Fast: return "fast";
        case BattleSpeed::Instant: return "instant";
        default: return "normal";
        }
    }

    const char *BattleSpeedTitle(BattleSpeed speed)
    {
        switch (speed)
        {
        case BattleSpeed::Fast: return "Fast";
        case BattleSpeed::Instant: return "Instant";
        default: return "Normal";
        }
    }

    static bool ParseKeys(const std::string &value, uint32_t &keys)
    {
        const std::string v = Squash(value);
        if (v == "none")
        {
            keys = 0;
            return true;
        }
        uint32_t out = 0;
        size_t start = 0;
        while (start <= v.size())
        {
            size_t end = v.find('+', start);
            if (end == std::string::npos)
                end = v.size();
            const std::string part = v.substr(start, end - start);
            uint32_t bits = 0;
            for (const KeyName &k : KeyNames)
                if (part == Lower(k.name))
                    bits = k.bits;
            if (bits == 0)
                return false;
            out |= bits;
            start = end + 1;
        }
        keys = out;
        return true;
    }

    static bool ParseBool(const std::string &value, bool &out)
    {
        const std::string v = Squash(value);
        if (v == "on" || v == "true" || v == "yes" || v == "1")
            out = true;
        else if (v == "off" || v == "false" || v == "no" || v == "0")
            out = false;
        else
            return false;
        return true;
    }

    static bool ParseSceneMode(const std::string &value, SceneMode &out)
    {
        const std::string v = Squash(value);
        if (v == "off")        out = SceneMode::Off;
        else if (v == "panel") out = SceneMode::Panel;
        else if (v == "full")  out = SceneMode::Full;
        else
            return false;
        return true;
    }

    static void SetScene(Settings &settings, const std::string &scene, SceneMode mode)
    {
        const std::string key = Lower(scene);
        for (auto &entry : settings.scenes)
            if (Lower(entry.first) == key)
            {
                entry.second = mode;
                return;
            }
        settings.scenes.emplace_back(scene, mode);
    }

    // Applies one `key = value` outside [scenes]. Returns an error, or "" if it applied.
    static std::string ApplyKey(Settings &s, const std::string &key, const std::string &value)
    {
        const std::string k = Lower(key);
        const std::string v = Squash(value);

        if (k == "glyphs")
        {
            if (!ParseGlyphFamily(value, s.glyphs))
            {
                s.glyphs = GlyphFamily::ThreeDS;
                return "bad glyphs '" + value + "' (use 3ds, xbox, playstation or nintendo; using 3ds)";
            }
        }
        else if (k == "instant_text")
        {
            if (v != "on" && v != "off")
                return "bad instant_text '" + value + "' (use on or off)";
            s.instantText = v == "on";
        }
        else if (k == "battle_messages" || k == "battle_bars")
        {
            if (!ParseBattleSpeed(value, k == "battle_messages" ? s.battleMessages : s.battleBars))
                return "bad " + key + " '" + value + "' (use normal, fast or instant)";
        }
        else if (k == "filter")
        {
            if (!ParseScreenFilter(value, s.filter))
                return "bad filter '" + value + "' (use off, warm, cool or vignette)";
        }
        else if (k == "pillarbox")
        {
            if (v == "tint") s.pillarbox = Pillarbox::Tint;
            else if (v == "pattern") s.pillarbox = Pillarbox::Pattern;
            else if (v == "off") s.pillarbox = Pillarbox::Off;
            else if (v == "blur") s.pillarbox = Pillarbox::Blur;
            else return "bad pillarbox '" + value + "' (use tint, pattern, off or blur)";
        }
        else if (k == "fps60")
        {
            const std::string v = Squash(value);
            if (v == "field" || v == "on") s.fps60 = true;
            else if (v == "off") s.fps60 = false;
            else return "bad fps60 '" + value + "' (use off or field)";
        }
        else if (k == "edge_blur")
        {
            if (v == "on") s.edgeBlur = true;
            else if (v == "off") s.edgeBlur = false;
            else return "bad edge_blur '" + value + "' (use on or off)";
        }
        else if (k == "fps60_player")
        {
            const std::string v = Squash(value);
            if (v == "smooth") s.fps60PlayerSteady = false;
            else if (v == "steady") s.fps60PlayerSteady = true;
            else return "bad fps60_player '" + value + "' (use smooth or steady)";
        }
        else if (k == "outlines")
        {
            if (!ParseBool(value, s.outlines))
                return "bad outlines '" + value + "' (use on or off)";
        }
        else if (k == "field_fov")
        {
            if (!ParseFieldFov(value, s.fieldFov))
                return "bad field_fov '" + value + "' (use a scale from 0.8 to 1.5)";
        }
        else if (k == "side_panels")
        {
            if (!ParseSidePanelMode(value, s.sidePanels))
                return "bad side_panels '" + value + "' (use off, battle, field or both)";
        }
        else if (k == "aspect")
        {
            if (!ParseAspect(value, s.aspect))
                return "bad aspect '" + value + "' (use 0, off, a positive float, 16:9 or 21:9)";
        }
        else if (k == "panel_key" || k == "touch_key" || k == "map_key" || k == "pc_key" || k == "save_key" || k == "photo_key")
        {
            uint32_t keys = 0;
            if (!ParseKeys(value, keys))
                return "bad key '" + value + "' (use A B X Y L R ZL ZR Start Select Up Down Left Right, "
                       "joined with +, or none)";
            (k == "panel_key" ? s.panelKey : k == "touch_key" ? s.touchKey
                : k == "map_key" ? s.mapKey : k == "pc_key" ? s.pcKey : k == "photo_key" ? s.photoKey : s.saveKey) = keys;
        }
        else if (k == "cursor_move")
        {
            if (v == "cstick")                          s.cursorSource = CursorSource::CStick;
            else if (v == "dpad")                       s.cursorSource = CursorSource::DPad;
            else if (v == "circlepad" || v == "cpad")   s.cursorSource = CursorSource::CirclePad;
            else
                return "bad cursor_move '" + value + "' (use cstick, dpad or circlepad)";
        }
        else if (k == "cursor_speed")
        {
            char *end = nullptr;
            const unsigned long n = std::strtoul(v.c_str(), &end, 10);
            if (v.empty() || *end != '\0' || n < 1 || n > 20)
                return "bad cursor_speed '" + value + "' (use 1 to 20)";
            s.cursorSpeed = (uint32_t)n;
        }
        else if (k == "size")
        {
            if (v == "1/2" || v == "half")  s.panelSize = PanelSize::Half;
            else if (v == "2/3")            s.panelSize = PanelSize::TwoThirds;
            else
                return "bad size '" + value + "' (use 1/2 or 2/3)";
        }
        else if (k == "corner")
        {
            if (v == "bottomright")     s.panelCorner = PanelCorner::BottomRight;
            else if (v == "bottomleft") s.panelCorner = PanelCorner::BottomLeft;
            else if (v == "topright")   s.panelCorner = PanelCorner::TopRight;
            else if (v == "topleft")    s.panelCorner = PanelCorner::TopLeft;
            else
                return "bad corner '" + value + "' (use bottom-right, bottom-left, top-right or top-left)";
        }
        else if (k == "auto")
        {
            if (!ParseBool(value, s.autoPanel))
                return "bad auto '" + value + "' (use on or off)";
        }
        else if (k == "layout")
        {
            if (!ParseBattleLayout(value, s.battleLayout))
                return "bad layout '" + value + "' (use classic, bar or rail)";
        }
        else if (k == "battle_size")
        {
            const std::string v = Squash(value);
            if (v == "medium") s.battleSize = BattleSize::Medium;
            else if (v == "small") s.battleSize = BattleSize::Small;
            else if (v == "extrasmall" || v == "xsmall") s.battleSize = BattleSize::ExtraSmall;
            else if (v == "minimal") s.battleSize = BattleSize::Minimal;
            else return "bad battle_size '" + value + "' (use medium, small, extra_small or minimal)";
        }
        else if (k == "language")
        {
            std::string v = value;
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(0, 1);
            if (v.size() >= sizeof(s.language)) return "bad language '" + value + "' (use auto, en, es, fr, de, it, pt-BR ...)";
            for (char c : v)
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-'))
                    return "bad language '" + value + "' (use auto, en, es, fr, de, it, pt-BR ...)";
            std::memset(s.language, 0, sizeof(s.language));
            std::memcpy(s.language, v.data(), v.size());
        }
        else if (k == "quick_reset")
        {
            if (!ParseBool(value, s.quickReset))
                return "bad quick_reset '" + value + "' (use on or off)";
        }
        else if (k == "shiny_odds")
        {
            // "4096", "1/4096" or "charm" (1365).
            std::string v = Squash(value);
            if (v.compare(0, 2, "1/") == 0) v = v.substr(2);
            const unsigned n = v == "charm" ? 1365u : v == "normal" ? 4096u : (unsigned)std::strtoul(v.c_str(), nullptr, 10);
            if (n < 256 || n > 16384)
                return "bad shiny_odds '" + value + "' (use 256 to 16384, e.g. 4096, 1024, charm)";
            s.shinyOdds = n;
        }
        else if (k == "crystal_onix")
        {
            const std::string v = Squash(value);
            if (v == "on" || v == "true" || v == "1") s.crystalOnix = true;
            else if (v == "off" || v == "false" || v == "0") s.crystalOnix = false;
            else return "bad crystal_onix '" + value + "' (use on or off)";
        }
        else if (k == "white_gengar" || k == "blue_dragonite" || k == "purple_garchomp" || k == "lavender_slowpoke")
        {
            const std::string v = Squash(value);
            bool &look = k == "white_gengar" ? s.whiteGengar : k == "blue_dragonite" ? s.blueDragonite
                        : k == "purple_garchomp" ? s.purpleGarchomp : s.lavenderSlowpoke;
            if (v == "on" || v == "true" || v == "1") look = true;
            else if (v == "off" || v == "false" || v == "0") look = false;
            else return "bad " + k + " '" + value + "' (use on or off)";
        }
        else if (k == "rotom_style")
        {
            const std::string v = Squash(value);
            if (v == "game" || v == "art" || v == "gameart") s.rotomStyle = 0;
            else if (v == "vector" || v == "hd") s.rotomStyle = 1;
            else if (v == "pixel") s.rotomStyle = 2;
            else return "bad rotom_style '" + value + "' (use game, vector or pixel)";
        }
        else if (k == "menu_size")
        {
            const std::string v = Squash(value);
            if (v == "medium") s.menuSize = MenuSize::Medium;
            else if (v == "small") s.menuSize = MenuSize::Small;
            else if (v == "minimal") s.menuSize = MenuSize::Minimal;
            else return "bad menu_size '" + value + "' (use medium, small or minimal)";
        }
        else if (k == "party_bar")
        {
            const std::string v = Squash(value);
            if (v == "always") s.partyBar = PartyBarMode::Always;
            else if (v == "menu") s.partyBar = PartyBarMode::Menu;
            else if (v == "off") s.partyBar = PartyBarMode::Off;
            else return "bad party_bar '" + value + "' (use always, menu or off)";
        }
        else
            return "unknown key '" + key + "'";
        return "";
    }

    Settings ParseSettings(const std::string &text, std::vector<std::string> &warnings)
    {
        Settings s;
        std::string section;
        bool sectionKnown = true;
        unsigned lineNo = 0;

        size_t start = 0;
        while (start < text.size())
        {
            size_t end = text.find('\n', start);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(start, end - start);
            start = end + 1;
            lineNo++;

            // No value uses ';' or '#', so either starts a comment anywhere.
            const size_t comment = line.find_first_of(";#");
            if (comment != std::string::npos)
                line.erase(comment);
            line = Trim(line);
            if (lineNo == 1 && line.size() >= 3 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
                line = Trim(line.substr(3));    // UTF-8 BOM from Notepad
            if (line.empty())
                continue;

            const std::string where = "line " + std::to_string(lineNo) + ": ";

            if (line.front() == '[')
            {
                if (line.back() != ']')
                {
                    warnings.push_back(where + "bad section header '" + line + "'");
                    continue;
                }
                section = Lower(Trim(line.substr(1, line.size() - 2)));
                sectionKnown = section == "controls" || section == "panel" || section == "scenes" || section == "display"
                           || section == "battle" || section == "speed";
                if (!sectionKnown)
                    warnings.push_back(where + "unknown section [" + section + "], its keys are ignored");
                continue;
            }

            const size_t eq = line.find('=');
            if (eq == std::string::npos)
            {
                warnings.push_back(where + "expected key = value, got '" + line + "'");
                continue;
            }
            const std::string key = Trim(line.substr(0, eq));
            const std::string value = Trim(line.substr(eq + 1));
            if (key.empty() || (value.empty() && Lower(key) != "glyphs"))
            {
                warnings.push_back(where + "empty key or value");
                continue;
            }
            if (!sectionKnown)
                continue;

            if (section == "scenes")
            {
                SceneMode mode;
                if (ParseSceneMode(value, mode))
                    SetScene(s, key, mode);
                else
                    warnings.push_back(where + "bad mode '" + value + "' for scene " + key + " (use off, panel or full)");
                continue;
            }

            // Keys are unique across sections, so a key in the wrong section
            // (or before any header) still works.
            const std::string error = ApplyKey(s, key, value);
            if (!error.empty())
                warnings.push_back(where + error);
        }
        return s;
    }

    std::string DefaultSettingsText(void)
    {
        return
            "; USUM One Screen settings. Read once at boot; the plugin menu can reload it.\n"
            "; Delete this file to get the defaults back. Lines starting with ; or # are comments.\n"
            "; Problems with this file are listed in usum-onescreen.log.\n"
            "\n"
            "[display]\n"
            "; Experimental 3D camera aspect: 0/off (original), 16:9, 21:9 or a positive float.\n"
            "; Only new cameras change; see docs/WIDESCREEN.md.\n"
            "aspect = 16:9\n"
            "; Optional party strips in the widescreen side areas.\n"
            "side_panels = off\n"
            "; Idle overworld vertical FOV multiplier: 0.8..1.5; 1 is stock.\n"
            "field_fov = 1.0\n"
            "; The game's black edge lines around Pokemon and character models: off removes them.\n"
            "outlines = off\n"
            "; Experimental: field = 60 frames per second while walking freely in the overworld\n"
            "; (battles, menus and events stay at 30). Needs the emulator at 4x resolution or less.\n"
            "fps60 = field\n"
            "; With fps60 on: smooth = your character's limbs move at 60 too (default; a rare one-frame\n"
            "; glitch of an arm or a turn); steady = at the game's own 30, with no glitches.\n"
            "fps60_player = smooth\n"
            "; The game's soft blur along the screen edges: on (default, the game as made) or off\n"
            "; (experimental: removes the ghosted border it shows when upscaled).\n"
            "edge_blur = on\n"
            "; Side bands: tint (default), pattern, off or blur (hires; otherwise tint).\n"
            "pillarbox = tint\n"
            "; Top-screen GPU filter: off (default), warm, cool or vignette.\n"
            "filter = off\n"
            "; X menu size: medium (default: buttons with icons and names), small (smaller buttons,\n"
            "; short names) or minimal (icon buttons only). X menu > Options > Menu Size saves it here.\n"
            "menu_size = medium\n"
            "; Rotom beside the text box when Rotom talks: game (default: the Rotom Dex art from your\n"
            "; game's Pokedex), vector (smooth HD drawing) or pixel (a pixel sprite). X menu > Options >\n"
            "; Rotom saves it here.\n"
            "rotom_style = game\n"
            "; Shiny Onix and shiny Steelix in crystal (on, default) or the game's own shiny colours\n"
            "; (off). X menu > Options > Crystal Onix & Steelix saves it here; it applies from the next\n"
            "; one you meet.\n"
            "crystal_onix = on\n"
            "; Shiny Gengar in white, after hex's look (on, default), or the game's own shiny colours\n"
            "; (off). X menu > Options > White Gengar saves it here; it applies from the next one you meet.\n"
            "white_gengar = on\n"
            "; Shiny Dragonite in baby blue (on, default) or the game's own green shiny (off).\n"
            "; X menu > Options > Blue Dragonite saves it here; it applies from the next one you meet.\n"
            "blue_dragonite = on\n"
            "; Shiny Garchomp in purple with magenta fins, after hex's look (on, default), or the game's\n"
            "; own shiny colours (off). X menu > Options > Purple Garchomp saves it here.\n"
            "purple_garchomp = on\n"
            "; Shiny Slowpoke in lavender, after hex's look (on, default), or the game's own pink shiny\n"
            "; (off). X menu > Options > Lavender Slowpoke saves it here.\n"
            "lavender_slowpoke = on\n"
            "; Shiny odds, 1 in this many per roll: 4096 is the game's own; 8192 rarer, 2048, 1365\n"
            "; (the Shiny Charm's), 1024 or 512 more often. The Shiny Charm and SOS chains still add\n"
            "; their extra rolls. The Select menu's \"Shiny odds\" entry changes it and saves it here.\n"
            "shiny_odds = 4096\n"
            "; Quick reset: after a soft reset (L + R + Start) the game goes straight back to your\n"
            "; save (opening, title and Continue pressed for you; hold B to stop it): on or off.\n"
            "quick_reset = on\n"
            "; Language of the Stars Deluxe menus: auto (the game's language, default) or one with a file\n"
            "; in the plugin's lang folder: en, es, fr, de, it, pt-BR. Missing texts show in English.\n"
            "language = auto\n"
            "\n"
            "[battle]\n"
            "; Native battle menu look: classic, bar or rail. The plugin menu's\n"
            "; \"Battle layout\" entry changes it and saves it here.\n"
            "layout = bar\n"
            "; Party bar under your Pokemon in battle: menu (only while choosing a command;\n"
            "; it also steps aside during attacks), always or off. The plugin menu's \"Party bar\"\n"
            "; entry changes it and saves it here.\n"
            "party_bar = menu\n"
            "; Battle display size: medium (default), small (80 %, each part toward its corner),\n"
            "; extra_small (65 %) or minimal (slim name / level / HP bars and compact choices).\n"
            "; X menu > Options > Battle Size saves it here.\n"
            "battle_size = medium\n"
            "\n"
            "[speed]\n"
            "; Remove typing delays; page ends still need a button press.\n"
            "instant_text = off\n"
            "; Battle message waits and HP/EXP bars: normal, fast or instant.\n"
            "battle_messages = normal\n"
            "battle_bars = normal\n"
            "\n"
            "[controls]\n"
            "; Prompt icons: 3ds, xbox, playstation or nintendo. auto means 3ds here.\n"
            "glyphs = 3ds\n"
            "; Cycles the bottom screen view: off, panel, full. Keys: A B X Y L R ZL ZR\n"
            "; Start Select Up Down Left Right (D-pad), joined with + for a combo, or none.\n"
            "panel_key = L+R\n"
            "; Touches the bottom screen at the cursor while held.\n"
            "touch_key = ZL\n"
            "; Opens and closes the top-screen map (B closes it too).\n"
            "map_key = ZR\n"
            "; Opens the PC boxes from the overworld, as if at a Pokemon Center PC\n"
            "; (docs/PC-ANYWHERE.md). none = off. Example: R+X (hold R, then press X).\n"
            "pc_key = none\n"
            "; Quick save through the game menu. none = off; e.g. R+Y.\n"
            "save_key = R+Y\n"
            "; Freeze the frame and hide plugin UI. none = off; e.g. R+Select.\n"
            "photo_key = none\n"
            "; What moves the cursor: cstick, dpad or circlepad. dpad and circlepad still\n"
            "; reach the game as well.\n"
            "cursor_move = cstick\n"
            "; Top cursor speed in pixels per frame, 1 to 20. It starts at 1 for precise\n"
            "; taps and speeds up while the stick stays held.\n"
            "cursor_speed = 6\n"
            "\n"
            "[panel]\n"
            "; Panel size: 1/2 or 2/3. 2/3 is easier to read but costs more emulator\n"
            "; speed (see docs/PERF.md).\n"
            "size = 1/2\n"
            "; Panel corner: bottom-right, bottom-left, top-right or top-left.\n"
            "corner = bottom-right\n"
            "; on: the view follows the scene below. off: it stays as panel_key sets it\n"
            "; (the default: native top-screen menus come first, the panel is a fallback).\n"
            "auto = on\n"
            "\n"
            "[scenes]\n"
            "; View per scene when auto = on: off, panel or full. A panel_key press holds\n"
            "; until the next scene change. Scene IDs are the ones in the log (scene: ...).\n"
            "TitleMenu = off\n"
            "; Overworld, and the X menu open over it (also Quick Link, the save\n"
            "; dialog and Festival Plaza's menu).\n"
            "FieldRo = off\n"
            "FieldRo.xmenu = panel\n"
            "; Pokedex\n"
            "Zukan = panel\n"
            "Battle = panel\n"
            "; Party\n"
            "main:00647FCC = full\n"
            "; Bag\n"
            "main:006488C8 = panel\n"
            "; Pokemon summary\n"
            "Status = panel\n"
            "; PC boxes\n"
            "Box = full\n"
            "TownMap = full\n"
            "TrainerPass = panel\n"
            "; Options\n"
            "Config = full\n"
            "; Pokemon Refresh\n"
            "Kawaigari = full\n"
            "; Teaching a move (a TM from the Bag, outside battle)\n"
            "WazaOshie = full\n"
            "; Evolution: nothing on its touch screen (B still cancels, as in the game)\n"
            "Evolution = off\n"
            "; Ultra Warp Ride: the ride is on the top screen\n"
            "LunaSolDive = off\n"
            "; New game: the language list and the look picker are on the top screen (their\n"
            "; touch screens hold only help text and a background)\n"
            "LangSelect = off\n"
            "HeroSelect = off\n"
            "BattleVideoPlayer = panel\n"
            "; Top-screen moments (egg hatching, Hall of Fame, credits): no window over them\n"
            "EggHatching = off\n"
            "DendouDemo = off\n"
            "EndRoll = off\n"
            "Staffroll = off\n"
            "; Played on the top screen, controls on the touch screen: Mantine Surf, Poke Finder,\n"
            "; the Photo Club camera\n"
            "MantainSurf = panel\n"
            "Finder = panel\n"
            "FinderStudioCapture = panel\n"
            "; Photo Album: the photo is on the top screen, its menus in the corner\n"
            "MyAlbum = panel\n"
            "; Battle Royal standings: on the top screen (its touch screen is only a background)\n"
            "BattleRoyalResult = off\n"
            "; Blacking out (all your Pokemon fainted): a black screen, nothing to touch\n"
            "GameOver = off\n"
            "; Any scene not listed (the Battle Tree's format and team screens...): its\n"
            "; screen large, readable. A corner panel is too small to read a menu in.\n"
            "default = full\n";
    }

    static const SceneMode *FindScene(const Settings &settings, const std::string &scene)
    {
        const std::string key = Lower(scene);
        for (auto it = settings.scenes.rbegin(); it != settings.scenes.rend(); ++it)
            if (Lower(it->first) == key)
                return &it->second;
        return nullptr;
    }

    const char *BattleSizeName(BattleSize size)
    {
        return size == BattleSize::Small ? "small" : size == BattleSize::ExtraSmall ? "extra_small"
               : size == BattleSize::Minimal ? "minimal" : "medium";
    }

    const char *MenuSizeName(MenuSize size)
    {
        return size == MenuSize::Small ? "small" : size == MenuSize::Minimal ? "minimal" : "medium";
    }

    const char *PartyBarName(PartyBarMode mode)
    {
        return mode == PartyBarMode::Always ? "always" : mode == PartyBarMode::Off ? "off" : "menu";
    }

    SceneMode ModeForScene(const Settings &settings, const std::string &scene, bool xmenuOpen)
    {
        const SceneMode *mode = nullptr;
        if (xmenuOpen && Lower(scene) == "fieldro")
            mode = FindScene(settings, "FieldRo.xmenu");
        if (mode == nullptr)
            mode = FindScene(settings, scene);
        if (mode == nullptr)
            mode = FindScene(settings, "default");
        return mode != nullptr ? *mode : SceneMode::Panel;
    }

    void CursorKeys(CursorSource source, uint32_t &up, uint32_t &down, uint32_t &left, uint32_t &right)
    {
        switch (source)
        {
        case CursorSource::DPad:
            up = KeyBits::DUp; down = KeyBits::DDown; left = KeyBits::DLeft; right = KeyBits::DRight;
            break;
        case CursorSource::CirclePad:
            up = KeyBits::CPadUp; down = KeyBits::CPadDown; left = KeyBits::CPadLeft; right = KeyBits::CPadRight;
            break;
        default:
            up = KeyBits::CStickUp; down = KeyBits::CStickDown; left = KeyBits::CStickLeft; right = KeyBits::CStickRight;
            break;
        }
    }

    std::string KeysToString(uint32_t keys)
    {
        if (keys == 0)
            return "none";
        std::string out;
        for (const KeyName &k : KeyNames)
            if (keys & k.bits)
                out += (out.empty() ? "" : "+") + std::string(k.name);
        return out;
    }

    const char *SceneModeName(SceneMode mode)
    {
        static const char *names[] = { "off", "panel", "full" };
        return names[(int)mode];
    }

    std::string DescribeSettings(const Settings &s)
    {
        static const char *pillarboxes[] = { "tint", "pattern", "off", "blur" };
        static const char *sources[] = { "cstick", "dpad", "circlepad" };
        static const char *sizes[] = { "1/2", "2/3" };
        static const char *corners[] = { "bottom-right", "bottom-left", "top-right", "top-left" };

        std::string out = "panel_key " + KeysToString(s.panelKey) + ", touch_key " + KeysToString(s.touchKey)
                          + ", map_key " + KeysToString(s.mapKey)
                          + ", pc_key " + KeysToString(s.pcKey)
                          + ", save_key " + KeysToString(s.saveKey)
                          + ", photo_key " + KeysToString(s.photoKey)
                          + ", glyphs " + GlyphFamilyName(s.glyphs)
                          + ", cursor_move " + sources[(int)s.cursorSource]
                          + ", cursor_speed " + std::to_string(s.cursorSpeed) + "\n"
                          + "size " + sizes[(int)s.panelSize] + ", corner " + corners[(int)s.panelCorner]
                          + ", auto " + (s.autoPanel ? "on" : "off") + "\n"
                          + "side panels " + SidePanelModeName(s.sidePanels) + "\n"
                          + "aspect " + (s.aspect == 0.0f ? std::string("off") : std::to_string(s.aspect))
                          + ", filter " + ScreenFilterName(s.filter)
                          + ", field_fov " + std::to_string(s.fieldFov)
                          + ", outlines " + (s.outlines ? "on" : "off")
                          + ", fps60 " + (s.fps60 ? "field" : "off")
                          + ", pillarbox " + pillarboxes[(int)s.pillarbox]
                          + ", battle layout " + BattleLayoutName(s.battleLayout) + "\n"
                          + "instant text " + (s.instantText ? "on" : "off")
                          + ", battle messages " + BattleSpeedName(s.battleMessages)
                          + ", battle bars " + BattleSpeedName(s.battleBars) + "\n"
                          + "scenes:";
        for (const auto &entry : s.scenes)
            out += " " + entry.first + "=" + SceneModeName(entry.second);
        return out;
    }

    const Settings &GetSettings(void)
    {
        return s_current;
    }

    void SetSettings(const Settings &settings)
    {
        s_current = settings;
        s_filter.store(settings.filter);
    }
}
