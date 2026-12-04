#include "Screens/Dialogue.hpp"

#include <array>

#include "ActionQueue.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: the game announces a new area with a wide wave banner across the bottom
    // of the top screen. Here it becomes a small tag at the top left, out of the way of the
    // player and of the dialogue box: a gold marker, the place name, and (when the game
    // gives two lines) the second line under it in the secondary colour.
    struct Place { std::string line1, line2; };
    static Place s_place, s_draw;       // plugin thread; under s_lock
    static Mutex s_lock;
    static bool s_dirty = false;
    static bool s_hidden = false;
    static UI::Layer s_layer;
    static constexpr UI::Rect Area = { 10, 10, 200, 46 };

    void PlaceBannerUpdate(const std::string &scene)
    {
        const bool host = UI::Record::HostActive() && scene == SceneField;
        Place now;
        if (!host || !PlaceBannerLines(now.line1, now.line2))
            now = Place();
        if (now.line1 != s_place.line1 || now.line2 != s_place.line2)
        {
            s_lock.Lock();
            s_draw = s_place = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        if (host != s_hidden)
        {
            SetPlaceBannerHidden(host);
            s_hidden = host;
        }
    }

    bool PlaceBannerOnScreen(const Screen &screen)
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
            if (s_draw.line1.empty())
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
                    {
                        const bool two = !s_draw.line2.empty();
                        s32 w = T::MeasureText(s_draw.line1, T::TextSize::Small);
                        if (two)
                            w = std::max<s32>(w, T::MeasureText(s_draw.line2, T::TextSize::Small));
                        w = std::min<s32>(w + 46, Area.w);
                        const UI::Rect box = { Area.x, Area.y, w, two ? 44 : 26 };
                        canvas.Shadow(box, 13);
                        canvas.FillRoundRect(box, 13, UI::Rgb(0x0E, 0x1B, 0x2E, 0xB0));
                        canvas.StrokeRoundRect(box, 13, T::SurfaceEdge, 1);
                        // Marker: a gold diamond with a navy centre.
                        const float cx = (float)box.x + 16, cy = (float)box.y + 13;
                        canvas.FillTriangle(cx - 6, cy, cx, cy - 6, cx + 6, cy, T::SunGold);
                        canvas.FillTriangle(cx - 6, cy, cx, cy + 6, cx + 6, cy, T::SunGold);
                        canvas.FillRect(UI::Rect{ (s32)cx - 1, (s32)cy - 1, 3, 3 }, T::SurfaceFill);
                        T::TextStyle text;
                        text.size = T::TextSize::Small;
                        text.color = T::WindowText;
                        T::DrawText(canvas, s_draw.line1, UI::Rect{ box.x + 30, box.y + 5, box.w - 40, 16 }, text);
                        if (two)
                        {
                            text.color = T::Lagoon;
                            T::DrawText(canvas, s_draw.line2, UI::Rect{ box.x + 30, box.y + 23, box.w - 40, 16 }, text);
                        }
                    }
                }
                s_layer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        return false;
    }
}
