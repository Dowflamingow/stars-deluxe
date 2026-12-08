#include "Screens/XMenu.hpp"
#include "UI/Record.hpp"

#include <CTRPluginFramework.hpp>

#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Buttons.hpp"
#include "Framebuffer.hpp"
#include "Panel.hpp"
#include "Scene.hpp"
#include "Widescreen.hpp"
#include "QuickSave.hpp"
#include "Screens/PartyScreen.hpp"
#include "Screens/Pokedex.hpp"
#include "Screens/Bag.hpp"
#include "Screens/Map.hpp"
#include "Screens/XMenuGrid.hpp"
#include "Cursor.hpp"
#include "UI/Assets.hpp"
#include "UI/Device.hpp"
#include "UI/ScreenBuffer.hpp"
#include "UI/Layer.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // Keys the native menu takes from the game while it shows. B, X and Y
    // stay with the game (close / close / save dialog), so the game's own
    // menu logic handles them exactly as without the plugin.
    static const u32 MoveUp    = Key::DPadUp | Key::CPadUp;
    static const u32 MoveDown  = Key::DPadDown | Key::CPadDown;
    static const u32 MoveLeft  = Key::DPadLeft | Key::CPadLeft;
    static const u32 MoveRight = Key::DPadRight | Key::CPadRight;
    // Y is captured too (Stars Deluxe): the game's own save question exists only on
    // the bottom screen, so Y closes the menu and runs the quick save instead.
    static const u32 CaptureKeys = Key::A | Key::Y | Key::DPadUp | Key::DPadDown | Key::DPadLeft | Key::DPadRight | Key::L | Key::R | Key::Start;

    // Held direction: first repeat after RepeatDelay frames, then every RepeatEvery.
    static const u32 RepeatDelay = 15, RepeatEvery = 5;
    // Field state turned 4: hold the panel off this long while the X menu
    // slides in (the probe sees it ~12 frames after X; coming back from
    // Party it shows ~20 frames after FieldRo).
    static const u32 PendingFrames = 45;
    // After the menu shows, look for the game's cursor this long.
    static const u32 ScanFrames = 60;
    static const u32 ScanStable = 3;
    // The probe drops for a frame or two while the game slides its page in;
    // the menu only counts as gone after this many frames without it.
    static const u32 GoneFrames = 6;

    // --- Shared with the OSD callback (game thread) ---
    static volatile bool s_shown = false;
    bool XMenuShownNow(void) { return s_shown; }
    // Stars Deluxe: drawn from the X press itself, before the game's menu has slid in (~12
    // frames later); input stays with the game until its menu is really up.
    static volatile bool s_early = false;
    static u32 s_earlyUntil = 0, s_prevHeld = 0;
    static int s_earlyFs = -1;
    static const u32 EarlyFrames = 24;
    // The game now and then drops an X press (tester, Mac: the menu drew from the press, then
    // vanished ~0.4 s later with no menu sound). Still free in the field when the early draw
    // runs out: press X once more for the player (s_retryX marks that press as ours).
    static bool s_earlyRetried = false, s_retryX = false;
    static volatile int  s_viewCursor = 0;
    static volatile int  s_viewOpening = -1;
    static volatile u32  s_viewVersion = 0;     // bumped whenever the view changes
    static volatile bool s_scanWanted = false;
    static volatile int  s_scanPage = -1, s_scanSlot = -1;
    static volatile u32  s_scanCount = 0;
    static const char *const Owner = "xmenu";   // UI::ScreenBuffer

    // --- Plugin thread ---
    static bool s_enabled = true;
    static XMenuCursor s_cursor;
    static unsigned s_enabledMask = 0;
    static bool s_forcedOff = false;    // we hold the panel off (AutoPanel manual override)
    static bool s_yield = false;        // the player turned the panel on: stay hidden until the X menu closes
    static bool s_capturing = false;
    static int  s_opening = -1;         // entry whose action is running
    // An entry with an HD screen of its own is opening: through the game's loading gap a plain
    // backdrop is up, so the game's own screen does not show for the frames before the HD one
    // (Options, Passport: ~2 frames, seen in a Thor recording, 29 Nov). Presented only during the
    // gap; the host keeps it ~150 ms after, and the HD screen, presented later, draws over it.
    static int  s_coverFor = -1;
    static u32  s_coverUntil = 0;
    static int  s_coverOwner = 0;
    static bool s_mapAfter = false;     // Map: open the native map once the X menu has closed
    static u32 s_saveAt = 0;            // Save: frame at which to request the quick save (0: none)
    static const u32 SaveDelay = 20;    // frames after the menu closed, so the field is idle again
    static bool s_synced = false;       // the game's cursor was read (or given up on) since the menu showed
    static u32  s_frames = 0;
    static u32  s_shownAt = 0;
    static u32  s_pendingUntil = 0;
    static bool s_retried = false;   // the last open was already tapped a second time
    static int  s_prevFieldState = -1;
    static std::string s_prevScene;
    static u32  s_repeatKey = 0, s_repeatAt = 0;
    static u32  s_lastScan = 0;
    static int  s_stablePage = -1, s_stableSlot = -1;
    static u32  s_stableCount = 0;
    static u32  s_probeMissing = GoneFrames;    // frames in a row the X menu probe was off

    // --- OSD callback ---

    static Mutex s_layoutLock;
    static std::vector<UI::Theme::PromptHit> s_prompts;   // the footer's prompts (HandleTouch)
    static UI::Layer s_layer;
    static u32 s_drawnVersion = ~0u;
    // The layer draws in the shared screen buffer (UI/ScreenBuffer.hpp),
    // borrowed while the menu shows.
    static bool s_drawnGameFont = false;    // the game font was loaded when last drawn

    // The game's cursor is a red arrow left of the pill it points at
    // (docs/LAYOUTS.md); it bobs a few pixels, so scan two rows across the gutter.
    static bool ArrowRed(const FbLayout &fb, s32 x, s32 y)
    {
        u8 r, g, b;
        DecodePixel(fb.origin + x * fb.stepX + y * fb.stepY, fb.format, r, g, b);
        return r > 200 && g < 60 && b < 60;
    }

    static void ScanGameCursor(const Screen &screen)
    {
        const FbLayout fb = GetLayout(screen);
        int found = -1;
        for (int slot = 0; slot < 6 && found != -2; slot++)
        {
            const s32 x0 = slot % 2 == 0 ? 14 : 156, y0 = 50 + 60 * (slot / 2);
            int hits = 0;
            for (s32 y = y0; y <= y0 + 1; y++)
                for (s32 x = x0; x < x0 + 26; x++)
                    hits += ArrowRed(fb, x, y);
            if (hits >= 2)
                found = found == -1 ? slot : -2;
        }
        s_scanPage = (ActionProbeFlags() & WorldXMenuPage2) ? 1 : 0;
        s_scanSlot = found >= 0 ? found : -1;
        s_scanCount = s_scanCount + 1;
    }

    static bool XMenuOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
        {
            if (s_scanWanted && s_shown)
                ScanGameCursor(screen);
            return false;
        }
        // Also while a quick save runs: it goes through the game's X menu, which dims the field.
        SetXMenuDimHidden((s_shown || s_early || QuickSaveRunning()) && UI::Record::HostActive());
        if (!s_shown && !s_early)
        {
            s_layer.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        bool fresh = false;
        u8 *const pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
        if (pixels == nullptr)
        {
            s_layer.Hide();
            return false;   // another screen holds it: next frame
        }

        UiInitFont();
        const UI::Surface fb = SurfaceFromScreen(screen);
        const u32 version = s_viewVersion;
        // Also once the game's font and icons have loaded (UI::Theme draws
        // with them from then on).
        const bool gameFont = UI::Theme::UsingGameFont();
        bool redraw = version != s_drawnVersion || gameFont != s_drawnGameFont;
        // fresh: another screen drew in the buffer since we last held it.
        // The dock while the host draws (16:9), the centred grid otherwise.
        const bool dock = UI::Record::HostActive();
        static bool s_wasDock = false;
        static s32 s_wasHeight = 0;
        if (dock != XMenuDocked())
            XMenuSetDock(dock);
        // The dock's height follows the entries the save has unlocked.
        if (fresh || !s_layer.Matches(fb) || dock != s_wasDock || XMenuActiveArea().h != s_wasHeight)
        {
            s_wasHeight = XMenuActiveArea().h;
            if (!s_layer.SetupHiRes(fb, XMenuActiveArea(), XMenuRadius, UI::MenuSlot, pixels, UI::ScreenBuffer::Bytes))
                return false;
            s_wasDock = dock;
            redraw = true;
        }
        if (redraw)
        {
            XMenuView view;
            view.cursor = s_viewCursor;
            view.opening = s_viewOpening;
            s_layoutLock.Lock();
            view.enabled = s_enabledMask;
            UI::Canvas canvas = s_layer.Begin();
            std::vector<UI::Theme::PromptHit> hits;
            UI::Theme::CapturePrompts(&hits);
            DrawXMenu(canvas, view);
            UI::Theme::CapturePrompts(nullptr);
            s_prompts = hits;
            s_layoutLock.Unlock();
            s_drawnVersion = version;
            s_drawnGameFont = gameFont;
        }
        return s_layer.Present(fb);
    }

    static const char *EntryName(int index);
    static void RefreshEnabled(void)
    {
        s_enabledMask = 0;
        for (int i = 0; i < (int)XMenuEntries().size(); i++)
        {
            if (CheckAction(XMenuAction(i)).empty())
                s_enabledMask |= 1u << i;
        }
    }

    static void RefreshLayout(std::vector<std::string> &log);

    void StartXMenu(void)
    {
        ActionSetXMenuPrepare(RefreshLayout);
        RefreshEnabled();
        OSD::Run(XMenuOnScreen);
    }

    // --- Plugin thread ---

    static const char *EntryName(int index)
    {
        const std::vector<XMenuEntry> &entries = XMenuEntries();
        return index >= 0 && index < (int)entries.size() ? entries[index].name : "?";
    }

    static bool Readable(u32 address, u32 size)
    {
        return address != 0 && Process::CheckAddress(address, MEMPERM_READ)
               && Process::CheckAddress(address + size - 1, MEMPERM_READ);
    }

    static u32 Read32(u32 address)
    {
        u32 value = 0;
        Process::Read32(address, value);
        return value;
    }

    static XMenuGameLayout ReadLayout(void)
    {
        XMenuGameLayout layout;
        if (!Readable(0x6A59C4, 4))
            return layout;
        const u32 manager = Read32(0x6A59C4);
        const u32 data = Readable(manager + 0x24, 4) ? Read32(manager + 0x24) : 0;
        const u32 save = Readable(data + 4, 4) ? Read32(data + 4) : 0;
        if (!Readable(save, 0x3AE0 + 0x34) || Read32(save) != 0x64F4A0)
            return layout;
        const u32 menu = save + 0x3AE0;
        if (Read32(menu) != 0x64F510)
            return layout;
        for (int i = 0; i < 12; i++)
            if (!Process::Read8(menu + 0x0C + i, layout.ids[i]))
                return XMenuGameLayout();
        u32 flags = 0;
        if (!Process::Read32(menu + 0x30, flags))
            return XMenuGameLayout();
        layout.unlocked = (u16)((flags >> 15) & 0xFFF);
        layout.read = true;
        return layout;
    }

    static void RefreshLayout(std::vector<std::string> &log)
    {
        // Actions retain their definitions and routing until they finish.
        if (ActionRunning())
            return;
        const XMenuGameLayout layout = ReadLayout();
        static bool logged = false;
        s_layoutLock.Lock();
        const bool changed = XMenuSetLayout(layout);
        if (changed)
        {
            RefreshEnabled();
            s_viewVersion = s_viewVersion + 1;
            s_synced = false;
            s_shownAt = s_frames;
            s_stableCount = 0;
            s_scanWanted = true;
        }
        if (changed || !logged)
        {
            logged = true;
            if (!XMenuCurrentLayout().read)
                log.push_back("xmenu: layout unreadable, using the default");
            std::string line = "xmenu: layout p1";
            for (int i = 0; i < 12; i++)
            {
                if (i == 6)
                    line += " | p2";
                const int entry = XMenuAtSlot(i / 6, i % 6);
                line += std::string(" ") + (entry < 0 ? "-" : EntryName(entry));
            }
            log.push_back(line);
        }
        s_layoutLock.Unlock();
    }

    static void Publish(void)
    {
        if (s_viewCursor != s_cursor.Index() || s_viewOpening != s_opening)
        {
            s_viewCursor = s_cursor.Index();
            s_viewOpening = s_opening;
            s_viewVersion = s_viewVersion + 1;
        }
    }

    static void MoveTo(int index, std::vector<std::string> &log)
    {
        s_synced = true;            // the player moved first: don't jump to the game's cursor
        s_scanWanted = false;
        if (!XMenuVisible(index) || index == s_cursor.Index())
            return;
        s_cursor.Set(index);
        log.push_back(Utils::Format("xmenu: cursor %s", EntryName(index)));
    }

    // Entry `index` opens a screen the plugin shows natively (and it is on).
    static bool OpensNative(int index)
    {
        const char *native = XMenuNativeScreen(index);
        return native != nullptr && std::string(native) == "pokedex" && PokedexEnabled();
    }

    // Save from the menu: close the game's X menu, then save through the quick
    // save, which shows Saving... / Saved on the top screen.
    static void SaveFromMenu(u32 sceneManager, std::vector<std::string> &log)
    {
        log.push_back("xmenu: save (closing the menu, then quick save)");
        if (!ActionStart(XMenuCloseAction(), sceneManager, log))
            return;
        s_opening = XMenuFind("save");
        s_mapAfter = false;
        s_saveAt = ~0u;   // armed; the frame is set once the close action has finished
    }

    static void Open(int index, u32 sceneManager, std::vector<std::string> &log)
    {
        if (((s_enabledMask >> index) & 1u) == 0)
        {
            log.push_back(Utils::Format("xmenu: %s not available: %s", EntryName(index),
                                        CheckAction(XMenuAction(index)).c_str()));
            return;
        }
        if (std::string(EntryName(index)) == "pokemon_refresh")
        {
            // Stars Deluxe: after five or more days without Refresh the game opens it with
            // the Pokémon's back turned, a state only a fast double tap on the touch
            // screen ends (dead end with a cursor). The day counter (save block Misc +0x123)
            // is cleared here, which is also what leaving Refresh normally does.
            static constexpr u32 DaysSinceRefresh = 0x3301532F;
            u8 days = 0;
            if (Process::Read8(DaysSinceRefresh, days) && days >= 5 && Process::Write8(DaysSinceRefresh, 0))
                log.push_back(Utils::Format("xmenu: refresh day counter %u cleared", (unsigned)days));
        }
        s_cursor.Chosen(index);
        s_synced = true;
        s_scanWanted = false;
        const bool native = std::string(EntryName(index)) == "map" && MapEnabled();
        log.push_back(Utils::Format("xmenu: open %s%s", EntryName(index),
                                    native ? " (native map)" : OpensNative(index) ? " (native)" : ""));
        if (!ActionStart(native ? XMenuCloseAction() : XMenuAction(index), sceneManager, log))
            return;
        s_opening = index;
        s_mapAfter = native;
        // Options, Passport, Battle Video: covered through the loading gap (XMenuUpdate).
        if (XMenuOpensNative(index))
        {
            s_coverFor = index;
            s_coverUntil = s_frames + 300;
        }
        // The Bag has a native screen: it takes over once the game's Bag is
        // up, and keeps the panel off until then.
        if (XMenuEntries()[index].opens == SceneBag)
            BagExpectOpen();
        // Pokémon opens the game's Party screen, which the native Party
        // screen takes over (Screens/PartyScreen.hpp): it holds the panel
        // off from here, so the panel doesn't flash on in between.
        if (index == XMenuFind("pokemon"))
            PartyScreenExpect();
    }

    // Taps on the HD dock (phones, Mac; host flag 8): the game's touch screen spans the picture,
    // so touch is hidden from the game (its own menu is under the dock) and a tap on an entry
    // does what A on it does.
    // The footer's prompts as last drawn ("A Open", "B Close", "Y Save", L / "R Page"): a tap on
    // one does what its button does, as on the HD Party and Bag (B goes to the game, which closes
    // its own menu). s_prompts, under s_layoutLock.
    static bool s_takesTaps = false;
    bool XMenuTakesTaps(void) { return s_takesTaps; }
    static void HandleTouch(u32 sceneManager, std::vector<std::string> &log)
    {
        static bool s_was = false;
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!began)
            return;
        float fx, fy;
        TouchToLayer(tx, ty, fx, fy);
        const int x = (int)fx, y = (int)fy;
        {
            UI::Theme::Button button;
            s_layoutLock.Lock();
            const bool onPrompt = UI::Theme::HitPrompt(s_prompts, x, y, button);
            s_layoutLock.Unlock();
            if (onPrompt)
            {
                using UI::Theme::Button;
                log.push_back(Utils::Format("xmenu: tap %d,%d on prompt %d", x, y, (int)button));
                if (button == Button::B)
                    ButtonsPress(Key::B, 3);
                else if (button == Button::Y
                         || (button == Button::A && std::string(EntryName(s_cursor.Index())) == "save"))
                    SaveFromMenu(sceneManager, log);
                else if (button == Button::A)
                    Open(s_cursor.Index(), sceneManager, log);
                else if (button == Button::L || button == Button::R)
                    MoveTo(XMenuFlipPage(s_cursor.Index(), button == Button::R ? 1 : 0, ~0u), log);
                return;
            }
        }
        for (int i = 0; i < (int)XMenuEntries().size(); i++)
        {
            const UI::Rect r = XMenuCellRect(i);
            if (r.w <= 0 || x < r.x || x >= r.Right() || y < r.y || y >= r.Bottom())
                continue;
            log.push_back(Utils::Format("xmenu: tap %d,%d on %s", x, y, EntryName(i)));
            MoveTo(i, log);
            if (std::string(EntryName(i)) == "save")
                SaveFromMenu(sceneManager, log);
            else
                Open(i, sceneManager, log);
            return;
        }
    }

    static void HandleInput(u32 sceneManager, std::vector<std::string> &log)
    {
        const u32 held = CaptureRealHeld();
        const u32 pressed = CaptureRealPressed();

        // One direction at a time, with key repeat while it is held.
        const u32 dirs[] = { MoveUp, MoveDown, MoveLeft, MoveRight };
        u32 dir = 0;
        for (u32 d : dirs)
            if (pressed & d)
                dir = d;
        if (dir != 0)
        {
            s_repeatKey = dir;
            s_repeatAt = s_frames + RepeatDelay;
        }
        else if (s_repeatKey != 0 && (held & s_repeatKey) && s_frames >= s_repeatAt)
        {
            dir = s_repeatKey;
            s_repeatAt = s_frames + RepeatEvery;
        }
        else if (!(held & s_repeatKey))
            s_repeatKey = 0;

        const int from = s_cursor.Index();
        if (dir == MoveUp)         MoveTo(XMenuMove(from, 0, -1, ~0u), log);
        else if (dir == MoveDown)  MoveTo(XMenuMove(from, 0, 1, ~0u), log);
        else if (dir == MoveLeft)  MoveTo(XMenuMove(from, -1, 0, ~0u), log);
        else if (dir == MoveRight) MoveTo(XMenuMove(from, 1, 0, ~0u), log);

        if (pressed & Key::L)
            MoveTo(XMenuFlipPage(s_cursor.Index(), 0, ~0u), log);
        else if (pressed & Key::R)
            MoveTo(XMenuFlipPage(s_cursor.Index(), 1, ~0u), log);
        else if (pressed & Key::Y)
            SaveFromMenu(sceneManager, log);
        else if (pressed & Key::A)
        {
            if (std::string(EntryName(s_cursor.Index())) == "save")
                SaveFromMenu(sceneManager, log);
            else
                Open(s_cursor.Index(), sceneManager, log);
        }
    }

    // While the menu shows, follow the game's cursor once it reads the same
    // ScanStable times in a row.
    static void SyncFromGame(std::vector<std::string> &log)
    {
        if (s_synced)
            return;
        if (s_frames - s_shownAt > ScanFrames)
        {
            s_synced = true;
            s_scanWanted = false;
            log.push_back("xmenu: game cursor not found, keeping " + std::string(EntryName(s_cursor.Index())));
            return;
        }
        if (s_scanCount == s_lastScan)
            return;
        s_lastScan = s_scanCount;
        const int page = s_scanPage, slot = s_scanSlot;
        if (slot < 0 || page != s_stablePage || slot != s_stableSlot)
        {
            s_stablePage = page;
            s_stableSlot = slot;
            s_stableCount = slot < 0 ? 0 : 1;
            return;
        }
        if (++s_stableCount < ScanStable)
            return;
        s_synced = true;
        s_scanWanted = false;
        const bool moved = s_cursor.FromGame(page, slot);
        log.push_back(Utils::Format("xmenu: game cursor page %d slot %d, native cursor %s%s", page + 1, slot,
                                    EntryName(s_cursor.Index()), moved ? " (followed)" : ""));
    }

    void XMenuUpdate(u32 sceneManager, const std::string &scene, int fieldState, std::vector<std::string> &log)
    {
        s_frames++;
        // The save's menu layout (which entries are unlocked) read ahead, once a second in the field:
        // it was read only when an entry opened, so the first X after starting drew the default
        // layout (every entry) for a moment before the locked ones went (tester, phone, alpha.8).
        if (!s_shown && scene == "FieldRo" && s_frames % 60 == 0)
            RefreshLayout(log);
        if (QuickSaveRunning())
        {
            // Do not retain a stale menu probe into the frame save finishes.
            // The action owns capture, so this screen must not end it.
            s_shown = false;
            s_scanWanted = false;
            s_probeMissing = GoneFrames;
            s_pendingUntil = 0;
            s_prevFieldState = fieldState;
            s_prevScene = scene;
            // The save's own X presses are not the player's: no early draw or retry after it.
            s_prevHeld = ButtonsXPresses();
            s_earlyUntil = 0;
            Publish();
            return;
        }
        const bool inField = scene == SceneField;
        if ((ActionProbeFlags() & WorldXMenu) != 0)
            s_probeMissing = 0;

        if (s_coverFor >= 0)
        {
            static int s_coverSlot = -1;
            const char *target = XMenuEntries()[s_coverFor].opens;
            static u32 s_inTarget = 0;   // passes in the target scene (a fallback: at most ~0.5 s)
            const bool inTarget = target != nullptr && scene == target;
            s_inTarget = inTarget ? s_inTarget + 1 : 0;
            const bool hdUp = (s_coverSlot >= 0 && UI::Record::NewerFullSlot(s_coverSlot)) || s_inTarget > 12;
            if (s_frames < s_coverUntil && !hdUp && (scene.empty() || (target != nullptr && scene == target)))
            {
                if (s_coverSlot < 0)
                {
                    s_coverSlot = UI::Record::Begin(&s_coverOwner, UI::Rect{ 0, 0, 400, 240 }, 0);
                    if (s_coverSlot >= 0)
                        UI::Record::FillRect(s_coverSlot, UI::Rect{ -40, 0, 480, 240 }, 0, UI::Rgb(0x06, 0x0C, 0x18));
                }
                if (s_coverSlot >= 0)
                    UI::Record::Present(s_coverSlot, 0);   // the same list again: stays up
            }
            else if (s_frames >= s_coverUntil || hdUp || (inField && !ActionRunning() && s_coverSlot < 0))
            {
                // The HD screen has been presented after it: no more presents; the host lets the
                // cover go ~150 ms later, under the HD screen. Timed out: hidden now.
                if (s_frames >= s_coverUntil)
                    UI::Record::Hide(&s_coverOwner);
                s_coverSlot = -1;
                s_coverFor = -1;
            }
        }
        else if (s_probeMissing < GoneFrames)
            s_probeMissing++;
        const bool menuUp = inField && s_probeMissing < GoneFrames;

        // Field state 4 just began (or the field came back with it): most
        // likely the X menu sliding in, so keep the panel from flashing on.
        if (inField && fieldState == FieldStateMenu && (s_prevFieldState != FieldStateMenu || s_prevScene != scene))
            s_pendingUntil = s_frames + PendingFrames;
        if (!inField || (fieldState >= 0 && fieldState != FieldStateMenu))
            s_pendingUntil = 0;
        s_prevFieldState = fieldState;
        s_prevScene = scene;

        if (!menuUp && s_frames >= s_pendingUntil)
            s_yield = false;

        // The panel: off while the native menu is (about to be) up. A panel
        // turned on while we hold it off is the player's doing (L+R): step aside.
        // Also while an entry with a native screen opens (field and loading
        // frames): the X menu is gone then, and the panel would show until
        // the native screen holds it off in its own scene.
        const bool nativeOpening = (inField || scene.empty()) && s_opening >= 0 && ActionRunning()
                                   && OpensNative(s_opening);
        bool holdOff = s_enabled && !s_yield && (menuUp || s_frames < s_pendingUntil || nativeOpening);
        // Only a real L+R / F9 counts: on a slow phone (~28 fps) the automatic panel came on
        // before the HD menu held it off, the menu took that for L+R and stood aside, and the
        // game's own menu showed in the corner at every X (tester, Galaxy A35, beta.1).
        static u32 s_seenCycles = 0;
        const bool byHand = PanelCycles() != s_seenCycles;
        s_seenCycles = PanelCycles();
        if (holdOff && s_forcedOff && GetPanelMode() != PanelMode::Off && byHand)
        {
            s_yield = true;
            holdOff = false;
            log.push_back("xmenu: panel turned on by hand, native menu hidden until the X menu closes");
        }
        if (holdOff)
        {
            if (GetPanelMode() != PanelMode::Off)
            {
                SetPanelMode(PanelMode::Off);
                log.push_back("xmenu: native menu up -> " + PanelStatus());
            }
            AutoPanelManualOverride();
            s_forcedOff = true;
        }
        else if (s_forcedOff)
        {
            // Clears the override: AutoPanel picks the mode for whatever is
            // up now (Quick Link and the save dialog: panel; Party: full).
            s_forcedOff = false;
            AutoPanelSetEnabled(AutoPanelEnabled());
        }

        if (s_opening >= 0 && !ActionRunning())
        {
            // The game sometimes drops the tap (about 1 in 50 in soaks 69-70: its menu
            // flickers and comes back, no screen opens). Still in the field with the menu
            // up and nothing opened: tap once more (no other screen for it to land on).
            const int dropped = s_opening;
            const bool stillHere = inField && menuUp && !s_mapAfter;
            s_opening = -1;
            if (stillHere && !s_retried && std::string(EntryName(dropped)) != "save")
            {
                s_retried = true;
                log.push_back(Utils::Format("xmenu: %s did not open, tapping again", EntryName(dropped)));
                Open(dropped, sceneManager, log);
            }
            else
                s_retried = false;
            if (s_mapAfter)
                MapRequestOpen();
            s_mapAfter = false;
            if (s_saveAt == ~0u)
                s_saveAt = s_frames + SaveDelay;
        }

        if (s_saveAt != 0 && s_saveAt != ~0u && s_frames >= s_saveAt)
        {
            s_saveAt = 0;
            if (!menuUp)
                QuickSaveRequest(sceneManager, log);
            else
                log.push_back("xmenu: save skipped, the menu is still up");
        }

        const bool shown = s_enabled && !s_yield && menuUp;
        {
            // A new X press while walking freely (or the frame after: the game may already
            // have moved on when we look) opens the menu: draw it now.
            const u32 presses = ButtonsXPresses();
            if (ActionRunning())
                s_earlyUntil = 0;   // an action's own presses (taps, quick save): not the player's
            else if (presses != s_prevHeld && inField && (fieldState == 0 || s_earlyFs == 0) && !s_shown)
            {
                s_earlyUntil = s_frames + EarlyFrames;
                if (!s_retryX)
                    s_earlyRetried = false;   // the player's own press: it may be retried once
            }
            if (presses != s_prevHeld)
                s_retryX = false;
            s_prevHeld = presses;
            if (s_earlyUntil != 0 && s_frames >= s_earlyUntil && !shown && !menuUp && inField && fieldState == 0
                && !s_earlyRetried && s_enabled && !s_yield && !ActionRunning())
            {
                s_earlyRetried = true;
                s_retryX = true;
                s_earlyUntil = s_frames + EarlyFrames;   // keeps drawing until the new press lands
                ButtonsPress(Key::X, 3);
                log.push_back("xmenu: the game dropped the X press, pressing X again");
            }
            s_earlyFs = fieldState;
            s_early = !shown && s_enabled && !s_yield && UI::Record::HostActive() && inField && s_frames < s_earlyUntil;
            SetFieldDimHidden(s_enabled && !s_yield && UI::Record::HostActive() && inField);
            if (shown)
                s_earlyUntil = 0;
        }
        if (menuUp && (!s_shown || s_frames % 30 == 0))
            RefreshLayout(log);
        if (shown && !s_shown)
        {
            // The game's font and icons (normally loaded at the first field
            // already); the menu redraws with them once they are in.
            UI::RequestAssets();
            s_shownAt = s_frames;
            s_synced = false;
            s_stableCount = 0;
            s_stableSlot = s_stablePage = -1;
            s_lastScan = s_scanCount;
            s_scanWanted = true;
            s_repeatKey = 0;
            log.push_back(Utils::Format("xmenu: shown (game page %d)", (ActionProbeFlags() & WorldXMenuPage2) ? 2 : 1));
            log.push_back(UI::ScreenBuffer::HeapLog("xmenu shown"));
        }
        else if (!shown && s_shown)
        {
            s_scanWanted = false;
            log.push_back("xmenu: hidden");
            log.push_back(UI::ScreenBuffer::HeapLog("xmenu hidden"));
        }
        s_shown = shown;

        // Not while an entry opens: the game turns its page then, and its
        // cursor is the entry being tapped anyway (Chosen).
        if (shown && s_opening < 0)
            SyncFromGame(log);

        // Input: ours while the menu shows and nothing is being opened. The
        // action layer captures everything while it runs and gives our
        // capture back afterwards, so ours is only ended once it is done.
        const bool owning = shown && s_opening < 0;
        s_takesTaps = shown && UI::Record::HostTapsOnPicture();
        CursorHideTouch(8, s_takesTaps);
        if (owning && !ActionRunning() && s_takesTaps)
            HandleTouch(sceneManager, log);
        if (owning && !ActionRunning())
        {
            if (!s_capturing)
            {
                InputCaptureBegin(CaptureKeys, true, false);
                s_capturing = true;
            }
            HandleInput(sceneManager, log);
        }
        else if (s_capturing && !owning && !ActionRunning())
        {
            InputCaptureEnd();
            s_capturing = false;
        }

        Publish();
    }

    bool XMenuCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log)
    {
        if (args == "on" || args == "off")
        {
            s_enabled = args == "on";
            log.push_back(XMenuStatus());
        }
        else if (args == "status")
            log.push_back(XMenuStatus());
        else if (args == "droptest")
        {
            // Test: the early draw as if the player pressed X and the game dropped it.
            s_earlyUntil = s_frames + EarlyFrames;
            s_earlyRetried = false;
            log.push_back("xmenu: early draw without a press (drop test)");
        }
        else if (args.compare(0, 7, "select ") == 0 || args.compare(0, 5, "open ") == 0)
        {
            const bool open = args[0] == 'o';
            const std::string name = args.substr(open ? 5 : 7);
            const int index = XMenuFind(name);
            if (index < 0)
                log.push_back("xmenu: no entry '" + name + "'");
            else if (!s_shown || s_opening >= 0 || ActionRunning())
                log.push_back("xmenu: " + args + " refused: the native menu isn't waiting for input");
            else if (open)
                Open(index, sceneManager, log);
            else
            {
                MoveTo(index, log);
                if (log.empty())
                    log.push_back(Utils::Format("xmenu: cursor %s", EntryName(index)));
            }
            Publish();
        }
        else
            return false;
        return true;
    }

    std::string XMenuStatus(void)
    {
        return Utils::Format("xmenu: %s, %s, cursor %s%s%s%s%s, layout %s v%lu", s_enabled ? "on" : "off",
                             s_shown ? "shown" : "hidden", EntryName(s_cursor.Index()),
                             s_opening >= 0 ? (std::string(", opening ") + EntryName(s_opening)).c_str() : "",
                             s_yield ? ", panel on by hand" : "", s_forcedOff ? ", holding panel off" : "",
                             s_capturing ? ", input captured" : "", XMenuCurrentLayout().read ? "saved" : "default",
                             (unsigned long)XMenuLayoutVersion());
    }
}
