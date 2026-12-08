#include "Buttons.hpp"

#include <CTRPluginFramework.hpp>

#include "Fps60.hpp"
#include "InputCapture.hpp"
#include "PcAnywhereRules.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static_assert(CaptureStickBits == (u32)Key::CPad, "stick capture bits");
    static_assert(CaptureTouchBit == (u32)Key::Touchpad, "touch capture bit");

    static Hook s_padHook;

    static volatile u32 s_held = 0;         // keys currently injected
    static volatile u32 s_frames[32] = {};  // per-key countdown, 0 = hold until released
    static u32 s_lastSeen = 0;              // injected keys as of the previous frame's first read
    static volatile bool s_newFrame = true; // set once per frame by ButtonsUpdate
    static volatile u32 s_reads = 0, s_injected = 0, s_gameSaw = 0, s_xPresses = 0, s_aPresses = 0;

    // Injected circle pad position (about -156..156 each way) and countdown.
    static volatile s16 s_stickX = 0, s_stickY = 0;
    static volatile u32 s_stickFrames = 0;

    // Capture request, written by the plugin thread with one store. Only the
    // hook touches s_capture, so ending capture can't race with its update.
    static volatile u32 s_captureRequest = 0;
    static PadCaptureState s_capture;

    // The latest read before masking (real input plus injected), for plugin menus.
    static volatile u32 s_realHeld = 0, s_realPrevHeld = 0, s_realPressed = 0;
    static volatile s16 s_realStickX = 0, s_realStickY = 0;

    // Keys from the action layer, added after capture, with their own edges.
    static volatile u32 s_actionKeys = 0;
    static u32 s_actionLastSeen = 0;
    static volatile bool s_actionNewFrame = true;

    // A key combo the plugin takes for itself (pc_key, PcAnywhere.cpp): the
    // hook counts its presses and hides its keys from the game until released.
    static volatile u32 s_combo = 0;
    static volatile u32 s_comboHits = 0;
    static volatile u32 s_saveCombo = 0, s_saveComboHits = 0;
    static volatile u32 s_photoCombo = 0, s_photoComboHits = 0, s_photoComboReads = 0;
    static PcComboState s_photoComboState;
    static PcComboState s_saveComboState;
    static PcComboState s_comboState;   // only the hook touches it

    // Debug: a ring of recent reads ("padlog"), and a press placed the way the HID module places a
    // real one ("rpress KEY DELAY HOLD", counted in reads, not frames): its edge lands on whatever
    // read comes next, not on the first read of a plugin frame like injected presses.
    struct PadLogEntry { u32 frame, tick, max, count, held, pressed; };
    static PadLogEntry s_padLog[64];
    static volatile u32 s_padLogPos = 0, s_frameNo = 0;
    static volatile u32 s_rpKey = 0, s_rpDelay = 0, s_rpHold = 0;
    static volatile bool s_rpEdge = false, s_rpRelease = false, s_rpEdgeRead = false;
    static volatile u32 s_rpEdgeTick = 0;

    // GameManager's tick count (+0xC): at 60 the game ticks every vblank.
    static u32 GameTick(void)
    {
        const u32 gm = *(const u32 *)0x006A59C4;
        return gm != 0 ? *(const u32 *)(gm + 0xC) : 0;
    }

    // Each game tick reads the pad twice, PadReader::Read then ReadLatest, through two readers in a
    // row that share the HID ring: samples the first takes, the second doesn't see. The field acts
    // on the first reader's press edges, so at 60 (Fps60.cpp) a press whose sample came in between
    // the two readers went to the second and was lost: players had to press A again and again to
    // talk to people (tester, beta.7, 7 Dec; fine with fps60 = off). In free roam at 60, keys
    // pressed in the second pass are hidden from it (ReadLatest derives presses from `held`) and
    // shown, with their edge, from the next tick's first pass on. Ticks come
    // from the game (GameManager +0xC), not plugin frames: those stall while the plugin is busy.
    static const u32 CarryKeys = Key::A | Key::B | Key::X | Key::Y | Key::L | Key::R | Key::ZL | Key::ZR
                                 | Key::Start | Key::Select;
    static volatile bool s_carryOn = true;     // "padfix on|off"
    static u32 s_carry = 0, s_carryTick = 0;   // only the hook touches these
    static u32 s_latestHeld = 0;               // held as ReadLatest last reported it
    static bool s_secondPass = false;

    // Circle pad direction bits the HID module sets alongside the raw position.
    static u32 StickBits(s32 x, s32 y)
    {
        const s32 dead = 40;
        u32 bits = 0;
        if (x >  dead) bits |= Key::CPadRight;
        if (x < -dead) bits |= Key::CPadLeft;
        if (y >  dead) bits |= Key::CPadUp;
        if (y < -dead) bits |= Key::CPadDown;
        return bits;
    }

    // Replaces the reader at 0x282548 (USUM v1.2):
    // (pad shm, samples out, max samples, int *count out, int *, int *).
    static u32 PadReadHook(u32 shm, PadSample *out, s32 max, s32 *count, s32 *a, s32 *b)
    {
        const u32 result = HookContext::GetCurrent().OriginalFunction<u32>(shm, out, max, count, a, b);

        s_reads++;
        if ((s_rpKey != 0 || s_rpRelease) && out != nullptr && max > 0 && count != nullptr)
        {
            if (*count < 1) { out[0] = PadSample(); *count = 1; }
            const s32 m = *count < max ? *count : max;
            if (s_rpRelease) { out[0].released |= s_rpRelease ? s_rpKey : 0; s_rpRelease = false; s_rpKey = 0; }
            else if (s_rpDelay > 0) s_rpDelay--;
            else
            {
                for (s32 i = 0; i < m; i++) out[i].held |= s_rpKey;
                if (!s_rpEdge) { out[0].pressed |= s_rpKey; s_rpEdge = true; s_rpEdgeTick = GameTick(); s_rpEdgeRead = max > 1; }
                if (s_rpHold > 0 && --s_rpHold == 0) s_rpRelease = true;
            }
        }
        if (out != nullptr && count != nullptr && max > 0)
        {
            const s32 n = *count < max ? *count : max;
            const bool read = max > 1;         // PadReader::Read; ReadLatest asks for one sample
            if (read)
            {
                const u32 tick = GameTick();
                s_secondPass = tick == s_carryTick;
                s_carryTick = tick;
                if (!s_secondPass && s_carry != 0 && n > 0)
                {
                    out[0].pressed |= s_carry;
                    s_carry = 0;
                }
            }
            if (s_secondPass && s_carryOn && Fps60Active() && n > 0)
            {
                if (read)
                    for (s32 i = 0; i < n; i++)
                        s_carry |= out[i].pressed & CarryKeys;
                else
                    s_carry |= out[0].held & CarryKeys & ~s_latestHeld;
                for (s32 i = 0; i < n; i++)
                {
                    out[i].held &= ~s_carry;
                    out[i].pressed &= ~s_carry;
                }
            }
            if (!read && n > 0)
                s_latestHeld = out[0].held;
        }
        const bool stick = s_stickFrames > 0;
        const u32 keys = s_held | (stick ? StickBits(s_stickX, s_stickY) : 0);
        if ((keys != 0 || s_lastSeen != 0) && out != nullptr && max > 0)
        {
            const s32 n = (count != nullptr && *count > 0) ? *count : 1;
            for (s32 i = 0; i < n && i < max; i++)
            {
                out[i].held |= keys;
                if (stick)
                {
                    out[i].stickX = s_stickX;
                    out[i].stickY = s_stickY;
                }
            }

            // PadReader::Read takes press/release edges from the samples, so
            // report them once per frame, on the first read after the change.
            if (s_newFrame)
            {
                out[0].pressed |= keys & ~s_lastSeen;
                out[0].released |= s_lastSeen & ~keys;
                s_lastSeen = keys;
                s_newFrame = false;
            }
            if (count != nullptr && *count < 1)
                *count = 1;
            if (keys)
                s_injected++;
        }

        const s32 n = (out != nullptr && count != nullptr) ? (*count < max ? *count : max) : 0;
        if (n > 0)
        {
            u32 held = 0;
            for (s32 i = 0; i < n; i++)
                held |= out[i].held;
            s_realHeld = held;
            s_realStickX = out[0].stickX;
            s_realStickY = out[0].stickY;
        }
        // Evaluate all against the same unmasked input. If combos overlap,
        // photo takes priority, then save, then PC.
        if (n > 0)
        {
            const u32 held = s_realHeld;
            const bool photo = PcComboRead(s_photoComboState, s_photoCombo, held);
            const bool save = PcComboRead(s_saveComboState, s_saveCombo, held);
            const bool pc = PcComboRead(s_comboState, s_combo, held);
            if (photo) s_photoComboHits = s_photoComboHits + 1;
            else if (save) s_saveComboHits = s_saveComboHits + 1;
            else if (pc) s_comboHits = s_comboHits + 1;
            const u32 hide = s_comboState.suppressed | s_saveComboState.suppressed | s_photoComboState.suppressed;
            for (s32 i = 0; i < n; i++)
            {
                out[i].held &= ~hide;
                out[i].pressed &= ~hide;
            }
        }
        MaskPadSamples(s_capture, s_captureRequest, out, n);
        {
            PadLogEntry &e = s_padLog[s_padLogPos++ & 63];
            e.frame = s_frameNo; e.tick = GameTick(); e.max = (u32)max; e.count = count ? (u32)*count : 0xFFFFFFFF;
            e.held = n > 0 ? out[0].held : 0;
            u32 pr = 0;
            for (s32 i = 0; i < n; i++) pr |= out[i].pressed;
            e.pressed = pr;
        }
        if (n > 0) s_photoComboReads = s_photoComboReads + 1;

        const u32 action = s_actionKeys;
        if ((action != 0 || s_actionLastSeen != 0) && out != nullptr && max > 0 && count != nullptr)
        {
            if (*count < 1)
            {
                out[0] = PadSample();
                *count = 1;
            }
            const s32 m = *count < max ? *count : max;
            for (s32 i = 0; i < m; i++)
                out[i].held |= action;
            if (s_actionNewFrame)
            {
                out[0].pressed |= action & ~s_actionLastSeen;
                out[0].released |= s_actionLastSeen & ~action;
                s_actionLastSeen = action;
                s_actionNewFrame = false;
            }
        }

        if (out != nullptr && count != nullptr && *count > 0)
        {
            // X presses as the game sees them (the X menu draws from the press itself).
            if ((out[0].held & Key::X) && !(s_gameSaw & Key::X))
                s_xPresses = s_xPresses + 1;
            if ((out[0].held & Key::A) && !(s_gameSaw & Key::A))
                s_aPresses = s_aPresses + 1;
            s_gameSaw = out[0].held;
        }
        return result;
    }

    bool StartButtons(u32 padReadAddress, std::string &report)
    {
        s_padHook.InitializeForMitm(padReadAddress, (u32)PadReadHook);
        const HookResult result = s_padHook.Enable();
        report = Utils::Format("buttons: pad hook at %08lX -> %d", padReadAddress, (int)result);
        return result == HookResult::Success;
    }

    void ButtonsUpdate(void)
    {
        u32 held = s_held;
        for (u32 bit = 0; bit < 32; bit++)
        {
            if ((held & (1u << bit)) && s_frames[bit] > 0 && --s_frames[bit] == 0)
                held &= ~(1u << bit);
        }
        s_held = held;
        if (s_stickFrames > 0)
            s_stickFrames--;
        s_newFrame = true;
        s_actionNewFrame = true;
        s_frameNo = s_frameNo + 1;

        const u32 real = s_realHeld;
        s_realPressed = real & ~s_realPrevHeld;
        s_realPrevHeld = real;
    }

    void ButtonsStick(s32 x, s32 y, u32 frames)
    {
        s_stickX = (s16)x;
        s_stickY = (s16)y;
        s_stickFrames = frames;
    }

    void ButtonsPress(u32 keys, u32 frames)
    {
        for (u32 bit = 0; bit < 32; bit++)
            if (keys & (1u << bit))
                s_frames[bit] = frames;
        s_held = s_held | keys;
    }

    void ButtonsRelease(u32 keys)
    {
        s_held = s_held & ~keys;
    }

    u32 ButtonFromName(const std::string &name)
    {
        static const struct { const char *name; u32 key; } keys[] =
        {
            { "a", Key::A }, { "b", Key::B }, { "x", Key::X }, { "y", Key::Y },
            { "l", Key::L }, { "r", Key::R }, { "zl", Key::ZL }, { "zr", Key::ZR },
            { "start", Key::Start }, { "select", Key::Select },
            { "up", Key::DPadUp }, { "down", Key::DPadDown },
            { "left", Key::DPadLeft }, { "right", Key::DPadRight },
            { "lr", Key::L | Key::R },   // test: L + R together (the game's own screen)
        };
        for (const auto &k : keys)
            if (name == k.name)
                return k.key;
        return 0;
    }

    void ButtonsActionSet(u32 keys)
    {
        s_actionKeys = keys;
    }

    void ButtonsSetPhotoCombo(u32 keys) { s_photoCombo = keys; }
    u32 ButtonsPhotoComboHits(void) { return s_photoComboHits; }
    u32 ButtonsPhotoComboReads(void) { return s_photoComboReads; }

    void ButtonsSetSaveCombo(u32 keys) { s_saveCombo = keys; }
    u32 ButtonsSaveComboHits(void) { return s_saveComboHits; }

    void ButtonsSetCombo(u32 keys)
    {
        s_combo = keys;
    }

    u32 ButtonsComboHits(void)
    {
        return s_comboHits;
    }

    u32 ButtonsGameHeld(void)
    {
        return s_gameSaw;
    }

    u32 ButtonsXPresses(void)
    {
        return s_xPresses;
    }

    u32 ButtonsAPresses(void)
    {
        return s_aPresses;
    }

    void InputCaptureBegin(u32 keys, bool captureStick, bool captureTouch)
    {
        s_captureRequest = (keys & ~(CaptureStickBits | CaptureTouchBit))
                           | (captureStick ? CaptureStickBits : 0)
                           | (captureTouch ? CaptureTouchBit : 0);
    }

    void InputCaptureEnd(void)
    {
        s_captureRequest = 0;
    }

    u32 InputCaptureRequest(void)
    {
        return s_captureRequest;
    }

    u32 CaptureRealHeld(void)
    {
        return s_realHeld;
    }

    u32 CaptureRealPressed(void)
    {
        return s_realPressed;
    }

    void CaptureRealStick(s32 &x, s32 &y)
    {
        x = s_realStickX;
        y = s_realStickY;
    }

    void ButtonsDeferSet(bool on) { s_carryOn = on; }

    void ButtonsRealPress(u32 key, u32 delayReads, u32 holdReads)
    {
        s_rpDelay = delayReads;
        s_rpHold = holdReads ? holdReads : 1;
        s_rpEdge = false;
        s_rpRelease = false;
        s_rpKey = key;
    }

    std::string ButtonsPadLog(void)
    {
        std::string out = Utils::Format("padlog: last rpress edge at tick %lu (%s, %s); now %lu (frame max count held pressed):",
                                        s_rpEdgeTick, s_rpEdgeTick & 1 ? "odd" : "even", s_rpEdgeRead ? "Read" : "ReadLatest", GameTick());
        const u32 end = s_padLogPos;
        for (u32 i = end > 64 ? end - 64 : 0; i < end; i++)
        {
            const PadLogEntry &e = s_padLog[i & 63];
            out += Utils::Format("\n  %lu t%lu %lu %ld %08lX %08lX", e.frame, e.tick, e.max, (long)(s32)e.count, e.held, e.pressed);
        }
        return out;
    }

    std::string ButtonsStatus(void)
    {
        return Utils::Format("buttons: injecting %08lX | game reads %lu, injected %lu, last held seen %08lX"
                             " | capture %08lX, suppressing %08lX, real held %08lX",
                             s_held, s_reads, s_injected, s_gameSaw,
                             s_captureRequest, s_capture.suppressed, s_realHeld);
    }
}
