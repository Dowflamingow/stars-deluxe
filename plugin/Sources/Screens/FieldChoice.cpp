#include "Screens/Dialogue.hpp"
#include "QuickSave.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "ActionQueue.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"
#include "Buttons.hpp"
#include "Cursor.hpp"
#include "Screens/BattleScreen.hpp"
#include "Screens/Boxes.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // Stars Deluxe: the field's choice list (Yes / No, Buy / Sell / No thanks, ...) and the
    // shop's money window, drawn by the host. The game's own stay in charge of input; they
    // are only hidden and read (Widescreen.cpp, FieldChoices / ShopMoney).
    struct Choice { std::vector<std::string> labels; int cursor = -1; std::string money; bool shop = false; bool above = false, below = false; };
    static Choice s_now, s_draw;        // plugin thread; s_draw under s_lock
    static Mutex s_lock;
    static bool s_dirty = false, s_hidden = false;
    static UI::Layer s_listLayer, s_moneyLayer;
    // The list stands at the right, its bottom just above the dialogue box (which starts
    // at y 172 with its speaker tag); the money at the top right.
    static constexpr UI::Rect ListArea = { 112, 4, 280, 166 };
    // In the shop the right side is its list: the question goes under the money instead.
    static constexpr UI::Rect ShopListArea = { 8, 40, 154, 130 };
    static UI::Rect s_listAt = {};
    static constexpr UI::Rect MoneyArea = { 260, 8, 132, 28 };
    // The rows as last drawn (400 x 240), for taps: first row, pitch, count.
    static volatile s32 s_rowX = 0, s_rowY = 0, s_rowW = 0, s_rowH = 0, s_rowPitch = 0, s_rowCount = 0;
    static bool s_takesTaps = false;
    bool FieldChoiceTakesTaps(void) { return s_takesTaps; }

    // Taps on the field's HD list (phones, Mac; host flag 8): the game's touch screen spans the
    // picture there and would get the tap (the Rotom Dex under it), so it is hidden from the game
    // and the row under the tap is chosen with the game's own keys: Up / Down to it, then A.
    static void ChoiceTaps(bool listUp, int cursor, int count)
    {
        static bool s_was = false;
        static int s_moves = 0;            // > 0 down, < 0 up, still to press
        static bool s_pressA = false;
        static u32 s_wait = 0, s_after = 0;
        const bool take = listUp && UI::Record::HostTapsOnPicture();
        // Keeps the touch hidden a little after the list goes (the host's block comes back
        // within a few frames).
        if (take) s_after = 12;
        else if (s_after > 0) s_after--;
        s_takesTaps = take;
        CursorHideTouch(1, take || s_after > 0);
        if (s_wait > 0) { s_wait--; return; }
        if (s_moves != 0 && listUp)
        {
            ButtonsPress(s_moves > 0 ? (u32)Key::DPadDown : (u32)Key::DPadUp, 3);
            s_moves += s_moves > 0 ? -1 : 1;
            s_wait = 6;
            return;
        }
        if (s_pressA && listUp)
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
        if (!take || !began || cursor < 0 || s_rowCount <= 0 || s_rowPitch <= 0)
            return;
        float fx, fy;
        TouchToLayer(tx, ty, fx, fy);
        const s32 ox = (s32)fx, oy = (s32)fy;
        if (ox < s_rowX || ox >= s_rowX + s_rowW)
            return;
        // Just above or below the rows (the scroll arrows of a long list): one step that way.
        const s32 bottom = s_rowY + s_rowCount * s_rowPitch;
        if (oy < s_rowY && oy >= s_rowY - 16) { s_moves = -1; return; }
        if (oy >= bottom && oy < bottom + 16) { s_moves = 1; return; }
        if (oy < s_rowY || oy >= bottom)
            return;
        const int row = (int)((oy - s_rowY) / s_rowPitch);
        if (row < 0 || row >= count)
            return;
        // A short question (Yes / No) picks at once; a longer list (hairstyles, the Battle Tree's
        // music...) takes two taps: the first moves the cursor there, the second picks (tester:
        // a single tap picked rows they only meant to look at).
        s_moves = row - cursor;
        s_pressA = count <= 3 || row == cursor;
    }

    void FieldChoiceUpdate(const std::string &scene)
    {
        const bool catchQuestion = BattleScreenCatchQuestion();
        const bool boxMenu = scene == SceneBox && BoxesMenuUp();
        const bool host = UI::Record::HostActive() && (scene == SceneField || catchQuestion || boxMenu);
        Choice now;
        // The evolution scene's question ("Should an old move be forgotten...?") is two
        // buttons on a black touch screen, as the catch's nickname question: drawn the same way.
        std::vector<std::string> evoLabels;
        int evoCursor = -1;
        const bool evoQuestion = UI::Record::HostActive() && scene == "Evolution" && ButtonChoices(evoLabels, evoCursor);
        const bool buttons = catchQuestion || evoQuestion;
        if (catchQuestion)
            ButtonChoices(now.labels, now.cursor);
        else if (evoQuestion)
        {
            now.labels = evoLabels;
            now.cursor = evoCursor;
        }
        else if (host)
        {
            // A quick save answers the game's save question itself: nothing to show (the
            // game's own list stays hidden too).
            if (!QuickSaveRunning() && FieldChoices(now.labels, now.cursor))
                FieldChoicesMore(now.above, now.below);
            ShopMoney(now.money);
            ShopText shop;
            now.shop = ShopScreenText(shop);
        }
        // A list that drops out for a few frames (the PC's slot menu reads as no menu while
        // its cursor moves) stays up instead of vanishing and fading back in.
        static u32 s_frame = 0, s_seenAt = 0;
        static std::string s_seenScene;
        s_frame++;
        if (!now.labels.empty())
        {
            s_seenAt = s_frame;
            s_seenScene = scene;
        }
        bool grace = false;
        // The PC's slot menu isn't laid out again every frame, so its rows can read as gone for
        // a while: while the box screen says its menu is up, the last list stays.
        if (now.labels.empty() && !s_now.labels.empty() && scene == s_seenScene
            && (s_frame - s_seenAt <= 30 || boxMenu))
        {
            now = s_now;
            grace = true;
        }
        if (now.labels != s_now.labels || now.cursor != s_now.cursor || now.money != s_now.money || now.shop != s_now.shop
            || now.above != s_now.above || now.below != s_now.below)
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        // Field lists, and the catch / evolution questions (same list; tester: the nickname Yes / No
        // took no taps). In the shop too: its Yes / No under the money (clicks did nothing there,
        // PuggyPup, Windows beta.11).
        ChoiceTaps(UI::Record::HostActive() && (buttons || (host && scene == SceneField)) && !now.labels.empty(), now.cursor,
                   (int)now.labels.size());
        const bool hide = host || grace;     // the game's own list stays hidden through the gap
        if (hide != s_hidden)
        {
            SetFieldChoiceHidden(hide);
            s_hidden = hide;
        }
        static bool s_buttonsHidden = false;
        if (buttons != s_buttonsHidden)
        {
            SetButtonListHidden(buttons);
            s_buttonsHidden = buttons;
        }
    }

    static void DrawList(UI::Canvas &canvas, const Choice &c, const UI::Rect &ListArea)
    {
        const s32 n = (s32)c.labels.size();
        s32 w = 0;
        for (const std::string &label : c.labels)
            w = std::max<s32>(w, T::MeasureText(label, T::TextSize::Body));
        // Room for the row's cursor inset and the host's HD font, which runs ~10% wider than
        // this measure ("Change music" was cut to "Change mu...").
        w = std::min<s32>(std::max<s32>(w * 11 / 10 + 48, 110), ListArea.w - 12);
        // Six choices (the PC's menu) fit by tightening the rows a little.
        const s32 pitch = std::min<s32>(T::RowPitch, (ListArea.h - 10) / std::max<s32>(n, 1));
        const s32 h = n * pitch + 10;
        const UI::Rect panel = { ListArea.Right() - w - 12, ListArea.Bottom() - h, w + 12, h };
        T::DrawSurface(canvas, panel, 14);
        s_rowX = panel.x + 6; s_rowY = panel.y + 6; s_rowW = w; s_rowPitch = pitch; s_rowCount = n;
        for (s32 i = 0; i < n; i++)
        {
            canvas.Group((u16)(80 + i));   // the choices come in one after another
            T::DrawRow(canvas, UI::Rect{ panel.x + 6, panel.y + 6 + i * pitch, w, std::min<s32>(T::OptionHeight, pitch - 1) },
                       T::RowKind::Option, c.labels[i], i == c.cursor);
        }
        canvas.Group(0);
        // A long list (Battle Tree music, hairstyles) goes on past its rows: the game's scroll
        // marks, as small gold arrows on the panel's top and bottom edges.
        const s32 cx = panel.x + panel.w / 2;
        if (c.above)
            canvas.FillTriangle(cx, panel.y - 3, cx - 7, panel.y + 4, cx + 7, panel.y + 4, T::SunGold);
        if (c.below)
            canvas.FillTriangle(cx, panel.Bottom() + 3, cx - 7, panel.Bottom() - 4, cx + 7, panel.Bottom() - 4, T::SunGold);
    }

    static void DrawMoney(UI::Canvas &canvas, const std::string &money)
    {
        const s32 textW = T::MeasureText(money, T::TextSize::Small);
        const s32 w = std::min<s32>(textW + 30, MoneyArea.w);
        const UI::Rect box = { MoneyArea.Right() - w, MoneyArea.y, w, 26 };
        canvas.Shadow(box, 13);
        canvas.FillRoundRect(box, 13, UI::Rgb(0x0E, 0x1B, 0x2E, 0xB0));
        canvas.StrokeRoundRect(box, 13, T::SurfaceEdge, 1);
        // A gold coin before the amount.
        canvas.FillRoundRect(UI::Rect{ box.x + 8, box.y + 7, 12, 12 }, 6, T::SunGold);
        canvas.FillRoundRect(UI::Rect{ box.x + 11, box.y + 10, 6, 6 }, 3, UI::Rgb(0xD0, 0x9A, 0x10));
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = T::WindowText;
        T::DrawText(canvas, money, UI::Rect{ box.x + 24, box.y + 5, box.w - 28, 16 }, text);
    }

    static volatile u32 s_dbgCalls = 0, s_dbgBusy = 0, s_dbgEmpty = 0, s_dbgShown = 0;
    std::string FieldChoiceDebug(void)
    {
        return Utils::Format("choice: calls %lu busy %lu empty %lu shown %lu", s_dbgCalls, s_dbgBusy, s_dbgEmpty, s_dbgShown);
    }

    bool FieldChoiceOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        s_dbgCalls = s_dbgCalls + 1;
        if (!UI::Record::HostActive())
        {
            s_listLayer.Hide();
            s_moneyLayer.Hide();
            return false;
        }
        if (!s_lock.TryLock())
        {
            const UI::Surface fb = SurfaceFromScreen(screen);
            if (s_draw.labels.empty())
            {
                s_dbgEmpty = s_dbgEmpty + 1;
                s_listLayer.Hide();
            }
            else
            {
                s_dbgShown = s_dbgShown + 1;
                bool fresh = s_dirty;
                const UI::Rect want = s_draw.shop ? ShopListArea : ListArea;
                if (!s_listLayer.Matches(fb) || want.x != s_listAt.x || want.y != s_listAt.y)
                {
                    s_listLayer.Setup(fb, want, 0, nullptr, 0);
                    s_listAt = want;
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_listLayer.Begin();
                    if (canvas.Recording())
                        DrawList(canvas, s_draw, want);
                }
                s_listLayer.SetLevel(1);
                s_listLayer.Present(fb);
            }
            if (s_draw.money.empty())
                s_moneyLayer.Hide();
            else
            {
                bool fresh = s_dirty;
                if (!s_moneyLayer.Matches(fb))
                {
                    s_moneyLayer.Setup(fb, MoneyArea, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_moneyLayer.Begin();
                    if (canvas.Recording())
                        DrawMoney(canvas, s_draw.money);
                }
                s_moneyLayer.SetLevel(1);
                s_moneyLayer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        else
            s_dbgBusy = s_dbgBusy + 1;
        return false;
    }
}
