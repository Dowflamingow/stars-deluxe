#include "Screens/Dialogue.hpp"
#include "Cursor.hpp"
#include "Buttons.hpp"

#include <array>

#include "ActionQueue.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "UI/SpeakerColors.hpp"
#include <cctype>
#include <cstring>
#include "Widescreen.hpp"
#include "Screens/BattleScreen.hpp"
#include "Screens/Boxes.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // The speaker's tag colours (UI/SpeakerColors.hpp, from the modern Alola palette): by name, as
    // the game writes it, also with a title in front ("Professor Kukui", "Captain Ilima").
    static void SpeakerTag(const std::string &who, UI::Color &fill, UI::Color &text)
    {
        auto lower = [](std::string t) { for (char &c : t) c = (char)std::tolower((unsigned char)c); return t; };
        std::string name = lower(who);
        static const char *const titles[] = { "professor ", "prof. ", "captain ", "kahuna ", "aether president ", "dr. " };
        for (const char *t : titles)
            if (name.compare(0, std::strlen(t), t) == 0)
                name = name.substr(std::strlen(t));
        for (const UI::Theme::SpeakerColor &c : UI::Theme::SpeakerColors)
            if (lower(c.name) == name)
            {
                fill = c.fill;
                text = c.text;
                return;
            }
        fill = UI::Theme::SpeakerDefaultFill;
        text = UI::Theme::SpeakerDefaultText;
    }

    static std::string s_speakerTest;   // DialogueSpeakerTest
    void DialogueSpeakerTest(const std::string &name) { s_speakerTest = name == "off" ? std::string() : name; }

    struct Lines { std::string line1, line2, name; bool choosing = false; };
    static Lines s_lines, s_draw;       // plugin thread; under s_lock
    // The field's story captions ("Three months later...", "The next day..."), in the HD font.
    struct Caption { std::string line1, line2; int alpha = 0; };
    static Caption s_cap, s_drawCap;
    static bool s_capDirty = false;
    static UI::Layer s_capLayer;
    static constexpr UI::Rect CapArea = { 40, 92, 320, 56 };
    static Mutex s_lock;
    static bool s_dirty = false;
    static int s_hideMode = 0;          // 0 none, 1 the field's talk window, 2 the evolution scene's
    static UI::Layer s_layer;
    // A wide strip above the bottom edge, with room above it for the speaker tag.
    static constexpr UI::Rect Area = { 40, 172, 320, 62 };

    // A tap on the field's HD message box (phones, Mac; host flag 8) is A, as the button: the
    // game's touch screen spans the picture there, so the touch is hidden from the game and the
    // host's tap block is lifted while the box waits (no choice list up).
    static bool s_takesTaps = false;
    bool DialogueTakesTaps(void) { return s_takesTaps; }
    static void DialogueTaps(bool boxUp)
    {
        static bool s_was = false;
        static u32 s_after = 0;
        const bool take = boxUp && UI::Record::HostTapsOnPicture();
        if (take) s_after = 12;
        else if (s_after > 0) s_after--;
        s_takesTaps = take;
        CursorHideTouch(4, take || s_after > 0);
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!take || !began)
            return;
        float x, y;
        TouchToLayer(tx, ty, x, y);
        if (x >= Area.x && x < Area.Right() && y >= Area.y && y < Area.Bottom())
            ButtonsPress(Key::A, 3);
    }

    void DialogueUpdate(const std::string &scene)
    {
        {
            Caption cap;
            // The story captions ("Three months later..." at the end of the intro's opening movie,
            // scene main:0064787C; "The next day..." in the field).
            const bool field = UI::Record::HostActive() && (scene == SceneField || scene == "main:0064787C");
            SetStoryCaptionHidden(field);
            if (field && StoryCaption(cap.line1, cap.line2, cap.alpha))
                cap.alpha = cap.alpha / 16 * 16 + (cap.alpha >= 248 ? 15 : 0);   // redraw in 16 steps of the fade
            else
                cap = Caption();
            if (cap.line1 != s_cap.line1 || cap.line2 != s_cap.line2 || cap.alpha != s_cap.alpha)
            {
                s_lock.Lock();
                s_drawCap = s_cap = cap;
                s_capDirty = true;
                s_lock.Unlock();
            }
        }
        Lines now;
        const bool boxMenu = scene == SceneBox && BoxesMenuUp();
        // The look picker and the name entry use the field's talk window (Pos_TalkWindow).
        const bool place = scene == SceneField || scene == "HeroSelect" || scene == "StrInput" || BattleScreenCatchQuestion();
        // The evolution scene's messages ("What? Weedle is evolving!", "Congratulations! ..."):
        // the same two-line layout as the Options description (Null_Text1 < Null_Text).
        const bool evolution = scene == "Evolution";
        // The intro (a new game: Kukui's video call, the look picker, the name entry) has its own
        // message box, which showed in the game's look (owner's playtest, 28 Nov).
        const bool intro = scene == "main:0064787C";
        const bool on = UI::Record::HostActive()
                        && (intro ? IntroMessageLines(now.line1, now.line2)
                            : boxMenu ? BoxMessageLines(now.line1, now.line2)
                            : evolution ? OptionsDescription(now.line1, now.line2)
                                        : place && FieldDialogueLines(now.line1, now.line2, now.name));
        if (!on)
            now = Lines();
        // Test only (`speakertest NAME`, `speakertest off`): the tag shows NAME on any message, so
        // each speaker's colour can be checked by eye.
        if (!now.line1.empty() && !s_speakerTest.empty())
            now.name = s_speakerTest;
        // A choice list is waiting (Buy / Sell, Yes / No): no "press A" arrow then.
        if (!now.line1.empty())
        {
            std::vector<std::string> labels;
            int cursor = -1;
            now.choosing = (FieldChoices(labels, cursor) && !labels.empty()) || ShopCounterUp();
        }
        DialogueTaps(scene == SceneField && !now.line1.empty() && !now.choosing);
        // The PC's question under its slot menu drops out for a few frames while the menu's
        // cursor moves: hold it (it faded out and back in on every move).
        static u32 s_frame = 0, s_seenAt = 0;
        s_frame++;
        if (!now.line1.empty())
            s_seenAt = s_frame;
        else if (scene == SceneBox && !s_lines.line1.empty() && (s_frame - s_seenAt <= 30 || boxMenu))
            now = s_lines;
        if (now.line1 != s_lines.line1 || now.line2 != s_lines.line2 || now.name != s_lines.name
            || now.choosing != s_lines.choosing)
        {
            s_lock.Lock();
            s_draw = s_lines = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        // The window is hidden for as long as the host draws in the field, not only while
        // text is up: its frame fades in a few frames before the text is there.
        // In the evolution scene: its window (Window_00 / _01), text and arrow (prefix match).
        const int hide = !UI::Record::HostActive() ? 0 : place ? 1 : evolution ? 2 : intro ? 3 : 0;
        if (hide != s_hideMode)
        {
            static const char *const field[] = { "Pos_TalkWindow" };
            static const char *const evo[] = { "Window_0", "Null_Text", "Cursor_0" };
            static const char *const introBox[] = { "TextMsg_0", "BG_00", "Cur_00" };
            if (hide == 2)
                SetHiddenPanes(evo, 3, 1);
            else if (hide == 3)
                SetHiddenPanes(introBox, 3, 1);
            else
                SetHiddenPanes(field, hide ? 1 : 0, 1);
            s_hideMode = hide;
        }
    }

    bool DialogueOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive())
        {
            s_layer.Hide();
            s_capLayer.Hide();
            return false;
        }
        if (!s_lock.TryLock())
        {
            if (s_drawCap.line1.empty() && s_drawCap.line2.empty())
                s_capLayer.Hide();
            else
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                bool fresh = s_capDirty;
                if (!s_capLayer.Matches(fb))
                {
                    s_capLayer.Setup(fb, CapArea, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_capLayer.Begin();
                    if (canvas.Recording())
                    {
                        const u8 a = (u8)(s_drawCap.alpha > 255 ? 255 : s_drawCap.alpha);
                        T::TextStyle text;
                        text.size = T::TextSize::Body;
                        text.color = UI::Rgb(0xF2, 0xF4, 0xF8, a);
                        text.align = UI::Align::Center;
                        const bool two = !s_drawCap.line2.empty();
                        T::DrawText(canvas, s_drawCap.line1, UI::Rect{ CapArea.x, CapArea.y + (two ? 6 : 16), CapArea.w, 22 }, text);
                        if (two)
                            T::DrawText(canvas, s_drawCap.line2, UI::Rect{ CapArea.x, CapArea.y + 28, CapArea.w, 22 }, text);
                        // A short gold rule under it, the Stars Deluxe accent.
                        const s32 rw = 48;
                        canvas.FillRoundRect(UI::Rect{ CapArea.x + (CapArea.w - rw) / 2, CapArea.Bottom() - 4, rw, 2 }, 1,
                                             UI::Rgb(0xFF, 0xC9, 0x3C, (u8)(a * 3 / 4)));
                    }
                }
                s_capLayer.Present(fb);
            }
            s_capDirty = false;
            const bool show = !s_draw.line1.empty() || !s_draw.line2.empty();
            if (!show)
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
                        const UI::Rect box = { Area.x, Area.y + 14, Area.w, Area.h - 14 };
                        canvas.Shadow(box, 14);
                        canvas.FillRoundRect(box, 14, UI::Rgb(0x0E, 0x1B, 0x2E, 0xC0));
                        canvas.StrokeRoundRect(box, 14, T::SurfaceEdge, 1);
                        T::TextStyle text;
                        text.size = T::TextSize::Small;
                        text.color = T::WindowText;
                        const bool two = !s_draw.line2.empty();
                        canvas.SetReveal(true);
                        T::DrawText(canvas, s_draw.line1, UI::Rect{ box.x + 16, box.y + (two ? 7 : 15), box.w - 44, 16 }, text);
                        if (two)
                            T::DrawText(canvas, s_draw.line2, UI::Rect{ box.x + 16, box.y + 25, box.w - 44, 16 }, text);
                        canvas.SetReveal(false);
                        // "Press A": a small gold arrow at the lower right.
                        const float ax = (float)box.Right() - 22, ay = (float)box.Bottom() - 16;
                        if (!s_draw.choosing)
                            canvas.FillTriangle(ax, ay, ax + 10, ay, ax + 5, ay + 7, T::SunGold);
                        if (!s_draw.name.empty())
                        {
                            // The speaker's own colour (owner, 4 Dec: hex's idea, done so it reads
                            // well): a light pill with dark text in the same hue, a soft shadow and
                            // a thin light rim so it sits on the glass.
                            UI::Color fill, ink;
                            SpeakerTag(s_draw.name, fill, ink);
                            T::TextStyle tag = text;
                            tag.color = ink;
                            tag.align = UI::Align::Center;
                            const s32 w = T::MeasureText(s_draw.name, T::TextSize::Small) + 26;
                            const UI::Rect plate = { box.x + 14, Area.y, w, 22 };
                            canvas.Shadow(plate, 11);
                            canvas.FillRoundRect(plate, 11, fill);
                            canvas.StrokeRoundRect(plate, 11, UI::Rgb(0xFF, 0xFF, 0xFF, 0x55), 1);
                            T::DrawText(canvas, s_draw.name, UI::Rect{ plate.x + 4, plate.y + 3, plate.w - 8, 16 }, tag);
                        }
                    }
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
