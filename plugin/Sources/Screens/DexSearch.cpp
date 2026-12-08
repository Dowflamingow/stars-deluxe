#include "Screens/Dialogue.hpp"

#include <algorithm>
#include <cctype>
#include <vector>
#include <string>

#include "Buttons.hpp"
#include "Scene.hpp"
#include "Screens/NativeScreen.hpp"
#include "UI/Assets.hpp"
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

    // Stars Deluxe: the Pokedex search (Y in the list) is a form on the game's bottom screen:
    // Sort, Name, Type 1, Type 2, Color, Shape (and a top row that is unused here), with Reset
    // and Confirm. The host draws it at the right of the top screen, beside the icon grid;
    // the game keeps the input, its cursor and its pickers.
    struct Search
    {
        std::string labels[7], values[7];
        bool usable[7] = {};
        int cursor = -1;
        bool on = false;
        // A picker (A on a row): its title and rows top to bottom; a row's type (0xFF none)
        // when the list is the types (they show as icons, the text is a placeholder).
        bool picker = false;
        u8 type1 = 0xFF, type2 = 0xFF;   // the form's chosen types (see s_chosenType)
        std::string title;
        std::string rows[7];
        u8 rowType[7] = {};
        u8 rowAlpha[7] = {};
        int rowCount = 0, pickCursor = -1;
        // The game's question over the form (B with changes: "Do you want to exit without
        // changing your settings?") and its Yes / No.
        bool ask = false;
        std::string ask1, ask2;
        std::vector<std::string> choices;
        int choice = -1;
        bool operator!=(const Search &o) const
        {
            if (ask != o.ask || ask1 != o.ask1 || ask2 != o.ask2 || choices != o.choices || choice != o.choice) return true;
            if (on != o.on || cursor != o.cursor || picker != o.picker || title != o.title || rowCount != o.rowCount
                || pickCursor != o.pickCursor || type1 != o.type1 || type2 != o.type2) return true;
            for (int i = 0; i < rowCount; i++)
                if (rows[i] != o.rows[i] || rowType[i] != o.rowType[i] || rowAlpha[i] != o.rowAlpha[i]) return true;
            for (int i = 0; i < 7; i++)
                if (labels[i] != o.labels[i] || values[i] != o.values[i] || usable[i] != o.usable[i]) return true;
            return false;
        }
    };
    static Search s_now, s_draw;
    // The types chosen in the pickers ("Type 1", "Type 2"; 0xFF none): the form shows a set
    // type as an icon over a hidden placeholder, so it is remembered from the picker (A on a
    // type row) and cleared by Reset (X) or "—".
    static u8 s_chosenType[2] = { 0xFF, 0xFF };
    static u8 s_pickType = 0xFF;
    static int s_pickSlot = -1;
    // The Shape row: the game shows the chosen shape as a picture with no text, so the HD form read
    // "-" with a shape set (seen on the Thor, 28 Nov). Tracked from its picker: "—" row or not.
    static bool s_shapeSet = false, s_shapePickDash = true, s_shapeWasUp = false;
    static u32 s_shapeA = 0;
    static u32 s_pickA = 0, s_formX = 0;
    static bool s_pickWasUp = false, s_pickDash = false;
    static Mutex s_lock;
    static bool s_dirty = false;
    static bool s_hidden = false;
    static UI::Layer s_layer;
    static constexpr UI::Rect Area = { 212, 20, 184, 216 };

    void DexSearchUpdate(const std::string &scene)
    {
        Search now;
        const bool host = UI::Record::HostActive() && scene == SceneDex;
        if (host)
            now.on = DexSearchRows(now.labels, now.values, now.usable, now.cursor);
        std::string title;
        std::vector<DexPickerRow> rows;
        int pickCursor = -1;
        // The Shape picker's options are pictures with no text (only its "—" row reads): drawn
        // as rows they came out blank. It stays the game's own picker.
        const bool picker = host && !now.on && DexPicker(title, rows, pickCursor);
        const bool shapeUp = picker && title.find("Shape") != std::string::npos;
        if (shapeUp)
        {
            if (!s_shapeWasUp)
                s_shapeA = ButtonsAPresses();
            // Frozen once A is pressed (the picker stays a frame or two while it closes).
            if (ButtonsAPresses() == s_shapeA && pickCursor >= 0 && pickCursor < (int)rows.size())
                s_shapePickDash = rows[pickCursor].text.find("\xE2\x80\x94") != std::string::npos
                                  || rows[pickCursor].text == "-";
        }
        else if (s_shapeWasUp && ButtonsAPresses() != s_shapeA)
            s_shapeSet = !s_shapePickDash;
        s_shapeWasUp = shapeUp;
        if (picker && !shapeUp)
        {
            // Type lists ("—" then the 18 types in the game's order) show icons: a row's entry
            // from its place, the scroll slider giving the first full row (106 at the top,
            // -106 at the bottom; 14 steps over 19 entries, 5 rows in full view).
            const bool types = title.find("Type") != std::string::npos;
            const int top = (int)((106.f - DexPickerSlider()) / (212.f / 14.f) + .5f);
            bool any = false;
            now.picker = true;
            now.title = title;
            now.pickCursor = pickCursor;
            for (const DexPickerRow &row : rows)
            {
                if (now.rowCount >= 7) break;
                const int i = now.rowCount++;
                now.rowAlpha[i] = row.alpha;
                now.rowType[i] = 0xFF;
                const int entry = top + (int)((93.f - row.y) / 42.f + (row.y <= 93.f ? .5f : -.5f));
                if (row.shown)
                    now.rows[i] = row.text;
                else if (types && entry >= 1 && entry <= 18)
                {
                    now.rowType[i] = (u8)(entry - 1);
                    now.rows[i] = UI::AssetTypeName((u8)(entry - 1));
                }
                any = any || !now.rows[i].empty();
            }
            now.on = any;
            if (!any)
                now.picker = false;
        }
        if (!now.on)
            now = Search();
        if (now.on && !now.picker && CommandQuestion(now.ask1, now.ask2, now.choices, now.choice))
            now.ask = true;
        else
            now.ask1.clear(), now.ask2.clear(), now.choices.clear(), now.choice = -1;
        // A picker closing with A: its row under the cursor is the new value.
        if (now.picker)
        {
            if (!s_pickWasUp)
                s_pickA = ButtonsAPresses();
            // Frozen once A is pressed: the picker stays up a frame or two while it closes,
            // without its cursor.
            if (ButtonsAPresses() == s_pickA && now.pickCursor >= 0)
            {
                s_pickSlot = now.title.find("2") != std::string::npos ? 1 : now.title.find("Type") != std::string::npos ? 0 : -1;
                s_pickType = now.rowType[now.pickCursor];
                s_pickDash = now.rowType[now.pickCursor] == 0xFF;
            }
        }
        else if (s_pickWasUp && ButtonsAPresses() != s_pickA && s_pickSlot >= 0)
            s_chosenType[s_pickSlot] = s_pickDash ? (u8)0xFF : s_pickType;
        s_pickWasUp = now.picker;
        if (now.on && !now.picker)
        {
            if (ButtonsXPresses() != s_formX)
            {
                s_chosenType[0] = s_chosenType[1] = 0xFF;   // Reset
                s_shapeSet = false;
            }
        }
        s_formX = ButtonsXPresses();
        if (!host || scene != SceneDex)
        {
            s_chosenType[0] = s_chosenType[1] = 0xFF;
            s_shapeSet = false;
        }
        // Shape set: the row says so (the game's own row has only a picture).
        for (int i = 0; i < 7 && s_shapeSet; i++)
            if (now.labels[i] == "Shape")
                now.values[i] = "Set";
        now.type1 = s_chosenType[0];
        now.type2 = s_chosenType[1];
        if (now != s_now)
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        if (now.on != s_hidden)
        {
            SetDexSearchHidden(now.on);
            s_hidden = now.on;
        }
    }

    bool DexSearchShown(void) { return s_now.on; }
    std::string DexSearchDebug(void)
    {
        return Utils::Format("chosen %u %u, pick slot %d type %u dash %d, A %lu/%lu, was up %d", s_chosenType[0], s_chosenType[1],
                             s_pickSlot, s_pickType, (int)s_pickDash, ButtonsAPresses(), s_pickA, (int)s_pickWasUp);
    }

    static void DrawPicker(UI::Canvas &canvas, const Search &s)
    {
        T::DrawSurface(canvas, Area, 14);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        std::string title = s.title;
        for (char &c : title) c = (char)std::toupper((unsigned char)c);
        T::DrawText(canvas, title, UI::Rect{ Area.x + 12, Area.y + 6, 160, 16 }, head);
        // The game's rows, 42 px apart on its screen: here 26 px; the half-shown top and
        // bottom rows (the list scrolling) are left out.
        s32 y = Area.y + 26;
        const s32 x = Area.x + 8, w = Area.w - 16;
        for (int i = 0; i < s.rowCount; i++)
        {
            if (s.rowAlpha[i] < 200)
                continue;
            const UI::Rect r = { x, y, w, 24 };
            canvas.FillRoundRect(r, 9, T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
            if (i == s.pickCursor)
            {
                canvas.Tag(599, 110);
                canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
            }
            if (s.rowType[i] != 0xFF)
                T::DrawTypePlate(canvas, UI::Rect{ r.x + (r.w - 72) / 2, r.y + 4, 72, 16 }, s.rowType[i], s.rows[i]);
            else
            {
                T::TextStyle text;
                text.size = T::TextSize::Small;
                text.align = UI::Align::Center;
                text.color = T::WindowText;
                T::DrawText(canvas, s.rows[i], UI::Rect{ r.x + 6, r.y + 4, r.w - 12, 16 }, text);
            }
            y += 28;
        }
        const s32 py = Area.Bottom() - 6 - T::PromptHeight;
        s32 px = Area.x + 10;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::A, "Choose") + 6;
        T::DrawButtonPrompt(canvas, px, py, T::Button::B, "Back");
    }

    // The game's question (it hid the form behind its own box): the two lines, then its
    // choices as rows with the cursor.
    static void DrawQuestion(UI::Canvas &canvas, const Search &s)
    {
        T::DrawSurface(canvas, Area, 14);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "SEARCH", UI::Rect{ Area.x + 12, Area.y + 6, 120, 16 }, head);
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = T::WindowText;
        const UI::Rect line = { Area.x + 12, Area.y + 30, Area.w - 24, 16 };
        text.fit = T::MeasureText(s.ask1, text.size) > line.w;
        T::DrawText(canvas, s.ask1, line, text);
        text.fit = T::MeasureText(s.ask2, text.size) > line.w;
        T::DrawText(canvas, s.ask2, UI::Rect{ line.x, line.y + 18, line.w, 16 }, text);
        s32 y = Area.y + 82;
        const s32 x = Area.x + 8, w = Area.w - 16;
        for (size_t i = 0; i < s.choices.size(); i++)
        {
            const UI::Rect r = { x, y, w, 24 };
            canvas.FillRoundRect(r, 9, T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
            if ((int)i == s.choice)
            {
                canvas.Tag(597, 110);
                canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
            }
            T::TextStyle t = text;
            t.fit = false;
            t.align = UI::Align::Center;
            T::DrawText(canvas, s.choices[i], UI::Rect{ r.x + 6, r.y + 4, r.w - 12, 16 }, t);
            y += 28;
        }
        const s32 py = Area.Bottom() - 6 - T::PromptHeight;
        T::DrawButtonPrompt(canvas, Area.x + 10, py, T::Button::A, "Choose");
    }

    static void Draw(UI::Canvas &canvas, const Search &s)
    {
        if (s.picker)
        {
            DrawPicker(canvas, s);
            return;
        }
        if (s.ask)
        {
            DrawQuestion(canvas, s);
            return;
        }
        T::DrawSurface(canvas, Area, 14);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "SEARCH", UI::Rect{ Area.x + 12, Area.y + 6, 120, 16 }, head);
        s32 y = Area.y + 24;
        const s32 rowH = 22, pitch = 24, x = Area.x + 8, w = Area.w - 16;
        for (int i = 0; i < 7; i++)
        {
            // A faded row is one the game doesn't show: the unused top row ("??????"), or the one
            // just past the end of its five visible rows, faded as a preview (it read as a
            // greyed-out option: Shape, then Name). Every option of the form can be used.
            if (s.labels[i].empty() || !s.usable[i])
                continue;
            const UI::Rect r = { x, y, w, rowH };
            canvas.Group((u16)(80 + i));     // the rows come in one after another
            canvas.FillRoundRect(r, 9, T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
            if (i == s.cursor)
            {
                canvas.Tag(596, 110);        // the gold frame glides to the next row
                canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
            }
            T::TextStyle label;
            label.size = T::TextSize::Small;
            label.color = s.usable[i] ? UI::Rgb(0xB8, 0xC4, 0xD6) : UI::Rgb(0x6A, 0x78, 0x8C);
            T::DrawText(canvas, s.labels[i], UI::Rect{ r.x + 10, r.y + 3, 70, 16 }, label);
            T::TextStyle value = label;
            value.color = s.usable[i] ? T::WindowText : UI::Rgb(0x6A, 0x78, 0x8C);
            value.align = UI::Align::Right;
            const u8 type = s.labels[i] == "Type 1" ? s.type1 : s.labels[i] == "Type 2" ? s.type2 : (u8)0xFF;
            if (type != 0xFF)
                T::DrawTypePlate(canvas, UI::Rect{ r.Right() - 10 - 64, r.y + 4, 64, 14 }, type, UI::AssetTypeName(type));
            else
            {
                const std::string v = s.values[i].empty() || s.values[i] == "?" ? std::string("-") : s.values[i];
                // From just after the label ("Sort" is short), so "Heaviest->Lightest" fits whole;
                // shrunk only if it still doesn't.
                const s32 x = r.x + 10 + std::min<s32>(64, T::MeasureText(s.labels[i], label.size)) + 10;
                const UI::Rect box = { x, r.y + 3, r.Right() - 10 - x, 16 };
                value.fit = T::MeasureText(v, value.size) > box.w;
                T::DrawText(canvas, v, box, value);
            }
            y += pitch;
        }
        canvas.Group(0);
        // Two prompt lines: the three do not fit the panel's width on one.
        const s32 py = Area.Bottom() - 6 - 2 * T::PromptHeight - 2;
        s32 px = Area.x + 10;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::A, "Change") + 6;
        T::DrawButtonPrompt(canvas, px, py, T::Button::X, "Reset");
        px = Area.x + 10;
        px += T::DrawButtonPrompt(canvas, px, py + T::PromptHeight + 2, T::Button::Y, "Search") + 6;
        T::DrawButtonPrompt(canvas, px, py + T::PromptHeight + 2, T::Button::B, "Back");
    }

    bool DexSearchOnScreen(const Screen &screen)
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
