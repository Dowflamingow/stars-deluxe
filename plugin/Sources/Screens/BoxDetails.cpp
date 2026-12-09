#include "Screens/Dialogue.hpp"
#include "UI/Text.hpp"
#include "UI/GameAssets.hpp"

#include <algorithm>
#include <cstdlib>

#include "ActionQueue.hpp"
#include "Screens/Boxes.hpp"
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

    // Stars Deluxe: the PC's details page (Y in the boxes) redrawn by the host. The game
    // keeps its page (and its 3D model of the Pokemon, top right) and follows the cursor;
    // only its 2D is hidden and read (Widescreen.cpp, BoxDetailsText).
    static BoxDetails s_now, s_draw;
    static bool s_on = false, s_drawOn = false, s_dirty = false, s_hidden = false;
    static Mutex s_lock;
    static UI::Layer s_info, s_side;
    static const char *const Owner = "boxdetails";
    static constexpr UI::Rect InfoArea = { 8, 8, 236, 224 };
    static constexpr UI::Rect SideArea = { 252, 126, 140, 106 };

    static bool Same(const BoxDetails &a, const BoxDetails &b)
    {
        if (a.name != b.name || a.level != b.level || a.dex != b.dex || a.species != b.species || a.ot != b.ot
            || a.hp != b.hp || a.hpMax != b.hpMax || a.nature != b.nature || a.ability != b.ability || a.item != b.item
            || a.comment != b.comment)
            return false;
        for (int i = 0; i < 5; i++) if (a.stats[i] != b.stats[i]) return false;
        for (int i = 0; i < 4; i++) if (a.moves[i] != b.moves[i]) return false;
        for (int i = 0; i < 6; i++) if (a.judge[i] != b.judge[i]) return false;
        return true;
    }

    void BoxDetailsUpdate(const std::string &scene)
    {
        BoxDetails now;
        const bool want = UI::Record::HostActive() && scene == SceneBox && BoxesDetailsShown();
        const bool on = want && BoxDetailsText(now);
        if (on != s_on || (on && !Same(now, s_now)))
        {
            s_lock.Lock();
            s_now = s_draw = now;
            s_on = s_drawOn = on;
            s_dirty = true;
            s_lock.Unlock();
        }
        if (want != s_hidden)
        {
            SetBoxDetailsHidden(want);
            s_hidden = want;
        }
    }

    static int Number(const std::string &text)
    {
        std::string digits;
        for (char c : text) if (c >= '0' && c <= '9') digits += c;
        return digits.empty() ? 0 : std::atoi(digits.c_str());
    }

    static void Row(UI::Canvas &canvas, s32 x, s32 y, s32 w, const char *label, const std::string &value)
    {
        T::TextStyle l;
        l.size = T::TextSize::Small;
        l.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, label, UI::Rect{ x, y, 72, 16 }, l);
        T::TextStyle v = l;
        v.color = T::WindowText;
        T::DrawText(canvas, value, UI::Rect{ x + 74, y, w - 74, 16 }, v);
    }

    static void DrawInfo(UI::Canvas &canvas, const BoxDetails &d)
    {
        const UI::Rect a = InfoArea;
        T::DrawSurface(canvas, a, 16);
        const s32 x = a.x + 14, w = a.w - 28;
        // Header: name, level, a gold rule.
        T::TextStyle name;
        name.color = T::WindowText;
        T::DrawText(canvas, d.name.empty() ? d.species : d.name, UI::Rect{ x, a.y + 8, w - 60, 20 }, name);
        // Back to the boxes: Y, at the bottom of the card.
        T::DrawButtonPrompt(canvas, x, a.Bottom() - 26, T::Button::Y, "Boxes");
        T::TextStyle lv;
        lv.size = T::TextSize::Small;
        lv.color = T::SunGold;
        lv.align = UI::Align::Right;
        if (!d.level.empty())
            T::DrawText(canvas, UI::Tr("Lv. ") + d.level, UI::Rect{ x + w - 70, a.y + 11, 70, 16 }, lv);
        canvas.FillRect(UI::Rect{ x, a.y + 31, w, 1 }, UI::Rgb(0xFF, 0xC9, 0x3C, 0x80));
        s32 y = a.y + 37;
        if (!d.dex.empty()) { Row(canvas, x, y, w, "No.", d.dex); y += 16; }
        if (!d.species.empty() && d.species != d.name) { Row(canvas, x, y, w, "Species", d.species); y += 16; }
        Row(canvas, x, y, w, "OT", d.ot); y += 16;
        Row(canvas, x, y, w, "Nature", d.nature); y += 16;
        Row(canvas, x, y, w, "Ability", d.ability); y += 16;
        Row(canvas, x, y, w, "Held item", d.item.empty() ? std::string("None") : d.item); y += 20;
        // HP with a bar, then the other five stats in two columns.
        const int hp = Number(d.hp), hpMax = Number(d.hpMax);
        T::TextStyle l;
        l.size = T::TextSize::Small;
        l.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "HP", UI::Rect{ x, y, 30, 16 }, l);
        T::TextStyle v = l;
        v.color = T::WindowText;
        v.align = UI::Align::Right;
        T::DrawText(canvas, d.hp + " / " + d.hpMax, UI::Rect{ x + w - 80, y, 80, 16 }, v);
        if (hpMax > 0)
            T::DrawHpBar(canvas, UI::Rect{ x + 30, y + 5, w - 118, 6 }, (u32)hp, (u32)hpMax);
        y += 20;
        static const char *const names[5] = { "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
        const s32 col = (w - 10) / 2;
        for (int i = 0; i < 5; i++)
        {
            const s32 cx = x + (i < 3 ? 0 : col + 10), cy = y + (i < 3 ? i : i - 3) * 16;
            T::DrawText(canvas, names[i], UI::Rect{ cx, cy, 64, 16 }, l);
            T::DrawText(canvas, d.stats[i], UI::Rect{ cx + col - 44, cy, 44, 16 }, v);
        }
    }

    static void DrawSide(UI::Canvas &canvas, const BoxDetails &d)
    {
        const UI::Rect a = SideArea;
        T::DrawSurface(canvas, a, 14);
        bool judge = false;
        for (const std::string &j : d.judge) judge |= !j.empty();
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, judge ? "JUDGE" : "MOVES", UI::Rect{ a.x + 12, a.y + 6, a.w - 24, 16 }, head);
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = T::WindowText;
        if (!judge)
        {
            for (int i = 0; i < 4; i++)
            {
                const UI::Rect row = { a.x + 8, a.y + 24 + i * 20, a.w - 16, 18 };
                canvas.FillRoundRect(row, 9, T::SurfaceRaised);
                // Stars Deluxe: the move's type as a coloured bar at the left, as on the X
                // menu tiles (the full type plates of the summary do not fit here).
                const UI::GameAssets *assets = UI::GetGameAssets();
                const u16 move = assets != nullptr ? assets->MoveByName(d.moves[i]) : 0;
                const UI::MoveInfo info = move != 0 ? assets->Move(move) : UI::MoveInfo();
                if (info.valid)
                    canvas.FillRoundRect(UI::Rect{ row.x + 5, row.y + 4, 4, row.h - 8 }, 2, T::TypeColor(info.type).light);
                T::DrawText(canvas, d.moves[i].empty() ? std::string("-") : d.moves[i],
                            UI::Rect{ row.x + 14, row.y + 1, row.w - 18, 16 }, text);
            }
            return;
        }
        // The game's chart order: HP, Attack, Defense, Sp. Atk, Sp. Def, Speed.
        static const char *const stat[6] = { "HP", "Atk", "SpA", "Def", "SpD", "Spe" };
        static const int order[6] = { 0, 1, 3, 2, 4, 5 };   // TextValue_0N -> row
        for (int n = 0; n < 6; n++)
        {
            int i = 0;
            for (int k = 0; k < 6; k++) if (order[k] == n) i = k;
            const s32 ry = a.y + 22 + n * 13;
            T::TextStyle l = head;
            T::DrawText(canvas, stat[n == 0 ? 0 : n == 1 ? 1 : n == 2 ? 3 : n == 3 ? 2 : n], UI::Rect{ a.x + 12, ry, 34, 14 }, l);
            text.color = d.judge[i] == "Best" ? T::SunGold : T::WindowText;
            T::DrawText(canvas, d.judge[i], UI::Rect{ a.x + 48, ry, a.w - 56, 14 }, text);
        }
    }

    static void Show(UI::Layer &layer, const UI::Surface &fb, const UI::Rect &area, u8 *pixels, bool fresh,
                     void (*draw)(UI::Canvas &, const BoxDetails &))
    {
        if (fresh || !layer.Matches(fb))
        {
            if (!layer.Setup(fb, area, 0, pixels, UI::ScreenBuffer::Bytes)) return;
            fresh = true;
        }
        if (fresh)
        {
            UI::Canvas canvas = layer.Begin();
            if (canvas.Recording())
                draw(canvas, s_draw);
        }
        layer.Present(fb);
    }

    bool BoxDetailsOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive() || !s_on)
        {
            s_info.Hide();
            s_side.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        if (!s_lock.TryLock())
        {
            bool fresh = false;
            // Recording layers never write the buffer; Setup only checks its size.
            u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
            if (pixels != nullptr && s_drawOn)
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                Show(s_info, fb, InfoArea, pixels, s_dirty || fresh, DrawInfo);
                Show(s_side, fb, SideArea, pixels, s_dirty || fresh, DrawSide);
                s_dirty = false;
            }
            s_lock.Unlock();
        }
        return false;
    }
}
