#include "Screens/Options.hpp"
#include "Lang.hpp"

#include <cstdio>

#include "UI/Layout.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    // Rows and values as the game shows them (USA v1.2, English), and the
    // ConfigSave bits each one is kept in (docs/OFFSETS.md: checked by
    // changing all five and confirming: 0x0002A026 -> 0x00020028).
    static const OptionRow s_rows[OptionRows] =
    {
        { "Text Speed",     { "Slow", "Normal", "Fast" }, 3, 0, 3 },
        { "Battle Effects", { "On", "Off", nullptr },     2, 2, 1 },
        { "Battle Style",   { "Switch", "Set", nullptr }, 2, 3, 1 },
        { "Button Mode",    { "Default", "L=A", nullptr }, 2, 13, 3 },
        { "Party/Box",      { "Manual", "Automatic", nullptr }, 2, 15, 1 },
    };

    void (*g_optionsSetBattleSize)(BattleSize size) = nullptr;

    // The Battle Size row (below the game's rows; see Options.hpp).
    static const char *const BattleSizeLabel = "Battle Size";
    static const char *const BattleSizeValues[4] = { "Medium", "Small", "Extra Small", "Minimal" };
    static constexpr int BattleSizeCount = 4;
    static const char *const MenuSizeValues[3] = { "Medium", "Small", "Minimal" };
    static constexpr int MenuSizeCount = 3;
    static int BattleSizeValue(void) { return (int)GetSettings().battleSize; }   // Medium 0, Small 1, Minimal 2
    // The Menu Size row (owner, 4 Dec): the X menu's size, the same three choices.
    void (*g_optionsSetMenuSize)(MenuSize size) = nullptr;
    static const char *const MenuSizeLabel = "Menu Size";
    static int MenuSizeValue(void) { return (int)GetSettings().menuSize; }
    // The Rotom row (owner, 5 Dec): the pop-up's vector art or pixel sprite.
    void (*g_optionsSetRotomStyle)(int style) = nullptr;
    static const char *const RotomLabel = "Rotom";
    static const char *const RotomValues[3] = { "Game art", "Vector", "Pixel" };
    static int RotomValue(void) { return GetSettings().rotomStyle <= 2 ? GetSettings().rotomStyle : 0; }
    // The shiny-look rows (owner, 5 Dec: "we will make it an optional toggle"; 6 Dec: Steelix under
    // the crystal one, White Gengar, Blue Dragonite and Purple Garchomp each their own): rows 4-7.
    void (*g_optionsSetShinyLook)(int look, bool on) = nullptr;
    static constexpr int FirstLookRow = 4, LookRows = 5;
    static const char *const LookLabels[LookRows] = { "Crystal Onix & Steelix", "White Gengar", "Blue Dragonite", "Purple Garchomp",
                                                          "Lavender Slowpoke" };
    static const char *const LookValues[2] = { "On", "Off" };
    static bool IsLookRow(int extra) { return extra >= FirstLookRow && extra < FirstLookRow + LookRows; }
    static int LookValue(int extra)
    {
        const Settings &s = GetSettings();
        const int look = extra - FirstLookRow;
        return (look == 0 ? s.crystalOnix : look == 1 ? s.whiteGengar : look == 2 ? s.blueDragonite
                : look == 3 ? s.purpleGarchomp : s.lavenderSlowpoke) ? 0 : 1;
    }
    // The Screen Shape row (owner, 6 Dec: Android follows the plugin's aspect like Windows): the
    // 16:9 picture, or filling a wider screen. Only where the host follows [display] aspect (host
    // flag 16, the Android app); elsewhere a wide aspect would squeeze the picture.
    void (*g_optionsSetScreenShape)(bool fill) = nullptr;
    static constexpr int ShapeRow = FirstLookRow + LookRows;
    static const char *const ShapeLabel = "Screen Shape";
    static const char *const ShapeValues[2] = { "16:9", "Fill" };
    static int ShapeValue(void) { return GetSettings().aspect > 2.0f ? 1 : 0; }
    // Our own rows after the game's: 1 Battle Size, 2 Menu Size, 3 Rotom, 4-7 the shiny looks,
    // 8 Screen Shape (where offered).
    static int ExtraRows(void) { return ShapeRow - 1 + (UI::Record::HostFollowsAspect() ? 1 : 0); }
    static int ExtraValue(int extra) { return extra == ShapeRow ? ShapeValue() : IsLookRow(extra) ? LookValue(extra) : extra == 3 ? RotomValue() : extra == 2 ? MenuSizeValue() : BattleSizeValue(); }
    static int ExtraCount(int extra) { return extra == ShapeRow || IsLookRow(extra) ? 2 : extra == 3 ? 3 : extra == 2 ? MenuSizeCount : BattleSizeCount; }
    static const char *ExtraName(int extra, int v) { return extra == ShapeRow ? ShapeValues[v] : IsLookRow(extra) ? LookValues[v] : extra == 3 ? RotomValues[v] : extra == 2 ? MenuSizeValues[v] : BattleSizeValues[v]; }
    static const char *ExtraLabel(int extra) { return extra == ShapeRow ? ShapeLabel : IsLookRow(extra) ? LookLabels[extra - FirstLookRow] : extra == 3 ? RotomLabel : extra == 2 ? MenuSizeLabel : BattleSizeLabel; }

    // --- What the Options screen shows, in our menus' language (Lang.hpp). The game's own rows
    // keep their English in s_rows for the log; these are only for drawing. ---
    static const char *ShownRowLabel(int row)
    {
        switch (row)
        {
        case 0: return TR("options.row.text_speed", "Text Speed", "Options row (the game's own option; use the game's word). Max 16");
        case 1: return TR("options.row.battle_effects", "Battle Effects", "Options row (the game's own option; use the game's word). Max 16");
        case 2: return TR("options.row.battle_style", "Battle Style", "Options row (the game's own option; use the game's word). Max 16");
        case 3: return TR("options.row.button_mode", "Button Mode", "Options row (the game's own option; use the game's word). Max 16");
        default: return TR("options.row.party_box", "Party/Box", "Options row: where caught Pokemon go (the game's own option; use the game's word). Max 16");
        }
    }
    static const char *ShownRowValue(int row, int v)
    {
        if (v < 0) return "?";
        switch (row * 4 + v)
        {
        case 0: return TR("options.value.slow", "Slow", "Options value (Text Speed). Game's word. Max 12");
        case 1: return TR("options.value.normal", "Normal", "Options value (Text Speed). Game's word. Max 12");
        case 2: return TR("options.value.fast", "Fast", "Options value (Text Speed). Game's word. Max 12");
        case 4: return TR("options.value.on", "On", "Options value: switched on. Max 12");
        case 5: return TR("options.value.off", "Off", "Options value: switched off. Max 12");
        case 8: return TR("options.value.switch", "Switch", "Options value (Battle Style). Game's word. Max 12");
        case 9: return TR("options.value.set", "Set", "Options value (Battle Style). Game's word. Max 12");
        case 12: return TR("options.value.default", "Default", "Options value (Button Mode). Game's word. Max 12");
        case 13: return "L=A";
        default: break;
        }
        if (row == 4) return v == 0 ? TR("options.value.manual", "Manual", "Options value (Party/Box). Game's word. Max 12")
                                    : TR("options.value.automatic", "Automatic", "Options value (Party/Box). Game's word. Max 12");
        return s_rows[row].values[v];
    }
    static const char *ShownExtraLabel(int extra)
    {
        if (extra == ShapeRow) return TR("options.row.screen_shape", "Screen Shape", "Options row (ours). Max 22");
        if (IsLookRow(extra))
            switch (extra - FirstLookRow)
            {
            case 0: return TR("options.row.look_onix", "Crystal Onix & Steelix", "Options row: shiny Onix/Steelix recolour. Max 22");
            case 1: return TR("options.row.look_gengar", "White Gengar", "Options row: shiny Gengar recolour. Max 22");
            case 2: return TR("options.row.look_dragonite", "Blue Dragonite", "Options row: shiny Dragonite recolour. Max 22");
            case 3: return TR("options.row.look_garchomp", "Purple Garchomp", "Options row: shiny Garchomp recolour. Max 22");
            default: return TR("options.row.look_slowpoke", "Lavender Slowpoke", "Options row: shiny Slowpoke recolour. Max 22");
            }
        if (extra == 3) return TR("options.row.rotom", "Rotom", "Options row: how Rotom looks beside the text box. Max 22");
        if (extra == 2) return TR("options.row.menu_size", "Menu Size", "Options row: size of the X menu. Max 22");
        return TR("options.row.battle_size", "Battle Size", "Options row: size of the battle display. Max 22");
    }
    static const char *ShownExtraName(int extra, int v)
    {
        if (extra == ShapeRow) return v == 0 ? "16:9" : TR("options.value.fill", "Fill", "Options value (Screen Shape): fill a wide screen. Max 12");
        if (IsLookRow(extra)) return v == 0 ? TR("options.value.on", "On", "Options value: switched on. Max 12") : TR("options.value.off", "Off", "Options value: switched off. Max 12");
        if (extra == 3)
            return v == 0 ? TR("options.value.game_art", "Game art", "Options value (Rotom): the game's own art. Max 12")
                 : v == 1 ? TR("options.value.vector", "Vector", "Options value (Rotom): smooth drawn art. Max 12")
                          : TR("options.value.pixel", "Pixel", "Options value (Rotom): pixel sprite. Max 12");
        const bool menu = extra == 2;
        const int size = menu && v == 2 ? 3 : v;   // Menu Size has no Extra Small
        return size == 0 ? TR("options.value.medium", "Medium", "Options value (Battle/Menu Size). Max 12")
             : size == 1 ? TR("options.value.small", "Small", "Options value (Battle/Menu Size). Max 12")
             : size == 2 ? TR("options.value.extra_small", "Extra Small", "Options value (Battle Size). Max 12")
                         : TR("options.value.minimal", "Minimal", "Options value (Battle/Menu Size). Max 12");
    }
    // The description of an extra row's value, "\n" between its two lines.
    static const char *ExtraDescription(int extra, int v)
    {
        if (extra == ShapeRow)
            switch (v)
            {
            case 0: return TR("options.desc.screen_shape.16_9", "The game's 16:9 picture, with bars at the\nsides of a wider screen.", "Options description box, two lines split by \\n. Max 46 per line");
            case 1: return TR("options.desc.screen_shape.fill", "The picture fills a screen wider than 16:9\n(most phones); the 3D view widens to match.", "Options description box, two lines split by \\n. Max 46 per line");
            }
        if (IsLookRow(extra))
        {
            const bool on = v == 0;
            switch (extra - FirstLookRow)
            {
            case 0: return on ? TR("options.desc.look_onix.on", "Shiny Onix and Steelix in ice-blue crystal\n(from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line")
                             : TR("options.desc.look_onix.off", "Shiny Onix and Steelix keep the game's own\nshiny colours (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line");
            case 1: return on ? TR("options.desc.look_gengar.on", "Shiny Gengar in white, after hex's look\n(from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line")
                             : TR("options.desc.look_gengar.off", "Shiny Gengar keeps the game's own shiny\ncolours (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line");
            case 2: return on ? TR("options.desc.look_dragonite.on", "Shiny Dragonite in baby blue\n(from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line")
                             : TR("options.desc.look_dragonite.off", "Shiny Dragonite keeps the game's own green\nshiny colours (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line");
            case 3: return on ? TR("options.desc.look_garchomp.on", "Shiny Garchomp in purple with magenta fins,\nafter hex's look (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line")
                             : TR("options.desc.look_garchomp.off", "Shiny Garchomp keeps the game's own shiny\ncolours (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line");
            case 4: return on ? TR("options.desc.look_slowpoke.on", "Shiny Slowpoke in lavender, after hex's look\n(from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line")
                             : TR("options.desc.look_slowpoke.off", "Shiny Slowpoke keeps the game's own pink\nshiny colours (from the next one you meet).", "Options description box, two lines split by \\n. Max 46 per line");
            }
        }
        if (extra == 3)
            switch (v)
            {
            case 0: return TR("options.desc.rotom.game_art", "Rotom beside the text box when it talks:\nthe Rotom Dex art from your game's Pokedex.", "Options description box, two lines split by \\n. Max 46 per line");
            case 1: return TR("options.desc.rotom.vector", "Rotom beside the text box when it talks:\nsmooth HD art.", "Options description box, two lines split by \\n. Max 46 per line");
            case 2: return TR("options.desc.rotom.pixel", "Rotom beside the text box when it talks:\na pixel sprite, like the classic games.", "Options description box, two lines split by \\n. Max 46 per line");
            }
        if (extra == 2)
            switch (v)
            {
            case 0: return TR("options.desc.menu_size.medium", "The X menu: Alola buttons with an icon and\nthe full name of each screen.", "Options description box, two lines split by \\n. Max 46 per line");
            case 1: return TR("options.desc.menu_size.small", "A smaller X menu: compact buttons with short\nnames, for more of the world in view.", "Options description box, two lines split by \\n. Max 46 per line");
            case 2: return TR("options.desc.menu_size.minimal", "The smallest X menu: icon buttons only; the\nchosen one's name shows under them.", "Options description box, two lines split by \\n. Max 46 per line");
            }
        switch (v)
        {
            case 0: return TR("options.desc.battle_size.medium", "The battle display: full plates with types,\nand the party bar on the command menu.", "Options description box, two lines split by \\n. Max 46 per line");
            case 1: return TR("options.desc.battle_size.small", "The battle display at 80 %, each part toward\nits corner, for more of the battlefield.", "Options description box, two lines split by \\n. Max 46 per line");
            case 2: return TR("options.desc.battle_size.extra_small", "The battle display at 65 %, each part toward\nits corner: small, and the most battlefield.", "Options description box, two lines split by \\n. Max 46 per line");
            case 3: return TR("options.desc.battle_size.minimal", "Slim bars with name, level and HP only: no\ntypes or party bar, for the clearest battlefield.", "Options description box, two lines split by \\n. Max 46 per line");
        }
        return "";
    }

    // The list scrolls (owner, 5 Dec: "make that like scrollable"): seven rows show; the window
    // keeps the cursor's row in view with one row below it where there is one.
    static constexpr int VisibleRows = 7;
    static int TotalRows(void) { return OptionRows + ExtraRows(); }
    static int TopRow(int cur)
    {
        int top = cur - (VisibleRows - 2);
        if (top > TotalRows() - VisibleRows) top = TotalRows() - VisibleRows;
        return top < 0 ? 0 : top;
    }

    const OptionRow &OptionRowAt(int row)
    {
        return s_rows[row < 0 || row >= OptionRows ? 0 : row];
    }

    void OptionsFromSaveWord(u32 word, int values[OptionRows])
    {
        for (int i = 0; i < OptionRows; i++)
        {
            const int v = (int)((word >> s_rows[i].shift) & s_rows[i].mask);
            values[i] = v < s_rows[i].count ? v : -1;
        }
    }

    std::string DescribeOptions(const int values[OptionRows])
    {
        std::string out;
        for (int i = 0; i < OptionRows; i++)
        {
            if (i > 0)
                out += ", ";
            out += s_rows[i].label;
            out += " ";
            out += values[i] >= 0 && values[i] < s_rows[i].count ? s_rows[i].values[values[i]] : "?";
        }
        return out;
    }

    int OptionValueFromArrows(int row, bool left, bool right)
    {
        const int count = OptionRowAt(row).count;
        if (left && right)
            return count == 3 ? 1 : -1;
        if (right)
            return 0;
        if (left)
            return count - 1;
        return -1;
    }

    // Row centres on the bottom screen: y 19 + 32 * row. The red cursor
    // arrow sits at x 2-9 (it bobs), the arrows at x 166-176 and 300-312
    // (docs/NATIVE-SCREENS.md has the colours).
    static const s16 RowY0 = 19, RowPitch = 32;
    static const s16 CursorX[4] = { 3, 5, 7, 9 };
    static const s16 LeftX[2] = { 170, 172 };
    static const s16 RightX[2] = { 306, 308 };
    static const int PerRow = 8;
    // The question: a dark box at the top (37,30,23 at y 20), the Yes and No
    // pills (light at x 285, y 107 / 135, right of their labels) and the red cursor left of the
    // chosen one (x 206-213, y 108 / 136).
    static const SamplePoint DialogBox[2] = { { 40, 20 }, { 280, 20 } };
    static const SamplePoint DialogPill[2] = { { 285, 107 }, { 285, 135 } };
    static const s16 DialogCursorY[2] = { 108, 136 };
    static const s16 DialogCursorX[5] = { 205, 207, 209, 211, 213 };

    const std::vector<SamplePoint> &OptionsSamplePoints(void)
    {
        static std::vector<SamplePoint> points;
        if (points.empty())
            for (int row = 0; row < OptionRows; row++)
            {
                const s16 y = RowY0 + RowPitch * row;
                for (s16 x : CursorX)
                    points.push_back(SamplePoint{ x, y });
                for (s16 x : LeftX)
                    points.push_back(SamplePoint{ x, y });
                for (s16 x : RightX)
                    points.push_back(SamplePoint{ x, y });
            }
        if (points.size() == OptionRows * PerRow)
        {
            points.push_back(DialogBox[0]);
            points.push_back(DialogBox[1]);
            points.push_back(DialogPill[0]);
            points.push_back(DialogPill[1]);
            for (s16 y : DialogCursorY)
                for (s16 x : DialogCursorX)
                    points.push_back(SamplePoint{ x, y });
        }
        return points;
    }

    // The value strip's light cyan: (205,253,255), (191,249,255) on the
    // last row. Arrows are grey (118,118,118) or, on the cursor's row, blue.
    static bool IsStrip(const Sample &s)
    {
        return s.r > 170 && s.g > 235 && s.b > 235;
    }

    static bool IsPill(const Sample &s)
    {
        return s.r > 180 && s.g > 220 && s.b > 220;
    }

    OptionsShown DecodeOptions(const Sample *samples)
    {
        OptionsShown shown;
        const Sample *d = samples + OptionRows * PerRow;
        if (IsDark(d[0]) && IsDark(d[1]) && IsPill(d[2]) && IsPill(d[3]))
        {
            int found = 0;
            for (int c = 0; c < 2; c++)
                for (int i = 0; i < 5; i++)
                    if (IsRed(d[4 + c * 5 + i]))
                    {
                        shown.choice = c;
                        found |= 1 << c;
                        break;
                    }
            shown.dialog = true;
            shown.valid = found == 1 || found == 2;
            if (!shown.valid)
                shown.choice = -1;
            return shown;
        }
        int cursorRows = 0;
        bool all = true;
        for (int row = 0; row < OptionRows; row++)
        {
            const Sample *s = samples + row * PerRow;
            if (IsRed(s[0]) || IsRed(s[1]) || IsRed(s[2]) || IsRed(s[3]))
            {
                shown.row = row;
                cursorRows++;
            }
            const bool left = !IsStrip(s[4]) && !IsStrip(s[5]);
            const bool right = !IsStrip(s[6]) && !IsStrip(s[7]);
            shown.values[row] = OptionValueFromArrows(row, left, right);
            all = all && shown.values[row] >= 0;
        }
        shown.valid = all && cursorRows == 1;
        if (!shown.valid)
            shown.row = -1;
        return shown;
    }

    static bool SameShown(const OptionsShown &a, const OptionsShown &b)
    {
        if (a.valid != b.valid || a.row != b.row || a.dialog != b.dialog || a.choice != b.choice)
            return false;
        for (int i = 0; i < OptionRows; i++)
            if (a.values[i] != b.values[i])
                return false;
        return true;
    }

    // --- The screen ---

    u32 OptionsScreen::CaptureKeys(void) const
    {
        // L and R too: with Button Mode L=A the game reads L as A.
        return ScreenKey::A | ScreenKey::DPad | ScreenKey::CPad | ScreenKey::L | ScreenKey::R | ScreenKey::Start;
    }

    void OptionsScreen::Begin(std::vector<std::string> &log)
    {
        m_shown = OptionsShown();
        m_candidate = OptionsShown();
        m_candidateCount = 0;
        m_confirming = m_confirmEnded = false;
        m_loggedSave = false;
        m_extra = 0;
        if (m_saveValid)
        {
            int values[OptionRows];
            OptionsFromSaveWord(m_saveWord, values);
            char word[16];
            std::snprintf(word, sizeof(word), "%08X", (unsigned)m_saveWord);
            log.push_back(std::string("options: save word ") + word + ": " + DescribeOptions(values));
        }
        else
            log.push_back("options: save word not readable");
    }

    void OptionsScreen::Sampled(const Sample *samples, std::vector<std::string> &log)
    {
        const OptionsShown now = DecodeOptions(samples);
        if (SameShown(now, m_candidate))
            m_candidateCount++;
        else
        {
            m_candidate = now;
            m_candidateCount = 1;
        }
        if (m_confirming && m_confirmEnded && now.valid && m_candidateCount >= StableSamples)
        {
            // Still on the list: the A didn't take. Let the player try again.
            m_confirming = m_confirmEnded = false;
            log.push_back("options: confirm didn't leave the screen");
        }
        // Only a valid reading replaces the last one: while the game slides
        // its screen out (Confirm, back) the samples stop decoding.
        if (m_candidateCount < StableSamples || !now.valid || SameShown(now, m_shown))
            return;

        const bool first = !m_shown.valid;
        if (now.dialog)
        {
            // The question covers part of the list: keep the values and
            // row from before it.
            if (first)
                return;
            const bool wasDialog = m_shown.dialog;
            OptionsShown kept = m_shown;
            kept.dialog = true;
            kept.choice = now.choice;
            m_shown = kept;
            log.push_back(std::string(wasDialog ? "options: question cursor " : "options: question (make these changes?), cursor ")
                          + (now.choice == 0 ? "Yes" : "No"));
            return;
        }
        const int oldRow = m_shown.row;
        int oldValues[OptionRows];
        for (int i = 0; i < OptionRows; i++)
            oldValues[i] = m_shown.values[i];
        if (m_shown.dialog)
            log.push_back("options: question gone, back on the list");
        m_shown = now;

        if (first)
        {
            log.push_back(std::string("options: shown, game row ") + std::to_string(now.row) + " ("
                          + s_rows[now.row].label + "), " + DescribeOptions(now.values));
            if (m_saveValid && !m_loggedSave)
            {
                int saved[OptionRows];
                OptionsFromSaveWord(m_saveWord, saved);
                bool same = true;
                for (int i = 0; i < OptionRows; i++)
                    same = same && saved[i] == now.values[i];
                log.push_back(same ? "options: screen matches the save word"
                                   : "options: screen differs from the save word: " + DescribeOptions(saved));
                m_loggedSave = true;
            }
            return;
        }
        if (now.row != oldRow)
            log.push_back(std::string("options: row ") + s_rows[now.row].label);
        for (int i = 0; i < OptionRows; i++)
            if (now.values[i] != oldValues[i])
                log.push_back(std::string("options: ") + s_rows[i].label + " " + s_rows[i].values[now.values[i]]);
    }

    static const ActionDef &ConfirmAction(void)
    {
        // A on the game's list is Confirm: it keeps the settings and goes
        // back to the X menu (page 2) in the field.
        static const ActionDef def = { "options-confirm", "Config: A (Confirm), wait for the field", InScene("Config"),
                                       { StepPress(ScreenKey::A), StepWaitFor(InScene(SceneField), 150) } };
        return def;
    }

    static const ActionDef &AnswerAction(void)
    {
        // Yes keeps the changes, No drops them; both go back to the X menu.
        static const ActionDef def = { "options-answer", "Config: A (answer the question), wait for the field",
                                       InScene("Config"),
                                       { StepPress(ScreenKey::A), StepWaitFor(InScene(SceneField), 150) } };
        return def;
    }

    const ActionDef *OptionsScreen::Key(u32 key, std::vector<std::string> &log)
    {
        if (!m_shown.valid || m_confirming)
            return nullptr;
        if (m_shown.dialog)
        {
            if (key == ScreenKey::Up || key == ScreenKey::Down)
                return &ScreenPressAction(key == ScreenKey::Up ? "options-up" : "options-down", Scene(), key, 4);
            if (key != ScreenKey::A)
                return nullptr;
            m_confirming = true;
            log.push_back(std::string("options: answer ") + (m_shown.choice == 0 ? "Yes: " : "No, keeping the saved settings; screen had: ")
                          + DescribeOptions(m_shown.values));
            return &AnswerAction();
        }
        const int row = m_shown.row;
        const int value = m_shown.values[row];
        const OptionRow &r = s_rows[row];
        // The Battle Size row: the plugin's own, nothing goes to the game.
        if (m_extra)
        {
            if (key == ScreenKey::Up)
            {
                m_extra--;
                log.push_back(m_extra == 0 ? std::string("options: back on the game's rows (Party/Box)") : std::string("options: row ") + ExtraLabel(m_extra));
                return nullptr;
            }
            if (key == ScreenKey::Down)
            {
                if (m_extra < ExtraRows())
                {
                    m_extra++;
                    log.push_back(std::string("options: row ") + ExtraLabel(m_extra));
                }
                return nullptr;     // the last row: nothing below
            }
            if (key == ScreenKey::Left || key == ScreenKey::Right)
            {
                const int next = ExtraValue(m_extra) + (key == ScreenKey::Left ? -1 : 1);
                if (next < 0 || next >= ExtraCount(m_extra))
                    return nullptr;
                if (m_extra == 1 && g_optionsSetBattleSize != nullptr)
                    g_optionsSetBattleSize((BattleSize)next);
                if (m_extra == 2 && g_optionsSetMenuSize != nullptr)
                    g_optionsSetMenuSize((MenuSize)next);
                if (m_extra == 3 && g_optionsSetRotomStyle != nullptr)
                    g_optionsSetRotomStyle(next);
                if (m_extra == ShapeRow && g_optionsSetScreenShape != nullptr)
                    g_optionsSetScreenShape(next == 1);
                if (IsLookRow(m_extra) && g_optionsSetShinyLook != nullptr)
                    g_optionsSetShinyLook(m_extra - FirstLookRow, next == 0);
                log.push_back(std::string("options: ") + ExtraLabel(m_extra) + " " + ExtraName(m_extra, next));
                return nullptr;
            }
            if (key != ScreenKey::A)
                return nullptr;     // B: not captured (the game's)
        }
        else if (key == ScreenKey::Down && row == OptionRows - 1 && !m_shown.dialog)
        {
            // Past the game's last row (the game would wrap to its first): Battle Size.
            m_extra = 1;
            log.push_back("options: row Battle Size");
            return nullptr;
        }
        if (key == ScreenKey::Up || key == ScreenKey::Down)
            return &ScreenPressAction(key == ScreenKey::Up ? "options-up" : "options-down", Scene(), key, 4);
        if (key == ScreenKey::Left || key == ScreenKey::Right)
        {
            // The game has no wrap; at an end nothing is pressed.
            const int next = value + (key == ScreenKey::Left ? -1 : 1);
            if (next < 0 || next >= r.count)
                return nullptr;
            return &ScreenPressAction(key == ScreenKey::Left ? "options-left" : "options-right", Scene(), key, 4);
        }
        if (key == ScreenKey::A)
        {
            m_confirming = true;
            log.push_back("options: confirm: " + DescribeOptions(m_shown.values));
            return &ConfirmAction();
        }
        return nullptr;
    }

    void OptionsScreen::ActionDone(std::vector<std::string> &log)
    {
        (void)log;
        // The confirm action ends early only when the field shows (then the
        // screen goes away); if it timed out, the next reading says so.
        if (m_confirming)
        {
            m_confirmEnded = true;
            m_candidateCount = 0;
        }
    }

    // Taps (phones, Mac): a row's label picks the row; the left / right half of its value strip
    // also turns the value that way. Another row: the cursor walks there with the game's Up /
    // Down, one press per settled reading (PendingKey), then the value key.
    u32 OptionsScreen::Tap(s32 x, s32 y, std::vector<std::string> &log)
    {
        if (!TakesTaps())
            return 0;
        const UI::Rect area = OptionsArea;
        const s32 pitch = 23, rowH = 21, split = 168;   // seven rows in view of the game's five and our three
        const int cur0 = m_extra ? OptionRows + m_extra - 1 : (m_shown.row < 0 ? 0 : m_shown.row);
        const int top = TopRow(cur0);
        const s32 slot = (y - (area.y + 6)) / pitch;
        const s32 row = top + slot;
        if (y < area.y + 6 || slot < 0 || slot >= VisibleRows || row > TotalRows() - 1 || (y - (area.y + 6)) % pitch >= rowH)
            return 0;
        const UI::Rect r = { area.x + 6, area.y + 6 + slot * pitch, area.w - 12, rowH };
        if (x < r.x || x >= r.Right())
            return 0;
        u32 key = 0;
        if (x >= r.x + split)
            key = x < r.x + split + (r.w - split) / 2 ? ScreenKey::Left : ScreenKey::Right;
        log.push_back(std::string("options: tap on row ") + std::to_string((int)row)
                      + (key == ScreenKey::Left ? " (left)" : key == ScreenKey::Right ? " (right)" : ""));
        const int cur = m_extra ? OptionRows + m_extra - 1 : m_shown.row;
        if (row == cur)
        {
            m_tapRow = -1;
            return key;
        }
        m_tapRow = (int)row;
        m_tapKey = key;
        return 0;
    }

    u32 OptionsScreen::PendingKey(void)
    {
        if (m_tapRow < 0 || !TakesTaps())
            return 0;
        // Settled: the latest reading has held and is the one shown.
        if (m_candidateCount < StableSamples + 2 || !SameShown(m_candidate, m_shown))
            return 0;
        const int cur = m_extra ? OptionRows + m_extra - 1 : m_shown.row;
        if (cur < m_tapRow) return ScreenKey::Down;
        if (cur > m_tapRow) return ScreenKey::Up;
        m_tapRow = -1;
        const u32 key = m_tapKey;
        m_tapKey = 0;
        return key;
    }

    u32 OptionsScreen::DrawKey(void) const
    {
        u32 key = (u32)(m_shown.row + 1) | (m_confirming ? 0x80u : 0u) | (m_shown.valid ? 0x40u : 0u)
                  | (m_shown.dialog ? 0x100u : 0u) | (m_shown.choice == 1 ? 0x200u : 0u);
        for (int i = 0; i < OptionRows; i++)
            key = key * 5 + (u32)(m_shown.values[i] + 1);
        for (char c : m_desc1 + "|" + m_desc2)
            key = key * 31 + (u8)c;
        key = key * 7 + (u32)m_extra * 3u + (u32)BattleSizeValue();
        key = key * 5 + (u32)MenuSizeValue();
        key = key * 3 + (u32)RotomValue();
        for (int look = 0; look < LookRows; look++)
            key = key * 3 + (u32)LookValue(FirstLookRow + look);
        key = key * 3 + (u32)ShapeValue() + (UI::Record::HostFollowsAspect() ? 1u : 0u) * 7u;
        return key;
    }

    // The game's value arrow: blue on the cursor's row, grey elsewhere,
    // with a dark edge; `left` points left.
    static void DrawValueArrow(UI::Canvas &canvas, s32 x, s32 centerY, bool left, bool active)
    {
        const UI::Color edge = UI::Rgb(0x24, 0x21, 0x21);
        const UI::Color fill = active ? UI::Rgb(0x00, 0x77, 0xEE) : UI::Rgb(0x9E, 0x9E, 0x9E);
        const float y = (float)centerY + 0.5f, x0 = (float)x, x1 = (float)x + 11;
        const float tip = left ? x0 : x1, base = left ? x1 : x0;
        canvas.FillTriangle(base, y - 7.5f, tip + (left ? -1.f : 1.f), y, base, y + 7.5f, edge);
        canvas.FillTriangle(base + (left ? -1.f : 1.f), y - 6, tip + (left ? 1.f : -1.f), y, base + (left ? -1.f : 1.f), y + 6, fill);
    }

    void OptionsScreen::Draw(UI::Canvas &canvas) const
    {
        using namespace UI::Theme;
        const UI::Rect area = OptionsArea;
        DrawWaterBackground(canvas, area);

        // The game's rows: a menu option pill with the label at the left
        // and a light value strip on the right half, the value between its
        // arrows; the cursor marks the row.
        // Seven rows (the game's five, Battle Size and Menu Size) and the description above the prompts.
        const s32 pitch = 23, rowH = 21, split = 168;
        // HD: a darker value strip in the navy row, white text; the game's light strip otherwise.
        const bool hd = Modern(canvas);
        const UI::Color strip = hd ? UI::Rgb(0x0E, 0x1B, 0x2E, 0xB0) : UI::Rgb(0xD6, 0xFF, 0xFF);
        const UI::Color divider = hd ? UI::Rgb(0x34, 0x4A, 0x6C) : UI::Rgb(0x64, 0x77, 0x77);
        const int cur = m_extra ? OptionRows + m_extra - 1 : (m_shown.row < 0 ? 0 : m_shown.row);
        const int top = TopRow(cur);
        // The scroll bar: a slim track at the right, its thumb the part in view.
        {
            const s32 trackY = area.y + 6, trackH = VisibleRows * pitch - (pitch - rowH);
            const UI::Rect track = { area.Right() - 5, trackY, 3, trackH };
            canvas.Group(79);
            canvas.FillRoundRect(track, 1, UI::Rgb(0xFF, 0xFF, 0xFF, 0x30));
            const s32 thumbH = trackH * VisibleRows / TotalRows(), thumbY = trackY + (trackH - thumbH) * top / (TotalRows() - VisibleRows);
            canvas.FillRoundRect(UI::Rect{ track.x, thumbY, 3, thumbH }, 1, UI::Rgb(0xFF, 0xFF, 0xFF, 0xB0));
        }
        for (int row = top; row < top + VisibleRows && row < TotalRows(); row++)
        {
            const UI::Rect r = { area.x + 6, area.y + 6 + (row - top) * pitch, area.w - 12, rowH };
            if (row >= OptionRows)
            {
                // Stars Deluxe's own rows: Battle Size, Menu Size, Rotom.
                const int extra = row - OptionRows + 1;
                const bool on = m_extra == extra && !m_confirming && !m_shown.dialog;
                canvas.Group((u16)(80 + row));
                DrawRowBackground(canvas, r, RowKind::Option);
                const UI::Rect s = { r.x + split, r.y + 2, r.w - split - 3, r.h - 4 };
                canvas.FillRoundRect(s, RowRadius - 4, strip);
                canvas.VLine(s.x, s.y, s.h, divider);
                TextStyle text;
                text.color = hd ? WindowText : OptionText;
                DrawText(canvas, ShownExtraLabel(extra), UI::Rect{ r.x + RowTextInset + 2, r.y + 1, split - RowTextInset - 6, r.h - 4 }, text);
                const int v = ExtraValue(extra);
                text.align = UI::Align::Center;
                DrawText(canvas, ShownExtraName(extra, v), UI::Inset(s, 22, 0, 22, 0), text);
                const s32 cy = s.y + s.h / 2;
                if (v > 0)
                    DrawValueArrow(canvas, s.x + 6, cy, true, on);
                if (v < ExtraCount(extra) - 1)
                    DrawValueArrow(canvas, s.Right() - 17, cy, false, on);
                if (on)
                {
                    DrawSelectionFrame(canvas, r, std::min(RowRadius, r.h / 2));
                    DrawSelectionCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
                }
                continue;
            }
            const bool selected = row == m_shown.row && !m_confirming && !m_shown.dialog && !m_extra;
            canvas.Group((u16)(80 + row));   // the rows come in one after another
            DrawRowBackground(canvas, r, RowKind::Option);
            const UI::Rect s = { r.x + split, r.y + 2, r.w - split - 3, r.h - 4 };
            canvas.FillRoundRect(s, RowRadius - 4, strip);
            canvas.VLine(s.x, s.y, s.h, divider);

            TextStyle text;
            text.color = hd ? WindowText : OptionText;
            DrawText(canvas, ShownRowLabel(row), UI::Rect{ r.x + RowTextInset + 2, r.y + 2, split - RowTextInset - 6, r.h - 6 }, text);
            const int v = m_shown.values[row];
            text.align = UI::Align::Center;
            DrawText(canvas, ShownRowValue(row, v), UI::Inset(s, 22, 0, 22, 0), text);
            const s32 cy = s.y + s.h / 2;
            if (v > 0)
                DrawValueArrow(canvas, s.x + 6, cy, true, selected);
            if (v >= 0 && v < s_rows[row].count - 1)
                DrawValueArrow(canvas, s.Right() - 17, cy, false, selected);
            if (selected)
            {
                DrawSelectionFrame(canvas, r, std::min(RowRadius, r.h / 2));
                DrawSelectionCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
            }
        }
        canvas.Group(0);

        // The row's description (the game's own box sits under the area): an HD window under the list.
        const int sizeNow = ExtraValue(m_extra) < ExtraCount(m_extra) ? ExtraValue(m_extra) : 0;
        std::string desc1 = m_desc1, desc2 = m_desc2;
        if (m_extra)
        {
            const std::string d = ExtraDescription(m_extra, sizeNow);
            const size_t cut = d.find('\n');
            desc1 = d.substr(0, cut);
            desc2 = cut == std::string::npos ? std::string() : d.substr(cut + 1);
        }
        if (!m_shown.dialog && !(desc1.empty() && desc2.empty()))
        {
            const s32 boxTop = area.y + 6 + VisibleRows * pitch + 1;
            const UI::Rect box = { area.x + 6, boxTop, area.w - 12, 2 * LineHeight(TextSize::Small) + 8 };
            DrawWindow(canvas, box);
            TextStyle d;
            d.size = TextSize::Small;
            d.color = hd ? UI::Rgb(0xC8, 0xD2, 0xE4) : WindowText;
            d.fit = true;
            const s32 lh = LineHeight(TextSize::Small);
            DrawText(canvas, desc1, UI::Rect{ box.x + WindowPad + 2, box.y + 4, box.w - 2 * WindowPad - 4, lh }, d);
            DrawText(canvas, desc2, UI::Rect{ box.x + WindowPad + 2, box.y + 4 + lh, box.w - 2 * WindowPad - 4, lh }, d);
        }

        if (!m_shown.dialog)
        {
            if (!m_confirming)
                DrawScreenPrompts(canvas, area, { { Button::B, TR("prompt.back", "Back", "Button hint beside B: go back. Max 10") } },
                                  { { Button::A, TR("prompt.confirm", "Confirm", "Button hint beside A: confirm. Max 10") } });
            return;
        }

        // The game's question: the list dims, the message window covers its
        // top, Yes / No pills at the right with the cursor.
        canvas.FillRect(area, UI::Rgb(0x00, 0x00, 0x00, 0x60));
        const UI::Rect below = DrawMessageWindow(canvas, UI::Inset(area, 4, 4, 4, 0), TR("options.question", "Would you like to make these changes?", "Options: the game's own question when leaving. Max 46"));
        const char *answers[2] = { TR("prompt.yes", "Yes", "Answer Yes. Max 10"), TR("prompt.no", "No", "Answer No. Max 10") };
        const s32 pillW = 124;
        for (int c = 0; c < 2; c++)
        {
            const UI::Rect pill = { area.Right() - 10 - pillW, below.y + 26 + c * 32, pillW, rowH };
            DrawRow(canvas, pill, RowKind::Option, answers[c], c == m_shown.choice && !m_confirming);
        }
        if (!m_confirming)
            DrawScreenPrompts(canvas, area, { { Button::B, TR("prompt.no", "No", "Answer No. Max 10") } },
                                  { { Button::A, TR("prompt.choose", "Choose", "Button hint beside A: choose this. Max 10") } });
    }

    std::string OptionsScreen::Status(void) const
    {
        if (!m_shown.valid)
            return "options: not read yet";
        if (m_shown.dialog)
            return std::string("options: question, cursor ") + (m_shown.choice == 0 ? "Yes" : "No") + ", list had "
                   + DescribeOptions(m_shown.values) + (m_confirming ? ", answering" : "");
        return std::string("options: row ") + s_rows[m_shown.row].label + ", " + DescribeOptions(m_shown.values)
               + (m_confirming ? ", confirming" : "");
    }
}
