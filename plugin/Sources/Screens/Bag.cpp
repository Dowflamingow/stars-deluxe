#include "Screens/Bag.hpp"
#include "Screens/PartyMenu.hpp"
#include "Cursor.hpp"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>

#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <set>

#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Buttons.hpp"
#include "Framebuffer.hpp"
#include "Panel.hpp"
#include "UI/IconService.hpp"
#include "Widescreen.hpp"
#include "UI/Record.hpp"
#include "Party.hpp"
#include "Scene.hpp"
#include "Screens/PartyScreen.hpp"
#include "UI/Assets.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/ScreenBuffer.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // --- The game's field Bag (USUM v1.2; found and checked as described in
    // docs/BAG.md) ---

    // Scene object (main image), top of the scene manager's stack.
    static const u32 VtBagScene = 0x6488C8;
    static const u32 SceneList = 0x88, SceneFrame = 0x90;
    // Item list window: rows shown, cursor row, first row (float, animates).
    static const u32 ListVisible = 0x14, ListCursor = 0x18, ListScroll = 0x1C;
    // Bag frame (Bag CRO): the open pocket as pointers to MyItem slots, mode bytes, param.
    static const u32 VtBagFrame = 0x16F9C;
    static const u32 FrameItems = 0x24, FrameItemCount = 0x28, FrameParam = 0x2C, FrameFlags = 0x4C, FrameMode = 0x54;
    // Bag param: MyItem, the item the menu is about, tab, party column, menu.
    static const u32 ParamMyItem = 0x24, ParamItem = 0x4C, ParamTab = 0x54, ParamPartyList = 0x64;
    static const u32 ParamMenu = 0x80, ParamCommands = 0x84, ParamState = 0xEC;
    static const u32 VtMyItem = 0x64F3C4, MyItemEnd = 0xE2C;
    // Party column (Bag CRO): cursor; menu (main image): entry count.
    static const u32 VtPartyList = 0x16D98, PartyListCursor = 0x1C6;
    static const u32 VtMenu = 0x6487C0, MenuCount = 0x158;
    static const u32 MaxItems = 430, MaxCommands = 8;
    // MyItem's Z-Crystals pocket (35 slots after the header): the game adds its tab only when it
    // holds something.
    static const u32 MyItemZPocket = 4 + 0xD68, ZPocketSlots = 35;

    static u32 Read32(u32 address)
    {
        u32 v = 0;
        Process::Read32(address, v);
        return v;
    }

    static u8 Read8(u32 address)
    {
        u8 v = 0;
        Process::Read8(address, v);
        return v;
    }

    // The Bag CRO's load address, for the module-relative vtables.
    static u32 BagModule(u32 vtable)
    {
        static u32 s_vtable = 0, s_module = 0;
        if (vtable != s_vtable)
        {
            s_vtable = vtable;
            const u32 module = CroModuleOf(vtable);
            s_module = CroModuleName(module) == "Bag" ? module : 0;
        }
        return s_module;
    }

    BagGame ReadBagGame(u32 sceneManager)
    {
        BagGame g;
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (scene == 0 || Read32(scene) != VtBagScene)
            return g;
        const u32 frame = Read32(scene + SceneFrame);
        const u32 frameVt = frame ? Read32(frame) : 0;
        const u32 module = frameVt ? BagModule(frameVt) : 0;
        if (module == 0 || frameVt != module + VtBagFrame)
            return g;
        const u32 param = Read32(frame + FrameParam);
        const u32 myItem = param ? Read32(param + ParamMyItem) : 0;
        if (myItem == 0 || Read32(myItem) != VtMyItem)
            return g;

        // Mode: frame +0x54 byte 0 = a menu or message is up, byte 1 = the
        // party pick; frame +0x4C byte 3 is 0 while a message waits. The
        // param's state byte is 0 only in the list (2 / 3 while a Use / Give
        // runs, also during the HP bar animation, when +0x54 is all 0).
        const u32 flags = Read32(frame + FrameFlags), mode = Read32(frame + FrameMode);
        const bool up = (mode & 0xFF) != 0, pick = ((mode >> 8) & 0xFF) != 0, input = (flags >> 24) != 0;
        if (pick)
            g.mode = BagMode::Pick;
        else if (up)
            g.mode = input ? BagMode::Menu : BagMode::Message;
        else if ((mode & 0xFFFF) == 0 && Read8(param + ParamState) == 0)
            g.mode = BagMode::List;
        else
            g.mode = BagMode::Busy;

        g.tab = Read8(param + ParamTab);
        if (g.tab >= BagTabCount)
            g.tab = -1;
        g.tabs = BagTabCount - 1;
        if (g.tab == BagTabZCrystals)
            g.tabs = BagTabCount;
        else
            for (u32 i = 0; i < ZPocketSlots; i++)
                if (DecodeBagSlot(Read32(myItem + MyItemZPocket + i * 4)).item != 0)
                {
                    g.tabs = BagTabCount;
                    break;
                }
        g.item = (u16)Read32(param + ParamItem);

        const u32 items = Read32(frame + FrameItems);
        u32 count = Read32(frame + FrameItemCount);
        if (count > MaxItems)
            count = 0;
        g.items.reserve(count);
        for (u32 i = 0; i < count && items != 0; i++)
        {
            const u32 slot = Read32(items + i * 4);
            if (slot < myItem + 4 || slot >= myItem + MyItemEnd)
                break;
            const BagSlot s = DecodeBagSlot(Read32(slot));
            BagItem item;
            item.id = s.item;
            item.count = s.count;
            item.isNew = s.isNew;
            g.items.push_back(item);
        }

        const u32 list = Read32(scene + SceneList);
        if (list != 0)
        {
            g.visible = (int)Read32(list + ListVisible);
            g.cursorRow = (int)Read32(list + ListCursor);
            float scroll = 0;
            const u32 bits = Read32(list + ListScroll);
            std::memcpy(&scroll, &bits, sizeof(scroll));
            const int whole = (int)(scroll + 0.5f);
            const float off = scroll - (float)whole;
            g.scroll = off > -0.001f && off < 0.001f && whole >= 0 ? whole : -1;
            if (g.visible < 0 || g.visible > 7 || g.cursorRow < 0 || g.cursorRow > 7)
                g.scroll = -1;
        }

        const u32 partyList = Read32(param + ParamPartyList);
        if (partyList != 0 && Read32(partyList) == module + VtPartyList)
        {
            const int c = Read8(partyList + PartyListCursor);
            g.partyCursor = c < 6 ? c : -1;
        }

        const u32 menu = Read32(param + ParamMenu);
        if (g.mode == BagMode::Menu && menu != 0 && Read32(menu) == VtMenu)
        {
            u16 n = 0;
            Process::Read16(menu + MenuCount, n);
            for (u32 i = 0; i < n && i < MaxCommands; i++)
                g.commands.push_back(Read8(param + ParamCommands + i));
        }
        return g;
    }

    // --- Shared with the OSD callback (game thread) ---
    // Handover without a lock: the plugin thread writes s_view only while
    // the callback has drawn the latest version, then bumps s_viewVersion;
    // the callback reads s_view only while the versions differ.
    static BagView       s_view;
    static volatile u32  s_viewVersion = 0; // bumped whenever s_view changes
    static volatile u32  s_drawnVersion = 0;
    static volatile bool s_shown = false;

    // --- Plugin thread ---
    static const u32 MoveUp    = Key::DPadUp | Key::CPadUp;
    static const u32 MoveDown  = Key::DPadDown | Key::CPadDown;
    static const u32 MoveLeft  = Key::DPadLeft | Key::CPadLeft;
    static const u32 MoveRight = Key::DPadRight | Key::CPadRight;
    // Everything the game's Bag reacts to except Select (the plugin menu):
    // its X (sort) and Y (move) would open screens the native Bag doesn't know.
    static const u32 CaptureKeys = Key::A | Key::B | Key::X | Key::Y | Key::L | Key::R | Key::Start
                                 | Key::DPadUp | Key::DPadDown | Key::DPadLeft | Key::DPadRight;
    static const u32 RepeatDelay = 15, RepeatEvery = 4;
    // After the X menu taps Bag, hold the panel off this long for the Bag to show.
    static const u32 ExpectFrames = 240;
    static const u32 PartyEvery = 30;
    static const u32 StatusFrames = 300;

    static bool s_enabled = true;
    static bool s_forcedOff = false;
    static bool s_yield = false;
    static u32  s_yieldCycles = 0;          // PanelCycles() when the player turned the panel on (L+R)
    static bool s_capturing = false;
    static u32  s_frames = 0;
    static u32  s_expectUntil = 0;
    static u32  s_coverUntil = 0;           // back from a handed-over screen: cover until then
    static bool s_covered = false;          // the HD Bag is up as a cover, not yet entered
    static const u32 CoverFrames = 45;
    static std::string s_prevScene;
    static u32  s_repeatKey = 0, s_repeatAt = 0;
    static BagDriver s_driver;
    static BagGame   s_game;
    static BagMode   s_prevMode = BagMode::None;
    static int  s_prevTab = -1;
    static int  s_cursor = 0, s_top = 0;
    static int  s_wantTab = -1;
    static int  s_menuCursor = 0;
    static u32  s_menuSignature = 0;
    static int  s_pickCursor = 0;
    static u32  s_partyAt = 0;
    static std::vector<BagMon> s_party;
    static PartyState s_partyState;
    static std::string s_status;
    static u32  s_statusUntil = 0;
    static std::map<u16, std::string> s_names;

    // A choice from the item menu in progress (Use, Give, Free Space,
    // On / Off), for the result line.
    struct Flow
    {
        bool active = false;
        u8 command = 0;
        u16 item = 0;
        int countBefore = 0;
        int slot = -1;
        PartyState before;
    };
    static Flow s_flow;
    // The game left the Bag screen during a flow (a TM's move-forget screen,
    // an evolution): that scene, until the Bag is back.
    static std::string s_handedTo;
    // Stepped aside during a flow (a screen the plugin doesn't read): the
    // panel shows until the game is back in its list.
    static bool s_aside = false;
    // A Rare Candy's level-up shown as an HD card (see BagLevelCard): from the moment the
    // Pokémon's level goes up until the game is back in its list (or leaves the Bag).
    static bool s_levelCard = false;
    static BagLevelCard s_card;
    // The party as it was when the Pokémon was picked (read fresh at the A press: the
    // periodic read can already hold the new level), what each level-up card counts from.
    // Several candies in a row each count from their own pick.
    static PartyState s_pickBefore;
    static bool s_sellCounter = false;   // aside for the sell counter, drawn in HD
    static u32  s_busyFrames = 0;

    // --- Pocket icons and descriptions (loaded once, in a Task) ---

    // Current text language (0-9, 2 = English), as in Screens/Map.cpp.
    static const u32 LanguageByte = 0x671A10;
    static BagAssets *s_assets = nullptr;       // set once loaded, never freed or changed
    static std::atomic<int> s_assetsState(0);   // 0 not started, 1 loading, 2 done, 3 logged
    static std::vector<std::string> s_assetsLog;
    static Task *s_assetsTask = nullptr;
    static u32 s_assetsMs = 0;
    static Handle s_romfs = 0;                  // the RomFS, open for descriptions
    static std::map<u16, std::string> s_descriptions;

    static s32 LoadAssetsTask(void *)
    {
        const u64 start = svcGetSystemTick();
        u8 lang = 0xFF;
        Process::Read8(LanguageByte, lang);
        static const u32 lowPath[3] = { 0, 0, 0 };
        const FS_Path archive = { PATH_EMPTY, 1, "" };
        const FS_Path file = { PATH_BINARY, sizeof(lowPath), lowPath };
        Handle handle = 0;
        const Result res = FSUSER_OpenFileDirectly(&handle, ARCHIVE_ROMFS, archive, file, FS_OPEN_READ, 0);
        BagAssets *assets = R_SUCCEEDED(res) ? new (std::nothrow) BagAssets() : nullptr;
        if (R_FAILED(res))
            s_assetsLog.push_back(Utils::Format("bag assets: can't open the RomFS (0x%08lX), drawn icons", (u32)res));
        else if (assets == nullptr)
            s_assetsLog.push_back("bag assets: no memory, drawn icons");
        else
        {
            const RomfsRead read = [handle](uint64_t offset, void *dst, u32 size) {
                u32 got = 0;
                return R_SUCCEEDED(FSFILE_Read(handle, &got, offset, dst, size)) && got == size;
            };
            LoadBagAssets(read, lang, *assets, s_assetsLog);
        }
        // Kept open for the descriptions, read one at a time when shown.
        if (assets != nullptr && assets->descriptionsSize != 0)
            s_romfs = handle;
        else if (R_SUCCEEDED(res))
            FSFILE_Close(handle);
        s_assetsMs = (u32)((svcGetSystemTick() - start) / CPU_TICKS_PER_MSEC);
        s_assets = assets;
        __sync_synchronize();   // complete before the plugin thread sees it
        s_assetsState.store(2, std::memory_order_release);
        return 0;
    }

    // The load needs about 120 KB while it runs (the RomFS tables, the
    // archive's header, the icons). The plugin is built without exceptions,
    // so running out of heap in it would abort the plugin: it only starts
    // with this much free (probed, then given back).
    static const size_t AssetsHeadroom = 192 * 1024;

    // Starts the load the first time the Bag shows, if there is room
    // and room to spare; writes its log once done.
    static void AssetsUpdate(bool shown, std::vector<std::string> &log)
    {
        const int state = s_assetsState.load(std::memory_order_acquire);
        if (state == 0 && shown)
        {
            u8 *probe = new (std::nothrow) u8[AssetsHeadroom];
            if (probe == nullptr)
            {
                log.push_back("bag assets: not loaded, less than 192 KB of heap free; drawn icons, no descriptions");
                s_assetsState.store(3);
                return;
            }
            delete[] probe;
            s_assetsTask = new (std::nothrow) Task(LoadAssetsTask, nullptr, -1);
            if (s_assetsTask == nullptr)
            {
                log.push_back("bag assets: no memory for the load task, drawn icons");
                s_assetsState.store(3);
                return;
            }
            s_assetsState.store(1);
            s_assetsTask->Start();
        }
        else if (state == 2)
        {
            for (const std::string &line : s_assetsLog)
                log.push_back(line);
            s_assetsLog = std::vector<std::string>();
            log.push_back(Utils::Format("bag assets: loaded in %lu ms", s_assetsMs));
            s_assetsState.store(3);
        }
    }

    static const BagAssets *Assets(void)
    {
        return s_assetsState.load(std::memory_order_acquire) >= 2 ? s_assets : nullptr;
    }

    // An item's description, read from the RomFS the first time (a few
    // hundred bytes) and kept.
    static const std::string &Description(u16 item)
    {
        auto it = s_descriptions.find(item);
        if (it != s_descriptions.end())
            return it->second;
        const BagAssets *assets = Assets();
        std::string text;
        if (assets != nullptr && s_romfs != 0)
        {
            const Handle handle = s_romfs;
            const RomfsRead read = [handle](uint64_t offset, void *dst, u32 size) {
                u32 got = 0;
                return R_SUCCEEDED(FSFILE_Read(handle, &got, offset, dst, size)) && got == size;
            };
            text = BagReadDescription(read, *assets, item);
        }
        return s_descriptions.emplace(item, text).first->second;
    }

    // Item icons, decoded one per frame as rows come into view and kept (up to IconKeep;
    // an icon in the shown list is never dropped). Read from the RomFS: one read per icon.
    static std::map<u16, UI::Image> s_icons;     // by icon index
    static std::vector<u16> s_iconOrder;         // oldest first
    static std::set<u16> s_iconFailed;
    static const size_t IconKeep = 32;

    static u16 IconIndex(u16 item)
    {
        u32 entry = 0;
        if (item == 0 || item > 959 || !Process::Read32(ItemIconTable + (item - 1) * 4, entry))
            return 0xFFFF;
        const u16 icon = (u16)(entry & 0xFFFF);
        return icon < ItemIconCount ? icon : (u16)0xFFFF;
    }

    static const UI::Image *IconFor(u16 item)
    {
        const u16 icon = IconIndex(item);
        auto it = s_icons.find(icon);
        return it != s_icons.end() ? &it->second : nullptr;
    }

    // Loads the first icon the visible rows (`ids`) lack; true if one came in.
    static bool LoadOneIconIds(const u16 *ids, int count)
    {
        const BagAssets *assets = Assets();
        if (assets == nullptr || s_romfs == 0 || assets->iconAt.empty())
            return false;
        std::set<u16> shown;
        u16 want = 0xFFFF;
        for (int i = 0; i < count; i++)
        {
            const u16 icon = IconIndex(ids[i]);
            if (icon == 0xFFFF) continue;
            shown.insert(icon);
            if (want == 0xFFFF && !s_icons.count(icon) && !s_iconFailed.count(icon))
                want = icon;
        }
        if (want == 0xFFFF || want >= assets->iconAt.size())
            return false;
        std::vector<u8> raw(assets->iconSize[want]), data;
        u32 got = 0;
        UI::Image image;
        std::string error;
        const bool ok = !raw.empty() && raw.size() < 64 * 1024
                        && R_SUCCEEDED(FSFILE_Read(s_romfs, &got, assets->iconAt[want], raw.data(), (u32)raw.size()))
                        && got == raw.size()
                        && (raw[0] == 0x11 ? UI::Lz11Decompress(raw.data(), raw.size(), data) : (data = raw, true))
                        && UI::DecodeFlim(data.data(), data.size(), image, error);
        if (!ok)
        {
            s_iconFailed.insert(want);
            return false;
        }
        // Make room: drop the oldest icon that is not on screen.
        while (s_iconOrder.size() >= IconKeep)
        {
            auto old = std::find_if(s_iconOrder.begin(), s_iconOrder.end(), [&](u16 i) { return !shown.count(i); });
            if (old == s_iconOrder.end()) break;
            s_icons.erase(*old);
            s_iconOrder.erase(old);
        }
        s_icons[want] = std::move(image);
        s_iconOrder.push_back(want);
        return true;
    }

    static bool LoadOneIcon(const std::vector<BagItem> &items, int top, int rows)
    {
        u16 ids[16];
        int n = 0;
        for (int i = top; i < top + rows && i < (int)items.size() && n < 16; i++)
            ids[n++] = items[i].id;
        return LoadOneIconIds(ids, n);
    }

    static const std::string &Name(u16 item)
    {
        auto it = s_names.find(item);
        if (it == s_names.end())
            it = s_names.emplace(item, ItemName(item)).first;
        return it->second;
    }

    static std::string NameOr(u16 item)
    {
        const std::string &name = Name(item);
        return name.empty() ? Utils::Format("#%u", item) : name;
    }

    static std::string MonName(const Pk7 &mon)
    {
        char buf[64];
        Utf16ToUtf8(mon.nickname, 13, buf, sizeof(buf));
        return buf;
    }

    static void ReadPartyNow(u32 sceneManager)
    {
        s_partyState = ReadParty(sceneManager);
        s_partyAt = s_frames;
        s_party.clear();
        if (!s_partyState.valid)
            return;
        for (u32 i = 0; i < s_partyState.count && i < 6; i++)
        {
            const Pk7 &mon = s_partyState.slots[i].mon;
            BagMon m;
            if (mon.form != Pk7Form::Invalid)
            {
                m.name = MonName(mon);
                m.level = mon.level;
                m.hp = mon.hp;
                m.maxHp = mon.maxHp;
                m.status = mon.status;
                m.pokerus = mon.pokerus;
                ApplyMarksTest(m.status, m.pokerus);
                m.egg = mon.isEgg;
                m.icon = UI::Icons::Index(mon.species, mon.altForm, mon.gender < 2 ? mon.gender : 0, mon.isEgg);
                if (mon.heldItem != 0)
                    m.held = NameOr(mon.heldItem);
            }
            else
                m.name = "?";
            s_party.push_back(m);
        }
    }

    static int CountOf(const BagGame &g, u16 item)
    {
        for (const BagItem &i : g.items)
            if (i.id == item)
                return i.count;
        return 0;
    }

    static void SetStatus(const std::string &text, u32 frames = StatusFrames)
    {
        s_status = text;
        s_statusUntil = s_frames + frames;
    }

    static const char *FlowName(u8 command)
    {
        switch (command)
        {
        case BagCommand::Use:            return "use";
        case BagCommand::Give:           return "give";
        case BagCommand::FreeSpace:      return "free-space";
        case BagCommand::ReturnToPocket: return "return";
        case BagCommand::On:             return "on";
        case BagCommand::Off:            return "off";
        }
        return "other";
    }

    static std::string MoveNameOr(u16 move)
    {
        return UI::AssetMoveName(move, Utils::Format("move %u", move));
    }

    static BagResult BaseResult(int countAfter)
    {
        BagResult r;
        r.command = s_flow.command;
        r.kind = BagItemKindOf(s_flow.item);
        r.item = NameOr(s_flow.item);
        r.countBefore = s_flow.countBefore;
        r.countAfter = countAfter;
        return r;
    }

    // The flow got back to the list (or to the party pick, after "It won't
    // have any effect"): say what changed.
    static void FinishFlow(u32 sceneManager, std::vector<std::string> &log)
    {
        if (!s_flow.active)
            return;
        s_flow.active = false;
        ReadPartyNow(sceneManager);
        const int countAfter = CountOf(s_game, s_flow.item);
        const std::string item = NameOr(s_flow.item);
        const int slot = s_flow.slot;
        if (slot < 0 || slot >= (int)s_partyState.count || slot >= (int)s_flow.before.count)
        {
            log.push_back(Utils::Format("bag: result %s %s(%u): count %d -> %d, no Pokémon chosen",
                                        FlowName(s_flow.command), item.c_str(), s_flow.item, s_flow.countBefore,
                                        countAfter));
            const std::string text = BagResultText(BaseResult(countAfter));
            if (!text.empty())
                SetStatus(text);
            return;
        }
        const Pk7 &a = s_flow.before.slots[slot].mon, &b = s_partyState.slots[slot].mon;
        BagResult r = BaseResult(countAfter);
        r.picked = true;
        r.mon = MonName(b);
        r.hpBefore = a.hp;
        r.hpAfter = b.hp;
        r.maxHp = b.maxHp;
        r.levelBefore = a.level;
        r.levelAfter = b.level;
        r.speciesBefore = a.species;
        r.speciesAfter = b.species;
        if (a.species != b.species)
            r.speciesName = SpeciesName(b.species);
        std::string movesA, movesB;
        for (int m = 0; m < 4; m++)
        {
            r.ppBefore += a.pp[m];
            r.ppAfter += b.pp[m];
            movesA += Utils::Format("%s%u", m ? "," : "", a.moves[m]);
            movesB += Utils::Format("%s%u", m ? "," : "", b.moves[m]);
            bool known = b.moves[m] == 0;
            for (int k = 0; k < 4 && !known; k++)
                known = a.moves[k] == b.moves[m];
            if (!known)
                r.learned.push_back(MoveNameOr(b.moves[m]));
        }
        r.heldBefore = a.heldItem ? NameOr(a.heldItem) : "";
        r.heldAfter = b.heldItem ? NameOr(b.heldItem) : "";
        r.holdsItem = b.heldItem == s_flow.item;
        log.push_back(Utils::Format("bag: result %s %s(%u) on slot %d %s: count %d -> %d, hp %u/%u -> %u/%u, held %s -> %s, "
                                    "level %u -> %u, moves %s -> %s, pp %d -> %d",
                                    FlowName(s_flow.command), item.c_str(), s_flow.item, slot + 1, r.mon.c_str(),
                                    s_flow.countBefore, countAfter, a.hp, a.maxHp, b.hp, b.maxHp,
                                    r.heldBefore.empty() ? "-" : r.heldBefore.c_str(),
                                    r.heldAfter.empty() ? "-" : r.heldAfter.c_str(), a.level, b.level, movesA.c_str(),
                                    movesB.c_str(), r.ppBefore, r.ppAfter));
        SetStatus(BagResultText(r));
    }

    // --- OSD callback ---

    static UI::Layer s_layer;
    static const char *const Owner = "bag";    // of the shared screen buffer

    static bool BagOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!s_shown)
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
            return false;   // another screen still has it: next frame
        }
        UiInitFont();
        const UI::Surface fb = SurfaceFromScreen(screen);
        const u32 version = s_viewVersion;
        bool redraw = version != s_drawnVersion;
        if (fresh || !s_layer.Matches(fb))
        {
            if (!s_layer.SetupHiRes(fb, BagArea, BagRadius, UI::MenuSlot, pixels, UI::ScreenBuffer::Bytes))
                return false;
            redraw = true;
        }
        if (redraw)
        {
            __sync_synchronize();
            UI::Canvas canvas = s_layer.Begin();
            DrawBag(canvas, s_view);
            __sync_synchronize();
            s_drawnVersion = version;
        }
        return s_layer.Present(fb);
    }

    void StartBag(void)
    {
        OSD::Run(BagOnScreen);
    }

    // --- Plugin thread ---

    static bool SameMons(const std::vector<BagMon> &a, const std::vector<BagMon> &b)
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].name != b[i].name || a[i].level != b[i].level || a[i].hp != b[i].hp || a[i].maxHp != b[i].maxHp
                || a[i].held != b[i].held || a[i].egg != b[i].egg || a[i].iconReady != b[i].iconReady || a[i].able != b[i].able
                || a[i].showLevel != b[i].showLevel || a[i].status != b[i].status)
                return false;
        return true;
    }

    static bool SameItems(const std::vector<BagItem> &a, const std::vector<BagItem> &b)
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].id != b[i].id || a[i].count != b[i].count || a[i].isNew != b[i].isNew || a[i].icon != b[i].icon)
                return false;
        return true;
    }

    // The item menu closing (Cancel, B): the game's menu reads as a column of stale "Use" rows for a
    // moment on its way out (tester video, phone, alpha.8). The list shows meanwhile, until the
    // game is back on it (a second at most).
    static u32 s_menuClosingUntil = 0;
    static void MenuClosing(void) { s_menuClosingUntil = s_frames + 60; }

    static void Publish(void)
    {
        BagView v;
        v.mode = s_game.mode;
        if (s_game.mode != BagMode::Menu || s_frames >= s_menuClosingUntil)
            s_menuClosingUntil = 0;
        else if (!s_game.YesNo())
            v.mode = BagMode::List;
        v.tab = s_game.tab;
        v.tabs = s_game.tabs;
        v.wantTab = s_driver.Goal() == BagGoal::Tab ? s_wantTab : -1;
        v.items = s_game.items;
        for (const BagItem &i : s_game.items)
            v.names.push_back(Name(i.id));
        // Icons for the rows on screen (one more loaded each frame until they are all in).
        LoadOneIcon(v.items, s_top, BagListRows);
        for (int i = s_top; i < s_top + BagListRows && i < (int)v.items.size(); i++)
            v.items[i].icon = IconFor(v.items[i].id);
        v.cursor = s_cursor;
        v.top = s_top;
        v.commands = s_game.commands;
        v.menuCursor = s_menuCursor;
        if (s_game.YesNo())
            v.menuTitle = s_flow.active && s_flow.command == BagCommand::Give ? "Would you like to switch the two items?"
                                                                             : NameOr(s_game.item) + ": Yes or No?";
        else if (v.mode == BagMode::Menu)
            v.menuTitle = "What do you want to do with the " + NameOr(s_game.item) + "?";
        if (v.mode == BagMode::Pick)
            v.pickQuestion = s_flow.active && s_flow.command == BagCommand::Give
                             ? "Which Pokémon do you want to give it to?" : BagPickQuestion(s_game.item);
        v.assets = Assets();
        if (v.assets != nullptr && s_cursor >= 0 && s_cursor < (int)s_game.items.size())
            v.description = Description(s_game.items[s_cursor].id);
        v.party = s_party;
        // Picking: the game's Able / Unable per Pokémon (only for items it checks).
        if (v.mode == BagMode::Pick)
            for (size_t i = 0; i < v.party.size() && i < 6; i++)
            {
                BagAbleLabel((int)i, v.party[i].able);
                v.party[i].showLevel = v.party[i].able.empty() && BagItemKindOf(s_game.item) == BagItemKind::RareCandy;
            }
        {
            u16 wanted[6] = {};
            bool ready[6] = {};
            for (size_t i = 0; i < v.party.size() && i < 6; i++) wanted[i] = v.party[i].icon;
            std::vector<std::string> ignored;
            UI::Icons::LoadAndCheck(wanted, ready, 6, ignored);
            for (size_t i = 0; i < v.party.size() && i < 6; i++) v.party[i].iconReady = ready[i];
        }
        v.partyCursor = s_pickCursor;
        v.busy = s_driver.Busy() || s_game.mode == BagMode::Message || s_game.mode == BagMode::Busy;
        if (s_levelCard)
            v.card = s_card;
        if (s_frames < s_statusUntil)
            v.status = s_status;
        else if (s_driver.Busy())
            v.status = "...";

        const BagView &o = s_view;
        const bool same = o.mode == v.mode && o.tab == v.tab && o.tabs == v.tabs && o.wantTab == v.wantTab && SameItems(o.items, v.items)
                          && o.names == v.names && o.cursor == v.cursor && o.top == v.top && o.commands == v.commands
                          && o.menuCursor == v.menuCursor && o.menuTitle == v.menuTitle && o.pickQuestion == v.pickQuestion
                          && o.description == v.description && o.assets == v.assets && SameMons(o.party, v.party)
                          && o.partyCursor == v.partyCursor && o.status == v.status && o.busy == v.busy
                          && o.card == v.card;
        // Not while the callback may still be drawing the last one: try
        // again next frame.
        if (same || s_drawnVersion != s_viewVersion)
            return;
        __sync_synchronize();
        s_view = v;
        __sync_synchronize();
        s_viewVersion = s_viewVersion + 1;
    }

    static u32 RepeatDir(u32 held, u32 pressed)
    {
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
        return dir;
    }

    static void MoveCursor(int delta, std::vector<std::string> &log)
    {
        const int count = (int)s_game.items.size();
        if (count == 0)
            return;
        s_cursor = BagMoveCursor(s_cursor, delta, count);
        s_top = BagListTop(s_top, s_cursor, count);
        log.push_back(Utils::Format("bag: cursor %d %s", s_cursor, NameOr(s_game.items[s_cursor].id).c_str()));
    }

    static void SwitchTab(int delta, std::vector<std::string> &log)
    {
        const int from = s_wantTab >= 0 ? s_wantTab : s_game.tab;
        const int tabs = s_game.tabs > 0 ? s_game.tabs : BagTabCount - 1;
        const int to = ((from + delta) % tabs + tabs) % tabs;
        s_wantTab = to;
        s_driver.Tab(to);
        log.push_back(std::string("bag: pocket -> ") + BagTabAt(to).name);
    }

    static void ChooseEntry(u32 sceneManager, std::vector<std::string> &log)
    {
        if (s_menuCursor < 0 || s_menuCursor >= (int)s_game.commands.size())
            return;
        const u8 command = s_game.commands[s_menuCursor];
        if (!BagEntryEnabled(s_game.commands, s_menuCursor))
        {
            SetStatus(std::string(BagCommandLabel(command)) + ": use the bottom screen (L+R)", 180);
            log.push_back(std::string("bag: ") + BagCommandLabel(command) + " is not native");
            return;
        }
        if (command != BagCommand::Cancel)
        {
            s_flow = Flow();
            s_flow.active = true;
            s_flow.command = command;
            s_flow.item = s_game.item;
            s_flow.countBefore = CountOf(s_game, s_game.item);
            ReadPartyNow(sceneManager);
            s_flow.before = s_partyState;
        }
        else
        {
            s_flow.active = false;
            MenuClosing();
        }
        log.push_back(Utils::Format("bag: choose %s (%s, %s)", BagCommandLabel(command), NameOr(s_game.item).c_str(),
                                    BagItemKindName(BagItemKindOf(s_game.item))));
        s_driver.Choose(s_menuCursor);
    }

    // A or B pressed while a follow step ran (the action layer has the keys then, so HandleInput
    // doesn't run): kept and acted on once it ends. They were lost, so A after scrolling far down a
    // pocket opened nothing on the Thor (its steps run longer than the Mac's).
    static u32 s_pressedDuringFollow = 0;

    // Taps on the HD Bag (phones, Mac; host flag 8). The list: a tap picks the row, a tap on the
    // row already picked opens it (as A); the pocket tab's halves turn the pocket (as L / R).
    // The item menu and the party plates (using an item): a tap chooses (as A). Touch is hidden
    // from the game while in the Bag (its own Bag is under ours).
    static bool s_takesTaps = false;
    bool BagTakesTaps(void) { return s_takesTaps; }
    static BagHit TappedHit(void)
    {
        static bool s_was = false;
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!began || !s_takesTaps)
            return BagHit();
        float fx, fy;
        TouchToLayer(tx, ty, fx, fy);
        return BagHitTest((int)fx, (int)fy, s_game.mode, (int)s_game.commands.size(),
                          s_party.empty() ? 6 : (int)s_party.size(), s_game.tabs > 0 ? s_game.tabs : BagTabCount - 1);
    }

    static void HandleInput(u32 sceneManager, std::vector<std::string> &log)
    {
        const u32 held = CaptureRealHeld();
        u32 pressed = CaptureRealPressed() | s_pressedDuringFollow;
        const BagHit hit = TappedHit();
        if (hit.kind != BagHit::None && !s_driver.Busy())
        {
            log.push_back(Utils::Format("bag: tap kind %d index %d", (int)hit.kind, hit.index));
            if (hit.kind == BagHit::TabLeft) pressed |= Key::L;
            else if (hit.kind == BagHit::TabRight) pressed |= Key::R;
            else if (hit.kind == BagHit::PromptA) pressed |= Key::A;
            else if (hit.kind == BagHit::PromptB) pressed |= Key::B;
            else if (hit.kind == BagHit::Pocket && s_game.mode == BagMode::List)
            {
                const int from = s_wantTab >= 0 ? s_wantTab : s_game.tab;
                if (hit.index != from)
                    SwitchTab(hit.index - from, log);
            }
            else if (hit.kind == BagHit::Row)
            {
                const int idx = s_top + hit.index;
                if (idx < (int)s_game.items.size())
                {
                    if (idx == s_cursor) pressed |= Key::A;
                    else MoveCursor(idx - s_cursor, log);
                }
            }
            else if (hit.kind == BagHit::Menu)
            {
                s_menuCursor = hit.index;
                pressed |= Key::A;
            }
            else if (hit.kind == BagHit::Plate)
            {
                s_pickCursor = hit.index;
                pressed |= Key::A;
            }
        }
        if (s_pressedDuringFollow != 0)
            log.push_back(Utils::Format("bag: %s pressed during a follow step, acted on now",
                                        (s_pressedDuringFollow & Key::A) ? "A" : "B"));
        s_pressedDuringFollow = 0;
        const u32 dir = RepeatDir(held, pressed);
        if (s_driver.Busy())
            return;
        if (pressed != 0 && s_frames < s_statusUntil)
            s_statusUntil = 0;

        switch (s_game.mode)
        {
        case BagMode::List:
            if (dir == MoveUp)
                MoveCursor(-1, log);
            else if (dir == MoveDown)
                MoveCursor(1, log);
            else if (dir == MoveLeft || (pressed & Key::L))
                SwitchTab(-1, log);
            else if (dir == MoveRight || (pressed & Key::R))
                SwitchTab(1, log);
            else if ((pressed & Key::A) && s_cursor < (int)s_game.items.size())
            {
                log.push_back(Utils::Format("bag: open %d %s", s_cursor, NameOr(s_game.items[s_cursor].id).c_str()));
                s_driver.Open(s_cursor, s_game.items[s_cursor].id);
            }
            else if (pressed & Key::B)
            {
                log.push_back("bag: close");
                s_driver.Close();
            }
            break;

        case BagMode::Menu:
        {
            const int n = (int)s_game.commands.size();
            if (n > 0 && (dir == MoveUp || dir == MoveDown))
            {
                s_menuCursor = (s_menuCursor + (dir == MoveUp ? n - 1 : 1)) % n;
                log.push_back(std::string("bag: menu cursor ") + BagCommandLabel(s_game.commands[s_menuCursor]));
            }
            else if (pressed & Key::A)
            {
                if (s_game.YesNo())
                {
                    log.push_back(std::string("bag: answer ") + (s_menuCursor == 0 ? "yes" : "no"));
                    s_driver.Answer(s_menuCursor == 0);
                }
                else
                    ChooseEntry(sceneManager, log);
            }
            else if (pressed & Key::B)
            {
                if (s_game.YesNo())
                {
                    log.push_back("bag: answer no");
                    s_driver.Answer(false);
                }
                else
                {
                    log.push_back("bag: back to the list");
                    s_flow.active = false;
                    MenuClosing();
                    s_driver.Cancel();
                }
            }
            break;
        }

        case BagMode::Pick:
        {
            const int n = s_party.empty() ? 6 : (int)s_party.size();
            if (dir == MoveUp || dir == MoveDown)
            {
                s_pickCursor = (s_pickCursor + (dir == MoveUp ? n - 1 : 1)) % n;
                log.push_back(Utils::Format("bag: pick cursor %d %s", s_pickCursor + 1,
                                            s_pickCursor < (int)s_party.size() ? s_party[s_pickCursor].name.c_str() : "?"));
            }
            else if (pressed & Key::A)
            {
                const std::string mon = s_pickCursor < (int)s_party.size() ? s_party[s_pickCursor].name : "?";
                log.push_back(Utils::Format("bag: pick slot %d %s", s_pickCursor + 1, mon.c_str()));
                s_flow.slot = s_pickCursor;
                s_pickBefore = ReadParty(sceneManager);
                s_driver.Pick(s_pickCursor);
            }
            else if (pressed & Key::B)
            {
                log.push_back("bag: back to the list");
                s_flow.active = false;
                s_driver.Cancel();
            }
            break;
        }

        default:
            break;
        }
    }

    // Follow what the game shows: new pocket, menu, pick, message.
    static void FollowGame(u32 sceneManager, std::vector<std::string> &log)
    {
        const BagGame &g = s_game;
        if (g.tab != s_prevTab && g.tab >= 0 && g.mode == BagMode::List && g.scroll >= 0)
        {
            s_prevTab = g.tab;
            s_cursor = g.Index() >= 0 && g.Index() < (int)g.items.size() ? g.Index() : 0;
            s_top = BagListTop(0, s_cursor, (int)g.items.size());
            log.push_back(Utils::Format("bag: pocket %s, %u items, game cursor %d", BagTabAt(g.tab).name,
                                        (unsigned)g.items.size(), g.Index()));
        }
        // The list can shrink under the cursor (an item used up).
        if (s_cursor >= (int)g.items.size())
            s_cursor = g.items.empty() ? 0 : (int)g.items.size() - 1;
        s_top = BagListTop(s_top, s_cursor, (int)g.items.size());

        if (g.mode == BagMode::Menu)
        {
            u32 sig = 0x811C9DC5u;
            for (u8 c : g.commands)
                sig = (sig ^ c) * 16777619u;
            sig ^= g.item;
            if (sig != s_menuSignature)
            {
                s_menuSignature = sig;
                s_menuCursor = 0;
                std::string entries;
                for (u8 c : g.commands)
                    entries += std::string(entries.empty() ? "" : ", ") + BagCommandLabel(c);
                log.push_back(Utils::Format("bag: %s %s: %s", g.YesNo() ? "question" : "menu",
                                            NameOr(g.item).c_str(), entries.c_str()));
            }
        }
        else
            s_menuSignature = 0;

        if (g.mode != s_prevMode)
        {
            static const char *const modes[] = { "none", "list", "menu", "pick", "message", "busy" };
            if (g.mode != BagMode::Busy && g.mode != BagMode::Menu)
                log.push_back(std::string("bag: game ") + modes[(int)g.mode]);
            if (g.mode == BagMode::Pick)
            {
                // Back at the pick after a Pokémon was chosen: that one is
                // done, the player may choose another.
                if (s_flow.active && s_flow.slot >= 0)
                {
                    const Flow again = s_flow;
                    FinishFlow(sceneManager, log);
                    s_flow = again;
                    s_flow.slot = -1;
                    s_flow.countBefore = CountOf(g, g.item);
                    s_flow.before = s_partyState;
                }
                ReadPartyNow(sceneManager);
                s_pickCursor = g.partyCursor >= 0 && g.partyCursor < (int)s_party.size() ? g.partyCursor : 0;
            }
            if (g.mode == BagMode::List)
                ReadPartyNow(sceneManager);
            s_prevMode = g.mode;
        }

        // Messages: A through them (the result is read from the game after).
        if (!s_driver.Busy() && g.mode == BagMode::Message)
            s_driver.Advance();
        if (!s_driver.Busy() && g.mode == BagMode::List && s_flow.active)
            FinishFlow(sceneManager, log);
        // Stars Deluxe: keep the game's list scrolled to the HD cursor while the player browses,
        // so A opens the item menu at once (it took 7+ presses, ~1.5-3 s, from far down a pocket).
        if (!s_driver.Busy() && !s_driver.Following() && g.mode == BagMode::List && !s_flow.active
            && !ActionRunning() && g.scroll >= 0 && s_cursor >= 0 && s_cursor < (int)g.items.size()
            && !(s_cursor >= g.scroll && s_cursor < g.scroll + g.visible && s_cursor - g.scroll < 7))
            s_driver.Follow(s_cursor, g.items[s_cursor].id);
    }

    static void RunDriver(u32 sceneManager, std::vector<std::string> &log)
    {
        const bool wasBusy = s_driver.Busy();
        const BagCmd cmd = s_driver.Update(s_game, ActionRunning(), log);
        if (cmd.step != BagStep::None)
        {
            const ActionDef *def = BagAction(cmd);
            if (def == nullptr)
                s_driver.Refused("no action for that step", log);
            else if (!ActionStart(*def, sceneManager, log))
                s_driver.Refused(std::string(def->name) + " refused", log);
        }
        if (wasBusy && !s_driver.Busy())
        {
            if (!s_driver.Failure().empty())
            {
                SetStatus("Didn't work (" + s_driver.Failure() + "): use the bottom screen (L+R)");
                s_flow.active = false;
            }
            s_wantTab = -1;
        }
    }

    void BagExpectOpen(void)
    {
        s_expectUntil = s_frames + ExpectFrames;
    }

    // The game's TM table (u16 move per TM, TM01 first) in its code (v1.2: 0x5BD98A, found by
    // its first entries: Work Up, Dragon Claw, Psyshock, Calm Mind, Roar). Read once.
    static void LoadTmMoves(std::vector<std::string> &log)
    {
        static bool s_done = false;
        if (s_done) return;
        s_done = true;
        static const u32 TmTable = 0x5BD98A;
        u16 moves[100] = {};
        for (int i = 0; i < 100; i++)
            if (!Process::Read16(TmTable + i * 2, moves[i]))
                return;
        if (moves[0] != 526 || moves[1] != 337 || moves[4] != 46)
        {
            log.push_back("bag: TM table not found; TM rows show no move");
            return;
        }
        UI::SetTmMoves(moves, 100);
        log.push_back("bag: TM table read");
    }

    const UI::Image *BagItemIcon(u16 item)
    {
        return IconFor(item);
    }

    const std::string &BagItemDescription(u16 item)
    {
        // Not before the assets are in: an empty text read then would be kept.
        static const std::string none;
        if (Assets() == nullptr || s_romfs == 0)
            return none;
        return Description(item);
    }

    void BagWantIcons(const u16 *items, int count)
    {
        // The Bag's assets (the RomFS kept open, the icons' index) load the first time
        // anything asks; their log lines are written when the Bag next updates.
        if (s_assetsState.load(std::memory_order_acquire) == 0)
        {
            std::vector<std::string> later;
            AssetsUpdate(true, later);
        }
        LoadOneIconIds(items, count);
    }

    void BagUpdate(u32 sceneManager, const std::string &scene, std::vector<std::string> &log)
    {
        s_frames++;
        LoadTmMoves(log);
        // The Party screen's Use item drives the Bag (Restore) itself.
        const bool inBag = scene == SceneBag && !PartyScreenUsingBag();
        s_game = inBag ? ReadBagGame(sceneManager) : BagGame();
        const bool expecting = s_frames < s_expectUntil && !inBag;
        if (inBag)
            s_expectUntil = 0;
        if (!inBag && !expecting)
            s_yield = false;

        // A flow can take the game to another screen (a TM's move-forget
        // screen, an evolution) and back into the Bag; keep it meanwhile.
        // Back in the field, the Bag is closed and the flow is over.
        if (!inBag && !scene.empty() && s_flow.active)
        {
            if (scene == SceneField || scene == SceneBag)
            {
                log.push_back("bag: the Bag closed during " + NameOr(s_flow.item));
                s_flow.active = false;
                s_handedTo.clear();
            }
            else if (s_handedTo.empty())
            {
                s_handedTo = scene;
                log.push_back("bag: handed over to " + scene + " (" + NameOr(s_flow.item) + ")");
            }
        }
        if (!inBag)
            s_aside = false;

        // A screen inside the Bag that the plugin doesn't read: step aside.
        s_busyFrames = inBag && s_game.mode == BagMode::Busy ? s_busyFrames + 1 : 0;
        static u32 s_emptyMenuFrames = 0;
        // Stars Deluxe: a menu with no entries is the game's own screen (selling at a shop:
        // its how-many counter is on the touch screen), so the game's screen takes over.
        s_emptyMenuFrames = inBag && s_game.mode == BagMode::Menu && s_game.commands.empty() ? s_emptyMenuFrames + 1 : 0;
        const bool emptyMenu = s_emptyMenuFrames >= 8 || (s_aside && s_game.mode == BagMode::Menu && s_game.commands.empty());
        // A Rare Candy: the card comes up as soon as the level goes up (the game then shows its
        // message and stats, Busy, which would otherwise keep the stale list up for 6 s).
        // The game's item menu back (Use / Give ...: commands listed) also ends it: after a
        // candy the game can return there instead of the list, and the card stayed up over it
        // (the next press went to the menu under the card).
        const bool itemMenu = s_game.mode == BagMode::Menu && !s_game.commands.empty();
        if (s_levelCard && (!inBag || !UI::Record::HostActive() || s_game.mode == BagMode::List
                            || s_game.mode == BagMode::Pick || itemMenu || !s_flow.active))
        {
            s_levelCard = false;
            s_card = BagLevelCard();
            log.push_back("bag: level-up card closed");
        }
        if (inBag && s_flow.active && s_flow.slot >= 0 && UI::Record::HostActive()
            && BagItemKindOf(s_flow.item) == BagItemKind::RareCandy
            && (s_game.mode == BagMode::Busy || s_game.mode == BagMode::Message
                || (s_game.mode == BagMode::Menu && s_game.commands.empty()) || s_levelCard)
            && !itemMenu && s_frames % 3 == 0)
        {
            const PartyState now = ReadParty(sceneManager);
            const int slot = s_flow.slot;
            if (now.valid && slot < (int)now.count && slot < (int)s_flow.before.count)
            {
                const Pk7 &b = now.slots[slot].mon;
                const Pk7 &a = s_pickBefore.valid && slot < (int)s_pickBefore.count ? s_pickBefore.slots[slot].mon
                                                                                     : s_flow.before.slots[slot].mon;
                if (b.form != Pk7Form::Invalid && a.form != Pk7Form::Invalid && b.calcValid && b.level > a.level)
                {
                    BagLevelCard card;
                    card.on = true;
                    card.name = MonName(b);
                    card.levelBefore = a.level;
                    card.levelAfter = b.level;
                    std::copy(a.stats, a.stats + 6, card.before);
                    std::copy(b.stats, b.stats + 6, card.after);
                    SellMessage(card.line1, card.line2);
                    FieldChoices(card.choices, card.cursor);
                    if (!s_levelCard)
                        log.push_back(Utils::Format("bag: level-up card: %s Lv. %u -> %u", card.name.c_str(),
                                                    (unsigned)a.level, (unsigned)b.level));
                    else
                        card.presses = s_card.presses;
                    s_levelCard = true;
                    s_card = card;
                }
            }
        }
        // A presses while the card is up (the game has the buttons; they are only counted).
        {
            static bool s_aWas = false;
            const bool aNow = (ButtonsGameHeld() & (u32)Key::A) != 0;
            if (s_levelCard && aNow && !s_aWas)
                s_card.presses++;
            if (!s_levelCard)
                s_card.presses = 0;
            s_aWas = aNow;
        }
        // The sell flow (counter, price question, receipt) latches from the counter until the
        // game is back in its list.
        if (s_sellCounter && (!inBag || !UI::Record::HostActive() || s_game.mode == BagMode::List
                              || s_game.mode == BagMode::Pick))
            s_sellCounter = false;
        const bool aside = s_enabled && !s_yield && inBag && s_game.Valid()
                           && (emptyMenu || s_sellCounter || s_levelCard
                               || BagFollowGame(s_game.mode, s_busyFrames, s_flow.active, s_aside) == BagFollow::Aside);
        // The sell counter with the host drawing: an HD card shows it (ShopScreen.cpp) and the
        // game keeps the buttons (its d-pad changes the amount), so no panel.
        // It stays on through the price question (Yes / No) and the receipt message that follow.
        std::string sellQ, sellN, sellT;
        if (aside && UI::Record::HostActive() && SellCounterText(sellQ, sellN, sellT))
            s_sellCounter = true;
        if (aside != s_aside)
        {
            s_aside = aside;
            if (aside && s_levelCard)
            {
                s_driver.Stop();
                log.push_back("bag: level-up shown in HD; the game takes the buttons");
            }
            else if (aside && s_sellCounter)
            {
                s_driver.Stop();
                log.push_back("bag: sell counter, shown in HD; the game takes the buttons");
            }
            else if (aside)
            {
                s_driver.Stop();
                SetPanelMode(PanelMode::Panel);
                log.push_back("bag: the game shows a screen the native Bag doesn't read (" + NameOr(s_flow.item)
                              + "), the panel takes over -> " + PanelStatus());
            }
            else
                log.push_back(std::string("bag: back from the bottom screen, game ") + (s_game.mode == BagMode::Pick ? "pick" : "list"));
        }

        // The panel: off while the native Bag is (about to be) up. A panel
        // turned on while we hold it off is the player's doing (L+R): step
        // aside. Not on a scene change: AutoPanel then clears its override
        // and picks the scene's mode itself (the panel, for the Bag).
        const bool sceneChanged = scene != s_prevScene;
        s_prevScene = scene;
        // Back into the Bag from a screen it handed over to (a TM's move-forget screen, an
        // evolution): the Bag scene is up some frames before its data reads. The HD Bag stays as
        // it was and the panel stays off meanwhile; the game's stretched original Bag flashed up.
        // The handed-to screen closes into a few frames with no scene before the Bag's scene is
        // back; the panel's default (full) showed the game's own orange Bag there (~0.4 s, seen
        // frame by frame on the Thor after "Don't learn", 28 Nov). That gap is covered too.
        const bool gap = scene.empty() && s_flow.active && !s_handedTo.empty();
        if (sceneChanged && (inBag || gap) && s_flow.active && !s_handedTo.empty())
            s_coverUntil = s_frames + CoverFrames;
        const bool covering = ((inBag && !s_game.Valid()) || gap) && s_frames < s_coverUntil;
        // L+R again while the native Bag is up by hand: back to the HD Bag at once (it stayed on
        // the game's Bag until the Bag closed, and the panel went on to the large view; tester,
        // Windows beta.10: "L+R again doesn't bring it back").
        if (s_yield && inBag && s_game.Valid() && PanelCycles() != s_yieldCycles)
        {
            s_yield = false;
            if (GetPanelMode() != PanelMode::Off)
                SetPanelMode(PanelMode::Off);
            log.push_back("bag: L+R again, the HD Bag is back -> " + PanelStatus());
        }
        bool holdOff = s_enabled && !s_yield && (!s_aside || s_sellCounter || s_levelCard)
                       && ((inBag && s_game.Valid()) || expecting || covering);
        if (holdOff && s_forcedOff && !sceneChanged && GetPanelMode() != PanelMode::Off)
        {
            s_yield = true;
            s_yieldCycles = PanelCycles();
            holdOff = false;
            s_driver.Stop();
            log.push_back("bag: panel turned on by hand, native Bag hidden until the Bag closes");
        }
        if (holdOff)
        {
            if (GetPanelMode() != PanelMode::Off)
            {
                SetPanelMode(PanelMode::Off);
                log.push_back("bag: native Bag up -> " + PanelStatus());
            }
            AutoPanelManualOverride();
            s_forcedOff = true;
        }
        else if (s_forcedOff)
        {
            s_forcedOff = false;
            if (inBag && !s_game.Valid())
                AutoPanelScreenClosed();
            else
                AutoPanelSetEnabled(AutoPanelEnabled());
        }

        // The level-up card sits over the HD Bag, which stays drawn (as it was) but neither
        // follows the game nor takes input meanwhile.
        const bool shown = s_enabled && !s_yield && (!s_aside || s_levelCard) && ((inBag && (s_game.Valid() || covering)) || (gap && covering));
        const bool interactive = shown && !s_levelCard && s_game.Valid();
        if (shown && (!s_shown || s_covered) && s_game.Valid())
        {
            s_covered = false;
            UI::RequestAssets();    // the game's font and cursor (usually loaded at the first field already)
            s_prevTab = -1;
            s_prevMode = BagMode::None;
            s_wantTab = -1;
            // Back from another screen or the panel: the flow goes on.
            if (!s_flow.active)
                s_statusUntil = 0;
            else if (!s_handedTo.empty())
                log.push_back("bag: back from " + s_handedTo);
            s_handedTo.clear();
            s_repeatKey = 0;
            ReadPartyNow(sceneManager);
            log.push_back(Utils::Format("bag: shown (pocket %s, %u items)", s_game.tab >= 0 ? BagTabAt(s_game.tab).name : "?",
                                        (unsigned)s_game.items.size()));
            log.push_back(UI::ScreenBuffer::HeapLog("bag shown"));
        }
        else if (!shown && s_shown)
        {
            s_driver.Stop();
            log.push_back("bag: hidden");
            log.push_back(UI::ScreenBuffer::HeapLog("bag hidden"));
        }
        if (covering && !s_game.Valid())
        {
            if (!s_shown) s_covered = true;   // entered "shown" properly once the Bag reads
            s_shown = true;     // the last drawn Bag stays up until the game's Bag reads
        }
        else
            s_shown = shown;
        AssetsUpdate(shown, log);

        if (interactive)
        {
            if (s_frames - s_partyAt >= PartyEvery && !s_driver.Busy())
                ReadPartyNow(sceneManager);
            FollowGame(sceneManager, log);
            RunDriver(sceneManager, log);
        }

        // Input: ours while the Bag shows; the action layer captures
        // everything while it runs and gives ours back afterwards.
        if (interactive && ActionRunning() && s_driver.Following())
            s_pressedDuringFollow |= CaptureRealPressed() & (Key::A | Key::B);
        s_takesTaps = interactive && UI::Record::HostTapsOnPicture();
        CursorHideTouch(32, shown && UI::Record::HostTapsOnPicture());
        if (interactive && !ActionRunning())
        {
            if (!s_capturing)
            {
                InputCaptureBegin(CaptureKeys, true, false);
                s_capturing = true;
            }
            HandleInput(sceneManager, log);
        }
        else if (s_capturing && !interactive && !ActionRunning())
        {
            InputCaptureEnd();
            s_capturing = false;
        }

        if (shown && s_game.Valid())
            Publish();
    }

    bool BagSellCounterActive(void) { return s_sellCounter; }

    bool BagCommandLine(const std::string &args, u32 sceneManager, std::vector<std::string> &log)
    {
        if (args == "on" || args == "off")
        {
            s_enabled = args == "on";
            log.push_back(BagStatus());
        }
        else if (args == "status")
            log.push_back(BagStatus());
        else if (args == "read")
        {
            const BagGame g = ReadBagGame(sceneManager);
            static const char *const modes[] = { "none", "list", "menu", "pick", "message", "busy" };
            std::string out = Utils::Format("bagui: mode %s tab %d items %u visible %d row %d scroll %d index %d item %u party %d commands",
                                            modes[(int)g.mode], g.tab, (unsigned)g.items.size(), g.visible, g.cursorRow,
                                            g.scroll, g.Index(), g.item, g.partyCursor);
            for (u8 c : g.commands)
                out += Utils::Format(" %02X", c);
            for (size_t i = 0; i < g.items.size() && i < 12; i++)
                out += Utils::Format("%s%s x%u", i == 0 ? "\n  " : ", ", NameOr(g.items[i].id).c_str(), g.items[i].count);
            log.push_back(out);
        }
        else if (args.compare(0, 7, "select ") == 0)
        {
            const int index = std::atoi(args.c_str() + 7);
            if (!s_shown || s_driver.Busy() || s_game.mode != BagMode::List)
                log.push_back("bagui: select refused: the native Bag isn't waiting in its list");
            else if (index < 0 || index >= (int)s_game.items.size())
                log.push_back(Utils::Format("bagui: no item %d (%u in this pocket)", index, (unsigned)s_game.items.size()));
            else
            {
                s_cursor = index;
                s_top = BagListTop(s_top, s_cursor, (int)s_game.items.size());
                log.push_back(Utils::Format("bag: cursor %d %s", s_cursor, NameOr(s_game.items[s_cursor].id).c_str()));
                Publish();
            }
        }
        else
            return false;
        return true;
    }

    std::string BagStatus(void)
    {
        static const char *const modes[] = { "none", "list", "menu", "pick", "message", "busy" };
        const BagAssets *assets = Assets();
        return Utils::Format("bagui: %s, %s, game %s, pocket %s, cursor %d, driver %s%s%s%s%s%s%s, icons %d, descriptions read %u, screen buffer %s, ",
                             s_enabled ? "on" : "off", s_shown ? "shown" : "hidden", modes[(int)s_game.mode],
                             s_game.tab >= 0 ? BagTabAt(s_game.tab).name : "-", s_cursor, s_driver.Status().c_str(),
                             s_yield ? ", panel on by hand" : "", s_aside ? ", stepped aside" : "",
                             s_handedTo.empty() ? "" : (", handed over to " + s_handedTo).c_str(),
                             s_flow.active ? (std::string(", ") + FlowName(s_flow.command) + " " + NameOr(s_flow.item)).c_str() : "",
                             s_forcedOff ? ", holding panel off" : "", s_capturing ? ", input captured" : "",
                             assets != nullptr ? assets->PocketCount() : 0,
                             (unsigned)s_descriptions.size(),
                             UI::ScreenBuffer::Holder() != nullptr ? UI::ScreenBuffer::Holder() : "free")
               + UI::ScreenBuffer::HeapStatus();
    }
}
