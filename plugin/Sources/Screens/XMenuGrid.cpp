#include "Screens/XMenuGrid.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <cstdlib>
#include <cstring>

#include "Lang.hpp"
#include "Settings.hpp"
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
    // Three sizes (owner, 4 Dec: Options > Menu Size, like Battle Size), right-aligned as before:
    // Medium, buttons with icon and name, 2 columns; Small, compact buttons with short names;
    // Minimal, icon buttons only, 3 columns (the chosen one's name shows in the footer).
    struct DockGeo { int w, cols, cellH, gap, colGap, bottomH; };
    static DockGeo Geo(void)
    {
        switch (GetSettings().menuSize)
        {
        case MenuSize::Small:   return DockGeo{ 148, 2, 23, 3, 4, 21 };
        case MenuSize::Minimal: return DockGeo{ 124, 3, 26, 4, 4, 21 };
        default:                return DockGeo{ 180, 2, 29, 3, 5, 24 };
        }
    }
    static bool Minimal(void) { return GetSettings().menuSize == MenuSize::Minimal; }
    static bool SmallMenu(void) { return GetSettings().menuSize == MenuSize::Small; }
    static int DockLeft(void) { return XMenuDockArea.Right() - Geo().w; }
    static int DockXf(void) { return DockLeft() + 8; }
    static const int DockY = XMenuDockArea.y + 6, DockPageGap = 8;
    static int DockCellWf(void) { const DockGeo g = Geo(); return (g.w - 16 - (g.cols - 1) * g.colGap) / g.cols; }
#define DockX DockXf()
#define DockCellW DockCellWf()
#define DockCellH (Geo().cellH)
#define DockGap (Geo().gap)
#define DockColGap (Geo().colGap)
#define DockBottomH (Geo().bottomH)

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
        const int cols = Geo().cols;
        return DockY + (n + cols - 1) / cols * (DockCellH + DockGap) + DockPageGap - DockGap;
    }

    static UI::Rect DockRankRect(int rank)
    {
        const int cols = Geo().cols;
        return UI::Rect{ DockX + (rank % cols) * (DockCellW + DockColGap), DockY + (rank / cols) * (DockCellH + DockGap),
                         DockCellW, DockCellH };
    }

    static UI::Rect DockArea(void)
    {
        const int bottom = DockBottomY() + DockBottomH + 5 + FooterH + 7;
        return UI::Rect{ DockLeft(), XMenuDockArea.y, Geo().w, std::min<int>(XMenuDockArea.h, bottom - XMenuDockArea.y) };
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
            const int half = (Geo().w - 16 - DockColGap) / 2;
            return UI::Rect{ DockX + (e.col >= 2 ? half + DockColGap : 0), DockBottomY(), half, DockBottomH };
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


    // --- Names in our menus' language (Lang.hpp) ---
    // The full name, "\n" between its two lines on a big button (the game's own names, so the
    // translations use each language's official X menu words).
    static std::string FullName(const XMenuEntry &e)
    {
        const std::string n = e.name;
        if (n == "pokemon")          return TR("xmenu.name.pokemon", "Pok\xC3\xA9mon", "X menu button, the party. Game's own word. Max 10 per line");
        if (n == "pokedex")          return TR("xmenu.name.pokedex", "Pok\xC3\xA9" "dex", "X menu button. Game's own word. Max 10 per line");
        if (n == "bag")              return TR("xmenu.name.bag", "Bag", "X menu button. Game's own word. Max 10 per line");
        if (n == "photo_album")      return TR("xmenu.name.photo_album", "Photo\nAlbum", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "quick_link")       return TR("xmenu.name.quick_link", "Quick\nLink", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "festival_plaza")   return TR("xmenu.name.festival_plaza", "Festival\nPlaza", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "trainer_passport") return TR("xmenu.name.trainer_passport", "Trainer\nPassport", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "poke_pelago")      return TR("xmenu.name.poke_pelago", "Pok\xC3\xA9\nPelago", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "pokemon_refresh")  return TR("xmenu.name.pokemon_refresh", "Pok\xC3\xA9mon\nRefresh", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "qr_scanner")       return TR("xmenu.name.qr_scanner", "QR\nScanner", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "battle_video")     return TR("xmenu.name.battle_video", "Battle\nVideo", "X menu button, two lines split by \\n. Game's own word. Max 10 per line");
        if (n == "options")          return TR("xmenu.name.options", "Options", "X menu button. Game's own word. Max 10 per line");
        if (n == "map")              return TR("xmenu.name.map", "Map", "X menu button (the island map). Max 10");
        if (n == "save")             return TR("xmenu.name.save", "Save", "X menu button (save the game); a Y badge shares the button, so keep it short. Max 7");
        return std::string(e.line1) + (e.line2[0] ? std::string("\n") + e.line2 : std::string());
    }

    static void NameLines(const XMenuEntry &e, std::string &l1, std::string &l2)
    {
        const std::string full = FullName(e);
        const size_t cut = full.find('\n');
        l1 = full.substr(0, cut);
        l2 = cut == std::string::npos ? std::string() : full.substr(cut + 1);
    }

    static std::string OneLine(const XMenuEntry &e)
    {
        std::string full = FullName(e);
        for (char &c : full) if (c == '\n') c = ' ';
        return full;
    }

    // White capitals with a dark outline in the entry's colour, one or two
    // lines, at the game's size if they fit, else smaller. The system font
    // (no game font loaded) is wider: there, labels that don't fit in
    // capitals keep their own case.
    static void DrawLabel(UI::Canvas &canvas, const XMenuEntry &e, const UI::Rect &r, UI::Color color)
    {
        std::string name1, name2;
        NameLines(e, name1, name2);
        const bool two = !name2.empty();
        const UI::Rect box = UI::Inset(r, 6, 3, 6, 4);
        Theme::TextStyle style;
        style.color = Rgb(255, 255, 255);
        style.outline = Mix(color, Rgb(0, 0, 0), 170);
        style.align = UI::Align::Center;
        std::string line1, line2;
        const auto fits = [&](bool upper, Theme::TextSize size)
        {
            line1 = upper ? Theme::Upper(name1) : name1;
            line2 = upper ? Theme::Upper(name2) : name2;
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

    // Small menu: one short word per button.
    static std::string ShortLabel(const XMenuEntry &e)
    {
        const std::string n = e.name;
        if (n == "trainer_passport") return TR("xmenu.short.trainer_passport", "Passport", "Small X menu: one short word for Trainer Passport. Max 9");
        if (n == "pokemon_refresh")  return TR("xmenu.short.pokemon_refresh", "Refresh", "Small X menu: one short word for Pokemon Refresh. Max 9");
        if (n == "poke_pelago")      return TR("xmenu.short.poke_pelago", "Pelago", "Small X menu: one short word for Poke Pelago. Max 9");
        if (n == "festival_plaza")   return TR("xmenu.short.festival_plaza", "Plaza", "Small X menu: one short word for Festival Plaza. Max 9");
        if (n == "photo_album")      return TR("xmenu.short.photo_album", "Album", "Small X menu: one short word for Photo Album. Max 9");
        if (n == "quick_link")       return TR("xmenu.short.quick_link", "Link", "Small X menu: one short word for Quick Link. Max 9");
        if (n == "qr_scanner")       return TR("xmenu.short.qr_scanner", "QR", "Small X menu: one short word for QR Scanner. Max 9");
        if (n == "battle_video")     return TR("xmenu.short.battle_video", "Video", "Small X menu: one short word for Battle Video. Max 9");
        std::string l1, l2;
        NameLines(e, l1, l2);
        return l1;
    }

    static std::string DockLabel(const XMenuEntry &e)
    {
        const std::string n = e.name;
        if (n == "trainer_passport") return TR("xmenu.dock.trainer_passport", "Passport", "X menu side dock: Trainer Passport on one line. Max 12");
        if (n == "pokemon_refresh")  return TR("xmenu.dock.pokemon_refresh", "Refresh", "X menu side dock: Pokemon Refresh on one line. Max 12");
        if (n == "poke_pelago")      return TR("xmenu.dock.poke_pelago", "Pok\xC3\xA9 Pelago", "X menu side dock: Poke Pelago on one line. Max 12");
        if (n == "festival_plaza")   return TR("xmenu.dock.festival_plaza", "Fest. Plaza", "X menu side dock: Festival Plaza on one line, abbreviated. Max 12");
        if (n == "photo_album")      return TR("xmenu.dock.photo_album", "Photo Album", "X menu side dock: Photo Album on one line. Max 12");
        if (n == "quick_link")       return TR("xmenu.dock.quick_link", "Quick Link", "X menu side dock: Quick Link on one line. Max 12");
        if (n == "qr_scanner")       return TR("xmenu.dock.qr_scanner", "QR Scanner", "X menu side dock: QR Scanner on one line. Max 12");
        if (n == "battle_video")     return TR("xmenu.dock.battle_video", "Battle Video", "X menu side dock: Battle Video on one line. Max 12");
        return OneLine(e);
    }

    // --- Stars Deluxe X menu buttons (owner, 4 Dec: "each option ... with a button image",
    // bright Alola pills like the reference): the entry's colour as a glossy raised pill, a
    // monstera leaf tucked in at its left end, a white icon, the label in white. ---

    // A rounded rect as one smooth outline (float corners, unlike FillRoundRect's whole pixels).
    static void RoundPath(UI::Canvas &canvas, float x, float y, float w, float h, float rad, UI::Color c)
    {
        rad = std::min(rad, std::min(w, h) / 2);
        float xy[2 * 40];
        int n = 0;
        const int steps = rad < 3 ? 2 : rad < 9 ? 5 : 9;
        const float cx[4] = { x + w - rad, x + rad, x + rad, x + w - rad }, cy[4] = { y + rad, y + rad, y + h - rad, y + h - rad };
        for (int k = 0; k < 4; k++)
            for (int i = 0; i <= steps; i++)
            {
                const float a = -1.5707963f * (k + (float)i / steps);
                xy[2 * n] = cx[k] + std::cos(a) * rad;
                xy[2 * n + 1] = cy[k] + std::sin(a) * rad;
                n++;
            }
        canvas.FillPath(xy, n, c);
    }

    // A ring: the outer circle one way round, the inner the other (the hole stays open).
    static void Ring(UI::Canvas &canvas, float cx, float cy, float r, float width, UI::Color c)
    {
        const int N = std::max(16, std::min(36, (int)(r * 3)));
        float xy[2 * (2 * 36 + 2)];
        int n = 0;
        for (int i = 0; i <= N; i++, n++)
        {
            const float a = 6.2831853f * i / N;
            xy[2 * n] = cx + std::cos(a) * r;
            xy[2 * n + 1] = cy + std::sin(a) * r;
        }
        for (int i = N; i >= 0; i--, n++)
        {
            const float a = 6.2831853f * i / N;
            xy[2 * n] = cx + std::cos(a) * (r - width);
            xy[2 * n + 1] = cy + std::sin(a) * (r - width);
        }
        canvas.FillPath(xy, n, c);
    }

    static void Poly(UI::Canvas &canvas, std::initializer_list<float> pts, float cx, float cy, float s, UI::Color c)
    {
        float xy[64];
        int n = 0;
        for (auto it = pts.begin(); it != pts.end() && n < 32; it += 2, n++)
        {
            xy[2 * n] = cx + *it * s;
            xy[2 * n + 1] = cy + *(it + 1) * s;
        }
        canvas.FillPath(xy, n, c);
    }

    // The entry's icon in `ink`, centred at (cx, cy), about 2s across; `cut` is the pill's own
    // colour, for the openings in it.
    void XMenuDrawIcon(UI::Canvas &canvas, const std::string &name, float cx, float cy, float s, UI::Color ink, UI::Color cut)
    {
        const float w = std::max(1.2f, s * 0.2f);
        if (name == "pokemon")
        {
            // A ball: the rim, the top half filled, the band and the button.
            float xy[2 * 26];
            for (int i = 0; i <= 24; i++)
            {
                const float a = 3.1415926f + 3.1415926f * i / 24;
                xy[2 * i] = cx + std::cos(a) * s;
                xy[2 * i + 1] = cy + std::sin(a) * s;
            }
            canvas.FillPath(xy, 25, ink);
            Ring(canvas, cx, cy, s, w, ink);
            RoundPath(canvas, cx - s, cy - w * 0.75f, 2 * s, w * 1.5f, 0, cut);
            Theme::FillCircle(canvas, cx, cy, s * 0.38f, cut);
            Ring(canvas, cx, cy, s * 0.34f, w, ink);
        }
        else if (name == "pokedex")
        {
            // A handheld dex: the body, its screen and the lens.
            RoundPath(canvas, cx - s * 0.75f, cy - s, s * 1.5f, s * 2, s * 0.3f, ink);
            RoundPath(canvas, cx - s * 0.5f, cy - s * 0.25f, s, s * 0.95f, s * 0.12f, cut);
            Theme::FillCircle(canvas, cx - s * 0.28f, cy - s * 0.6f, s * 0.2f, cut);
            Theme::FillCircle(canvas, cx + s * 0.22f, cy - s * 0.6f, s * 0.1f, cut);
        }
        else if (name == "bag")
        {
            // A satchel: the handle, the body and its flap.
            Ring(canvas, cx, cy - s * 0.45f, s * 0.5f, w, ink);
            RoundPath(canvas, cx - s, cy - s * 0.45f, s * 2, s * 1.4f, s * 0.35f, ink);
            RoundPath(canvas, cx - s * 0.7f, cy - s * 0.1f, s * 1.4f, w, w / 2, cut);
            RoundPath(canvas, cx - s * 0.18f, cy - s * 0.1f, s * 0.36f, s * 0.42f, s * 0.08f, cut);
        }
        else if (name == "photo_album")
        {
            // A camera: the body, the bump and the lens.
            RoundPath(canvas, cx - s * 0.4f, cy - s * 0.85f, s * 0.8f, s * 0.5f, s * 0.12f, ink);
            RoundPath(canvas, cx - s, cy - s * 0.55f, s * 2, s * 1.45f, s * 0.3f, ink);
            Theme::FillCircle(canvas, cx, cy + s * 0.15f, s * 0.48f, cut);
            Theme::FillCircle(canvas, cx, cy + s * 0.15f, s * 0.28f, ink);
        }
        else if (name == "festival_plaza")
        {
            // A festival tent: the roof, the walls, the door and a pennant.
            Poly(canvas, { 0.0f, -0.72f, 1.0f, 0.0f, -1.0f, 0.0f }, cx, cy, s, ink);
            RoundPath(canvas, cx - s * 0.8f, cy - s * 0.05f, s * 1.6f, s * 0.95f, s * 0.08f, ink);
            Poly(canvas, { 0.0f, 0.05f, 0.32f, 0.9f, -0.32f, 0.9f }, cx, cy, s, cut);
            canvas.Line(cx, cy - s * 0.7f, cx, cy - s, std::max(1.0f, w * 0.7f), ink);
            Poly(canvas, { 0.0f, -1.05f, 0.55f, -0.92f, 0.0f, -0.78f }, cx, cy, s, ink);
        }
        else if (name == "trainer_passport")
        {
            // An ID card: a portrait and two lines.
            RoundPath(canvas, cx - s, cy - s * 0.72f, s * 2, s * 1.44f, s * 0.22f, ink);
            Theme::FillCircle(canvas, cx - s * 0.45f, cy - s * 0.18f, s * 0.24f, cut);
            Poly(canvas, { -0.85f, 0.5f, -0.75f, 0.15f, -0.45f, 0.05f, -0.15f, 0.15f, -0.05f, 0.5f }, cx, cy, s, cut);
            RoundPath(canvas, cx + s * 0.05f, cy - s * 0.3f, s * 0.75f, w, w / 2, cut);
            RoundPath(canvas, cx + s * 0.05f, cy + s * 0.12f, s * 0.55f, w, w / 2, cut);
        }
        else if (name == "poke_pelago")
        {
            // A sprout (owner, 4 Dec): two leaves on a short stem, rising from a seed mound.
            const auto leaf = [&](float bx, float by, float tx, float ty, float bulge) {
                // A lens from base to tip, wider on one side, as one smooth outline.
                float xy[2 * 26];
                const float dx = tx - bx, dy = ty - by, nx = -dy, ny = dx;
                for (int i = 0; i <= 12; i++)
                {
                    const float t = i / 12.0f, b = std::sin(3.1415926f * t) * bulge;
                    xy[2 * i] = bx + dx * t + nx * b;
                    xy[2 * i + 1] = by + dy * t + ny * b;
                }
                for (int i = 1; i < 12; i++)
                {
                    const float t = 1.0f - i / 12.0f, b = std::sin(3.1415926f * t) * bulge * 0.35f;
                    xy[2 * (12 + i)] = bx + dx * t - nx * b;
                    xy[2 * (12 + i) + 1] = by + dy * t - ny * b;
                }
                canvas.FillPath(xy, 24, ink);
            };
            // The mound.
            float xy[2 * 18];
            for (int i = 0; i <= 16; i++)
            {
                const float a = 3.1415926f + 3.1415926f * i / 16;
                xy[2 * i] = cx + std::cos(a) * s * 0.78f;
                xy[2 * i + 1] = cy + s * 0.95f + std::sin(a) * s * 0.36f;
            }
            canvas.FillPath(xy, 17, ink);
            // The stem, then a leaf to each side, the right one larger.
            canvas.Line(cx, cy + s * 0.7f, cx, cy - s * 0.05f, std::max(1.2f, w), ink);
            leaf(cx, cy - s * 0.02f, cx - s * 0.88f, cy - s * 0.52f, 0.30f);
            leaf(cx, cy - s * 0.02f, cx + s * 0.95f, cy - s * 0.85f, -0.30f);
        }
        else if (name == "pokemon_refresh")
        {
            // A heart.
            float xy[2 * 48];
            for (int i = 0; i < 48; i++)
            {
                const float t = 6.2831853f * i / 48, st = std::sin(t);
                xy[2 * i] = cx + s * 0.062f * 16 * st * st * st;
                xy[2 * i + 1] = cy - s * 0.062f * (13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t)) - s * 0.1f;
            }
            canvas.FillPath(xy, 48, ink);
        }
        else if (name == "battle_video")
        {
            // A screen with the play mark.
            RoundPath(canvas, cx - s, cy - s * 0.75f, s * 2, s * 1.5f, s * 0.3f, ink);
            Poly(canvas, { -0.28f, -0.42f, 0.45f, 0.0f, -0.28f, 0.42f }, cx, cy, s, cut);
        }
        else if (name == "options")
        {
            // A gear.
            static const int Teeth = 8;
            float xy[2 * Teeth * 4];
            for (int k = 0, n = 0; k < Teeth; k++)
            {
                const float a = 6.2831853f * k / Teeth, h = 0.2f;
                const float rs[4] = { 0.72f, 1.0f, 1.0f, 0.72f }, as[4] = { a - 0.39f + 0.06f, a - h, a + h, a + 0.39f - 0.06f };
                for (int j = 0; j < 4; j++, n++)
                {
                    xy[2 * n] = cx + std::cos(as[j]) * rs[j] * s;
                    xy[2 * n + 1] = cy + std::sin(as[j]) * rs[j] * s;
                }
            }
            canvas.FillPath(xy, Teeth * 4, ink);
            Theme::FillCircle(canvas, cx, cy, s * 0.3f, cut);
        }
        else if (name == "map")
        {
            // A map pin.
            float xy[2 * 40];
            int n = 0;
            for (int i = 0; i <= 32; i++, n++)
            {
                const float a = 2.4f + (6.2831853f - 1.6f) * i / 32 + 0.0f;
                xy[2 * n] = cx + std::cos(a + 0.0f) * s * 0.68f;
                xy[2 * n + 1] = cy - s * 0.3f + std::sin(a) * s * 0.68f;
            }
            xy[2 * n] = cx;
            xy[2 * n + 1] = cy + s;
            n++;
            canvas.FillPath(xy, n, ink);
            Theme::FillCircle(canvas, cx, cy - s * 0.3f, s * 0.26f, cut);
        }
        else if (name == "save")
        {
            // A notebook with a pen line.
            RoundPath(canvas, cx - s * 0.8f, cy - s, s * 1.6f, s * 2, s * 0.22f, ink);
            for (int i = 0; i < 3; i++)
                RoundPath(canvas, cx - s * 0.45f, cy - s * 0.5f + i * s * 0.42f, s * 0.9f, w, w / 2, cut);
        }
        else if (name == "fight")
        {
            // A lightning bolt.
            Poly(canvas, { 0.2f, -1.0f, -0.62f, 0.12f, -0.06f, 0.12f, -0.26f, 1.0f, 0.62f, -0.18f, 0.06f, -0.18f, 0.3f, -1.0f },
                 cx, cy, s, ink);
        }
        else if (name == "run")
        {
            // Two chevrons pointing away.
            for (int k = 0; k < 2; k++)
            {
                const float o = k == 0 ? -0.42f : 0.38f;
                Poly(canvas, { o - 0.5f, -0.78f, o - 0.08f, -0.78f, o + 0.42f, 0.0f, o - 0.08f, 0.78f, o - 0.5f, 0.78f, o, 0.0f },
                     cx, cy, s, ink);
            }
        }
        else if (name == "quick_link")
        {
            Ring(canvas, cx - s * 0.35f, cy, s * 0.6f, w, ink);
            Ring(canvas, cx + s * 0.35f, cy, s * 0.6f, w, ink);
        }
        else if (name == "qr_scanner")
        {
            const float q = s * 0.8f;
            for (int k = 0; k < 3; k++)
            {
                const float x = k == 1 ? cx + s * 0.1f : cx - s, y = k == 2 ? cy + s * 0.1f : cy - s;
                RoundPath(canvas, x, y, q * 1.1f, q * 1.1f, s * 0.12f, ink);
                RoundPath(canvas, x + q * 0.3f, y + q * 0.3f, q * 0.5f, q * 0.5f, 0, cut);
            }
            RoundPath(canvas, cx + s * 0.35f, cy + s * 0.35f, s * 0.6f, s * 0.6f, s * 0.1f, ink);
        }
    }

    // One X menu button. Selected: a gold ring (it glides between buttons) and a brighter pill.
    static void DrawAlolaButton(UI::Canvas &canvas, const XMenuEntry &e, const UI::Rect &r, bool selected, bool enabled)
    {
        const std::string name = e.name;
        const UI::Color base = enabled ? e.color : Mix(e.color, Rgb(0x6E, 0x7A, 0x8C), 210);
        const float rad = r.h / 2.0f;
        Theme::DrawAlolaPill(canvas, r, e.color, selected, enabled, 540);
        // The icon: at the left end, or centred on Minimal's icon buttons.
        const bool minimal = s_dock && Minimal(), iconOnly = minimal && name != "save";
        const float s = std::min(r.h * (iconOnly ? 0.33f : 0.3f), 8.0f) * (r.h >= 36 ? 1.35f : 1.0f);
        const float ix = iconOnly ? r.x + r.w / 2.0f : r.x + rad + 2.0f, iy = r.y + r.h / 2.0f;
        const UI::Color ink = enabled ? Rgb(255, 255, 255) : Rgb(0xDD, 0xE2, 0xEA);
        XMenuDrawIcon(canvas, name, ix, iy, s, ink, Mix(base, Rgb(0, 0, 0), 25));
        // The label, white with an outline in the pill's dark tone; two lines if one is too wide.
        const int textX = (int)(ix + s + 5);
        const bool save = name == "save";
        if (minimal)
        {
            // Icons only; Save keeps its Y badge, inside the round right end.
            if (save)
            {
                const int badgeD = r.h - 8;
                const float bc = r.Right() - rad, br = badgeD / 2.0f;
                Theme::FillCircle(canvas, bc, iy, br + 1.0f, Rgb(255, 255, 255, 0xE0));
                Theme::FillCircle(canvas, bc, iy, br, Rgb(0x10, 0x16, 0x22));
                Theme::TextStyle y;
                y.size = Theme::TextSize::Small;
                y.align = UI::Align::Center;
                y.color = Rgb(255, 255, 255);
                y.fit = true;
                y.maxHeight = badgeD - 4;
                Theme::DrawText(canvas, "Y", UI::Rect{ (int)(bc - br), (int)(iy - br) + 2, badgeD, badgeD - 4 }, y);
            }
            return;
        }
        // The label keeps clear of the round right end (and of Save's Y badge).
        const int badgeD = r.h - 8;
        const UI::Rect box{ textX, r.y, r.Right() - textX - (save ? badgeD + 8 : (int)(rad * 0.55f) + 2), r.h };
        Theme::TextStyle style;
        style.size = r.h >= 36 ? Theme::TextSize::Body : Theme::TextSize::Small;
        style.align = UI::Align::Left;
        style.color = ink;
        style.outline = Mix(base, Rgb(0, 0, 0), 150);
        style.fit = true;
        const bool small = s_dock && SmallMenu();
        std::string name1, name2;
        NameLines(e, name1, name2);
        const std::string one = small ? ShortLabel(e) : s_dock ? DockLabel(e) : OneLine(e);
        const int line = Theme::LineHeight(style.size);
        if (small || Theme::MeasureText(one, style.size) <= box.w || name2.empty())
        {
            // One line, never taller than the pill less a margin.
            const int h = std::min<int>(line, r.h - 8);
            style.maxHeight = h;
            if (small)
            {
                // One size for every button: each label shrunk on its own made "Bag" and "Album"
                // bigger than "Pokemon" and "Options" beside them. The longest label sets it.
                float ratio = 1.0f;
                for (const XMenuEntry &o : XMenuEntries())
                {
                    const std::string label = ShortLabel(o);
                    const int w = r.Right() - textX - (std::string(o.name) == "save" ? badgeD + 8 : (int)(rad * 0.55f) + 2);
                    const int m = Theme::MeasureText(label, style.size);
                    if (m > 0 && w > 0)
                        ratio = std::min(ratio, (float)w / (float)m);
                }
                style.maxHeight = std::max<int>(8, std::min<int>(h, (int)(line * ratio)));
            }
            Theme::DrawText(canvas, one, UI::Rect{ box.x, r.y + (r.h - h) / 2, box.w, h }, style);
        }
        else
        {
            // Two compact lines, 3 px clear of the rim top and bottom (owner: Poke Pelago stuck out).
            std::string l1 = name1, l2 = name2;
            if (name == "festival_plaza" && s_dock) l1 = TR("xmenu.dock.festival_plaza_line1", "Fest.", "X menu side dock, first of two lines for Festival Plaza, abbreviated. Max 6");
            const int h = std::min<int>(line, (r.h - 6) / 2);
            const int t = r.y + (r.h - 2 * h) / 2;
            style.maxHeight = h;
            Theme::DrawText(canvas, l1, UI::Rect{ box.x, t, box.w, h }, style);
            Theme::DrawText(canvas, l2, UI::Rect{ box.x, t + h, box.w, h }, style);
        }
        if (save)
        {
            // Save's Y badge, wholly inside the pill's round right end (owner: the Y stuck out).
            const float bc = r.Right() - rad, br = badgeD / 2.0f;
            Theme::FillCircle(canvas, bc, iy, br + 1.0f, Rgb(255, 255, 255, 0xE0));
            Theme::FillCircle(canvas, bc, iy, br, Rgb(0x10, 0x16, 0x22));
            Theme::TextStyle y;
            y.size = Theme::TextSize::Small;
            y.align = UI::Align::Center;
            y.color = Rgb(255, 255, 255);
            y.fit = true;
            y.maxHeight = badgeD - 4;
            Theme::DrawText(canvas, "Y", UI::Rect{ (int)(bc - br), (int)(iy - br) + 2, badgeD, badgeD - 4 }, y);
        }
    }

    static void DrawCell(UI::Canvas &canvas, const XMenuEntry &e, const UI::Rect &r, bool selected, bool enabled,
                         bool dim)
    {
        UI::Color color = e.color;
        if (!enabled)
            color = Mix(color, Disabled, 200);
        if (Theme::Modern(canvas))
        {
            DrawAlolaButton(canvas, e, r, selected, enabled);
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
            message = Lang::Fill(TR("xmenu.opening", "Opening {name}...", "X menu footer while a screen opens; {name} is an X menu entry. Max 30"),
                                 { { "name", OneLine(e) } });
        }
        else if (valid && !Enabled(view.enabled, view.cursor))
            message = TR("xmenu.not_here", "Not available here: use the bottom screen (panel)", "X menu footer for an entry our menu can't open here. Max 52");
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
        const Chip chips[] = { { Theme::Button::A, bottom ? TR("xmenu.prompt.open_lr", "Open (L+R)", "X menu button hint beside A; L+R is the key combo, keep it. Max 12")
                                                          : TR("xmenu.prompt.open", "Open", "X menu button hint beside A. Max 10") },
                               { Theme::Button::B, TR("prompt.close", "Close", "Button hint beside B: close this menu. Max 10") },
                               { Theme::Button::Y, TR("xmenu.prompt.save", "Save", "X menu button hint beside Y: save the game. Max 10") },
                               { Theme::Button::L, "" }, { Theme::Button::R, TR("xmenu.prompt.page", "Page", "X menu button hint beside R: next page of buttons. Max 10") } };
        // The dock has no room (or need) for Y (on the Save tile) and the page keys.
        const int count = s_dock ? 2 : 5;
        if (s_dock && Minimal())
        {
            // Minimal: the chosen entry's name at the left, bare A and B badges at the right.
            const int bW = Theme::PromptWidth(Theme::Button::B, ""), aW = Theme::PromptWidth(Theme::Button::A, "");
            int x = footer.Right() - bW;
            Theme::DrawButtonPrompt(canvas, x, footer.y, Theme::Button::B, "");
            x -= aW + 4;
            Theme::DrawButtonPrompt(canvas, x, footer.y, Theme::Button::A, "");
            if (valid)
            {
                Theme::TextStyle t;
                t.size = Theme::TextSize::Small;
                t.color = Rgb(255, 255, 255);
                t.outline = Rgb(0x05, 0x0C, 0x18, 0xC0);
                t.fit = true;
                Theme::DrawText(canvas, DockLabel(entries[view.cursor]), UI::Rect{ footer.x + 2, footer.y + 2, x - 6 - footer.x, Theme::PromptHeight - 4 }, t);
            }
            return;
        }
        int width = 0;
        for (int i = 0; i < count; i++)
            width += Theme::PromptWidth(chips[i].button, chips[i].label) + (s_dock ? 7 : 4);
        int x = footer.x + std::max<int>(0, (footer.w - width + 4) / 2);
        for (int i = 0; i < count; i++)
            x += Theme::DrawButtonPrompt(canvas, x, footer.y, chips[i].button, chips[i].label) + (chips[i].button == Theme::Button::L ? 2 : s_dock ? 7 : 4);
    }

    void DrawXMenu(UI::Canvas &canvas, const XMenuView &view)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        DrawBackground(canvas);

        if (s_dock)
        {
            // Above Map and Save: a thin line across the dock.
            canvas.FillRect(UI::Rect{ DockX + 8, DockBottomY() - DockPageGap / 2 - 1, Geo().w - 32, 1 },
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
        // The selected one last: its cursor reaches past the pill's left end. In its own group
        // too: a button outside its group while selected came back as a "new" group when the
        // cursor left it, and the host played the opening slide-and-fade on it (the buttons
        // blinked at every move, testers, 5 Dec).
        if (XMenuVisible(view.cursor))
        {
            if (s_dock) canvas.Group((u16)(50 + view.cursor));
            DrawCell(canvas, entries[view.cursor], XMenuCellRect(view.cursor), true,
                     Enabled(view.enabled, view.cursor), view.opening >= 0);
            if (s_dock) canvas.Group(0);
        }

        const UI::Rect last = XMenuCellRect(XMenuFind("save"));
        if (s_dock)
            DrawFooter(canvas, UI::Rect{ DockX, last.Bottom() + 5, Geo().w - 16, FooterH }, view);
        else
        DrawFooter(canvas, UI::Rect{ GridX, last.Bottom() + FooterGap, ColX(3) + CellW - GridX, FooterH }, view);
    }
#undef DockX
#undef DockCellW
#undef DockCellH
#undef DockGap
#undef DockColGap
#undef DockBottomH
}
