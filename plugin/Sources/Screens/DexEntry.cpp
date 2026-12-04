#include "Screens/Dialogue.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "ActionQueue.hpp"
#include "Screens/Pokedex.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: a Pokedex entry's text (category, height, weight, description) is on the
    // game's bottom screen, which the player does not see. The host shows it in a card on the
    // right of the top screen, beside the game's 3D model.
    struct Entry { std::string category, height, weight, description; bool on = false; };
    static Entry s_now, s_draw;
    static Mutex s_lock;
    static bool s_dirty = false;
    static UI::Layer s_layer;
    // The right column: category / height / weight in the top corner, the entry text in the
    // bottom corner (one card down the side crowded wide models: Mankey's fist, Zubat's wing).
    static constexpr UI::Rect Area = { 262, 4, 134, 232 };

    void DexEntryUpdate(const std::string &scene)
    {
        Entry now;
        if (UI::Record::HostActive() && scene == SceneDex && PokedexEntryShown() && !PokedexInfoHidden())
            now.on = DexEntryText(now.category, now.height, now.weight, now.description);
        if (!now.on) now = Entry();
        if (now.on != s_now.on || now.category != s_now.category || now.height != s_now.height
            || now.weight != s_now.weight || now.description != s_now.description)
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
    }

    static void Draw(UI::Canvas &canvas, const Entry &e)
    {
        const s32 x = Area.x + 10, w = Area.w - 20;
        // Top corner: category, height, weight.
        const UI::Rect top = { Area.x, Area.y, Area.w, 58 };
        T::DrawSolidSurface(canvas, top, 12);
        T::TextStyle cat;
        cat.size = T::TextSize::Small;
        cat.color = T::SunGold;
        cat.fit = true;
        T::DrawText(canvas, e.category, UI::Rect{ x, top.y + 5, w, 16 }, cat);
        T::TextStyle label;
        label.size = T::TextSize::Small;
        label.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::TextStyle value = label;
        value.color = T::WindowText;
        value.align = UI::Align::Right;
        T::DrawText(canvas, "Height", UI::Rect{ x, top.y + 22, 60, 16 }, label);
        T::DrawText(canvas, e.height, UI::Rect{ x + 44, top.y + 22, w - 44, 16 }, value);
        T::DrawText(canvas, "Weight", UI::Rect{ x, top.y + 38, 60, 16 }, label);
        T::DrawText(canvas, e.weight, UI::Rect{ x + 44, top.y + 38, w - 44, 16 }, value);

        // Bottom corner: the entry text, or a note while the Pokémon is only seen (the game's
        // category is "?????" then).
        // Wrapped to 88% of the width: the HD font runs ~10% wider than the measure ("...long, long"
        // ran past the card's edge).
        std::vector<std::string> lines = T::WrapText(e.description, w * 88 / 100, T::TextSize::Small, 16);
        const bool unknown = lines.empty() && e.category.find('?') != std::string::npos;
        if (unknown)
            lines.push_back("Not caught yet.");
        if (lines.empty())
            return;
        const size_t maxLines = 9;
        if (lines.size() > maxLines)
        {
            lines.resize(maxLines);
            std::string &last = lines.back();
            while (!last.empty() && T::MeasureText(last + "...", T::TextSize::Small) > w)
                last.pop_back();
            last += "...";
        }
        const s32 h = (s32)lines.size() * 15 + 12;
        const UI::Rect body = { Area.x, Area.Bottom() - h, Area.w, h };
        T::DrawSolidSurface(canvas, body, 12);
        T::TextStyle text = label;
        text.color = unknown ? UI::Rgb(0x8A, 0x9B, 0xB4) : T::WindowText;
        for (size_t i = 0; i < lines.size(); i++)
            T::DrawText(canvas, lines[i], UI::Rect{ x, body.y + 5 + (s32)i * 15, w, 16 }, text);
    }

    bool DexEntryOnScreen(const Screen &screen)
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
                s_layer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        return false;
    }
}
