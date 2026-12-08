#include "UI/Record.hpp"
#include "Widescreen.hpp"
#include "Screens/SubScreens.hpp"

#include <new>

#include <CTRPluginFramework.hpp>

#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Buttons.hpp"
#include "Cursor.hpp"
#include "Framebuffer.hpp"
#include "Panel.hpp"
#include "PartyData.hpp"
#include "Screens/BattleVideo.hpp"
#include "Screens/Options.hpp"
#include "Screens/RidePager.hpp"
#include "Screens/Pelago.hpp"
#include "Screens/FestivalPlaza.hpp"
#include "Screens/TrainerPassport.hpp"
#include "UI/Assets.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/ScreenBuffer.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    static bool s_takesTaps = false;   // the HD screen up hit-tests taps (SubScreenTakesTaps)

    using namespace CTRPluginFramework;

    // Held direction: first repeat after RepeatDelay frames, then every
    // RepeatEvery (as the X menu).
    static const u32 RepeatDelay = 15, RepeatEvery = 5;

    static OptionsScreen  s_options;
    static PassportScreen s_passport;
    static VideoScreen    s_video;
    static RidePagerScreen s_pager;
    static PelagoScreen   s_pelago;
    static FestivalPlazaScreen s_festival;
    static NativeScreen *const s_screens[] = { &s_options, &s_passport, &s_video, &s_pager, &s_pelago, &s_festival };
    static const int ScreenCount = sizeof(s_screens) / sizeof(s_screens[0]);

    // --- Shared with the OSD callback (game thread), under s_lock ---
    static Mutex          s_lock;
    static volatile int   s_sampling = -1;      // screen whose points the OSD samples
    static volatile int   s_drawing = -1;       // screen the OSD draws (shown)
    static volatile u32   s_sampleSeq = 0;
    static Sample         s_sampleBuf[MaxScreenSamples];
    static const char *const Owner = "subscreens";  // UI::ScreenBuffer

    // --- Plugin thread ---
    static bool s_enabled = true;
    static int  s_active = -1;          // screen whose scene is up
    // The button prompts the shown screen drew last ("B Back", "A Open", "L R Page"...): a tap on
    // one presses its button (phones, Mac; testers found these dead). Written by the drawing
    // thread under s_lock; s_promptFor is the screen they belong to.
    static std::vector<UI::Theme::PromptHit> s_promptHits;
    static volatile int s_promptFor = -1;
    static volatile bool s_hasPrompts = false;
    static bool s_shown = false;
    static bool s_forcedOff = false;    // we hold the panel off (AutoPanel manual override)
    static bool s_yield = false;        // the player turned the panel on: stay hidden until the scene ends
    static bool s_capturing = false;
    static u32  s_captureKeys = 0;
    static bool s_running = false;      // an action from Key() runs
    static u32  s_seenSeq = 0;
    static u32  s_frames = 0;
    static u32  s_repeatKey = 0, s_repeatAt = 0;
    static u32  s_pendingKey = 0;       // pressed while an action ran: handled after it

    // --- Memory (docs/OFFSETS.md) ---

    static bool Readable(u32 address, u32 size)
    {
        return address != 0 && Process::CheckAddress(address, MEMPERM_READ)
               && Process::CheckAddress(address + size - 1, MEMPERM_READ);
    }

    static u32 Read32(u32 address)
    {
        u32 v = 0;
        Process::Read32(address, v);
        return v;
    }

    static u16 Read16(u32 address)
    {
        u16 v = 0;
        Process::Read16(address, v);
        return v;
    }

    static u8 Read8(u32 address)
    {
        u8 v = 0;
        Process::Read8(address, v);
        return v;
    }

    static const u32 GameManagerGlobal = 0x6A59C4;  // GameManager*; +0x24 GameData, +0x04 SaveData
    static const u32 VtSaveData   = 0x64F4A0;
    static const u32 VtConfigSave = 0x64F064;       // Savedata::ConfigSave (RTTI)
    static const u32 VtMyStatus   = 0x64F460;       // Savedata::MyStatus (RTTI)
    static const u32 VtMisc       = 0x64F384;       // Savedata::Misc (RTTI)
    static const u32 VtPlayTime   = 0x64F480;       // play time (hours u16 +4, minutes u8 +6)
    static const u32 VtMsgData    = 0x64B104;       // gfl2::str::MsgData
    static const u32 SaveDataConfig = 0x3B30;
    static const u32 PassportLines = 52;            // the passport's message file

    static bool ReadSaveWord(u32 &word)
    {
        const u32 manager = Read32(GameManagerGlobal);
        const u32 data = Readable(manager + 0x24, 4) ? Read32(manager + 0x24) : 0;
        const u32 save = Readable(data + 4, 4) ? Read32(data + 4) : 0;
        if (!Readable(save, SaveDataConfig + 8) || Read32(save) != VtSaveData)
            return false;
        const u32 config = save + SaveDataConfig;
        if (Read32(config) != VtConfigSave)
            return false;
        word = Read32(config + 4);
        return true;
    }

    int GameTextSpeed(void)
    {
        u32 word = 0;
        if (!ReadSaveWord(word))
            return -1;
        const int v = (int)(word & 3);
        return v <= 2 ? v : -1;
    }

    static u32 SceneObject(u32 sceneManager)
    {
        // As SceneModule(): the scene object is *(*sceneManager).
        const u32 manager = Readable(sceneManager, 4) ? Read32(sceneManager) : 0;
        return Readable(manager, 4) ? Read32(manager) : 0;
    }

    // The Trainer Passport's work object: scene +0x14. It holds (+0x10) the
    // stamp book, whose +0x1C is the scene and +0x20 the page (0-based),
    // MyStatus (+0x14), play time (+0x20), Misc (+0x24) and the passport's
    // message file (+0x2C, 52 lines).
    static u32 PassportWork(u32 sceneManager)
    {
        const u32 scene = SceneObject(sceneManager);
        const u32 work = Readable(scene + 0x14, 4) ? Read32(scene + 0x14) : 0;
        if (!Readable(work, 0x30) || Read32(Read32(work + 0x14)) != VtMyStatus)
            return 0;
        return work;
    }

    static int PassportPage(u32 sceneManager)
    {
        const u32 scene = SceneObject(sceneManager);
        const u32 work = PassportWork(sceneManager);
        const u32 book = work ? Read32(work + 0x10) : 0;
        if (!Readable(book, 0x24) || Read32(book + 0x1C) != scene)
            return -1;
        const u32 page = Read32(book + 0x20);
        return page < (u32)PassportPages ? (int)page : -1;
    }

    // One line of a full-load MsgData (docs/RE2-text.md); "" if anything is off.
    static std::string MsgLine(u32 msg, u32 line)
    {
        if (!Readable(msg, 0x30) || Read32(msg) != VtMsgData || Read8(msg + 0x08) != 1)
            return "";
        const u32 header = Read32(msg + 0x14), section = Read32(msg + 0x18);
        if (!Readable(header, 4) || !Readable(section, 4) || line >= Read16(header + 2))
            return "";
        const u32 size = Read32(section);
        const u32 entry = section + 4 + line * 8;
        if (4 + line * 8 + 8 > size)
            return "";
        const u32 offset = Read32(entry);
        const u32 length = Read16(entry + 4);
        if (length == 0 || length > 96 || offset + length * 2 > size || !Readable(section + offset, length * 2))
            return "";
        u16 encrypted[96], text[96];
        for (u32 i = 0; i < length; i++)
            encrypted[i] = Read16(section + offset + i * 2);
        DecryptMsgLine(encrypted, length, line, text, 96);
        char utf8[3 * 96 + 1];
        Utf16ToUtf8(text, 96, utf8, sizeof(utf8));
        return utf8;
    }

    static PassportData ReadPassport(u32 sceneManager)
    {
        PassportData d;
        const u32 work = PassportWork(sceneManager);
        if (work == 0)
            return d;
        d.found = true;
        const u32 status = Read32(work + 0x14);
        if (Readable(status + 0x40, 26))
        {
            u16 name[13];
            for (u32 i = 0; i < 13; i++)
                name[i] = Read16(status + 0x40 + i * 2);
            name[12] = 0;
            char utf8[3 * 13 + 1];
            Utf16ToUtf8(name, 13, utf8, sizeof(utf8));
            d.name = utf8;
        }
        d.idValid = Readable(status + 8, 4);
        d.id = d.idValid ? Read32(status + 8) : 0;
        const u32 misc = Read32(work + 0x24);
        d.moneyValid = Readable(misc, 12) && Read32(misc) == VtMisc;
        d.money = d.moneyValid ? Read32(misc + 8) : 0;
        const u32 time = Read32(work + 0x20);
        d.timeValid = Readable(time, 8) && Read32(time) == VtPlayTime;
        d.hours = d.timeValid ? Read16(time + 4) : 0;
        d.minutes = d.timeValid ? Read8(time + 6) : 0;

        const u32 msg = Read32(work + 0x2C);
        const u32 header = Readable(msg, 0x30) ? Read32(msg + 0x14) : 0;
        if (Readable(header, 4) && Read16(header + 2) == PassportLines)
        {
            d.labelName = MsgLine(msg, 0);
            d.labelId = MsgLine(msg, 2);
            d.labelMoney = MsgLine(msg, 7);
            d.labelTime = MsgLine(msg, 13);
            for (int i = 0; i < PassportPages; i++)
            {
                d.stampName[i] = MsgLine(msg, 22 + 2 * i);
                d.stampText[i] = MsgLine(msg, 23 + 2 * i);
            }
        }
        return d;
    }

    // --- OSD callback ---

    static UI::Layer s_layer;
    static int s_layerScreen = -1;
    static UI::Rect s_layerArea = { 0, 0, 0, 0 }; // the area the layer was set up with
    static u32 s_drawnKey = ~0u;
    static bool s_drawnGameFont = false;    // the game font was loaded when last drawn

    static void SampleBottom(const Screen &screen, int index)
    {
        const std::vector<SamplePoint> &points = s_screens[index]->Samples();
        const FbLayout fb = GetLayout(screen);
        const size_t count = points.size() < MaxScreenSamples ? points.size() : MaxScreenSamples;
        for (size_t i = 0; i < count; i++)
        {
            Sample &s = s_sampleBuf[i];
            DecodePixel(fb.origin + points[i].x * fb.stepX + points[i].y * fb.stepY, fb.format, s.r, s.g, s.b);
        }
        s_sampleSeq = s_sampleSeq + 1;
    }

    static bool SubScreensOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
        {
            const int index = s_sampling;
            if (index >= 0 && !s_lock.TryLock())
            {
                SampleBottom(screen, index);
                s_lock.Unlock();
            }
            return false;
        }
        const int index = s_drawing;
        if (index < 0)
        {
            s_layer.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        bool fresh = false;
        u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
        if (pixels == nullptr)
        {
            s_layer.Hide();
            return false;
        }

        UiInitFont();
        const UI::Surface fb = SurfaceFromScreen(screen);
        NativeScreen *ns = s_screens[index];
        bool redraw = fresh || index != s_layerScreen;
        // A screen may move its area with its state (Pelago: the isle bar, then the hint above
        // Mohn's nameplate in his menus).
        const UI::Rect area = ns->Area();
        const bool moved = area.x != s_layerArea.x || area.y != s_layerArea.y || area.w != s_layerArea.w || area.h != s_layerArea.h;
        if (fresh || !s_layer.Matches(fb) || index != s_layerScreen || moved)
        {
            if (!s_layer.SetupHiRes(fb, area, ScreenStyle::Radius, UI::MenuSlot, pixels, UI::ScreenBuffer::Bytes))
                return false;
            s_layerScreen = index;
            s_layerArea = area;
            redraw = true;
        }
        // Redraw only when the screen's content changed, and only if the
        // plugin thread isn't changing it right now (else next frame).
        if (!s_lock.TryLock())
        {
            // Also once the game's font and icons have loaded (UI::Theme
            // draws with them from then on).
            const u32 key = ns->DrawKey();
            const bool gameFont = UI::Theme::UsingGameFont();
            if (redraw || key != s_drawnKey || gameFont != s_drawnGameFont)
            {
                UI::Canvas canvas = s_layer.Begin();
                std::vector<UI::Theme::PromptHit> hits;
                UI::Theme::CapturePrompts(&hits);
                ns->Draw(canvas);
                UI::Theme::CapturePrompts(nullptr);
                s_promptHits = hits;
                s_promptFor = index;
                s_hasPrompts = !hits.empty();
                s_drawnKey = key;
                s_drawnGameFont = gameFont;
            }
            s_lock.Unlock();
        }
        else if (redraw)
            return false;
        return s_layer.Present(fb);
    }

    void StartSubScreens(void)
    {
        // Build the sample point tables here, not first in the OSD thread.
        for (NativeScreen *ns : s_screens)
            ns->Samples();
        OSD::Run(SubScreensOnScreen);
    }

    // --- Plugin thread ---

    static u32 FoldPad(u32 keys)
    {
        if (keys & ScreenKey::CPadUp)    keys |= ScreenKey::Up;
        if (keys & ScreenKey::CPadDown)  keys |= ScreenKey::Down;
        if (keys & ScreenKey::CPadLeft)  keys |= ScreenKey::Left;
        if (keys & ScreenKey::CPadRight) keys |= ScreenKey::Right;
        return keys & ~ScreenKey::CPad;
    }

    // The one key to hand the screen this frame (0: none), with repeat for
    // a held direction.
    static u32 NextKey(void)
    {
        const u32 held = FoldPad(CaptureRealHeld());
        const u32 pressed = FoldPad(CaptureRealPressed());
        if (s_active >= 0 && (s_screens[s_active] == &s_pelago || s_screens[s_active] == &s_festival))
        {
            // No direction repeat or key queue on the touch playgrounds.
            // Uncaptured movement must not swallow a simultaneous Leave.
            if ((held & (ScreenKey::L | ScreenKey::R)) == (ScreenKey::L | ScreenKey::R)) return 0;
            // Select: the Plaza's Leave (it never got here, so Select did nothing; 7 Dec).
            const u32 pelagoKeys[] = { ScreenKey::B, ScreenKey::L, ScreenKey::R, ScreenKey::Start, ScreenKey::Select };
            for (u32 k : pelagoKeys)
                if (pressed & k) return k;
            return 0;
        }
        const u32 dirs[] = { ScreenKey::Up, ScreenKey::Down, ScreenKey::Left, ScreenKey::Right };
        for (u32 d : dirs)
            if (pressed & d)
            {
                s_repeatKey = d;
                s_repeatAt = s_frames + RepeatDelay;
                return d;
            }
        const u32 others[] = { ScreenKey::B, ScreenKey::A, ScreenKey::L, ScreenKey::R, ScreenKey::Start, 1u << 11 };
        for (u32 k : others)
            if (pressed & k)
                return k;
        if (s_repeatKey != 0 && (held & s_repeatKey) && s_frames >= s_repeatAt)
        {
            s_repeatAt = s_frames + RepeatEvery;
            return s_repeatKey;
        }
        if (!(held & s_repeatKey))
            s_repeatKey = 0;
        return 0;
    }

    static void EndCapture(void)
    {
        if (s_capturing && !ActionRunning())
        {
            InputCaptureEnd();
            s_capturing = false;
            s_captureKeys = 0;
        }
    }

    static bool s_rideHelp = false;     // the Ride Pager's help page (X) is up

    static void ReleasePanel(void)
    {
        if (s_forcedOff)
        {
            // Clears the override: AutoPanel picks the mode for what is up now.
            s_forcedOff = false;
            AutoPanelSetEnabled(AutoPanelEnabled());
        }
    }

    static void Leave(std::vector<std::string> &log)
    {
        if (s_active < 0)
            return;
        if (s_shown)
        {
            log.push_back(std::string(s_screens[s_active]->Name()) + ": hidden");
            log.push_back(UI::ScreenBuffer::HeapLog((std::string(s_screens[s_active]->Name()) + " hidden").c_str()));
        }
        u32 word = 0;

        if (s_active == 0 && ReadSaveWord(word))
        {
            // What the game kept (Confirm / Yes) or not (back, No): in its
            // memory only, nothing is written to the save file here.
            int values[OptionRows];
            OptionsFromSaveWord(word, values);
            log.push_back(Utils::Format("options: closed, save word %08lX: ", word) + DescribeOptions(values));
        }
        s_shown = false;
        s_drawing = -1;
        s_sampling = -1;
        s_running = false;
        s_pendingKey = 0;
        s_yield = false;
        s_active = -1;
    }

    void SubScreensUpdate(u32 sceneManager, const std::string &scene, std::vector<std::string> &log)
    {
        s_frames++;
        RidePagerState pager = ReadRidePager(sceneManager, scene);
        // At 60 fps the pager's list reads as missing on some frames; each miss closed and
        // reopened the screen, so it never settled (the Ride Pager never showed on the Thor).
        // Keep the last good state through a few misses.
        static RidePagerState s_lastPager;
        static int s_pagerMiss = 0;
        if (RidePagerValid(pager))
        {
            s_lastPager = pager;
            s_pagerMiss = 0;
        }
        // Moving the cursor (our own press) redraws the game's list for about a second: the HD
        // pager vanished and faded back on every move. Right after one of our actions the
        // grace is longer; otherwise (B closes it) it stays short.
        static u32 s_actionAt = 0;
        if (ActionRunning())
            s_actionAt = s_frames;
        const int grace = s_frames - s_actionAt < 90 ? 150 : 45;
        if (!RidePagerValid(pager) && s_active == 3 && scene == SceneField && ++s_pagerMiss < grace)
            pager = s_lastPager;
        int active = -1;
        if (s_enabled)
            for (int i = 0; i < ScreenCount; i++)
                if ((i == 3 ? RidePagerValid(pager) : scene == s_screens[i]->Scene())
                    && (s_screens[i] != &s_pelago || PelagoDetected(sceneManager, scene))
                    && (s_screens[i] != &s_festival || FestivalPlazaDetected(sceneManager, scene)))
                    active = i;

        // The Ride Pager's dock leaves the field in view: the game's prompt bar and dim behind
        // it go too (Widescreen.cpp).
        SetRidePromptHidden(active == 3 && UI::Record::HostActive());

        // (Latched before Leave() forgets that the pager was up: the pager closes while the
        // scene is still the field, after X; the scene then goes through "" to the help page.)
        static u32 s_pagerX = 0;
        if (s_active == 3 && (ButtonsGameHeld() & (u32)Key::X) != 0)
            s_pagerX = s_frames;
        static u32 s_rideHelpAt = 0;
        if (s_active == 3 && active < 0 && s_frames - s_pagerX < 30)
        {
            s_rideHelp = true;
            s_rideHelpAt = s_frames;
        }
        if (active != s_active)
        {
            Leave(log);
            if (active >= 0)
            {
                UI::RequestAssets();
                std::vector<std::string> begin;
                if (active == 0)
                {
                    u32 word = 0;
                    const bool ok = ReadSaveWord(word);
                    s_options.SetSaveWord(word, ok);
                }
                s_lock.Lock();
                s_screens[active]->Begin(begin);
                s_lock.Unlock();
                log.insert(log.end(), begin.begin(), begin.end());
                s_active = active;
                s_seenSeq = s_sampleSeq;
                s_sampling = active;
                s_repeatKey = 0;
            }
        }
        // Stars Deluxe: X in the Ride Pager opens the ride's help page (the Pelago scene id,
        // but not Pelago); its bottom screen is empty, so the window would only cover the
        // help's text. Hold the panel off from the pager until the field is back.
        // Over once the field is back (not in the first frames: the pager closes while the
        // scene still reads as the field) or another screen is up.
        if (s_rideHelp && ((scene == SceneField && s_frames - s_rideHelpAt > 60) || (active >= 0 && active != 3)))
            s_rideHelp = false;
        if (s_rideHelp && active < 0 && UI::Record::HostActive() && (scene.empty() || scene == PelagoScene))
        {
            if (GetPanelMode() != PanelMode::Off)
                SetPanelMode(PanelMode::Off);
            AutoPanelManualOverride();
            s_forcedOff = true;
            EndCapture();
            return;
        }
        if (s_active < 0)
        {
            ReleasePanel();
            EndCapture();
            return;
        }
        NativeScreen *ns = s_screens[s_active];

        s_lock.Lock();
        if (s_screens[s_active] == &s_video)
        {
            std::string title;
            std::vector<std::string> lines;
            VideoInfoText(title, lines);
            static size_t s_loggedLines = ~(size_t)0;
            if (lines.size() != s_loggedLines)
            {
                s_loggedLines = lines.size();
                log.push_back(Utils::Format("video: explanation read, %u lines", (unsigned)lines.size()));
            }
            s_video.SetInfo(title, lines);
        }
        if (s_active == 0)
        {
            std::string d1, d2;
            OptionsDescription(d1, d2);
            s_options.SetDescription(d1, d2);
        }
        if (s_active == 3)
            s_pager.SetState(pager);
        if (s_active == 1)
        {
            if (!s_passport.HasData() && s_frames % 10 == 0)
                s_passport.SetData(ReadPassport(sceneManager), log);
            s_passport.SetPage(PassportPage(sceneManager));
        }
        if (s_sampleSeq != s_seenSeq)
        {
            s_seenSeq = s_sampleSeq;
            Sample samples[MaxScreenSamples];
            for (u32 i = 0; i < MaxScreenSamples; i++)
                samples[i] = s_sampleBuf[i];
            ns->Sampled(samples, log);
        }
        if (s_running && !ActionRunning())
        {
            s_running = false;
            ns->ActionDone(log);
        }
        s_lock.Unlock();

        // The panel: off while the scene is up. A panel turned on while we
        // hold it off is the player's doing (L+R): step aside.
        // Stars Deluxe: Poké Pelago's play is on the bottom screen (the top is an info card).
        // When the host presents the bottom screen itself, in HD, keep it up large with the bar.
        const PanelMode want = UI::Record::HostActive() && ns == &s_pelago ? PanelMode::Full : PanelMode::Off;
        if (!s_yield && s_forcedOff && GetPanelMode() != want)
        {
            s_yield = true;
            log.push_back(std::string(ns->Name()) + ": panel turned on by hand, native screen hidden until the scene ends");
        }
        if (ns == &s_festival && !ns->Ready() && !s_running)
            ReleasePanel(); // hub submenus use the existing full-mode policy
        else if (!s_yield)
        {
            if (GetPanelMode() != want)
            {
                SetPanelMode(want);
                log.push_back(std::string(ns->Name()) + ": native screen up -> " + PanelStatus());
            }
            AutoPanelManualOverride();
            s_forcedOff = true;
        }
        else
            ReleasePanel();

        const bool shown = !s_yield && ns->Ready();
        if (shown && !s_shown)
        {
            log.push_back(std::string(ns->Name()) + ": shown");
            log.push_back(UI::ScreenBuffer::HeapLog((std::string(ns->Name()) + " shown").c_str()));
        }
        else if (!shown && s_shown)
        {
            log.push_back(std::string(ns->Name()) + ": hidden (" + ns->Status() + ")");
            log.push_back(UI::ScreenBuffer::HeapLog((std::string(ns->Name()) + " hidden").c_str()));
        }

        s_shown = shown;
        s_drawing = shown ? s_active : -1;
        // Taps: hidden from the game while the screen hit-tests them (owner 64).
        const bool prompts = shown && s_hasPrompts && s_promptFor == s_active && GetPanelMode() == PanelMode::Off;
        s_takesTaps = shown && (ns->TakesTaps() || prompts) && UI::Record::HostTapsOnPicture();
        CursorHideTouch(64, s_takesTaps);
        u32 tapKey = 0;
        {
            static bool s_was = false;
            u32 tx = 0, ty = 0;
            const bool touching = CaptureRealTouch(tx, ty);
            if (touching && !s_was && s_takesTaps && !ActionRunning())
            {
                float fx, fy;
                TouchToLayer(tx, ty, fx, fy);
                s_lock.Lock();
                tapKey = ns->TakesTaps() ? ns->Tap((s32)fx, (s32)fy, log) : 0;
                UI::Theme::Button button;
                const bool onPrompt = tapKey == 0 && prompts && UI::Theme::HitPrompt(s_promptHits, (s32)fx, (s32)fy, button);
                s_lock.Unlock();
                if (onPrompt)
                {
                    // As if the button itself were pressed: the screen (or the game) does the rest.
                    using UI::Theme::Button;
                    const u32 k = button == Button::A ? (u32)Key::A : button == Button::B ? (u32)Key::B
                                : button == Button::X ? (u32)Key::X : button == Button::Y ? (u32)Key::Y
                                : button == Button::L ? (u32)Key::L : button == Button::R ? (u32)Key::R
                                : button == Button::Start ? (u32)Key::Start : button == Button::Select ? (u32)Key::Select : 0u;
                    if (k != 0)
                    {
                        ButtonsPress(k, 3);
                        log.push_back(std::string(ns->Name()) + ": tap on a button prompt");
                    }
                }
            }
            s_was = touching;
        }

        // Input: the screen's keys while it shows and no action runs. The
        // action layer captures everything while it runs and restores this
        // capture afterwards; a key pressed meanwhile (the player's real
        // keys are still read) waits for it, the last one only.
        if (ActionRunning())
        {
            if (shown && s_running && ns != &s_pelago && ns != &s_festival)
            {
                const u32 key = NextKey();
                if (key != 0)
                    s_pendingKey = key;
            }
            return;
        }
        const u32 keys = shown ? ns->CaptureKeys() : 0;
        if (keys == 0)
        {
            EndCapture();
            return;
        }
        if (!s_capturing || keys != s_captureKeys)
        {
            InputCaptureBegin(keys & ~ScreenKey::CPad, (keys & ScreenKey::CPad) != 0, false);
            s_capturing = true;
            s_captureKeys = keys;
        }
        u32 key = NextKey();
        if (key == 0)
        {
            key = s_pendingKey;
            s_pendingKey = 0;
        }
        if (key == 0)
            key = tapKey;
        if (key == 0 && s_takesTaps)
        {
            s_lock.Lock();
            key = ns->PendingKey();
            s_lock.Unlock();
        }
        if (key == 0)
            return;
        s_lock.Lock();
        const ActionDef *def = ns->Key(key, log);
        s_lock.Unlock();
        if (def != nullptr && ActionStart(*def, sceneManager, log))
            s_running = true;
        else if (def != nullptr)
        {
            s_lock.Lock();
            ns->ActionDone(log);
            s_lock.Unlock();
        }
    }

    // One of these HD screens (Ride Pager, Options, ...) is up or opening (Rotom's talk key and
    // badge stand aside meanwhile: Up in the Ride Pager also started a Rotom chat).
    bool SubScreenUp(void) { return s_active >= 0; }
    bool SubScreenTakesTaps(void) { return s_takesTaps; }

    bool SubScreensCommand(const std::string &args, std::vector<std::string> &log)
    {
        if (args == "on" || args == "off")
        {
            s_enabled = args == "on";
            log.push_back(SubScreensStatus());
        }
        else if (args == "status")
            log.push_back(SubScreensStatus());
        else
            return false;
        return true;
    }

    std::string SubScreensStatus(void)
    {
        std::string out = std::string("screens: ") + (s_enabled ? "on" : "off");
        if (s_active < 0)
            return out + ", none up";
        s_lock.Lock();
        const std::string status = s_screens[s_active]->Status();
        s_lock.Unlock();
        return out + ", " + s_screens[s_active]->Name() + (s_shown ? " shown" : " hidden") + (s_yield ? " (panel on by hand)" : "")
               + (s_capturing ? ", input captured" : "") + "; " + status;
    }
}
