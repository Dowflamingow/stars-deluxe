#include "Screens/Boxes.hpp"

#include <cstring>

#include <3ds.h>
#include <CTRPluginFramework.hpp>

#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Box.hpp"
#include "Buttons.hpp"
#include "Cursor.hpp"
#include "Panel.hpp"
#include "Screens/BoxesGrid.hpp"
#include "Widescreen.hpp"
#include "Screens/Dialogue.hpp"
#include "UI/Assets.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/PokeIcons.hpp"
#include "UI/ScreenBuffer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static_assert(BoxesKeyA == (u32)Key::A && BoxesKeyL == (u32)Key::L && BoxesKeyR == (u32)Key::R
                  && BoxesKeyX == (u32)Key::X && BoxesKeyY == (u32)Key::Y, "box keys");

    // Keys the native screen takes from the game while it waits for input.
    // The D-pad and B stay with the game: its cursor is the one shown, and B
    // puts a held Pokémon back or leaves the PC. X is taken only so the game
    // doesn't switch to another mode under the native screen.
    static const u32 CaptureKeys = Key::A | Key::L | Key::R | Key::X | Key::Y;
    // Slots are read again this often, and whenever the box or mode changes.
    static const u32 RefreshFrames = 30;
    // After the Box scene starts, hold the panel off this long while its
    // screen isn't readable yet, so it doesn't flash on.
    static const u32 EnterFrames = 90;
    // The listener reads as none of the known ones for a few frames between
    // modes (e.g. ~8 after a drop); only hide after this many.
    static const u32 UnknownFrames = 20;

    // --- Shared with the OSD callback (game thread) ---
    static Mutex          s_lock;
    static BoxesView      s_shared;             // under s_lock
    static volatile u32   s_sharedVersion = 0;
    static volatile bool  s_shown = false;
    static volatile bool  s_details = false;
    static const char *const Owner = "boxes";   // UI::ScreenBuffer
    // The badge (details page) lives at the buffer's tail, the box window at
    // its head; the two never overlap.
    static const size_t   BadgeBytes = BoxesBadgeArea.w * BoxesBadgeArea.h * 4;
    static const size_t   PixelBytes = UI::ScreenBuffer::Bytes - BadgeBytes;

    // --- Plugin thread ---
    static bool s_enabled = true;
    static bool s_forcedOff = false;    // we hold the panel off (AutoPanel manual override)
    static bool s_yield = false;        // the player turned the panel on: hidden until the PC closes
    static bool s_capturing = false;
    static bool s_ourAction = false;    // an action of ours is running
    static u32  s_frames = 0, s_enteredAt = 0, s_refreshedAt = 0, s_detailsAt = 0;
    // The HD box picker (A on "Box List"): counted box by box while it is open.
    static int  s_countNext = 32;
    static int  s_jumpFrom = -1;
    static u32  s_jumpAt = 0;
    static u32  s_pickRepeatAt = 0, s_pickRepeatKey = 0;
    static const u32 PickKeys = Key::DPadUp | Key::DPadDown | Key::DPadLeft | Key::DPadRight
                                | Key::CPadUp | Key::CPadDown | Key::CPadLeft | Key::CPadRight | Key::B;
    static u32  s_unknown = 0;          // frames in a row the mode was unknown
    // D-pad moves the HD layout makes differently from the game's (BoxNavFor): the keys taken
    // at the current cursor, a held key's repeat, the move under way and its one-key press.
    static u32  s_navMask = 0;          // BoxNav bits in the capture now
    static u32  s_navRepeatDir = 0, s_navRepeatAt = 0;
    static u32  s_navTarget = ~0u, s_navAt = 0;
    static u32  s_navPressFrames = 0;
    static u32  s_navHeldPrev = 0, s_navQueued = 0, s_navFrom = 0;
    static bool s_navNative = false;    // the move under way is the game's own (any step counts)
    static std::string s_prevScene;
    static const u32 TraceSize = 96;
    static std::string s_trace[TraceSize];
    static u32 s_traceCount = 0;
    static BoxView s_game;              // latest read
    static BoxesView s_view;            // what we show
    static bool s_dirty = false;
    static bool s_haveView = false;
    static bool s_gameFont = false;     // the game font was loaded at the last publish
    static u32  s_lrKey = 0;            // L or R pressed, acted on when released
    static bool s_lrSpoiled = false;    // ... unless the other one joined in (L+R: panel)

    // --- Box icons (docs/BOXES.md, "Icons") ---
    // Loaded on the plugin thread a few per frame while the screen shows,
    // freed when it hides. The OSD callback draws from the cache under
    // s_iconLock; the plugin thread takes it only to add an icon or clear.
    static const u32 IconsPerFrame = 3;
    // A redraw costs ~50 ms of the game thread (emulated): while icons come
    // in, redraw when a batch is complete or at most this often.
    static const u32 IconRedrawFrames = 8;
    static const u32 WantedIcons = BoxSlots + BoxPartySlots + 1;    // box, party, the held one
    static Mutex               s_iconLock;
    static UI::PokeIconCache   s_icons;
    static UI::PokeIconArchive s_iconArchive;
    static UI::PokeIconTable   s_iconTable;
    static Handle              s_romfs = 0;
    static bool                s_iconsOpen = false;
    static bool                s_iconsSettled = true;   // every wanted icon is in (or failed), logged
    static u32                 s_iconsStart = 0;        // frame the current batch started
    static u32                 s_iconsDecoded = 0;
    static u32                 s_iconsShownAt = 0;      // frame of the last redraw for new icons
    static bool                s_iconsPending = false;  // decoded, not drawn yet
    static u64                 s_iconTicks = 0, s_iconTicksMax = 0;  // decode time: total, worst frame
    static volatile u32        s_drawTicksMax = 0;      // OSD: slowest redraw since the last log
    static volatile u32        s_drawTicksLast = 0;     // OSD: the last redraw
    static bool                s_iconsEnabled = true;   // `boxes icons on|off`

    // --- OSD callback ---

    static UI::Layer s_layer, s_badge;
    static u32 s_drawnVersion = ~0u;
    static bool s_badgeDrawn = false;
    static BoxesView s_drawView;

    static bool BoxesGridOnScreen(const Screen &screen);
    // The Marking card goes after the grid so it is presented later: on top.
    static bool BoxesOnScreen(const Screen &screen)
    {
        const bool drew = BoxesGridOnScreen(screen);
        PcMarkingOnScreen(screen);
        return drew;
    }

    static bool BoxesGridOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        // While the host draws, the details page is the HD card (BoxDetails.cpp), which has
        // the buffer and its own Y prompt.
        if (!s_shown || (s_details && UI::Record::HostActive()))
        {
            s_layer.Hide();
            s_badge.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return false;
        }
        bool fresh = false;
        u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
        if (pixels == nullptr)
        {
            s_layer.Hide();
            s_badge.Hide();
            return false;
        }
        UiInitFont();
        const UI::Surface fb = SurfaceFromScreen(screen);
        if (fresh)
        {
            s_badge.Hide();
            s_layer.Hide();
            s_badge = UI::Layer();
            s_layer = UI::Layer();
        }
        // Details draws only the badge; the normal view draws only the menu.
        // Accumulate each present without short-circuiting GPU work.
        bool drew = false;
        if (s_details)
        {
            s_layer.Hide();
            if (!s_badge.Matches(fb))
            {
                if (!s_badge.SetupHiRes(fb, BoxesBadgeArea, 8, UI::BadgeSlot, pixels + PixelBytes, BadgeBytes))
                    return false;
                s_badgeDrawn = false;
            }
            if (!s_badgeDrawn)
            {
                UI::Canvas canvas = s_badge.Begin();
                DrawBoxesBadge(canvas);
                s_badgeDrawn = true;
            }
            drew |= s_badge.Present(fb);
            return drew;
        }

        s_badge.Hide();
        bool redraw = s_sharedVersion != s_drawnVersion;
        if (!s_layer.Matches(fb))
        {
            if (!s_layer.SetupHiRes(fb, BoxesArea, BoxesRadius, UI::MenuSlot, pixels, PixelBytes))
                return false;
            redraw = true;
        }
        if (redraw)
        {
            s_lock.Lock();
            s_drawView = s_shared;
            s_drawnVersion = s_sharedVersion;
            s_lock.Unlock();
            UI::Canvas canvas = s_layer.Begin();
            const u64 start = svcGetSystemTick();
            s_iconLock.Lock();
            DrawBoxes(canvas, s_drawView, &s_icons);
            s_iconLock.Unlock();
            const u32 ticks = (u32)(svcGetSystemTick() - start);
            if (ticks > s_drawTicksMax)
                s_drawTicksMax = ticks;
            s_drawTicksLast = ticks;
        }
        drew |= s_layer.Present(fb);
        return drew;
    }

    void StartBoxes(void)
    {
        OSD::Run(BoxesOnScreen);
    }

    // --- Plugin thread ---

    static void Publish(void)
    {
        if (!s_dirty)
            return;
        s_dirty = false;
        s_lock.Lock();
        s_shared = s_view;
        s_sharedVersion = s_sharedVersion + 1;
        s_lock.Unlock();
    }

    static const std::string &LabelAt(u32 cursor)
    {
        static const std::string none;
        if (cursor < BoxSlots)
            return s_view.slots[cursor];
        if (cursor < BoxSlots + BoxPartySlots)
            return s_view.party[cursor - BoxSlots];
        return none;
    }

    static u16 IconAt(u32 cursor)
    {
        if (cursor < BoxSlots)
            return s_view.slotIcons[cursor];
        if (cursor < BoxSlots + BoxPartySlots)
            return s_view.partyIcons[cursor - BoxSlots];
        return 0;
    }

    static u8 BallAt(u32 cursor)
    {
        if (cursor < BoxSlots)
            return s_view.slotBalls[cursor];
        if (cursor < BoxSlots + BoxPartySlots)
            return s_view.partyBalls[cursor - BoxSlots];
        return 0;
    }

    static bool ReadGame(u32 address, void *dst, u32 size)
    {
        if (size == 0 || !Process::CheckAddress(address, MEMPERM_READ)
            || !Process::CheckAddress(address + size - 1, MEMPERM_READ))
            return false;
        std::memcpy(dst, (const void *)address, size);
        return true;
    }

    static double Ms(u64 ticks)
    {
        return (double)ticks / CPU_TICKS_PER_MSEC;
    }

    // The game's icon table, the RomFS and the icon archive, once per show.
    static void OpenIcons(std::vector<std::string> &log)
    {
        if (!s_iconsEnabled || s_iconsOpen)
            return;
        const u64 start = svcGetSystemTick();
        std::string error;
        if (!UI::FindPokeIconTable(ReadGame, s_iconTable, error))
        {
            log.push_back("boxes: icons not loaded (" + error + "), names only");
            return;
        }
        static const u32 lowPath[3] = { 0, 0, 0 };
        const FS_Path archive = { PATH_EMPTY, 1, "" };
        const FS_Path file = { PATH_BINARY, sizeof(lowPath), lowPath };
        const Result res = FSUSER_OpenFileDirectly(&s_romfs, ARCHIVE_ROMFS, archive, file, FS_OPEN_READ, 0);
        if (R_FAILED(res))
        {
            s_romfs = 0;
            log.push_back(Utils::Format("boxes: icons not loaded (can't open the RomFS, 0x%08lX), names only", (u32)res));
            return;
        }
        const Handle handle = s_romfs;
        const RomfsRead read = [handle](uint64_t offset, void *dst, u32 size) {
            u32 got = 0;
            return R_SUCCEEDED(FSFILE_Read(handle, &got, offset, dst, size)) && got == size;
        };
        if (!s_iconArchive.Open(read, error))
        {
            FSFILE_Close(s_romfs);
            s_romfs = 0;
            log.push_back("boxes: icons not loaded (a/0/6/2: " + error + "), names only");
            return;
        }
        s_iconsOpen = true;
        log.push_back(Utils::Format("boxes: icons: a/0/6/2, %lu entries, table 0x%08lX, egg %lu, opened in %.1f ms (%u KB)",
                                    s_iconArchive.Count(), s_iconTable.table, s_iconTable.egg,
                                    Ms(svcGetSystemTick() - start), (unsigned)(s_iconArchive.Bytes() / 1024)));
    }

    static void CloseIcons(void)
    {
        s_iconLock.Lock();
        s_icons.Clear();
        s_iconLock.Unlock();
        s_iconArchive.Close();
        if (s_romfs != 0)
            FSFILE_Close(s_romfs);
        s_romfs = 0;
        s_iconsOpen = false;
        s_iconsSettled = true;
        s_iconsPending = false;
    }

    static u16 IconFor(const Pk7 &mon)
    {
        if (!s_iconsOpen || mon.form == Pk7Form::Invalid || mon.species == 0)
            return 0;
        const u32 index = UI::PokeIconIndex(ReadGame, s_iconTable, mon.species, mon.altForm, mon.gender, mon.isEgg);
        return index < s_iconArchive.Count() && index <= 0xFFFF ? (u16)index : 0;
    }

    // A few of the icons on screen that aren't decoded yet; a redraw when
    // any came in, log lines once all of them are in.
    static void LoadIcons(std::vector<std::string> &log)
    {
        if (!s_iconsOpen)
            return;
        u32 wanted[WantedIcons];
        for (u32 i = 0; i < BoxSlots; i++)
            wanted[i] = s_view.slotIcons[i] != 0 ? s_view.slotIcons[i] : UI::PokeIconNone;
        for (u32 i = 0; i < BoxPartySlots; i++)
            wanted[BoxSlots + i] = s_view.partyIcons[i] != 0 ? s_view.partyIcons[i] : UI::PokeIconNone;
        wanted[WantedIcons - 1] = s_view.heldIcon != 0 ? s_view.heldIcon : UI::PokeIconNone;

        static UI::PokeIcon scratch;
        const u64 start = svcGetSystemTick();
        u32 done = 0;
        for (; done < IconsPerFrame; done++)
        {
            const u32 index = s_icons.Next(wanted, WantedIcons);
            if (index == UI::PokeIconNone)
                break;
            if (s_iconsSettled)
            {
                s_iconsSettled = false;
                s_iconsStart = s_frames;
                s_iconsDecoded = 0;
                s_iconTicks = s_iconTicksMax = 0;
            }
            std::string error;
            bool ok = s_iconArchive.Load(index, scratch, error);
            if (ok)
            {
                s_iconLock.Lock();
                ok = s_icons.Store(scratch);
                s_iconLock.Unlock();
                if (!ok)
                    error = "no room in the cache";
            }
            if (!ok)
            {
                s_icons.Fail(index);
                log.push_back(Utils::Format("boxes: icon %lu not loaded (%s)", index, error.c_str()));
            }
            else
                s_iconsDecoded++;
        }
        if (done == 0)
        {
            if (s_iconsPending)
            {
                s_iconsPending = false;
                s_iconsShownAt = s_frames;
                s_dirty = true;
            }
            if (!s_iconsSettled)
            {
                s_iconsSettled = true;
                log.push_back(Utils::Format("boxes: icons: %lu decoded over %lu frames, %.1f ms (worst frame %.1f ms), "
                                            "cache %lu (%u KB), slowest redraw %.1f ms",
                                            s_iconsDecoded, s_frames - s_iconsStart, Ms(s_iconTicks),
                                            Ms(s_iconTicksMax), s_icons.Size(), (unsigned)(s_icons.Bytes() / 1024),
                                            Ms(s_drawTicksMax)));
                log.push_back(UI::ScreenBuffer::HeapLog("boxes icons in"));
                s_drawTicksMax = 0;
            }
            return;
        }
        const u64 ticks = svcGetSystemTick() - start;
        s_iconTicks += ticks;
        if (ticks > s_iconTicksMax)
            s_iconTicksMax = ticks;
        s_iconsPending = true;
        if (s_frames - s_iconsShownAt >= IconRedrawFrames)
        {
            s_iconsPending = false;
            s_iconsShownAt = s_frames;
            s_dirty = true;
        }
    }

    // Reads the box on screen and the screen's party.
    static void Refresh(void)
    {
        // Polling the game is cheap compared with a 960x570 redraw/upload.
        // Publish only when a displayed field actually changes.
        const auto update = [](auto &old, const auto &value) {
            if (old != value)
            {
                old = value;
                s_dirty = true;
            }
        };
        const BoxStorage storage = ReadBoxStorage();
        update(s_view.tray, s_game.tray);
        update(s_view.unlocked, storage.valid ? storage.unlocked : 1u);
        update(s_view.boxName, BoxName(storage, s_game.tray));
        for (u32 i = 0; i < BoxSlots; i++)
        {
            const Pk7 mon = ReadBoxMon(storage, s_game.tray, i);
            update(s_view.slots[i], BoxMonLabel(mon));
            update(s_view.slotBalls[i], mon.isEgg ? (u8)0 : mon.ball);   // the game shows no ball for an egg
            update(s_view.slotShiny[i], mon.shiny && !mon.isEgg && mon.form != Pk7Form::Invalid);
            update(s_view.slotIcons[i], IconFor(mon));
        }
        for (u32 i = 0; i < BoxPartySlots; i++)
        {
            const Pk7 mon = s_game.partyValid ? ReadParam(s_game.party[i]) : Pk7();
            update(s_view.party[i], s_game.partyValid ? BoxMonLabel(mon) : "");
            update(s_view.partyBalls[i], mon.isEgg ? (u8)0 : mon.ball);
            update(s_view.partyShiny[i], mon.shiny && !mon.isEgg && mon.form != Pk7Form::Invalid);
            update(s_view.partyIcons[i], s_game.partyValid ? IconFor(mon) : (u16)0);
        }
        s_refreshedAt = s_frames;
    }

    static std::string Where(u32 cursor)
    {
        const std::string &label = LabelAt(cursor);
        switch (BoxCursorKindOf(cursor))
        {
        case BoxCursorKind::Slot:    return Utils::Format("slot %lu (%s)", cursor, label.empty() ? "empty" : label.c_str());
        case BoxCursorKind::Party:   return Utils::Format("party %lu (%s)", cursor - BoxSlots + 1, label.empty() ? "empty" : label.c_str());
        case BoxCursorKind::Name:    return "box name";
        case BoxCursorKind::BoxList: return "box list";
        default:                     return Utils::Format("%lu", cursor);
        }
    }

    static void Run(BoxesCommand command, u32 sceneManager, std::vector<std::string> &log)
    {
        const u32 cursor = s_game.cursor;
        const ActionDef *def = nullptr;
        std::string busy;
        switch (command)
        {
        case BoxesCommand::Details:
            // An empty slot has no details: the game stays on its boxes, and the HD page would
            // have hidden the grid over nothing (a blank screen with no way back).
            if (!s_details && BoxCursorKindOf(cursor) != BoxCursorKind::Party && LabelAt(cursor).empty()
                && BoxCursorKindOf(cursor) == BoxCursorKind::Slot)
            {
                log.push_back("boxes: details refused, empty slot");
                return;
            }
            s_details = !s_details;
            s_detailsAt = s_frames;
            log.push_back(std::string("boxes: details ") + (s_details ? "on" : "off"));
            return;
        case BoxesCommand::Menu:
            def = &BoxesMenuAction(cursor);
            busy = "Options for " + LabelAt(cursor) + "...";
            log.push_back("boxes: menu " + Where(cursor));
            break;
        case BoxesCommand::Pick:
            def = &BoxesPickAction(cursor);
            busy = "Picking up " + LabelAt(cursor) + "...";
            log.push_back("boxes: pick " + Where(cursor));
            break;
        case BoxesCommand::Drop:
            def = &BoxesDropAction(cursor);
            busy = "Putting " + (s_view.held.empty() ? std::string("it") : s_view.held) + " down...";
            log.push_back("boxes: drop at " + Where(cursor));
            break;
        case BoxesCommand::PrevBox:
        case BoxesCommand::NextBox:
            def = &BoxesTurnAction(command == BoxesCommand::NextBox);
            busy = "Turning the box...";
            log.push_back(std::string("boxes: ") + (command == BoxesCommand::NextBox ? "next" : "previous") + " box");
            break;
        default:
            log.push_back("boxes: nothing to do at " + Where(cursor) + " (" + BoxModeName(s_game.mode) + ")");
            return;
        }
        if (!ActionStart(*def, sceneManager, log))
            return;
        if (command == BoxesCommand::Pick)
        {
            s_view.held = LabelAt(cursor);
            s_view.heldBall = BallAt(cursor);
            s_view.heldIcon = IconAt(cursor);
            s_view.heldTray = (int)s_game.tray;
            s_view.heldIndex = (int)cursor;
        }
        s_ourAction = true;
        s_view.busy = busy;
        s_dirty = true;
    }

    static void ClosePicker(std::vector<std::string> &log, const char *why)
    {
        s_view.picker = false;
        s_dirty = true;
        InputCaptureEnd();
        InputCaptureBegin(CaptureKeys, false, false);
        s_navMask = 0;
        log.push_back(std::string("boxes: picker closed (") + why + ")");
    }

    static void OpenPicker(std::vector<std::string> &log)
    {
        const BoxStorage storage = ReadBoxStorage();
        if (!storage.valid)
            return;
        s_view.picker = true;
        s_view.pickCursor = (int)s_game.tray;
        for (u32 t = 0; t < 32; t++)
        {
            s_view.counts[t] = -1;
            s_view.boxNames[t] = t < storage.unlocked ? BoxName(storage, t) : std::string();
        }
        s_countNext = 0;
        s_dirty = true;
        InputCaptureEnd();
        InputCaptureBegin(CaptureKeys | PickKeys, true, false);
        s_navMask = 0;
        s_navTarget = ~0u;
        log.push_back(Utils::Format("boxes: picker open (%lu boxes)", storage.unlocked));
    }

    // While the picker is open: count a couple of boxes per frame (960 decodes in all).
    static void CountBoxes(void)
    {
        if (!s_view.picker || s_countNext >= 32)
            return;
        const BoxStorage storage = ReadBoxStorage();
        for (int k = 0; k < 2 && s_countNext < 32; k++, s_countNext++)
        {
            if ((u32)s_countNext >= storage.unlocked)
                continue;
            int c = 0;
            for (u32 slot = 0; slot < BoxSlots; slot++)
                if (ReadBoxMon(storage, (u32)s_countNext, slot).species != 0)
                    c++;
            s_view.counts[s_countNext] = c;
            s_dirty = true;
        }
    }

    static void PickerInput(u32 held, u32 pressed, std::vector<std::string> &log)
    {
        const int n = (int)std::min<u32>(std::max<u32>(s_view.unlocked, 1), 32);
        static const u32 up = Key::DPadUp | Key::CPadUp, down = Key::DPadDown | Key::CPadDown,
                         left = Key::DPadLeft | Key::CPadLeft, right = Key::DPadRight | Key::CPadRight;
        u32 dir = 0;
        for (u32 d : { up, down, left, right })
            if (pressed & d) dir = d;
        if (dir) { s_pickRepeatKey = dir; s_pickRepeatAt = s_frames + 18; }
        else if (s_pickRepeatKey && (held & s_pickRepeatKey) && s_frames >= s_pickRepeatAt)
        { dir = s_pickRepeatKey; s_pickRepeatAt = s_frames + 5; }
        int c = s_view.pickCursor;
        if (dir == left) c = (c + n - 1) % n;
        else if (dir == right) c = (c + 1) % n;
        else if (dir == up) c = c - 8 >= 0 ? c - 8 : c;
        else if (dir == down) c = c + 8 < n ? c + 8 : c;
        if (c != s_view.pickCursor) { s_view.pickCursor = c; s_dirty = true; }
        if (pressed & Key::A)
        {
            s_view.jumpTo = s_view.pickCursor;
            s_jumpFrom = -1;
            log.push_back(Utils::Format("boxes: go to box %d", s_view.jumpTo + 1));
            ClosePicker(log, "chosen");
        }
        else if (pressed & Key::B)
            ClosePicker(log, "back");
    }

    static u32 NavKeys(u32 dirs)
    {
        u32 keys = 0;
        if (dirs & BoxNavUp)    keys |= Key::DPadUp | Key::CPadUp;
        if (dirs & BoxNavDown)  keys |= Key::DPadDown | Key::CPadDown;
        if (dirs & BoxNavLeft)  keys |= Key::DPadLeft | Key::CPadLeft;
        if (dirs & BoxNavRight) keys |= Key::DPadRight | Key::CPadRight;
        return keys;
    }

    static const char *NavName(u32 dir)
    {
        return dir == BoxNavUp ? "up" : dir == BoxNavDown ? "down" : dir == BoxNavLeft ? "left" : "right";
    }

    // The directions held now, D-pad and circle pad together (the pad as its stronger axis).
    static u32 NavHeldDirs(u32 held)
    {
        s32 x = 0, y = 0;
        CaptureRealStick(x, y);
        u32 dirs = BoxNavStickDir(x, y);
        if (held & Key::DPadUp)    dirs |= BoxNavUp;
        if (held & Key::DPadDown)  dirs |= BoxNavDown;
        if (held & Key::DPadLeft)  dirs |= BoxNavLeft;
        if (held & Key::DPadRight) dirs |= BoxNavRight;
        return dirs;
    }

    // Every direction is ours while the box view waits on the player: the D-pad and the circle
    // pad both. Left to the game, the pad made the game's own moves (Box List up onto slot 29,
    // past the party) and a held key stopped where the HD layout's moves begin or end. Kept
    // while a move is under way so the key isn't handed back mid-move.
    static void NavCapture(void)
    {
        u32 want = 0;
        if (s_navTarget != ~0u)
            want = s_navMask;
        else if (!s_view.picker && s_view.jumpTo < 0 && s_view.busy.empty() && s_game.realCursor != 0)
            want = BoxNavUp | BoxNavDown | BoxNavLeft | BoxNavRight;
        if (want == s_navMask || s_view.picker)
            return;
        s_navMask = want;
        InputCaptureBegin(CaptureKeys | NavKeys(want), want != 0, false);
    }

    // A direction: one D-pad press for the game's cursor. Where the HD layout moves differently
    // (BoxNavFor) the cursor is first put next to the target, so the press steps onto it (the
    // game's own move, sound and all). Held, it repeats (18 frames, then every 6), across the
    // box/party edge too. True while a move is under way (the other keys wait for it).
    static bool NavInput(u32 held, std::vector<std::string> &log)
    {
        const u32 dirs = NavHeldDirs(held);
        const u32 fresh = dirs & ~s_navHeldPrev;
        s_navHeldPrev = dirs;
        if (s_navMask == 0)
            return false;
        if (fresh)
            s_navQueued = BoxNavPick(fresh);
        if (s_navTarget != ~0u || s_navPressFrames > 0)
        {
            const bool arrived = s_navNative ? s_game.cursor != s_navFrom : s_game.cursor == s_navTarget;
            if (s_navPressFrames > 0 || (!arrived && s_frames - s_navAt < 20))
                return true;
            s_navTarget = ~0u;
        }
        u32 dir = 0;
        if (s_navQueued)
        {
            dir = s_navQueued;
            s_navQueued = 0;
            s_navRepeatDir = dir;
            s_navRepeatAt = s_frames + 18;
        }
        else if (s_navRepeatDir & dirs)
        {
            if (s_frames >= s_navRepeatAt)
            {
                dir = s_navRepeatDir;
                s_navRepeatAt = s_frames + 6;
            }
        }
        else if (dirs)
        {
            s_navRepeatDir = BoxNavPick(dirs);  // the key held on after a diagonal's other let go
            s_navRepeatAt = s_frames + 18;
        }
        else
            s_navRepeatDir = 0;
        if (dir == 0)
            return false;
        u32 now = 0;
        if (s_game.realCursor == 0 || !Process::Read32(s_game.realCursor, now))
            return true;
        if (now != s_game.cursor)
        {
            s_navQueued = dir;      // the game's cursor is moving: try again next frame
            return true;
        }
        const BoxNavMove move = BoxNavFor(s_game.cursor, dir);
        static const u32 DPad = Key::DPadUp | Key::DPadDown | Key::DPadLeft | Key::DPadRight;
        if (move.remap)
        {
            if (move.from != now)
                Process::Write32(s_game.realCursor, move.from);
            ButtonsActionSet(NavKeys(move.dir) & DPad);
            s_navTarget = move.target;
            s_navNative = false;
            log.push_back(std::string("boxes: ") + NavName(dir) + " -> " + Where(move.target));
        }
        else
        {
            ButtonsActionSet(NavKeys(dir) & DPad);
            s_navTarget = s_game.cursor;
            s_navFrom = s_game.cursor;
            s_navNative = true;
        }
        s_navPressFrames = 2;
        s_navAt = s_frames;
        return true;
    }

    // Taps on the HD box (phones, Mac; host flag 8): a tap on a slot or party slot walks the
    // game's cursor there, a tap on the cursor's own slot is A; the arrows turn the box, the
    // name and the Box List open the picker, the footer's prompts press their keys. In the
    // picker a tile goes to its box, outside it is Back. Touch is hidden from the game meanwhile
    // (its own screen under ours lines up with nothing).
    static bool s_takesTaps = false;
    bool BoxesTakesTaps(void) { return s_takesTaps; }

    static BoxesHit TappedHit(void)
    {
        static bool s_was = false;
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!began || !s_takesTaps)
            return BoxesHit();
        float fx, fy;
        TouchToLayer(tx, ty, fx, fy);
        return BoxesHitTest(s_view, (int)fx, (int)fy);
    }

    // The keys a tap stands for (A, X, Y); the rest it does itself. True if it did something.
    static bool TapInput(const BoxesHit &hit, u32 &pressed, u32 sceneManager, std::vector<std::string> &log)
    {
        if (hit.kind == BoxesHit::None)
            return false;
        log.push_back(Utils::Format("boxes: tap kind %d index %d", (int)hit.kind, hit.index));
        const bool free = s_view.busy.empty() && s_navTarget == ~0u && s_navPressFrames == 0 && !ActionRunning();
        if (!free)
            return true;
        const u32 cursor = s_game.cursor;
        switch (hit.kind)
        {
        case BoxesHit::Cell:
        {
            const u32 target = (u32)hit.index;
            if (target == cursor)
            {
                pressed |= Key::A;
                return false;
            }
            const BoxNavMove move = BoxNavTo(target);
            u32 now = 0;
            if (s_game.realCursor == 0 || !Process::Read32(s_game.realCursor, now) || now != cursor)
                return true;
            if (move.from != now)
                Process::Write32(s_game.realCursor, move.from);
            ButtonsActionSet(NavKeys(move.dir) & (Key::DPadUp | Key::DPadDown | Key::DPadLeft | Key::DPadRight));
            s_navPressFrames = 2;
            s_navTarget = move.target;
            s_navNative = false;
            s_navAt = s_frames;
            log.push_back("boxes: tap -> " + Where(target));
            return true;
        }
        case BoxesHit::Name:
        case BoxesHit::BoxList:
            OpenPicker(log);
            return true;
        case BoxesHit::PrevBox:
        case BoxesHit::NextBox:
            Run(BoxesCommandFor(hit.kind == BoxesHit::NextBox ? BoxesKeyR : BoxesKeyL, s_game.mode, cursor, false),
                sceneManager, log);
            return true;
        case BoxesHit::Key:
            if (hit.index == (int)BoxesKeyL || hit.index == (int)BoxesKeyR)
            {
                Run(BoxesCommandFor((u32)hit.index, s_game.mode, cursor, false), sceneManager, log);
                return true;
            }
            if (hit.index == (int)BoxesKeyB)
            {
                ButtonsActionSet(Key::B);       // the game's own B: exit, or put the Pokemon back
                s_navPressFrames = 2;
                return true;
            }
            pressed |= (u32)hit.index;
            return false;
        default:
            return false;
        }
    }

    static void HandleInput(u32 sceneManager, std::vector<std::string> &log)
    {
        const u32 held = CaptureRealHeld();
        u32 pressed = CaptureRealPressed();
        const u32 cursor = s_game.cursor;
        const bool occupied = !LabelAt(cursor).empty();
        const BoxesHit hit = TappedHit();
        if (s_view.picker || s_view.jumpTo >= 0 || !s_view.busy.empty())
            s_navHeldPrev = NavHeldDirs(held);  // a key held from here on isn't a new press later
        if (s_view.picker)
        {
            if (hit.kind == BoxesHit::PickTile)
            {
                s_view.pickCursor = hit.index;
                pressed |= Key::A;
            }
            else if (hit.kind == BoxesHit::Key)
                pressed |= (u32)hit.index;
            PickerInput(held, pressed, log);
            return;
        }
        // Turning towards the box chosen in the picker, one box at a time, the short way round.
        if (s_view.jumpTo >= 0)
        {
            const int n = (int)std::max<u32>(s_view.unlocked, 1);
            if ((int)s_game.tray == s_view.jumpTo || s_view.jumpTo >= n)
            {
                s_view.jumpTo = -1;
                s_dirty = true;
            }
            else if (s_view.busy.empty())
            {
                const int fwd = (s_view.jumpTo - (int)s_game.tray + n) % n;
                const bool next = fwd <= n - fwd;
                // Only once the last flip has shown (the tray moved): a tap during the page turn
                // would be lost.
                if (s_jumpFrom != (int)s_game.tray || s_frames - s_jumpAt > 60)
                {
                    s_jumpFrom = (int)s_game.tray;
                    s_jumpAt = s_frames;
                    ActionStart(BoxesJumpAction(next), sceneManager, log);
                }
            }
            if ((pressed & Key::B) && s_view.jumpTo >= 0) { s_view.jumpTo = -1; s_dirty = true; }
            return;
        }
        if (TapInput(hit, pressed, sceneManager, log))
            return;
        if (s_view.busy.empty() && NavInput(held, log))
            return;
        // A on the box name: the game's own box menu (jump, wallpaper, name). A is ours here, so
        // it is handed to the game as one press.
        if ((pressed & Key::A) && cursor == BoxCursorName && s_game.mode == BoxMode::Idle && s_view.busy.empty()
            && s_navPressFrames == 0)
        {
            ButtonsActionSet(Key::A);
            s_navPressFrames = 2;
            log.push_back("boxes: box name -> the game's box menu");
            return;
        }
        if ((pressed & Key::A) && cursor == BoxCursorBoxList
            && (s_game.mode == BoxMode::Idle || s_game.mode == BoxMode::Carrying))
        {
            OpenPicker(log);
            return;
        }

        // L / R act when released, so L+R (the panel key) doesn't turn the box. Held alone,
        // they keep turning boxes (after ~0.4 s, each turn once the last one is done), so a box
        // far away is a short hold instead of a press per box (32 boxes).
        const u32 lr = Key::L | Key::R;
        static u32 s_lrFrames = 0;
        static bool s_lrRepeated = false;
        if (s_lrKey == 0 && (pressed & lr) != 0)
        {
            s_lrKey = (pressed & Key::L) ? (u32)Key::L : (u32)Key::R;
            s_lrSpoiled = (held & lr) == lr;
            s_lrFrames = 0;
            s_lrRepeated = false;
        }
        else if (s_lrKey != 0)
        {
            if ((held & lr) == lr)
                s_lrSpoiled = true;
            if (!(held & s_lrKey))
            {
                if (!s_lrSpoiled && !s_lrRepeated)
                    Run(BoxesCommandFor(s_lrKey, s_game.mode, cursor, occupied), sceneManager, log);
                s_lrKey = 0;
                return;
            }
            if (!s_lrSpoiled && ++s_lrFrames >= 12 && !ActionRunning() && s_view.busy.empty())
            {
                Run(BoxesCommandFor(s_lrKey, s_game.mode, cursor, occupied), sceneManager, log);
                s_lrRepeated = true;
            }
            return;
        }

        if (pressed & Key::Y)
            Run(BoxesCommand::Details, sceneManager, log);
        else if (pressed & Key::X)
            Run(BoxesCommandFor(BoxesKeyX, s_game.mode, cursor, occupied), sceneManager, log);
        else if (pressed & Key::A)
            Run(BoxesCommandFor(BoxesKeyA, s_game.mode, cursor, occupied), sceneManager, log);
    }

    void BoxesUpdate(u32 sceneManager, const std::string &scene, std::vector<std::string> &log)
    {
        s_frames++;
        // A nav move's key: held two frames, then let go (only ours: no action runs meanwhile).
        if (s_navPressFrames > 0 && --s_navPressFrames == 0 && !ActionRunning())
            ButtonsActionSet(0);
        const bool inBox = scene == SceneBox;
        if (inBox && s_prevScene != SceneBox)
            s_enteredAt = s_frames;
        s_prevScene = scene;
        if (!inBox)
        {
            s_yield = false;
            s_details = false;
        }

        // The details page is the game's: if it never shows (or has closed), drop the HD flag
        // rather than keep the grid hidden over nothing.
        if (s_details && s_frames - s_detailsAt > 90)
        {
            BoxDetails probe;
            if (!BoxDetailsText(probe))
            {
                s_details = false;
                log.push_back("boxes: details page not up, back to the boxes");
            }
        }

        const BoxView before = s_game;
        s_game = inBox ? ReadBoxView(sceneManager) : BoxView();
        s_unknown = s_game.valid && s_game.mode == BoxMode::Unknown ? s_unknown + 1 : 0;
        // Stars Deluxe: the Marking window (slot menu > Marking) is drawn as an HD card over the
        // boxes (PcMarking.cpp): the boxes stay, as for the game's other questions.
        u8 marks[6];
        int markCursor = -1;
        if (inBox && UI::Record::HostActive() && s_game.valid && BoxMarking(marks, markCursor))
        {
            s_game.mode = BoxMode::Modal;
            s_unknown = 0;
        }
        // The box menu (A on the box name: Switch Box / Wallpaper / Name) and its theme list run
        // with no listener; while the game's list is up they are drawn in HD over the boxes like
        // the slot menu. The wallpaper picker itself (no list) stays the game's, in the window.
        std::vector<std::string> boxMenu;
        int boxMenuCursor = -1;
        if (inBox && UI::Record::HostActive() && s_game.valid && s_game.mode == BoxMode::Unknown
            && s_game.cursor == BoxCursorName && FieldChoices(boxMenu, boxMenuCursor) && !boxMenu.empty())
        {
            s_game.mode = BoxMode::Modal;
            s_unknown = 0;
        }
        const bool known = s_game.valid && (s_game.mode != BoxMode::Unknown || (s_shown && s_unknown < UnknownFrames));

        // The panel: off while the native screen is (about to be) up. A panel
        // turned on while we hold it off is the player's doing: step aside.
        bool holdOff = s_enabled && !s_yield && inBox && (known || s_frames - s_enteredAt < EnterFrames);
        if (holdOff && s_forcedOff && GetPanelMode() != PanelMode::Off)
        {
            s_yield = true;
            holdOff = false;
            log.push_back("boxes: panel turned on by hand, native boxes hidden until the PC closes");
        }
        if (holdOff)
        {
            if (GetPanelMode() != PanelMode::Off)
            {
                SetPanelMode(PanelMode::Off);
                log.push_back("boxes: native boxes up -> " + PanelStatus());
            }
            AutoPanelManualOverride();
            s_forcedOff = true;
        }
        else if (s_forcedOff)
        {
            s_forcedOff = false;
            if (inBox && !s_game.valid)
                AutoPanelScreenClosed();
            else
                AutoPanelSetEnabled(AutoPanelEnabled());
        }

        if (s_ourAction && !ActionRunning())
        {
            s_ourAction = false;
            s_view.busy.clear();
            s_dirty = true;
        }

        const bool shown = s_enabled && !s_yield && known;
        if (shown && !s_shown)
        {
            s_lrKey = 0;
            s_haveView = false;
            // The game's font and icons (normally loaded at the first field
            // already); the screen redraws with them once they are in.
            UI::RequestAssets();
            OpenIcons(log);
        }
        if (shown)
        {
            if (!s_haveView || s_game.tray != s_view.tray || s_game.mode != before.mode
                || s_frames - s_refreshedAt >= RefreshFrames)
            {
                if (s_haveView && s_game.tray != s_view.tray)
                    log.push_back(Utils::Format("boxes: box %lu", s_game.tray + 1));
                Refresh();
            }
            if (!s_shown)
            {
                log.push_back(Utils::Format("boxes: shown (box %lu \"%s\", %s, cursor %s)", s_game.tray + 1,
                                            s_view.boxName.c_str(), BoxModeName(s_game.mode),
                                            Where(s_game.cursor).c_str()));
                log.push_back(UI::ScreenBuffer::HeapLog("boxes shown"));
            }
            else
            {
                if (s_game.mode != before.mode)
                    log.push_back(std::string("boxes: mode ") + BoxModeName(s_game.mode));
                if (s_game.cursor != before.cursor)
                    log.push_back("boxes: cursor " + Where(s_game.cursor));
            }
            s_haveView = true;
            LoadIcons(log);
        }
        else if (s_shown)
        {
            CloseIcons();
            log.push_back(std::string("boxes: hidden") + (s_yield ? " (panel on by hand)" : ""));
            log.push_back(UI::ScreenBuffer::HeapLog("boxes hidden"));
        }

        s_shown = shown;

        // Held: set when our pick starts; gone once nothing is held (dropped,
        // put back with B, or the pick didn't take).
        if (s_game.mode != BoxMode::Carrying && !s_ourAction && s_view.heldIndex >= 0)
        {
            s_view.held.clear();
            s_view.heldBall = 0;
            s_view.heldIcon = 0;
            s_view.heldTray = s_view.heldIndex = -1;
        }
        if (s_view.cursor != s_game.cursor || s_view.mode != s_game.mode)
        {
            // For the box tests (boxes trace): each move with its frame and the game's mode.
            if (s_traceCount < TraceSize)
                s_trace[s_traceCount++] = Utils::Format("%lu:%lu%c", s_frames, s_game.cursor,
                    s_game.mode == BoxMode::Carrying ? 'c' : s_game.mode == BoxMode::Idle ? 'i' : 'm');
            s_view.cursor = s_game.cursor;
            s_view.mode = s_game.mode;
            s_dirty = true;
        }

        // Input: ours while the game waits on its box view (not while its
        // slot menu or a message is up: those take A and B). The action
        // layer captures everything while it runs and gives our capture back
        // afterwards, so ours only ends once it is done.
        const bool owning = shown && (s_game.mode == BoxMode::Idle || s_game.mode == BoxMode::Carrying);
        s_takesTaps = owning && UI::Record::HostTapsOnPicture() && GetPanelMode() == PanelMode::Off;
        CursorHideTouch(1024, s_takesTaps);
        if (owning && !ActionRunning())
        {
            if (!s_capturing)
            {
                InputCaptureBegin(CaptureKeys, false, false);
                s_capturing = true;
                s_navMask = 0;
                s_navTarget = ~0u;
                s_navQueued = 0;
                s_navHeldPrev = NavHeldDirs(CaptureRealHeld());
            }
            HandleInput(sceneManager, log);
            NavCapture();
        }
        else if (s_capturing && !owning && !ActionRunning())
        {
            InputCaptureEnd();
            s_capturing = false;
            s_lrKey = 0;
            s_navMask = 0;
            s_navTarget = ~0u;
        }

        CountBoxes();
        if (s_view.picker && (!owning || !inBox))
        {
            s_view.picker = false;
            s_dirty = true;
        }

        // Redraw once the game's font and icons have loaded (UI::Theme draws
        // with them from then on).
        if (UI::Theme::UsingGameFont() != s_gameFont)
        {
            s_gameFont = !s_gameFont;
            s_dirty = true;
        }
        Publish();
        void BoxesDebugTick(void);
        BoxesDebugTick();
    }

    bool BoxesDetailsShown(void) { return s_details; }
    bool BoxesMenuUp(void) { return s_shown && s_game.valid && s_game.mode == BoxMode::Modal && !ActionRunning(); }

    bool BoxesRunCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log)
    {
        BoxesCommand command = BoxesCommand::None;
        if (args == "on" || args == "off")
        {
            s_enabled = args == "on";
            log.push_back(BoxesStatus());
            return true;
        }
        if (args == "icons on" || args == "icons off")
        {
            s_iconsEnabled = args == "icons on";
            if (!s_iconsEnabled)
                CloseIcons();
            else if (s_shown)
                OpenIcons(log);
            if (s_shown)
                Refresh();
            Publish();
            log.push_back(BoxesStatus());
            return true;
        }
        if (args == "status")
        {
            log.push_back(BoxesStatus());
            return true;
        }
        if (args == "trace")
        {
            std::string out = Utils::Format("boxes trace (frame %lu):", s_frames);
            for (u32 i = 0; i < s_traceCount; i++)
                out += " " + s_trace[i];
            s_traceCount = 0;
            log.push_back(out);
            return true;
        }
        if (args == "details")
            command = BoxesCommand::Details;
        else if (args == "pick" || args == "drop")
        {
            const u32 cursor = s_game.cursor;
            command = BoxesCommandFor(BoxesKeyA, s_game.mode, cursor, !LabelAt(cursor).empty());
            if (command != (args == "pick" ? BoxesCommand::Pick : BoxesCommand::Drop))
                command = BoxesCommand::None;
        }
        else if (args == "prev")
            command = BoxesCommandFor(BoxesKeyL, s_game.mode, s_game.cursor, false);
        else if (args == "next")
            command = BoxesCommandFor(BoxesKeyR, s_game.mode, s_game.cursor, false);
        else
            return false;

        if (!s_shown || ActionRunning())
            log.push_back("boxes: " + args + " refused: the native boxes aren't waiting for input");
        else
        {
            Run(command, sceneManager, log);
            Publish();
        }
        return true;
    }

    bool BoxesMenuUp(void);
    static u32 s_menuFlips = 0, s_menuDownFrames = 0, s_modeFlips = 0;
    static bool s_menuWas = false;
    static BoxMode s_modeWas = BoxMode::Unknown;
    void BoxesDebugTick(void)
    {
        const bool up = BoxesMenuUp();
        if (up != s_menuWas) { s_menuFlips++; s_menuWas = up; }
        if (!up) s_menuDownFrames++;
        if (s_game.mode != s_modeWas) { s_modeFlips++; s_modeWas = s_game.mode; }
    }

    // The game's own cursor (the frame's) beside the draw side's copy, for the box tests.
    static std::string RealCursorText(void)
    {
        u32 real = 0;
        if (s_game.realCursor == 0 || !Process::Read32(s_game.realCursor, real))
            return ", real cursor unknown";
        return Utils::Format(", real cursor %lu at %08lX, nav %s, listener %lX", real, s_game.realCursor,
                             s_navTarget != ~0u ? Where(s_navTarget).c_str() : "-", s_game.listenerVt);
    }

    std::string BoxesStatus(void)
    {
        std::string FieldChoiceDebug(void);
        return Utils::Format("boxes: menu flips %lu, down frames %lu, mode flips %lu, shown %d valid %d running %d | ",
                             s_menuFlips, s_menuDownFrames, s_modeFlips, (int)s_shown, (int)s_game.valid, (int)ActionRunning())
            + FieldChoiceDebug() + " | "
            + Utils::Format("%s, %s%s, box %lu, mode %s, cursor %s%s%s%s%s, icons %s (%lu cached, %u KB), "
                             "last redraw %.1f ms", s_enabled ? "on" : "off",
                             s_shown ? "shown" : "hidden", s_details ? " (details)" : "", s_game.tray + 1,
                             BoxModeName(s_game.mode), Where(s_game.cursor).c_str(),
                             s_view.held.empty() ? "" : (", holding " + s_view.held).c_str(),
                             s_yield ? ", panel on by hand" : "", s_forcedOff ? ", holding panel off" : "",
                             s_capturing ? ", input captured" : "", !s_iconsEnabled ? "off" : s_iconsOpen ? "on" : "not loaded",
                             s_icons.Size(), (unsigned)(s_icons.Bytes() / 1024), Ms(s_drawTicksLast))
            + RealCursorText() + (s_view.picker ? Utils::Format(", picker on box %d", s_view.pickCursor + 1) : "");
    }
}
