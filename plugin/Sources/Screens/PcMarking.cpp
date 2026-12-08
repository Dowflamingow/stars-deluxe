#include "Screens/Dialogue.hpp"

#include <string>

#include "Scene.hpp"
#include "Screens/NativeScreen.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Layout.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: the PC's Marking window (slot menu > Marking) in HD, over the boxes. The
    // game keeps its window on the bottom screen and all the input (d-pad, A to cycle a mark
    // off / blue / red, Confirm, Cancel); this card shows the six marks, their state and the
    // game's cursor (read from the window's panes, Widescreen.cpp BoxMarking).
    struct Marks
    {
        u8 state[6] = {};
        int cursor = -1;
        bool on = false;
        bool operator!=(const Marks &o) const
        {
            if (on != o.on || cursor != o.cursor) return true;
            for (int i = 0; i < 6; i++)
                if (state[i] != o.state[i]) return true;
            return false;
        }
    };
    static Marks s_now, s_draw;
    static Mutex s_lock;
    static bool s_dirty = false;
    static UI::Layer s_layer;
    // Above the message strip ("Choose a mark."), which says what to do; the footer has A / B.
    static constexpr UI::Rect Area = { 124, 16, 152, 168 };

    void PcMarkingUpdate(const std::string &scene)
    {
        Marks now;
        if (UI::Record::HostActive() && scene == SceneBox)
            now.on = BoxMarking(now.state, now.cursor);
        if (!now.on)
            now = Marks();
        if (now != s_now)
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
    }

    bool PcMarkingShown(void) { return s_now.on; }

    // The six marks, in the game's order: circle, triangle, square, heart, star, diamond;
    // about 12 px across, centred on (cx, cy).
    static void DrawMark(UI::Canvas &canvas, int mark, float cx, float cy, UI::Color c)
    {
        switch (mark)
        {
        case 0:
            canvas.FillRoundRect(UI::Rect{ (s32)cx - 6, (s32)cy - 6, 12, 12 }, 6, c);
            break;
        case 1:
            canvas.FillTriangle(cx, cy - 6.5f, cx + 7.f, cy + 5.5f, cx - 7.f, cy + 5.5f, c);
            break;
        case 2:
            canvas.FillRect(UI::Rect{ (s32)cx - 5, (s32)cy - 5, 11, 11 }, c);
            break;
        case 3:
            canvas.FillRoundRect(UI::Rect{ (s32)cx - 6, (s32)cy - 6, 7, 7 }, 3, c);
            canvas.FillRoundRect(UI::Rect{ (s32)cx, (s32)cy - 6, 7, 7 }, 3, c);
            canvas.FillTriangle(cx - 6.f, cy - 1.f, cx + 7.f, cy - 1.f, cx + .5f, cy + 6.5f, c);
            break;
        case 4:
        {
            static const float px[10] = { 0, 1.6f, 6.6f, 2.6f, 4.1f, 0, -4.1f, -2.6f, -6.6f, -1.6f };
            static const float py[10] = { -7, -2.2f, -2.2f, 1, 6.5f, 3.4f, 6.5f, 1, -2.2f, -2.2f };
            for (int i = 0; i < 10; i++)
            {
                const int next = (i + 1) % 10;
                canvas.FillTriangle(cx, cy, cx + px[i], cy + py[i], cx + px[next], cy + py[next], c);
            }
            break;
        }
        default:
            canvas.FillTriangle(cx, cy - 7.f, cx + 6.f, cy, cx - 6.f, cy, c);
            canvas.FillTriangle(cx - 6.f, cy, cx + 6.f, cy, cx, cy + 7.f, c);
            break;
        }
    }

    static void Draw(UI::Canvas &canvas, const Marks &m)
    {
        T::DrawSurface(canvas, Area, 14);
        // Solid: the box name and the Pokémon's tab behind it read through the glass.
        canvas.FillRoundRect(Area, 14, UI::Rgb(0x0E, 0x1B, 0x2E, 0xFF));
        canvas.StrokeRoundRect(Area, 14, T::SurfaceEdge, 1);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "MARKING", UI::Rect{ Area.x + 12, Area.y + 6, 120, 16 }, head);
        static const UI::Color off = UI::Rgb(0x5E, 0x6C, 0x82), blue = UI::Rgb(0x3A, 0x8D, 0xFF),
                               red = UI::Rgb(0xFF, 0x4F, 0x8A);
        const s32 cellW = 62, cellH = 26, gap = 6;
        const s32 x0 = Area.x + (Area.w - 2 * cellW - gap) / 2, y0 = Area.y + 26;
        for (int i = 0; i < 6; i++)
        {
            const UI::Rect r = { x0 + (i % 2) * (cellW + gap), y0 + (i / 2) * (cellH + 4), cellW, cellH };
            canvas.Group((u16)(100 + i));     // the marks come in one after another
            canvas.FillRoundRect(r, 9, m.state[i] ? T::SurfaceRaised : UI::Rgb(0x12, 0x1C, 0x2E));
            canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
            if (i == m.cursor)
            {
                canvas.Tag(598, 110);        // the gold frame glides with the game's cursor
                canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
            }
            DrawMark(canvas, i, r.x + r.w / 2.f, r.y + r.h / 2.f, m.state[i] == 1 ? blue : m.state[i] == 2 ? red : off);
        }
        canvas.Group(0);
        // Confirm and Cancel, as the game's two buttons under the marks: stacked, as the game
        // has them (Down from Confirm goes to Cancel).
        const s32 by = y0 + 3 * (cellH + 4) + 2;
        static const char *const labels[2] = { "Confirm", "Cancel" };
        for (int i = 0; i < 2; i++)
        {
            const UI::Rect r = { x0, by + i * 24, 2 * cellW + gap, 20 };
            const bool at = m.cursor == 6 + i;
            canvas.Group((u16)(106 + i));
            canvas.FillRoundRect(r, 11, at ? T::SunGold : T::SurfaceRaised);
            if (!at)
                canvas.StrokeRoundRect(r, 11, T::SurfaceEdge, 1);
            if (at)
                canvas.Tag(598, 110);
            T::TextStyle label;
            label.size = T::TextSize::Small;
            label.align = UI::Align::Center;
            label.color = at ? T::ListText : T::WindowText;
            T::DrawText(canvas, labels[i], UI::Rect{ r.x, r.y + 2, r.w, 16 }, label);
        }
        canvas.Group(0);
    }

    bool PcMarkingOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive())
        {
            s_layer.Hide();
            return false;
        }
        if (!s_lock.TryLock())
        {
            if (!s_draw.on)
                s_layer.Hide();
            else
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                bool fresh = s_dirty;
                if (!s_layer.Matches(fb))
                {
                    s_layer.Setup(fb, Area, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_layer.Begin();
                    if (canvas.Recording())
                        Draw(canvas, s_draw);
                }
                s_layer.SetLevel(1);
                s_layer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        return false;
    }
}
