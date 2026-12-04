#include "Cursor.hpp"
#include "Widescreen.hpp"

#include "Buttons.hpp"
#include "Framebuffer.hpp"
#include "InputCapture.hpp"
#include "Settings.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static Hook s_touchHook;
    static TouchCaptureState s_capture;   // only the hook touches it

    static volatile s32 s_x = BottomWidth / 2;
    static volatile s32 s_y = ScreenHeight / 2;
    static volatile bool s_zlTouch = false;     // ZL held
    static volatile bool s_cmdTouch = false;    // "touch on" from the command file
    static volatile u32 s_tapFrames = 0;        // "tap N" countdown
    // A drag (CursorDrag): touch at the start, hold, move in a straight line over `move`
    // touch reads (one per game frame), hold, release. Step 0 = none.
    static volatile u32 s_dragStep = 0, s_dragMove = 0;
    static volatile s32 s_dragX0 = 0, s_dragY0 = 0, s_dragX1 = 0, s_dragY1 = 0;
    static const u32 DragHold = 8;

    // What the game's reader last returned, and how many reads we overrode.
    static volatile u16 s_seenX = 0, s_seenY = 0;
    static volatile u8 s_seenTouching = 0;
    static volatile u32 s_reads = 0, s_injected = 0;

    // The latest read before capture masking, for plugin menus.
    static volatile u16 s_realX = 0, s_realY = 0;
    static volatile u8 s_realTouching = 0;

    // Touch from the action layer, applied after capture.
    static volatile bool s_actionTouching = false;
    static volatile u32 s_hideMask = 0;            // owners hiding touch (CursorHideTouch)
    static volatile bool s_hideHeld = false;
    static volatile u16 s_actionX = 0, s_actionY = 0;

    static bool IsTouching(void)
    {
        return s_zlTouch || s_cmdTouch || s_tapFrames > 0 || s_dragStep > 0;
    }

    // One touch read of a drag: where the finger is now (the cursor follows it).
    static void DragAdvance(void)
    {
        if (s_dragStep == 0)
            return;
        const u32 step = s_dragStep - 1;
        const u32 total = DragHold + s_dragMove + DragHold;
        if (step >= total)
        {
            s_dragStep = 0;
            return;
        }
        u32 t = step < DragHold ? 0 : step - DragHold;
        if (t > s_dragMove) t = s_dragMove;
        s_x = s_dragX0 + (s_dragX1 - s_dragX0) * (s32)t / (s32)(s_dragMove ? s_dragMove : 1);
        s_y = s_dragY0 + (s_dragY1 - s_dragY0) * (s32)t / (s32)(s_dragMove ? s_dragMove : 1);
        s_dragStep = s_dragStep + 1;
    }

    // Replaces the reader at 0x2826F0 (USUM v1.2):
    // (touch shm, samples out, max samples, int *count out, int *, int *).
    static u32 TouchReadHook(u32 shm, TouchSample *out, s32 max, s32 *count, s32 *a, s32 *b)
    {
        const u32 result = HookContext::GetCurrent().OriginalFunction<u32>(shm, out, max, count, a, b);

        s_reads++;
        DragAdvance();
        if (IsTouching() && out != nullptr && max > 0)
        {
            const s32 n = (count != nullptr && *count > 0) ? *count : 1;
            for (s32 i = 0; i < n && i < max; i++)
            {
                out[i].x = (u16)s_x;
                out[i].y = (u16)s_y;
                out[i].touching = 1;
            }
            if (count != nullptr && *count < 1)
                *count = 1;
            s_injected++;
        }

        const s32 n = (out != nullptr && count != nullptr) ? (*count < max ? *count : max) : 0;
        if (n > 0)
        {
            s_realX = out[0].x;
            s_realY = out[0].y;
            s_realTouching = out[0].touching;
        }
        MaskTouchSamples(s_capture, InputCaptureRequest(), out, n);
        // A screen that takes taps itself (CursorHideTouch): the game sees none, and a touch held
        // when hiding ends stays hidden until it is lifted.
        if (s_hideMask != 0 || s_hideHeld)
        {
            bool touching = false;
            for (s32 i = 0; i < n; i++)
            {
                touching = touching || out[i].touching;
                out[i].touching = 0;
            }
            s_hideHeld = s_hideMask == 0 && touching;
        }

        s32 seen = n;
        if (s_actionTouching && out != nullptr && max > 0 && count != nullptr)
        {
            if (*count < 1)
                *count = 1;
            seen = *count < max ? *count : max;
            for (s32 i = 0; i < seen; i++)
            {
                out[i].x = s_actionX;
                out[i].y = s_actionY;
                out[i].touching = 1;
            }
        }

        if (seen > 0)
        {
            s_seenX = out[0].x;
            s_seenY = out[0].y;
            s_seenTouching = out[0].touching;
        }
        return result;
    }

    bool StartCursor(u32 touchReadAddress, std::string &report)
    {
        s_touchHook.InitializeForMitm(touchReadAddress, (u32)TouchReadHook);
        const HookResult result = s_touchHook.Enable();
        report = Utils::Format("cursor: touch hook at %08lX -> %d", touchReadAddress, (int)result);
        return result == HookResult::Success;
    }

    static s32 Clamp(s32 v, s32 lo, s32 hi)
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    void CursorUpdate(void)
    {
        static u32 held = 0;

        // Keys and top speed come from settings (cursor_move, touch_key, cursor_speed).
        const Settings &settings = GetSettings();
        uint32_t up, down, left, right;
        CursorKeys(settings.cursorSource, up, down, left, right);
        const s32 top = (s32)settings.cursorSpeed;

        const u32 keys = Controller::GetKeysDown();
        s32 dx = 0, dy = 0;
        if (keys & left)  dx--;
        if (keys & right) dx++;
        if (keys & up)    dy--;
        if (keys & down)  dy++;

        // Start slow for precise taps, speed up while the stick stays held.
        if (dx || dy)
        {
            held++;
            const s32 speed = held < 10 ? 1 : (held < 30 ? (top < 3 ? top : 3) : top);
            s_x = Clamp(s_x + dx * speed, 0, BottomWidth - 1);
            s_y = Clamp(s_y + dy * speed, 0, ScreenHeight - 1);
        }
        else
            held = 0;

        s_zlTouch = settings.touchKey != 0 && (keys & settings.touchKey) == settings.touchKey;

        if (s_tapFrames > 0)
            s_tapFrames--;
    }

    void CursorMoveTo(u32 x, u32 y)
    {
        s_x = Clamp((s32)x, 0, BottomWidth - 1);
        s_y = Clamp((s32)y, 0, ScreenHeight - 1);
    }

    void CursorSetTouching(bool touching)
    {
        s_cmdTouch = touching;
    }

    void CursorTap(u32 frames)
    {
        s_tapFrames = frames;
    }

    void CursorDrag(u32 x0, u32 y0, u32 x1, u32 y1, u32 frames)
    {
        s_dragX0 = Clamp((s32)x0, 0, BottomWidth - 1);
        s_dragY0 = Clamp((s32)y0, 0, ScreenHeight - 1);
        s_dragX1 = Clamp((s32)x1, 0, BottomWidth - 1);
        s_dragY1 = Clamp((s32)y1, 0, ScreenHeight - 1);
        s_dragMove = frames < 2 ? 2 : (frames > 600 ? 600 : frames);
        s_x = s_dragX0;
        s_y = s_dragY0;
        s_dragStep = 1;
    }

    bool CursorDragging(void)
    {
        return s_dragStep > 0;
    }

    bool CursorGet(u32 &x, u32 &y)
    {
        x = (u32)s_x;
        y = (u32)s_y;
        return IsTouching();
    }

    void CursorHideTouch(u32 owner, bool hide)
    {
        const u32 mask = hide ? (s_hideMask | owner) : (s_hideMask & ~owner);
        if (mask == 0 && s_hideMask != 0)
            s_hideHeld = s_realTouching != 0;
        s_hideMask = mask;
    }

    void TouchToLayer(u32 tx, u32 ty, float &x, float &y)
    {
        const float squeeze = WidescreenSqueeze();
        const float picture = (float)tx * 400.f / 320.f;
        x = squeeze > 1.0f ? 200.f + (picture - 200.f) * squeeze : picture;
        y = (float)ty;
    }

    bool CaptureRealTouch(u32 &x, u32 &y)
    {
        x = s_realX;
        y = s_realY;
        return s_realTouching != 0;
    }

    void CursorActionTouch(bool touching, u32 x, u32 y)
    {
        s_actionX = (u16)Clamp((s32)x, 0, BottomWidth - 1);
        s_actionY = (u16)Clamp((s32)y, 0, ScreenHeight - 1);
        s_actionTouching = touching;
    }

    std::string CursorStatus(void)
    {
        return Utils::Format("cursor: at %ld,%ld touching %d | game reads %lu, injected %lu, last seen %u,%u touching %u"
                             " | touch captured %d, suppressed %d",
                             s_x, s_y, IsTouching() ? 1 : 0, s_reads, s_injected,
                             s_seenX, s_seenY, s_seenTouching,
                             s_capture.applied ? 1 : 0, s_capture.suppressed ? 1 : 0);
    }
}
