#include "Screens/Dialogue.hpp"
#include "Screens/Bag.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "ActionQueue.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/ScreenBuffer.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"
#include "Buttons.hpp"
#include "Cursor.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: the Poké Mart's list screen redrawn by the host: money at the top left,
    // the item list as a panel on the right with the chosen row in gold, the description
    // along the bottom, the quantity counter as a card. The game's own screen keeps running
    // underneath (input, cursor, prices); only its 2D is hidden. Its item picture stays.
    struct Shop
    {
        bool on = false;
        std::vector<std::string> names, prices;
        int cursor = -1;
        std::string money, inBag, description, amount, total;
        bool above = false, below = false;     // more items past the seven rows
        bool operator==(const Shop &o) const
        {
            return on == o.on && names == o.names && prices == o.prices && cursor == o.cursor && money == o.money
                   && inBag == o.inBag && description == o.description && amount == o.amount && total == o.total
                   && above == o.above && below == o.below;
        }
    };
    static Shop s_now, s_draw;
    static Mutex s_lock;
    static bool s_dirty = false, s_hidden = false;
    static const char *const Owner = "shop";
    static UI::Layer s_list, s_money, s_desc, s_counter;
    static constexpr UI::Rect ListArea = { 168, 8, 224, 162 };
    static constexpr UI::Rect MoneyArea = { 8, 8, 152, 160 };
    // Under the list, so the left of the screen (the shop) stays in view.
    static constexpr UI::Rect DescArea = { 168, 174, 224, 62 };
    static constexpr UI::Rect CounterArea = { 216, 112, 168, 52 };
    // Seven rows fit the list's 162 px (a pitch of 20 put the seventh, e.g. Max Potion, past
    // the panel's bottom edge).
    static constexpr s32 RowPitch = 19, RowH = 18, HeaderH = 22;

    // Amounts without the currency sign (the coin stands for it): digits and separators.
    static std::string Digits(const std::string &text)
    {
        std::string out;
        for (char c : text)
            if ((c >= '0' && c <= '9') || c == ',' || c == '.') out += c;
        return out;
    }

    // The quantity counter is up ("How many would you like?"): the message waits on it.
    bool ShopCounterUp(void) { return s_now.on && !s_now.amount.empty(); }

    // Taps / clicks on the HD shop (phones, Mac, Windows; host flag 8). Clicks did nothing here
    // (PuggyPup, Windows beta.11): the game's own list is on its hidden bottom screen, so the
    // tap is kept from the game and turned into its keys, as on the field's lists. A tap on a
    // row moves the cursor there, a tap on the chosen row buys it (A); just above or below the
    // rows scrolls one. On the counter: its up / down marks change the amount, the rest is A.
    // A question over the shop (Yes / No) is the field list's (FieldChoice.cpp).
    static bool s_takesTaps = false;
    bool ShopTakesTaps(void) { return s_takesTaps; }
    static void ShopTaps(const Shop &s, bool question)
    {
        static bool s_was = false;
        static int s_moves = 0;
        static bool s_pressA = false;
        static u32 s_wait = 0, s_after = 0;
        const bool take = s.on && !question && UI::Record::HostTapsOnPicture();
        if (take) s_after = 12;
        else if (s_after > 0) s_after--;
        s_takesTaps = take;
        CursorHideTouch(8192, take || s_after > 0);
        if (s_wait > 0) { s_wait--; return; }
        if (s_moves != 0 && take)
        {
            ButtonsPress(s_moves > 0 ? (u32)Key::DPadDown : (u32)Key::DPadUp, 3);
            s_moves += s_moves > 0 ? -1 : 1;
            s_wait = 6;
            return;
        }
        if (s_pressA && take)
        {
            ButtonsPress(Key::A, 3);
            s_pressA = false;
            s_wait = 6;
            return;
        }
        s_moves = 0;
        s_pressA = false;
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!take || !began)
            return;
        float fx, fy;
        TouchToLayer(tx, ty, fx, fy);
        const s32 x = (s32)fx, y = (s32)fy;
        if (!s.amount.empty())
        {
            const UI::Rect box = { CounterArea.x, CounterArea.y, CounterArea.w, 46 };
            if (x < box.x || x >= box.Right() || y < box.y || y >= box.Bottom())
                return;
            if (x < box.x + 40)
                s_moves = y < box.y + box.h / 2 ? -1 : 1;     // up adds one: the game's Up
            else
                s_pressA = true;
            if (s_moves != 0)
            {
                ButtonsPress(s_moves < 0 ? (u32)Key::DPadUp : (u32)Key::DPadDown, 3);
                s_moves = 0;
                s_wait = 6;
            }
            return;
        }
        if (x < ListArea.x || x >= ListArea.Right() || y < ListArea.y || y >= ListArea.Bottom() || s.cursor < 0)
            return;
        const s32 rowsTop = ListArea.y + HeaderH + 4, n = (s32)s.names.size();
        const s32 rowsBottom = rowsTop + n * RowPitch;
        if (y < rowsTop) { if (s.above || s.cursor > 0) s_moves = -1; return; }
        if (y >= rowsBottom) { if (s.below) s_moves = 1; return; }
        const int row = (int)((y - rowsTop) / RowPitch);
        if (row < 0 || row >= n)
            return;
        s_moves = row - s.cursor;
        s_pressA = row == s.cursor;
    }

    void ShopUpdate(const std::string &scene)
    {
        const bool host = UI::Record::HostActive() && scene == SceneField;
        ShopText text;
        Shop now;
        if (host && ShopScreenText(text))
        {
            now.on = true;
            float best = 1e9f;
            for (int i = 0; i < 7; i++)
            {
                if (text.names[i].empty()) continue;
                const float d = std::fabs(text.rowY[i] - text.cursorY);
                if (d < best) { best = d; now.cursor = (int)now.names.size(); }
                now.names.push_back(text.names[i]);
                now.prices.push_back(Digits(text.prices[i]));
            }
            // More above / below (the game's list has a scroll bar, no arrows). The slider
            // runs from barH / 2 - 3 down to barH - 48 units lower (96, measured) over however many
            // rows the list scrolls (6 a row with 23 items, 32 with 10): at the bottom, the end.
            // The cursor going past the middle row (3) also means the list can't scroll on.
            // Fewer than seven rows can't scroll, whatever the bar says (a short stock).
            if (text.bar && text.barH > 60.f && now.names.size() >= 7)
            {
                const float top = text.barH / 2 - 3, travel = text.barH - 48;
                const float t = top - text.sliderY;
                now.above = t > 0.5f;
                now.below = !(t >= travel - 0.5f || now.cursor > 3);
            }
            now.money = Digits(text.money);
            now.inBag = Digits(text.inBag);
            now.description = text.description;
            now.amount = Digits(text.amount);
            now.total = Digits(text.total);
        }

        if (!(now == s_now))
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        std::vector<std::string> labels;
        int choice = -1;
        ShopTaps(now, now.on && FieldChoices(labels, choice) && !labels.empty());
        if (now.on != s_hidden)
        {
            SetShopHidden(now.on);
            s_hidden = now.on;
        }
    }

    static void Coin(UI::Canvas &canvas, s32 x, s32 y, s32 size, bool onGold = false)
    {
        canvas.FillRoundRect(UI::Rect{ x, y, size, size }, size / 2, onGold ? UI::Rgb(0x0E, 0x1B, 0x2E) : T::SunGold);
        canvas.FillRoundRect(UI::Rect{ x + size / 4, y + size / 4, size / 2, size / 2 }, size / 4,
                             onGold ? T::SunGold : UI::Rgb(0xD0, 0x9A, 0x10));
    }

    static void DrawList(UI::Canvas &canvas, const Shop &s)
    {
        T::DrawSolidSurface(canvas, ListArea, 14);   // solid: the shop showed through
        T::TextStyle label;
        label.size = T::TextSize::Small;
        label.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "IN BAG", UI::Rect{ ListArea.x + 14, ListArea.y + 4, 80, 16 }, label);
        label.color = T::WindowText;
        label.align = UI::Align::Right;
        T::DrawText(canvas, s.inBag, UI::Rect{ ListArea.x + 80, ListArea.y + 4, ListArea.w - 94, 16 }, label);
        canvas.FillRect(UI::Rect{ ListArea.x + 10, ListArea.y + HeaderH, ListArea.w - 20, 1 }, T::SurfaceEdge);
        for (int i = 0; i < (int)s.names.size(); i++)
        {
            const bool on = i == s.cursor;
            const UI::Rect row = { ListArea.x + 6, ListArea.y + HeaderH + 4 + i * RowPitch, ListArea.w - 12, RowH };
            canvas.Group((u16)(80 + i));     // the rows come in one after another
            if (on)
            {
                canvas.Tag(592, 110);     // glides to the next row (host drawing)
                canvas.FillRoundRect(row, RowH / 2, T::SunGold);
            }
            T::TextStyle text;
            text.size = T::TextSize::Small;
            text.color = on ? UI::Rgb(0x0E, 0x1B, 0x2E) : T::WindowText;
            T::DrawText(canvas, s.names[i], UI::Rect{ row.x + 10, row.y + 1, row.w - 90, 16 }, text);
            text.align = UI::Align::Right;
            T::DrawText(canvas, s.prices[i], UI::Rect{ row.x + row.w - 90, row.y + 1, 72, 16 }, text);
            Coin(canvas, row.Right() - 15, row.y + 4, 10, on);
        }
        canvas.Group(0);
        // More items above / below (the game's scroll bar): gold arrows on the panel's top and
        // bottom edges, as on the long field lists.
        const s32 cx = ListArea.x + ListArea.w / 2;
        if (s.above)
            canvas.FillTriangle(cx, ListArea.y + HeaderH - 4, cx - 6, ListArea.y + HeaderH + 2, cx + 6, ListArea.y + HeaderH + 2, T::SunGold);
        if (s.below)
            canvas.FillTriangle(cx, ListArea.Bottom() - 1, cx - 6, ListArea.Bottom() - 6, cx + 6, ListArea.Bottom() - 6, T::SunGold);
    }

    static void DrawMoney(UI::Canvas &canvas, const Shop &s)
    {
        const UI::Rect box = { MoneyArea.x, MoneyArea.y, MoneyArea.w, 30 };
        canvas.FillRoundRect(box, 15, T::SurfaceFill);
        canvas.StrokeRoundRect(box, 15, T::SurfaceEdge, 1);
        Coin(canvas, box.x + 9, box.y + 8, 14);
        T::TextStyle text;
        text.color = T::WindowText;
        text.align = UI::Align::Right;
        T::DrawText(canvas, s.money, UI::Rect{ box.x + 28, box.y + 5, box.w - 40, 20 }, text);
        // The game's own item picture stays where the game puts it, without a frame: the
        // picture is small and sits elsewhere on some layouts, so a fixed frame stood empty
        // and drew over the Yes / No choice (26 Nov).
    }

    static std::vector<std::string> Wrap(const std::string &all, s32 width, size_t most)
    {
        return T::WrapText(all, width, T::TextSize::Small, (int)most);
    }

    static void DrawDescription(UI::Canvas &canvas, const Shop &s)
    {
        T::DrawSolidSurface(canvas, DescArea, 14);
        // Up to four lines (a TM's text runs to four: "...only in a hailstorm." was cut after
        // three, PuggyPup, beta.11); a fifth tightens the lines, past that "...".
        std::string all = s.description;
        for (char &c : all) if (c == '\n' || c == '\r') c = ' ';
        const s32 width = DescArea.w - 28;
        std::vector<std::string> lines = Wrap(all, width, 16);
        if (lines.size() > 5)
        {
            lines.resize(5);
            std::string &last = lines.back();
            while (!last.empty() && T::MeasureText(last + "...", T::TextSize::Small) > width)
                last.pop_back();
            last += "...";
        }
        const s32 pitch = lines.size() <= 3 ? 15 : lines.size() == 4 ? 14 : 12;
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = T::WindowText;
        const s32 top = DescArea.y + (DescArea.h - (s32)lines.size() * pitch) / 2 - 1;
        for (size_t i = 0; i < lines.size(); i++)
            T::DrawText(canvas, lines[i], UI::Rect{ DescArea.x + 14, top + (s32)i * pitch, width, 16 }, text);
    }

    static void DrawCounter(UI::Canvas &canvas, const Shop &s)
    {
        const UI::Rect box = { CounterArea.x, CounterArea.y, CounterArea.w, 46 };
        canvas.FillRoundRect(box, 14, UI::Rgb(0x1B, 0x2C, 0x47, 0xF8));
        canvas.StrokeRoundRect(box, 14, T::SunGold, 1);
        // Up and down marks: the d-pad changes the amount.
        const float ax = (float)box.x + 22, top = (float)box.y + 7, bottom = (float)box.Bottom() - 7;
        canvas.FillTriangle(ax - 5, top + 6, ax, top, ax + 5, top + 6, T::SunGold);
        canvas.FillTriangle(ax - 5, bottom - 6, ax, bottom, ax + 5, bottom - 6, T::SunGold);
        T::TextStyle text;
        text.color = T::WindowText;
        T::DrawText(canvas, "\xC3\x97 " + s.amount, UI::Rect{ box.x + 36, box.y + 13, 60, 20 }, text);
        text.align = UI::Align::Right;
        T::DrawText(canvas, s.total, UI::Rect{ box.x + 90, box.y + 13, box.w - 120, 20 }, text);
        Coin(canvas, box.Right() - 24, box.y + 17, 12);
    }

    struct Sell
    {
        std::string question, amount, total, line1, line2;
        std::vector<std::string> choices;
        int cursor = -1;
        bool on = false;
        bool operator==(const Sell &o) const
        {
            return on == o.on && question == o.question && amount == o.amount && total == o.total && line1 == o.line1
                   && line2 == o.line2 && choices == o.choices && cursor == o.cursor;
        }
    };
    static Sell s_sellNow, s_sellDraw;
    static void DrawSell(UI::Canvas &canvas, const Sell &s);

    static void Show(UI::Layer &layer, const UI::Surface &fb, const UI::Rect &area, u8 *pixels, bool fresh, bool want,
                     void (*draw)(UI::Canvas &, const Shop &))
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
            if (canvas.Recording())
            {
                if (draw != nullptr) draw(canvas, s_draw);
                else DrawSell(canvas, s_sellDraw);
            }
        }
        layer.Present(fb);
    }

    // --- The sell counter (the Bag in sell mode asks "How many ... will you sell?") ---
    static bool s_sellDirty = false;
    static UI::Layer s_sellLayer;
    static const char *const SellOwner = "sell";
    static constexpr UI::Rect SellArea = { 12, 8, 376, 224 };

    void SellUpdate(const std::string &scene)
    {
        Sell now;
        if (UI::Record::HostActive() && scene == SceneBag && BagSellCounterActive())
        {
            now.on = true;
            if (!SellCounterText(now.question, now.amount, now.total))
            {
                now.question.clear(); now.amount.clear(); now.total.clear();
                SellMessage(now.line1, now.line2);
                FieldChoices(now.choices, now.cursor);
            }
        }
        if (!(now == s_sellNow))
        {
            s_lock.Lock();
            s_sellDraw = s_sellNow = now;
            s_sellDirty = true;
            s_lock.Unlock();
        }
    }

    static void DrawSell(UI::Canvas &canvas, const Sell &s)
    {
        T::DrawSolidSurface(canvas, SellArea, 16);
        if (s.amount.empty())
        {
            // The price question and the receipt: the game's lines, then its choices.
            T::TextStyle q;
            q.color = T::WindowText;
            q.align = UI::Align::Center;
            const s32 top = SellArea.y + (s.choices.empty() ? 82 : 46);
            T::DrawText(canvas, s.line1, UI::Rect{ SellArea.x + 20, top, SellArea.w - 40, 20 }, q);
            T::DrawText(canvas, s.line2, UI::Rect{ SellArea.x + 20, top + 22, SellArea.w - 40, 20 }, q);
            const s32 w = 160, x = SellArea.x + (SellArea.w - w) / 2;
            for (int i = 0; i < (int)s.choices.size(); i++)
                T::DrawRow(canvas, UI::Rect{ x, top + 62 + i * T::RowPitch, w, T::OptionHeight }, T::RowKind::Option,
                           s.choices[i], i == s.cursor);
            const s32 y = SellArea.Bottom() - 30;
            s32 px = SellArea.Right() - 24 - T::PromptWidth(T::Button::A, s.choices.empty() ? "OK" : "Choose");
            T::DrawButtonPrompt(canvas, px, y, T::Button::A, s.choices.empty() ? "OK" : "Choose");
            return;
        }
        // The question, as the game asks it.
        T::TextStyle q;
        q.color = T::WindowText;
        q.align = UI::Align::Center;
        T::DrawText(canvas, s.question, UI::Rect{ SellArea.x + 20, SellArea.y + 28, SellArea.w - 40, 20 }, q);
        // The amount, big, between up and down marks; the total under it.
        const s32 cx = SellArea.x + SellArea.w / 2;
        const UI::Rect card = { cx - 110, SellArea.y + 66, 220, 96 };
        canvas.FillRoundRect(card, 16, UI::Rgb(0x1B, 0x2C, 0x47, 0xF8));
        canvas.StrokeRoundRect(card, 16, T::SunGold, 1);
        canvas.FillTriangle((float)cx - 8, (float)card.y + 16, (float)cx, (float)card.y + 8, (float)cx + 8, (float)card.y + 16, T::SunGold);
        canvas.FillTriangle((float)cx - 8, (float)card.Bottom() - 16, (float)cx, (float)card.Bottom() - 8, (float)cx + 8,
                            (float)card.Bottom() - 16, T::SunGold);
        T::TextStyle n;
        n.color = T::WindowText;
        n.align = UI::Align::Center;
        std::string amount = Digits(s.amount);
        while (amount.size() > 1 && amount[0] == '0') amount.erase(0, 1);
        T::DrawText(canvas, "\xC3\x97 " + amount, UI::Rect{ card.x, card.y + 24, card.w, 20 }, n);
        const std::string total = Digits(s.total);
        const s32 tw = T::MeasureText(total, T::TextSize::Body);
        T::TextStyle t;
        t.color = T::SunGold;
        T::DrawText(canvas, total, UI::Rect{ cx - (tw + 18) / 2 + 18, card.y + 52, tw + 4, 20 }, t);
        Coin(canvas, cx - (tw + 18) / 2, card.y + 56, 13);
        // Prompts: the game's own keys.
        s32 x = SellArea.x + 24;
        const s32 y = SellArea.Bottom() - 30;
        T::TextStyle hint;
        hint.size = T::TextSize::Small;
        hint.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "\xE2\x86\x91\xE2\x86\x93 1    \xE2\x86\x90\xE2\x86\x92 10",
                    UI::Rect{ x, y + 2, 150, 16 }, hint);
        x = SellArea.Right() - 24;
        x -= T::PromptWidth(T::Button::B, "Back");
        T::DrawButtonPrompt(canvas, x, y, T::Button::B, "Back");
        x -= T::PromptWidth(T::Button::A, "Sell") + 6;
        T::DrawButtonPrompt(canvas, x, y, T::Button::A, "Sell");
    }

    bool SellOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive() || !s_sellNow.on)
        {
            s_sellLayer.Hide();
            UI::ScreenBuffer::GiveBack(SellOwner);
            return false;
        }
        if (!s_lock.TryLock())
        {
            bool fresh = false;
            u8 *pixels = UI::ScreenBuffer::Borrow(SellOwner, fresh);
            if (pixels != nullptr)
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                Show(s_sellLayer, fb, SellArea, pixels, s_sellDirty || fresh, s_sellDraw.on, nullptr);
                s_sellDirty = false;
            }
            s_lock.Unlock();
        }
        return false;
    }

    bool ShopOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive() || !s_now.on)
        {
            s_list.Hide(); s_money.Hide(); s_desc.Hide(); s_counter.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        if (!s_lock.TryLock())
        {
            bool fresh = false;
            u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
            if (pixels != nullptr)
            {
                // Only the size of the buffer matters: recording layers never write to it.
                const UI::Surface fb = SurfaceFromScreen(screen);
                const bool redraw = s_dirty || fresh;
                Show(s_list, fb, ListArea, pixels, redraw, s_draw.on, DrawList);
                Show(s_money, fb, MoneyArea, pixels, redraw, s_draw.on && !s_draw.money.empty(), DrawMoney);
                Show(s_desc, fb, DescArea, pixels, redraw, s_draw.on && !s_draw.description.empty(), DrawDescription);
                Show(s_counter, fb, CounterArea, pixels, redraw, s_draw.on && !s_draw.amount.empty(), DrawCounter);
                s_dirty = false;
            }
            s_lock.Unlock();
        }
        return false;
    }
}
