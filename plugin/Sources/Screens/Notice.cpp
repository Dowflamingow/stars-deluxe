#include "Screens/Notice.hpp"

#include <algorithm>

#include <CTRPluginFramework.hpp>

#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Screens/XMenuGrid.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    struct Notice { std::string text; NoticeKind kind = NoticeKind::Done; unsigned frames = 0; unsigned seq = 0; };
    static Notice s_next;               // set by ShowNotice, under s_lock
    static Notice s_shown;              // the drawing thread's copy
    static Mutex s_lock;
    static UI::Layer s_layer;
    static unsigned s_seq = 0, s_drawnSeq = 0;
    // The top right, clear of the place tag (top left) and the dialogue box (bottom).
    static constexpr UI::Rect Area = { 8, 8, 388, 28 };   // the pill sits at its right end

    void ShowNotice(const std::string &text, NoticeKind kind, unsigned frames)
    {
        if (!UI::Record::HostActive())
        {
            OSD::Notify(text);
            return;
        }
        s_lock.Lock();
        s_next.text = text;
        s_next.kind = kind;
        s_next.frames = frames;
        s_next.seq = ++s_seq;
        s_lock.Unlock();
    }

    static volatile bool s_showing = false;
    bool NoticeShowing(void) { return s_showing || s_next.seq != s_shown.seq; }

    bool NoticeOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive())
        {
            s_layer.Hide();
            return false;
        }
        s_lock.Lock();
        const bool fresh = s_next.seq != s_shown.seq;
        if (fresh)
            s_shown = s_next;
        s_lock.Unlock();
        s_showing = s_shown.frames != 0 && !s_shown.text.empty();
        if (!s_showing)
        {
            s_layer.Hide();
            return false;
        }
        s_shown.frames--;
        const UI::Surface fb = SurfaceFromScreen(screen);
        static bool s_wasBesideMenu = false;
        const bool besideMenu = XMenuShownNow() && XMenuDocked();
        bool redraw = fresh || s_drawnSeq != s_shown.seq || besideMenu != s_wasBesideMenu;
        s_wasBesideMenu = besideMenu;
        if (!s_layer.Matches(fb))
        {
            s_layer.Setup(fb, Area, 0, nullptr, 0);
            redraw = true;
        }
        if (redraw)
        {
            UI::Canvas canvas = s_layer.Begin();
            if (canvas.Recording())
            {
                const s32 w = std::min<s32>(T::MeasureText(s_shown.text, T::TextSize::Small) + 36, Area.w);
                // With the X menu's dock up (after saving from it), left of the dock instead of
                // over its first row.
                const s32 right = XMenuShownNow() && XMenuDocked() ? XMenuActiveArea().x - 6 : Area.Right();
                const UI::Rect box = { right - w, Area.y, w, 26 };
                canvas.Shadow(box, 13);
                canvas.FillRoundRect(box, 13, UI::Rgb(0x0E, 0x1B, 0x2E, 0xC8));
                canvas.StrokeRoundRect(box, 13, T::SurfaceEdge, 1);
                // A dot: gold while it works, lagoon when done, coral for a problem.
                const UI::Color dot = s_shown.kind == NoticeKind::Busy ? T::SunGold
                                      : s_shown.kind == NoticeKind::Done ? T::Lagoon : T::Coral;
                canvas.FillRoundRect(UI::Rect{ box.x + 10, box.y + 8, 10, 10 }, 5, dot);
                T::TextStyle text;
                text.size = T::TextSize::Small;
                text.color = T::WindowText;
                T::DrawText(canvas, s_shown.text, UI::Rect{ box.x + 26, box.y + 5, box.w - 34, 16 }, text);
            }
            s_drawnSeq = s_shown.seq;
        }
        s_layer.SetLevel(1);
        s_layer.Present(fb);
        return false;
    }
}
