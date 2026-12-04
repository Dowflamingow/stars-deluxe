#include "Screens/XMenuGrid.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "UI/Layout.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using UI::Rgb;

    // HID key bit for Y (same value as CTRPF's Key::Y): Save in the X menu.
    static const u32 XMenuKeyY = 1u << 11;

    static XMenuGameLayout s_layout;
    static u32 s_layoutVersion = 0;

    const XMenuGameLayout &XMenuCurrentLayout(void) { return s_layout; }
    u32 XMenuLayoutVersion(void) { return s_layoutVersion; }

    bool XMenuSetLayout(const XMenuGameLayout &layout)
    {
        XMenuGameLayout next = layout.read ? layout : XMenuGameLayout();
        unsigned seen = 0;
        for (u8 id : next.ids)
        {
            if (id >= 12 || (seen & (1u << id)))
            {
                next = XMenuGameLayout();
                break;
            }
            seen |= 1u << id;
        }
        next.unlocked &= 0xFFF;
        bool changed = next.read != s_layout.read || next.unlocked != s_layout.unlocked;
        for (int i = 0; i < 12; i++)
            changed = changed || next.ids[i] != s_layout.ids[i];
        if (!changed)
            return false;
        s_layout = next;
        int slots[12];
        for (int id = 0; id < 12; id++)
            slots[id] = -1;
        for (int i = 0; i < 12; i++)
            if (next.unlocked & (1u << next.ids[i]))
                slots[next.ids[i]] = i;
        ActionSetXMenuSlots(slots);
        s_layoutVersion++;
        return true;
    }

    const std::vector<XMenuEntry> &XMenuEntries(void)
    {
        // Game entry ids, then the two extras.
        // Colours: page 1 and Save measured on the game's pills
        // (docs/VISUAL-STYLE.md), the others picked to match.
        // Scenes from docs/OFFSETS.md; Quick Link and Festival Plaza stay in
        // FieldRo (the X menu just goes away).
        static std::vector<XMenuEntry> entries =
        {
            { "pokemon",           "Pokémon",     "",          -1, -1, nullptr, SceneParty,          -1, -1, 1, Rgb(0, 168, 96) },
            { "pokedex",           "Pokédex",     "",          -1, -1, nullptr, SceneDex,            -1, -1, 1, Rgb(232, 44, 64) },
            { "bag",               "Bag",         "",          -1, -1, nullptr, SceneBag,            -1, -1, 1, Rgb(244, 124, 20) },
            { "photo_album",       "Photo",       "Album",     -1, -1, nullptr, "MyAlbum",           -1, -1, 1, Rgb(224, 64, 160) },
            { "quick_link",        "Quick",       "Link",      -1, -1, nullptr, nullptr,             -1, -1, 1, Rgb(16, 72, 224) },
            { "festival_plaza",    "Festival",    "Plaza",     -1, -1, nullptr, nullptr,             -1, -1, 1, Rgb(16, 164, 170) },
            { "trainer_passport",  "Trainer",     "Passport",  -1, -1, nullptr, "TrainerPass",       -1, -1, 1, Rgb(24, 104, 232) },
            { "poke_pelago",       "Pok\xC3\xA9", "Pelago",    -1, -1, nullptr, nullptr,             -1, -1, 1, Rgb(64, 168, 64) },
            { "pokemon_refresh",   "Pokémon",     "Refresh",   -1, -1, nullptr, "Kawaigari",         -1, -1, 1, Rgb(224, 150, 20) },
            { "qr_scanner",        "QR",          "Scanner",   -1, -1, nullptr, "QRReader",          -1, -1, 1, Rgb(120, 64, 210) },
            { "battle_video",      "Battle",      "Video",     -1, -1, nullptr, "BattleVideoPlayer", -1, -1, 1, Rgb(20, 128, 224) },
            { "options",           "Options",     "",          -1, -1, nullptr, "Config",            -1, -1, 1, Rgb(206, 48, 160) },
            { "map",               "Map",         "",          -1, -1, nullptr, SceneTownMap,         0,  3, 2, Rgb(30, 150, 160) },
            { "save",              "Save",        "",          -1, -1, nullptr, nullptr,              2,  3, 2, Rgb(17, 182, 255) },
        };
        static u32 version = ~0u;
        if (version != XMenuLayoutVersion())
        {
            for (int id = 0; id < 12; id++)
            {
                XMenuEntry &e = entries[id];
                e.page = e.slot = e.col = e.row = -1;
                e.button = nullptr;
                for (int i = 0; i < 12; i++)
                    if (s_layout.ids[i] == id && (s_layout.unlocked & (1u << id)))
                    {
                        e.page = i / 6;
                        e.slot = i % 6;
                        e.col = e.page * 2 + e.slot % 2;
                        e.row = e.slot / 2;
                        e.button = ActionXMenuButton(id);
                        break;
                    }
            }
            version = XMenuLayoutVersion();
        }
        return entries;
    }

    int XMenuFind(const std::string &name)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        for (size_t i = 0; i < entries.size(); i++)
            if (name == entries[i].name)
                return (int)i;
        return -1;
    }

    int XMenuAtSlot(int page, int slot)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        for (size_t i = 0; i < entries.size(); i++)
            if (entries[i].page == page && entries[i].slot == slot && slot >= 0)
                return (int)i;
        return -1;
    }

    static volatile bool s_dock = false;

    // Not in the dock: the online entries, of no use on this device (Quick Link needs a
    // local wireless partner, the QR Scanner a camera the game cannot reach).
    static bool DockHidden(const XMenuEntry &e)
    {
        return std::strcmp(e.name, "quick_link") == 0 || std::strcmp(e.name, "qr_scanner") == 0;
    }

    bool XMenuVisible(int index)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        return index >= 0 && index < (int)entries.size() && entries[index].row >= 0
               && !(s_dock && DockHidden(entries[index]));
    }

    int XMenuCursor::Index(void) const
    {
        if (m_layoutVersion != XMenuLayoutVersion())
        {
            m_layoutVersion = XMenuLayoutVersion();
            m_gamePage = m_gameSlot = -1;
        }
        if (XMenuVisible(m_index))
            return m_index;
        for (int i = 0; i < (int)XMenuEntries().size(); i++)
            if (XMenuVisible(i))
            {
                m_index = i;
                return i;
            }
        return 0;
    }

    static bool Enabled(unsigned enabled, int i)
    {
        return XMenuVisible(i) && ((enabled >> i) & 1u) != 0;
    }

    void XMenuSetDock(bool dock) { s_dock = dock; }
    bool XMenuDocked(void) { return s_dock; }
    static UI::Rect DockArea(void);
    UI::Rect XMenuActiveArea(void) { return s_dock ? DockArea() : XMenuArea; }

    // The dock: moves go to the nearest entry on screen in that direction.
    static int DockMove(int from, int dx, int dy, unsigned enabled)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        const UI::Rect f = XMenuCellRect(from);
        const int fx = f.x + f.w / 2, fy = f.y + f.h / 2;
        int best = -1, bestScore = 0;
        for (int i = 0; i < (int)entries.size(); i++)
        {
            if (i == from || !Enabled(enabled, i))
                continue;
            const UI::Rect r = XMenuCellRect(i);
            const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
            int score;
            if (dx != 0)
            {
                if (std::abs(cy - fy) > r.h / 2 || (cx - fx) * dx <= 0)
                    continue;
                score = std::abs(cx - fx);
            }
            else
            {
                if (dy == 0 || (cy - fy) * dy <= 0)
                    continue;
                const bool overlap = r.x < f.Right() && f.x < r.Right();
                score = (overlap ? 0 : 1000) + std::abs(cy - fy) * 4 + std::abs(cx - fx);
            }
            if (best < 0 || score < bestScore)
            {
                best = i;
                bestScore = score;
            }
        }
        return best < 0 ? from : best;
    }

    int XMenuMove(int from, int dx, int dy, unsigned enabled)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        if (!XMenuVisible(from))
        {
            for (int i = 0; i < (int)entries.size(); i++)
                if (Enabled(enabled, i))
                    return i;
            return from;
        }
        if (s_dock)
            return DockMove(from, dx, dy, enabled);
        const XMenuEntry &f = entries[from];
        // Centres in half columns, so spans stay whole numbers.
        const int fx = 2 * f.col + f.span;
        int best = -1;
        int bestScore = 0;
        for (int i = 0; i < (int)entries.size(); i++)
        {
            if (i == from || !Enabled(enabled, i))
                continue;
            const XMenuEntry &c = entries[i];
            const int cx = 2 * c.col + c.span;
            int score;
            if (dx != 0)
            {
                const int d = (cx - fx) * dx;
                if (c.row != f.row || d <= 0)
                    continue;
                score = d;
            }
            else
            {
                const int d = (c.row - f.row) * dy;
                if (dy == 0 || d <= 0)
                    continue;
                const bool overlap = c.col < f.col + f.span && f.col < c.col + c.span;
                score = (overlap ? 0 : 1000) + d * 100 + std::abs(cx - fx);
            }
            if (best < 0 || score < bestScore)
            {
                best = i;
                bestScore = score;
            }
        }
        return best < 0 ? from : best;
    }

    int XMenuFlipPage(int from, int page, unsigned enabled)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        if (!XMenuVisible(from))
            return XMenuMove(from, 0, 0, enabled);
        if (entries[from].page < 0 || entries[from].page == page)
            return from;
        const XMenuEntry &f = entries[from];
        int best = -1, bestScore = 0;
        for (int i = 0; i < (int)entries.size(); i++)
        {
            const XMenuEntry &c = entries[i];
            if (c.page != page || !Enabled(enabled, i))
                continue;
            const int score = std::abs(c.slot / 2 - f.slot / 2) * 10 + std::abs(c.slot % 2 - f.slot % 2);
            if (best < 0 || score < bestScore)
            {
                best = i;
                bestScore = score;
            }
        }
        return best < 0 ? from : best;
    }

    bool XMenuCursor::FromGame(int page, int slot)
    {
        m_index = Index();
        if (page == m_gamePage && slot == m_gameSlot)
            return false;
        m_gamePage = page;
        m_gameSlot = slot;
        const int index = XMenuAtSlot(page, slot);
        if (index < 0 || index == m_index)
            return false;
        m_index = index;
        return true;
    }

    void XMenuCursor::Chosen(int index)
    {
        m_index = index;
        m_index = Index();
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        if (index >= 0 && index < (int)entries.size() && entries[index].page >= 0)
        {
            m_gamePage = entries[index].page;
            m_gameSlot = entries[index].slot;
        }
    }

    bool XMenuOpensNative(int index)
    {
        static const char *const native[] = { "options", "trainer_passport", "battle_video" };
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        if (index < 0 || index >= (int)entries.size())
            return false;
        for (const char *name : native)
            if (std::string(entries[index].name) == name)
                return true;
        return false;
    }

    static std::vector<ActionDef> MakeXMenuActions(void)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        const ActionCond menu = InScene(SceneField).With(WorldXMenu);
        const ActionCond gone = InScene(SceneField).Without(WorldXMenu);

        // Names and summaries must outlive the definitions.
        static std::vector<std::string> names, summaries;
        names.reserve(entries.size());
        summaries.reserve(entries.size());

        std::vector<ActionDef> list;
        for (const XMenuEntry &e : entries)
        {
            names.push_back(std::string("xmenu-") + e.name);
            ActionDef def = { names.back().c_str(), nullptr, menu, {} };
            std::vector<ActionStep> &s = def.steps;
            if (&e - entries.data() < 12)
            {
                s.push_back(StepXMenuEntry((int)(&e - entries.data())));
                // No re-tap: a second tap could land on the new screen.
                s.push_back(e.opens != nullptr ? StepWaitFor(InScene(e.opens), 240)
                                              : StepWaitFor(AnyScene().Without(WorldXMenu), 120));
                summaries.push_back(std::string("X menu: tap ") + e.name);
            }
            else if (std::string(e.name) == "save")
            {
                // Y opens the save dialog ("Would you like to save...?"); the
                // player answers it on the bottom screen.
                s.push_back(StepPress(XMenuKeyY));
                s.push_back(StepWaitFor(gone, 60));
                summaries.push_back("X menu: Y (save dialog)");
            }
            else
            {
                // Map: close the X menu with B (AutoPanel follows B), wait for
                // Rotom's screen, tap the map.
                s.push_back(StepPress(ActionKeyB));
                s.push_back(StepWaitFor(gone, 60));
                s.push_back(StepWait(30));
                s.push_back(StepTap("field.map"));
                s.push_back(StepWaitFor(InScene(SceneTownMap), 150).Retry(3, 1));
                summaries.push_back("B, then tap field.map");
            }
            list.push_back(def);
        }
        for (size_t i = 0; i < list.size(); i++)
            list[i].summary = summaries[i].c_str();
        return list;
    }

    const ActionDef &XMenuAction(int index)
    {
        static const std::vector<ActionDef> actions = MakeXMenuActions();
        return actions[index < 0 || index >= (int)actions.size() ? 0 : index];
    }

    const char *XMenuNativeScreen(int index)
    {
        return index >= 0 && index == XMenuFind("pokedex") ? "pokedex" : nullptr;
    }

    const ActionDef &XMenuCloseAction(void)
    {
        static const ActionDef def = {
            "xmenu-close", "X menu: B (close)", InScene(SceneField).With(WorldXMenu),
            { StepPress(ActionKeyB), StepWaitFor(InScene(SceneField).Without(WorldXMenu), 60) } };
        return def;
    }

    // --- Drawing ---

    // The game's own X menu (docs/VISUAL-STYLE.md, measured on its bottom
    // screen): a yellow sun background, lighter in the middle; entries are
    // coloured pills with a white rim and a dark line; the red arrow cursor
    // marks the selection; Save is a blue bar with the Y button. Text and
    // icons come from UI::Theme, which uses the game's font and icons once
    // they are loaded and its own shapes and the system font before.
    namespace Theme = UI::Theme;

    static constexpr UI::Color SunEdge   = Rgb(0xE2, 0xC9, 0x24);   // the background at the screen's edge
    static constexpr UI::Color SunMid    = Rgb(0xF5, 0xE5, 0x69);
    static constexpr UI::Color SunCentre = Rgb(0xFF, 0xFF, 0xC4);   // around the middle (#FFF7C4 .. #FFFFC7)
    static constexpr UI::Color SunRay    = Rgb(0xFF, 0xF4, 0x8C, 0x70);
    static constexpr UI::Color Frame     = Rgb(0xA0, 0x8B, 0x36);   // the dark gold of the sun's rings
    static constexpr UI::Color PillRim   = Rgb(0xFB, 0xFB, 0xFF);
    static constexpr UI::Color Disabled  = Rgb(0x8A, 0x86, 0x7A);

    // Grid geometry inside XMenuArea: 4 columns (a wider gap between the
    // pages), 3 rows of pills, then the bottom row and the prompts.
    static const int GridX = XMenuArea.x + 10;
    static const int GridY = XMenuArea.y + 10;
    static const int CellW = 82, CellH = 44;
    static const int ColGap = 6, PageGap = 16, RowGap = 6;
    static const int BottomGap = 8, BottomH = 30;
    static const int FooterGap = 6, FooterH = Theme::PromptHeight;
    static const int PillRadius = 14;

    static int ColX(int col)
    {
        return GridX + col * (CellW + ColGap) + (col >= 2 ? PageGap - ColGap : 0);
    }

    // The dock: two pages of 2 x 3, one above the other, then Map and Save, then prompts.
    // The same frame as the Pokemon and Bag docks, so opening either keeps the footprint.
    static const int DockX = XMenuDockArea.x + 8, DockY = XMenuDockArea.y + 6, DockColGap = 5;
    static const int DockCellW = (XMenuDockArea.w - 16 - DockColGap) / 2, DockCellH = 25, DockGap = 3, DockPageGap = 8;
    static const int DockBottomH = 22;

    // The dock packs the game's entries in its order (page 1, then page 2), two to a row,
    // with no gaps for empty slots or hidden entries: a shorter dock, more world in view.
    static int DockRank(int index, int *count = nullptr)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        int rank = -1, n = 0;
        for (int page = 0; page < 2; page++)
            for (int slot = 0; slot < 6; slot++)
            {
                const int i = XMenuAtSlot(page, slot);
                if (i < 0 || DockHidden(entries[i]))
                    continue;
                if (i == index)
                    rank = n;
                n++;
            }
        if (count != nullptr)
            *count = n;
        return rank;
    }

    static int DockBottomY(void)
    {
        int n = 0;
        DockRank(-1, &n);
        return DockY + (n + 1) / 2 * (DockCellH + DockGap) + DockPageGap - DockGap;
    }

    static UI::Rect DockRankRect(int rank)
    {
        return UI::Rect{ DockX + (rank % 2) * (DockCellW + DockColGap), DockY + (rank / 2) * (DockCellH + DockGap),
                         DockCellW, DockCellH };
    }

    static UI::Rect DockArea(void)
    {
        const int bottom = DockBottomY() + DockBottomH + 5 + FooterH + 7;
        return UI::Rect{ XMenuDockArea.x, XMenuDockArea.y, XMenuDockArea.w, std::min<int>(XMenuDockArea.h, bottom - XMenuDockArea.y) };
    }

    UI::Rect XMenuCellRect(int index)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        const XMenuEntry &e = entries[index < 0 || index >= (int)entries.size() ? 0 : index];
        if (e.row < 0)
            return UI::Rect{ 0, 0, 0, 0 };
        if (s_dock)
        {
            if (e.row < 3 && e.page >= 0)
            {
                const int rank = DockRank(index);
                return rank >= 0 ? DockRankRect(rank) : UI::Rect{ 0, 0, 0, 0 };
            }
            // Map on the left half, Save on the right.
            return UI::Rect{ DockX + (e.col >= 2 ? DockCellW + DockColGap : 0), DockBottomY(), DockCellW, DockBottomH };
        }
        const int x = ColX(e.col);
        const int w = ColX(e.col + e.span - 1) + CellW - x;
        if (e.row < 3)
            return UI::Rect{ x, GridY + e.row * (CellH + RowGap), w, CellH };
        return UI::Rect{ x, GridY + 3 * CellH + 2 * RowGap + BottomGap, w, BottomH };
    }

    static UI::Color Mix(UI::Color a, UI::Color b, int t)
    {
        return Rgb((u8)(a.r + (b.r - a.r) * t / 255), (u8)(a.g + (b.g - a.g) * t / 255),
                   (u8)(a.b + (b.b - a.b) * t / 255), a.a);
    }

    static UI::Color Alpha(UI::Color c, u8 a)
    {
        return Rgb(c.r, c.g, c.b, a);
    }

    // The sun: edge colour to a light middle in rings, with rays between.
    static void DrawBackground(UI::Canvas &canvas)
    {
        const UI::Rect a = XMenuActiveArea();
        if (Theme::Modern(canvas))
        {
            Theme::DrawSurface(canvas, a, XMenuRadius);
            return;
        }
        canvas.FillRoundRect(a, XMenuRadius, Frame);
        canvas.FillRoundRect(UI::Inset(a, 2), XMenuRadius - 2, SunEdge);
        canvas.SetClip(UI::Inset(a, 2));
        const int cx = a.x + a.w / 2, cy = a.y + a.h / 2 - 8;
        static const int Rings = 10;
        for (int i = 0; i < Rings; i++)
        {
            const int r = 176 - i * 16;
            const UI::Color c = i < Rings / 2 ? Mix(SunEdge, SunMid, 255 * (i + 1) / (Rings / 2))
                                              : Mix(SunMid, SunCentre, 255 * (i + 1 - Rings / 2) / (Rings / 2));
            canvas.FillRoundRect(UI::Rect{ cx - r, cy - r, 2 * r, 2 * r }, r, c);
        }
        // Twelve rays, as on the game's sun.
        for (int i = 0; i < 12; i += 2)
        {
            static const float Dirs[12][2] = { { 1.f, 0.f }, { .866f, .5f }, { .5f, .866f }, { 0.f, 1.f },
                                               { -.5f, .866f }, { -.866f, .5f }, { -1.f, 0.f }, { -.866f, -.5f },
                                               { -.5f, -.866f }, { 0.f, -1.f }, { .5f, -.866f }, { .866f, -.5f } };
            const float *d0 = Dirs[i], *d1 = Dirs[(i + 1) % 12];
            canvas.FillTriangle((float)cx, (float)cy, cx + d0[0] * 260, cy + d0[1] * 260, cx + d1[0] * 260,
                                cy + d1[1] * 260, SunRay);
        }
        canvas.ResetClip();
    }

    // A pill in the entry's colour: white rim, dark line, light upper half.
    static void DrawPill(UI::Canvas &canvas, const UI::Rect &r, UI::Color color)
    {
        const int radius = std::min<int>(PillRadius, r.h / 2);
        canvas.FillRoundRect(r, radius, PillRim);
        canvas.FillRoundRect(UI::Inset(r, 2), radius - 2, Mix(color, Rgb(0, 0, 0), 150));
        const UI::Rect fill = UI::Inset(r, 4);
        canvas.FillRoundRect(fill, radius - 4, Mix(color, Rgb(0, 0, 0), 30));
        canvas.FillRoundRect(UI::Rect{ fill.x + 2, fill.y + 1, fill.w - 4, fill.h / 2 }, radius - 5,
                             Mix(color, Rgb(255, 255, 255), 70));
        canvas.HLine(fill.x + radius - 4, fill.y + fill.h - 3, fill.w - 2 * (radius - 4), Mix(color, Rgb(0, 0, 0), 90));
    }

    // White capitals with a dark outline in the entry's colour, one or two
    // lines, at the game's size if they fit, else smaller. The system font
    // (no game font loaded) is wider: there, labels that don't fit in
    // capitals keep their own case.
    static void DrawLabel(UI::Canvas &canvas, const XMenuEntry &e, const UI::Rect &r, UI::Color color)
    {
        const bool two = e.line2[0] != '\0';
        const UI::Rect box = UI::Inset(r, 6, 3, 6, 4);
        Theme::TextStyle style;
        style.color = Rgb(255, 255, 255);
        style.outline = Mix(color, Rgb(0, 0, 0), 170);
        style.align = UI::Align::Center;
        std::string line1, line2;
        const auto fits = [&](bool upper, Theme::TextSize size)
        {
            line1 = upper ? Theme::Upper(e.line1) : std::string(e.line1);
            line2 = upper ? Theme::Upper(e.line2) : std::string(e.line2);
            style.size = size;
            return Theme::MeasureText(line1, size) <= box.w && Theme::MeasureText(line2, size) <= box.w
                   && (two ? 2 : 1) * Theme::LineHeight(size) <= box.h + 4;
        };
        if (!fits(true, Theme::TextSize::Body) && !fits(true, Theme::TextSize::Small)
            && !fits(false, Theme::TextSize::Body))
            fits(false, Theme::TextSize::Small);
        const int line = Theme::LineHeight(style.size);
        if (!two)
            Theme::DrawText(canvas, line1, box, style);
        else
        {
            const int top = box.y + (box.h - 2 * line) / 2;
            Theme::DrawText(canvas, line1, UI::Rect{ box.x, top, box.w, line }, style);
            Theme::DrawText(canvas, line2, UI::Rect{ box.x, top + line, box.w, line }, style);
        }
    }

    static std::string DockLabel(const XMenuEntry &e)
    {
        const std::string n = e.name;
        if (n == "trainer_passport") return "Passport";
        if (n == "pokemon_refresh")  return "Refresh";
        if (n == "poke_pelago")      return "Pok\xC3\xA9 Pelago";
        if (n == "festival_plaza")   return "Fest. Plaza";
        if (n == "photo_album")      return "Photo Album";
        if (n == "quick_link")       return "Quick Link";
        if (n == "qr_scanner")       return "QR Scanner";
        if (n == "battle_video")     return "Battle Video";
        return e.line2[0] ? std::string(e.line1) + " " + e.line2 : std::string(e.line1);
    }

    static void DrawCell(UI::Canvas &canvas, const XMenuEntry &e, const UI::Rect &r, bool selected, bool enabled,
                         bool dim)
    {
        UI::Color color = e.color;
        if (!enabled)
            color = Mix(color, Disabled, 200);
        if (Theme::Modern(canvas))
        {
            // Stars Deluxe: a glass tile with the entry's colour as a bar on its left edge.
            // The selected tile fills with sun gold and takes dark text; a tile that cannot
            // be opened is dimmer and keeps its label readable.
            const int radius = 10;
            if (selected)
            {
                // Tagged: the gold tile glides to the new choice.
                canvas.Tag(540, 110);
                canvas.FillRoundRect(r, radius, Theme::SunGold);
                canvas.FillRoundRect(UI::Rect{ r.x + 6, r.y + 7, 5, r.h - 14 }, 2, Mix(e.color, Rgb(0, 0, 0), 60));
            }
            else
            {
                canvas.FillRoundRect(r, radius, enabled ? Theme::SurfaceRaised : Rgb(0x1B, 0x2C, 0x47, 0x80));
                canvas.StrokeRoundRect(r, radius, Theme::SurfaceEdge, 1);
                canvas.FillRoundRect(UI::Rect{ r.x + 6, r.y + 7, 5, r.h - 14 }, 2, color);
            }
            Theme::TextStyle style;
            style.align = UI::Align::Center;
            style.color = selected ? Theme::ListText : enabled ? Rgb(255, 255, 255) : Rgb(0x9A, 0xA6, 0xB8);
            if (s_dock)
            {
                // One line, the short name.
                style.size = Theme::TextSize::Small;
                style.align = UI::Align::Left;
                Theme::DrawText(canvas, DockLabel(e), UI::Rect{ r.x + 15, r.y + (r.h - 15) / 2 - 1, r.w - 17, 16 }, style);
                if (std::string(e.name) == "save")
                    Theme::DrawButtonPrompt(canvas, r.Right() - 26, r.y + (r.h - Theme::PromptHeight) / 2, Theme::Button::Y, "");
                return;
            }
            const bool two = e.line2[0] != '\0';
            const UI::Rect box = UI::Inset(r, 14, 3, 6, 4);
            const std::string line1 = Theme::Upper(e.line1), line2 = Theme::Upper(e.line2);
            style.size = Theme::MeasureText(line1, Theme::TextSize::Body) <= box.w
                         && Theme::MeasureText(line2, Theme::TextSize::Body) <= box.w ? Theme::TextSize::Body : Theme::TextSize::Small;
            const int line = Theme::LineHeight(style.size);
            if (!two)
                Theme::DrawText(canvas, line1, box, style);
            else
            {
                const int top = box.y + (box.h - 2 * line) / 2;
                Theme::DrawText(canvas, line1, UI::Rect{ box.x, top, box.w, line }, style);
                Theme::DrawText(canvas, line2, UI::Rect{ box.x, top + line, box.w, line }, style);
            }
            if (std::string(e.name) == "save")
                Theme::DrawButtonPrompt(canvas, r.x + 16, r.y + (r.h - Theme::PromptHeight) / 2, Theme::Button::Y, "");
            return;
        }
        DrawPill(canvas, r, color);
        DrawLabel(canvas, e, r, color);
        // Save shows the Y button at its left end, as in the game.
        if (std::string(e.name) == "save")
            Theme::DrawButtonPrompt(canvas, r.x + 6, r.y + (r.h - Theme::PromptHeight) / 2, Theme::Button::Y, "");
        if (dim && !selected)
            canvas.FillRoundRect(r, std::min<int>(PillRadius, r.h / 2), Alpha(SunMid, 150));
        // The game marks the selected entry only with its cursor, its tip
        // just inside the pill's left end.
        if (selected)
            Theme::DrawCursor(canvas, r.x + 8, r.y + r.h / 2);
    }

    // Entry `index` opens a screen that only shows on the bottom screen (the
    // panel, L+R): a scene no native screen takes over. Party, Pok�dex, the
    // Bag and the map have their own (Screens/*), as do XMenuOpensNative's.
    static bool OpensOnBottom(int index)
    {
        const XMenuEntry &e = XMenuEntries()[index];
        const std::string name = e.name;
        return (e.opens != nullptr || name == "poke_pelago") && !XMenuOpensNative(index) && XMenuNativeScreen(index) == nullptr
               && name != "pokemon" && name != "bag" && name != "map";
    }

    // The prompts row: button chips, or one line of text in a window.
    static void DrawFooter(UI::Canvas &canvas, const UI::Rect &footer, const XMenuView &view)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        const bool valid = view.cursor >= 0 && view.cursor < (int)entries.size();
        std::string message;
        if (view.opening >= 0 && view.opening < (int)entries.size())
        {
            const XMenuEntry &e = entries[view.opening];
            message = std::string("Opening ") + e.line1 + (e.line2[0] ? " " : "") + e.line2 + "...";
        }
        else if (valid && !Enabled(view.enabled, view.cursor))
            message = "Not available here: use the bottom screen (panel)";
        if (!message.empty())
        {
            const UI::Rect window = UI::Inset(footer, 0, -3, 0, -3);
            Theme::DrawWindow(canvas, window);
            Theme::TextStyle text;
            text.size = Theme::TextSize::Small;
            text.color = Theme::WindowText;
            text.align = UI::Align::Center;
            Theme::DrawText(canvas, message, UI::Inset(window, Theme::WindowPad, 0, Theme::WindowPad, 0), text);
            return;
        }
        // In the dock (host drawing) the window comes up by itself where a screen needs it,
        // so no "(L+R)" hint.
        const bool bottom = valid && OpensOnBottom(view.cursor) && !s_dock;
        struct Chip { Theme::Button button; const char *label; };
        const Chip chips[] = { { Theme::Button::A, bottom ? "Open (L+R)" : "Open" }, { Theme::Button::B, "Close" },
                               { Theme::Button::Y, "Save" }, { Theme::Button::L, "" }, { Theme::Button::R, "Page" } };
        // The dock has no room (or need) for Y (on the Save tile) and the page keys.
        const int count = s_dock ? 2 : 5;
        int width = 0;
        for (int i = 0; i < count; i++)
            width += Theme::PromptWidth(chips[i].button, chips[i].label) + 4;
        int x = footer.x + std::max<int>(0, (footer.w - width + 4) / 2);
        for (int i = 0; i < count; i++)
            x += Theme::DrawButtonPrompt(canvas, x, footer.y, chips[i].button, chips[i].label) + (chips[i].button == Theme::Button::L ? 2 : 4);
    }

    void DrawXMenu(UI::Canvas &canvas, const XMenuView &view)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        DrawBackground(canvas);

        if (s_dock)
        {
            // Above Map and Save: a thin line across the dock.
            canvas.FillRect(UI::Rect{ DockX + 8, DockBottomY() - DockPageGap / 2 - 1, XMenuDockArea.w - 32, 1 },
                            Theme::SurfaceEdge);
        }
        else
        {
        // Between the game's two pages.
        const int divX = ColX(2) - PageGap / 2;
        canvas.VLine(divX, GridY + 4, 3 * CellH + 2 * RowGap - 8, Alpha(Frame, 140));

        // Slots the game leaves empty (page 2's last row on this save).
        for (int page = 0; page < 2; page++)
            for (int slot = 0; slot < 6; slot++)
                if (XMenuAtSlot(page, slot) < 0)
                    canvas.StrokeRoundRect(UI::Rect{ ColX(page * 2 + slot % 2), GridY + slot / 2 * (CellH + RowGap),
                                                     CellW, CellH }, PillRadius, Alpha(Frame, 120), 2);
        }

        for (int i = 0; i < (int)entries.size(); i++)
            if (i != view.cursor && XMenuVisible(i))
            {
                if (s_dock) canvas.Group((u16)(50 + i));
                DrawCell(canvas, entries[i], XMenuCellRect(i), false, Enabled(view.enabled, i), view.opening >= 0);
                if (s_dock) canvas.Group(0);
            }
        // The selected one last: its cursor reaches past the pill's left end.
        if (XMenuVisible(view.cursor))
            DrawCell(canvas, entries[view.cursor], XMenuCellRect(view.cursor), true,
                     Enabled(view.enabled, view.cursor), view.opening >= 0);

        const UI::Rect last = XMenuCellRect(XMenuFind("save"));
        if (s_dock)
            DrawFooter(canvas, UI::Rect{ DockX, last.Bottom() + 5, XMenuDockArea.w - 16, FooterH }, view);
        else
        DrawFooter(canvas, UI::Rect{ GridX, last.Bottom() + FooterGap, ColX(3) + CellW - GridX, FooterH }, view);
    }
}
