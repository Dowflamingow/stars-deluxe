#include "Screens/Dialogue.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "ActionQueue.hpp"
#include "AutoPanel.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/ScreenBuffer.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: the clothing shops (scene "Kisekae": Hau'oli, Heahea, Konikoni, Malie) in
    // HD. The game puts its whole list on the bottom screen and the player trying the clothes on
    // on the top, so the panel covered the model. Here the panel stays off: the list sits on the
    // right of the top screen, the message, the chosen piece and the "OK?" question on the left,
    // and the model stays in the middle. The game's own screen keeps running underneath (input,
    // cursor, prices, the try-on).
    struct Kisekae
    {
        bool on = false;
        std::vector<KisekaeRow> rows;
        int cursor = -1, tab = -1, tabs = 0;
        std::string message, buttonY, buttonX, line1, line2;
        std::vector<std::string> choices, help;
        std::string empty;
        int choice = -1;
        bool above = false, below = false, dimY = false, dimX = false;
        bool dressing = false;   // the fitting room: what you own, no prices
        bool operator==(const Kisekae &o) const
        {
            if (on != o.on || cursor != o.cursor || tab != o.tab || tabs != o.tabs || message != o.message || buttonY != o.buttonY
                || buttonX != o.buttonX || line1 != o.line1 || line2 != o.line2 || choices != o.choices || choice != o.choice
                || above != o.above || below != o.below || dimY != o.dimY || dimX != o.dimX || dressing != o.dressing || help != o.help || empty != o.empty
                || rows.size() != o.rows.size())
                return false;
            for (size_t i = 0; i < rows.size(); i++)
            {
                const KisekaeRow &a = rows[i], &b = o.rows[i];
                if (a.name != b.name || a.colour != b.colour || a.price != b.price || a.bought != b.bought || a.fresh != b.fresh
                    || a.full != b.full || a.check != b.check)
                    return false;
            }
            return true;
        }
    };
    static Kisekae s_now, s_draw;
    static Mutex s_lock;
    static bool s_dirty = false;
    static int s_missing = 0;
    static const char *const Owner = "kisekae";
    static UI::Layer s_list, s_card, s_ask, s_keys, s_help;
    // The model stands at about x 150-245: the list right of it, the cards left of it.
    static constexpr UI::Rect ListArea = { 248, 8, 144, 224 };
    // The fitting room: the game names what is worn along the top screen's bottom edge.
    static constexpr UI::Rect ListShort = { 248, 8, 144, 196 };
    static constexpr UI::Rect CardArea = { 8, 8, 136, 92 };
    // The question takes the card's place: below it is the game's money box.
    static constexpr UI::Rect AskArea = { 8, 8, 136, 146 };
    static constexpr UI::Rect KeysArea = { 8, 104, 136, 48 };
    static constexpr UI::Rect KeysTop = { 8, 8, 136, 48 };   // no card (the fitting room)
    static constexpr UI::Rect HelpArea = { 8, 8, 150, 176 }; // the mirror: its keys
    static constexpr s32 HeaderH = 26;
    static s32 Pitch(const Kisekae &s) { return s.dressing ? 26 : 34; }
    static constexpr const char *SceneKisekae = "Kisekae";

    // The game's tabs, left to right (the icons: shirt, trousers, socks, shoes, bag, cap,
    // glasses, bow), when all eight show (the shops). Other counts get no name.
    static const char *const TabNames[8] = { "Tops", "Bottoms", "Socks", "Shoes", "Bags", "Hats", "Eyewear", "Accessories" };

    static std::string Digits(const std::string &text)
    {
        std::string out;
        for (char c : text)
            if ((c >= '0' && c <= '9') || c == ',' || c == '.') out += c;
        return out;
    }

    void KisekaeUpdate(const std::string &scene)
    {
        const bool in = UI::Record::HostActive() && scene == SceneKisekae;
        SetKisekaeCapture(in);
        Kisekae now;
        KisekaeText text;
        if (in && KisekaeScreenText(text))
        {
            s_missing = 0;
            now.on = true;
            for (KisekaeRow &r : text.rows) r.price = Digits(r.price);
            now.rows = text.rows;
            now.cursor = text.cursor;
            now.tab = text.tab;
            now.tabs = text.tabs;
            now.message = text.message;
            now.buttonY = text.buttonY;
            now.buttonX = text.buttonX;
            now.dimY = text.dimY;
            now.dimX = text.dimX;
            now.help = text.help;
            now.empty = text.empty;
            bool priced = false;
            for (const KisekaeRow &r : now.rows) priced |= !r.price.empty() || r.bought;
            now.dressing = !priced && (!now.buttonY.empty() || !now.buttonX.empty());
            now.above = text.above;
            now.below = text.below;
            SellMessage(now.line1, now.line2);
            FieldChoices(now.choices, now.choice);
            if (now.choices.empty() && !now.line1.empty())
            {
                // The game's own line over the list ("Thank you very much!"): in the card.
                now.message = now.line2.empty() ? now.line1 : now.line1 + " " + now.line2;
                now.line1.clear();
                now.line2.clear();
            }
        }
        else if (in && s_now.on && ++s_missing < 20)
        {
            now = s_now;   // a page turn or a tab change: the rows come back in a few frames
        }
        // The panel stays off while the screen is up (and while the scene is, a moment longer:
        // the list loads after the scene does). Without a list it falls back to the panel.
        AutoPanelSetKisekae(in && (now.on || s_missing < 60));
        if (in && !now.on) s_missing++;
        if (!in) s_missing = 0;

        if (!(now == s_now))
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
    }

    static void Coin(UI::Canvas &canvas, s32 x, s32 y, s32 size, bool onGold = false)
    {
        canvas.FillRoundRect(UI::Rect{ x, y, size, size }, size / 2, onGold ? UI::Rgb(0x0E, 0x1B, 0x2E) : T::SunGold);
        canvas.FillRoundRect(UI::Rect{ x + size / 4, y + size / 4, size / 2, size / 2 }, size / 4,
                             onGold ? T::SunGold : UI::Rgb(0xD0, 0x9A, 0x10));
    }

    static void DrawList(UI::Canvas &canvas, const Kisekae &s)
    {
        const UI::Rect ListArea = s.dressing ? ListShort : OneScreen::ListArea;
        const s32 RowPitch = Pitch(s), RowH = RowPitch - 2;
        T::DrawSolidSurface(canvas, ListArea, 14);
        // The category, between the d-pad's left and right marks, and a dot per tab.
        const s32 cx = ListArea.x + ListArea.w / 2;
        const float hy = (float)ListArea.y + 11;
        canvas.FillTriangle((float)ListArea.x + 10, hy, (float)ListArea.x + 16, hy - 5, (float)ListArea.x + 16, hy + 5, T::SunGold);
        canvas.FillTriangle((float)ListArea.Right() - 10, hy, (float)ListArea.Right() - 16, hy - 5, (float)ListArea.Right() - 16,
                            hy + 5, T::SunGold);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = T::WindowText;
        head.align = UI::Align::Center;
        const std::string name = s.tabs == 8 && s.tab >= 0 && s.tab < 8 ? TabNames[s.tab]
                                 : s.tab >= 0 ? "Type " + std::to_string(s.tab + 1) : "";
        T::DrawText(canvas, name, UI::Rect{ ListArea.x + 20, ListArea.y + 3, ListArea.w - 40, 16 }, head);
        if (s.tabs > 1 && s.tabs <= 12)
        {
            const s32 pitch = 7, x0 = cx - (s.tabs - 1) * pitch / 2;
            for (int i = 0; i < s.tabs; i++)
                canvas.FillRoundRect(UI::Rect{ x0 + i * pitch - 2, ListArea.y + 18, 4, 4 }, 2,
                                     i == s.tab ? T::SunGold : UI::Rgb(0x5A, 0x6A, 0x84));
        }
        canvas.FillRect(UI::Rect{ ListArea.x + 10, ListArea.y + HeaderH, ListArea.w - 20, 1 }, T::SurfaceEdge);

        // The game's five rows (the end ones half shown): the three in the middle, or wherever
        // the cursor is, in full; the list scrolls under a fixed cursor in the middle.
        const int n = (int)s.rows.size();
        int first = 0;
        if (n > 5) first = std::max(0, std::min(n - 5, s.cursor - 2));
        const int count = std::min(n - first, 5);
        for (int k = 0; k < count; k++)
        {
            const int i = first + k;
            const KisekaeRow &r = s.rows[i];
            const bool on = i == s.cursor;
            const UI::Rect row = { ListArea.x + 6, ListArea.y + HeaderH + 5 + k * RowPitch, ListArea.w - 12, RowH };
            canvas.Group((u16)(80 + k));
            if (on)
            {
                canvas.Tag(593, 110);
                canvas.FillRoundRect(row, 10, T::SunGold);
            }
            const UI::Color ink = on ? UI::Rgb(0x0E, 0x1B, 0x2E) : T::WindowText;
            const UI::Color soft = on ? UI::Rgb(0x3A, 0x34, 0x20) : UI::Rgb(0xDC, 0xE6, 0xF4);
            T::TextStyle text;
            text.size = T::TextSize::Small;
            text.color = ink;
            s32 nameW = row.w - 16;
            if (r.fresh)
            {
                // NEW: a small gold tag at the row's top right.
                const UI::Rect tag = { row.Right() - 30, row.y + 3, 24, 12 };
                canvas.FillRoundRect(tag, 6, on ? UI::Rgb(0x0E, 0x1B, 0x2E) : T::SunGold);
                T::TextStyle t;
                t.size = T::TextSize::Small;
                t.color = on ? T::SunGold : UI::Rgb(0x0E, 0x1B, 0x2E);
                t.align = UI::Align::Center;
                T::DrawText(canvas, "NEW", UI::Rect{ tag.x, tag.y - 2, tag.w, 14 }, t);
                nameW -= 30;
            }
            s32 nameX = row.x + 8;
            const s32 nameY = s.dressing ? row.y + (RowH - 16) / 2 : row.y + 1;
            if (r.check >= 0)
            {
                // The fitting room's tick box: ticked = chosen to wear.
                const UI::Rect box = { row.x + 8, nameY + 3, 11, 11 };
                canvas.StrokeRoundRect(box, 2, ink, 1);
                if (r.check > 0)
                    canvas.FillRoundRect(UI::Rect{ box.x + 3, box.y + 3, 5, 5 }, 1, ink);
                nameX += 16;
                nameW -= 16;
            }
            T::DrawText(canvas, r.name, UI::Rect{ nameX, nameY, nameW, 16 }, text);
            text.color = soft;
            T::DrawText(canvas, r.colour, UI::Rect{ row.x + 8, row.y + 15, row.w - 76, 16 }, text);
            text.align = UI::Align::Right;
            if (r.bought)
            {
                text.color = on ? ink : UI::Rgb(0x7F, 0xD8, 0x9A);
                T::DrawText(canvas, "Owned", UI::Rect{ row.Right() - 70, row.y + 15, 62, 16 }, text);
            }
            else if (!r.price.empty())
            {
                text.color = ink;
                T::DrawText(canvas, r.price, UI::Rect{ row.Right() - 82, row.y + 15, 60, 16 }, text);
                Coin(canvas, row.Right() - 18, row.y + 18, 10, on);
            }
        }
        canvas.Group(0);
        if (n == 0 && !s.empty.empty())
        {
            // The game's sign for an empty category ("No socks available.").
            T::TextStyle t;
            t.size = T::TextSize::Small;
            t.color = UI::Rgb(0xDC, 0xE6, 0xF4);
            t.align = UI::Align::Center;
            const std::vector<std::string> lines = T::WrapText(s.empty, ListArea.w - 24, T::TextSize::Small, 3);
            s32 y = ListArea.y + HeaderH + 40;
            for (const std::string &line : lines)
            {
                T::DrawText(canvas, line, UI::Rect{ ListArea.x + 12, y, ListArea.w - 24, 16 }, t);
                y += 15;
            }
        }
        if (s.above || first > 0)
            canvas.FillTriangle(cx, ListArea.y + HeaderH - 1, cx - 5, ListArea.y + HeaderH + 4, cx + 5, ListArea.y + HeaderH + 4, T::SunGold);
        const s32 bottom = ListArea.y + HeaderH + 5 + 5 * RowPitch;
        if (s.below || first + count < n)
            canvas.FillTriangle(cx, bottom + 4, cx - 6, bottom - 2, cx + 6, bottom - 2, T::SunGold);

        // The keys, under the list.
        s32 y = ListArea.Bottom() - 21;
        const std::string aLabel = !s.choices.empty() ? "OK" : s.dressing ? "Choose" : "Buy";
        const s32 wa = T::PromptWidth(T::Button::A, aLabel), wb = T::PromptWidth(T::Button::B, "Back");
        const s32 gap = std::max<s32>(0, std::min<s32>(8, ListArea.w - 12 - wa - wb));
        s32 x = ListArea.x + std::max<s32>(4, (ListArea.w - wa - wb - gap) / 2);
        x += T::DrawButtonPrompt(canvas, x, y, T::Button::A, aLabel) + gap;
        T::DrawButtonPrompt(canvas, x, y, T::Button::B, "Back");
    }

    static void DrawCard(UI::Canvas &canvas, const Kisekae &s)
    {
        T::DrawSolidSurface(canvas, CardArea, 14);
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        const std::vector<std::string> lines = T::WrapText(s.message, CardArea.w - 20, T::TextSize::Small, 2);
        s32 y = CardArea.y + 6;
        for (const std::string &line : lines)
        {
            T::DrawText(canvas, line, UI::Rect{ CardArea.x + 10, y, CardArea.w - 20, 16 }, text);
            y += 14;
        }
        if (s.cursor >= 0 && s.cursor < (int)s.rows.size())
        {
            const KisekaeRow &r = s.rows[s.cursor];
            y = std::max(y + 4, CardArea.y + 38);
            text.color = T::WindowText;
            T::DrawText(canvas, r.name, UI::Rect{ CardArea.x + 10, y, CardArea.w - 20, 16 }, text);
            text.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            T::DrawText(canvas, r.colour, UI::Rect{ CardArea.x + 10, y + 15, CardArea.w - 20, 16 }, text);
            text.align = UI::Align::Right;
            if (r.bought)
            {
                text.color = UI::Rgb(0x7F, 0xD8, 0x9A);
                T::DrawText(canvas, "Owned", UI::Rect{ CardArea.x + 10, y + 32, CardArea.w - 20, 16 }, text);
            }
            else if (!r.price.empty())
            {
                text.color = T::SunGold;
                T::DrawText(canvas, r.price, UI::Rect{ CardArea.x + 10, y + 32, CardArea.w - 36, 16 }, text);
                Coin(canvas, CardArea.Right() - 22, y + 35, 11);
            }
        }
    }

    // The game's Y and X buttons ("Change clothes", "Check mirror"), under the card.
    static void DrawKeys(UI::Canvas &canvas, const Kisekae &s)
    {
        const UI::Rect area = s.dressing && s.message.empty() ? KeysTop : KeysArea;
        s32 y = area.y + 2;
        // A greyed key (Change clothes before anything is ticked) is left out.
        if (!s.buttonY.empty() && !s.dimY)
        {
            T::DrawButtonPrompt(canvas, area.x + 4, y, T::Button::Y, s.buttonY);
            y += 22;
        }
        if (!s.buttonX.empty() && !s.dimX)
            T::DrawButtonPrompt(canvas, area.x + 4, y, T::Button::X, s.buttonX);
    }

    // The mirror (Y in the fitting room): the game's key help, heading lines in grey.
    static void DrawHelp(UI::Canvas &canvas, const Kisekae &s)
    {
        T::DrawSolidSurface(canvas, HelpArea, 14);
        s32 y = HelpArea.y + 8;
        for (const std::string &line : s.help)
        {
            const bool head = !line.empty() && line.back() == ':';
            T::TextStyle t;
            t.size = T::TextSize::Small;
            t.color = head ? UI::Rgb(0xA8, 0xB6, 0xCC) : T::WindowText;
            if (head && y > HelpArea.y + 8) y += 4;
            for (const std::string &part : T::WrapText(line, HelpArea.w - 20, T::TextSize::Small, 2))
            {
                if (y > HelpArea.Bottom() - 40) break;
                T::DrawText(canvas, part, UI::Rect{ HelpArea.x + 10, y, HelpArea.w - 20, 16 }, t);
                y += 15;
            }
        }
        T::DrawButtonPrompt(canvas, HelpArea.x + 10, HelpArea.Bottom() - 26, T::Button::B, "Back");
    }

    static void DrawAsk(UI::Canvas &canvas, const Kisekae &s)
    {
        canvas.FillRoundRect(AskArea, 14, UI::Rgb(0x1B, 0x2C, 0x47, 0xF8));
        canvas.StrokeRoundRect(AskArea, 14, T::SunGold, 1);
        T::TextStyle q;
        q.size = T::TextSize::Small;
        q.color = T::WindowText;
        q.align = UI::Align::Center;
        const std::vector<std::string> lines =
            T::WrapText(s.line2.empty() ? s.line1 : s.line1 + " " + s.line2, AskArea.w - 20, T::TextSize::Small, 3);
        s32 y = AskArea.y + 8;
        for (const std::string &line : lines)
        {
            T::DrawText(canvas, line, UI::Rect{ AskArea.x + 10, y, AskArea.w - 20, 16 }, q);
            y += 14;
        }
        y = std::max(y + 6, AskArea.y + 40);
        const int n = std::min((int)s.choices.size(), 3);
        const s32 w = 104, x = AskArea.x + (AskArea.w - w) / 2;
        for (int i = 0; i < n; i++)
            T::DrawRow(canvas, UI::Rect{ x, y + i * 26, w, 24 }, T::RowKind::Option, s.choices[i], i == s.choice);
        y += n * 26 - 26;
        // The item being bought, under the choices.
        // (Only on the price question: "put on your latest purchases?" is about more than one.)
        if (s.cursor >= 0 && s.cursor < (int)s.rows.size() && s.line1.find_first_of("0123456789") != std::string::npos)
        {
            T::TextStyle t;
            t.size = T::TextSize::Small;
            t.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            t.align = UI::Align::Center;
            const KisekaeRow &r = s.rows[s.cursor];
            T::DrawText(canvas, r.name + " \xC2\xB7 " + r.colour, UI::Rect{ AskArea.x + 8, y + 30, AskArea.w - 16, 16 }, t);
        }
    }

    static void Show(UI::Layer &layer, const UI::Surface &fb, const UI::Rect &area, u8 *pixels, bool fresh, bool want,
                     void (*draw)(UI::Canvas &, const Kisekae &))
    {
        if (!want) { layer.Hide(); return; }
        if (fresh || !layer.Matches(fb))
        {
            if (!layer.Setup(fb, area, 0, pixels, UI::ScreenBuffer::Bytes)) return;
            fresh = true;
        }
        if (fresh)
        {
            UI::Canvas canvas = layer.Begin();
            if (canvas.Recording()) draw(canvas, s_draw);
        }
        layer.Present(fb);
    }

    bool KisekaeOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive() || !s_now.on)
        {
            s_list.Hide(); s_card.Hide(); s_ask.Hide(); s_keys.Hide(); s_help.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        if (!s_lock.TryLock())
        {
            bool fresh = false;
            u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
            if (pixels != nullptr)
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                const bool redraw = s_dirty || fresh;
                const bool mirror = s_draw.rows.empty() && !s_draw.help.empty();
                Show(s_list, fb, s_draw.dressing ? ListShort : ListArea, pixels, redraw, s_draw.on && !mirror, DrawList);
                Show(s_help, fb, HelpArea, pixels, redraw, s_draw.on && mirror, DrawHelp);
                const bool ask = s_draw.on && !s_draw.choices.empty() && !s_draw.line1.empty();
                // The fitting room has no card: its list holds names only, the game names what is worn.
                Show(s_card, fb, CardArea, pixels, redraw,
                     s_draw.on && !ask && !mirror && (!s_draw.message.empty() || (s_draw.cursor >= 0 && !s_draw.dressing)), DrawCard);
                Show(s_ask, fb, AskArea, pixels, redraw, ask, DrawAsk);
                const bool keys = (!s_draw.buttonY.empty() && !s_draw.dimY) || (!s_draw.buttonX.empty() && !s_draw.dimX);
                Show(s_keys, fb, s_draw.dressing && s_draw.message.empty() ? KeysTop : KeysArea, pixels, redraw, s_draw.on && !ask && !mirror && keys, DrawKeys);
                s_dirty = false;
            }
            s_lock.Unlock();
        }
        return false;
    }
}
