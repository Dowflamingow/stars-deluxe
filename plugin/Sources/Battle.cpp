#include "Battle.hpp"

#include <3ds.h>
#include <cstring>
#include <CTRPluginFramework.hpp>

#include <vector>

#include "Party.hpp"
#include "PartyData.hpp"
#include "Scene.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // Battle CRO, USUM v1.2. Vtables are offsets from the module header so
    // they hold wherever the module loads. Found and checked as described in
    // docs/RE1-battle.md.
    static const u32 VtView        = 0x10A528;  // view object at scene +0x94
    static const u32 VtMenuCommand = 0x10B598;  // Fight / Pokémon / Bag / Run
    static const u32 VtMenuTarget  = 0x10B848;  // SOS/Royal, research live verified
    static const u32 VtMenuMoves   = 0x10B724;  // move list
    static const u32 VtBusy        = 0x10B43C;  // under the menus: animations, messages

    static const u32 SceneView     = 0x94;      // scene -> view object
    static const u32 ViewPokeCon   = 0xD0;      // view -> poke container
    static const u32 DemoViewMons  = 0x348;     // catch tutorial view: battler records (2 words)
    static const u32 PokeConParty  = 0x04;      // party[client]: 6 record pointers + u32 count
    static const u32 PartyStride   = 0x1C;
    static const u32 ManagerSlots  = 8;         // scene manager: stack of scene objects

    // Battler record.
    static const u32 MonSpecies = 0x0C, MonMaxHp = 0x0E, MonHp = 0x10, MonAbility = 0x16, MonLevel = 0x18;
    static const u32 MonPartyIndex = 0x19;
    static const u32 MonMoves = 0x1FC, MoveStride = 0x0E;   // u16 move, u8 pp, u8 max pp, ...

    // Command menu: highlighted button.
    static const u32 CommandCursor = 0x278;

    // Move list object.
    static const u32 ListCount = 0xA8, ListFirst = 0xB0, ListStride = 0x18, ListCursor = 0x114;

    // Pokémon list: a main-image class; its parameter object holds the cursor.
    static const u32 VtPokeList = 0x648394, VtPokeListParam = 0x647F9C;
    static const u32 PokeListParam = 0xA8, ParamCount = 0x28, ParamCursor = 0x52;

    // Bag: Bag CRO frame -> child frame (linked at frame +0x40, node at child
    // +4) -> main-image Bag view (vtable 0x6488C8) -> item list.
    static const u32 VtBagFrame = 0x16E24, VtBagChild = 0x16EB0;
    static const u32 BagChildLink = 0x40, BagPocket = 0xD8, BagView = 0xCC, BagViewList = 0x88;
    static const u32 VtBagView = 0x6488C8;
    static const u32 ItemListCount = 0x10, ItemListCursor = 0x18;
    // Bag frame: u8 1 while the item list shows, 0 on an item's page (Use).
    static const u32 BagFrameListShown = 0x6E;
    // Bag child frame (W7-1, docs/OFFSETS.md "Battle Pokémon list and Bag"):
    // +0xA4 the pockets' item lists, +0xBC the Bag work object, +0xDD u8 1
    // while it asks "Which Pokémon do you want to use this item on?".
    static const u32 BagChildPockets = 0xA4, BagChildWork = 0xBC, BagChildPick = 0xDD;
    // Pocket lists: +0x10 + pocket * 8 {u32 *items, u8 count, u8 (0 so far),
    // u8 first row shown, u8 cursor row << 4}; items in the save's MyItem
    // format (DecodeBagSlot). The two position bytes are the pocket's place
    // the Bag keeps when it closes on an item's page, for its next opening
    // in this session: 0 until then, which is why the count once read well
    // as a u32 (Balls after closing on the 18th ball: 0x600B0016, 22 items,
    // row 11 + 6).
    static const u32 PocketsFirst = 0x10, PocketStride = 8, BattlePockets = 5, MaxBagItems = 64;
    // Work object (vtable Bag+0x16FF0): +0x64 the party column (vtable
    // Bag+0x16D98, u8 cursor +0x1C6, as in the field Bag), +0x240 u8 the
    // item an item's page shows (index in the pocket).
    static const u32 VtBagWork = 0x16FF0, VtBagParty = 0x16D98;
    static const u32 WorkParty = 0x64, PartyCursor = 0x1C6, WorkPageIndex = 0x240;

    // One Pokémon's page (Switch / Restore / Summary), after a tap on a slot
    // of the Pokémon list.
    static const u32 VtPokemonPage = 0x10BCD0;
    // The battle's two-choice question ("Use next Pokémon?", learning a
    // move): u32 cursor +0xA8, u32 entry count +0xB0. Its message: view
    // +0x230 -> +0x104 u16 message ID.
    static const u32 VtQuestion = 0x10B3B0, QuestionCursor = 0xA8, QuestionCount = 0xB0;
    static const u32 ViewMessage = 0x230, MessageId = 0x104;

    // The busy object (always on the stack in battle) holds the battle's
    // WordSet; its loader (+0x14) keeps the message files it loaded:
    // u32 count +0xC, entries +0x10 of {buffer, size, u32 dat, MsgData*}.
    static const u32 BusyWordSet = 0x94, WordSetLoader = 0x14;
    static const u32 LoaderCount = 0x0C, LoaderEntries = 0x10, LoaderStride = 0x10;
    static const u32 EntryDat = 0x08, EntryMsg = 0x0C;
    static const u32 MoveNameDat = 118, MoveNameLines = 729;

    static u8 Read8(u32 address)
    {
        u8 v = 0;
        Process::Read8(address, v);
        return v;
    }

    static u16 Read16(u32 address)
    {
        u16 v = 0;
        Process::Read16(address, v);
        return v;
    }

    static u32 Read32(u32 address)
    {
        u32 v = 0;
        Process::Read32(address, v);
        return v;
    }

    static bool ReadMon(u32 address, BattleMon &mon)
    {
        if (address == 0 || !Process::CheckAddress(address, MEMPERM_READ)
            || !Process::CheckAddress(address + 0x300, MEMPERM_READ))
            return false;
        mon.address = address;
        mon.pokemonParam = Read32(address);
        mon.fakeParam = Read32(address + 4);
        if (mon.fakeParam != 0 && !Process::CheckAddress(mon.fakeParam, MEMPERM_READ))
            mon.fakeParam = 0;
        mon.species = Read16(address + MonSpecies);
        mon.maxHp = Read16(address + MonMaxHp);
        mon.hp = Read16(address + MonHp);
        mon.ability = Read16(address + MonAbility);
        for (u32 i = 0; i < 3; i++) mon.types[i] = Read8(address + 0x1E4 + i);
        for (u32 i = 0; i < 7; i++) mon.stages[i] = Read8(address + 0x1EA + i);
        mon.level = Read8(address + MonLevel);
        mon.partyIndex = Read8(address + MonPartyIndex);
        // Seen on the Thor while paralysed (Stun Spore): +0x28 = 0x61, the other slots 0xF8.
        mon.status = 0;
        for (u32 k = 0; k < 5 && mon.status == 0; k++)
            if ((Read8(address + 0x28 + k * 8) & 7) != 0)
                mon.status = (u8)(k + 1);
        // Each slot holds the Pokemon's own move (+0) and the move it has in this battle (+6):
        // Transform and Mimic change only the second (Ditto showed only "Transform" after it had
        // become Furfrou: Kichou, beta.13; seen on the Mac: +6 held the foe's moves at 5 PP, as
        // the game's own list). The battle moves are used whenever the first slot has one.
        const u32 at = Read16(address + MonMoves + 6) != 0 ? 6 : 0;
        for (u32 i = 0; i < 4; i++)
        {
            const u32 move = address + MonMoves + i * MoveStride + at;
            mon.moves[i] = Read16(move);
            mon.pp[i] = Read8(move + 2);
            mon.maxPp[i] = Read8(move + 3);
        }
        return true;
    }

    // Test only (`foemoves A B C D`): the wild foe's moves in battle (each foe record of
    // client 1), full PP. Teleport (100) makes it flee (BUG-HUNT C4), status moves test B5.
    std::string EditFoeMovesForTest(u32 sceneManager, const u16 *moves, u32 client)
    {
        // Test only (BUG-HUNT C4: a foe that flees with Teleport). The record read here is one
        // of two copies of each battler: the engine decides from another one (found 7 Dec in the
        // battle heap, same move block), so every copy of the foe's move block is patched. Each
        // slot (0x0E) holds the Pokemon's own move (+0: id, pp, max) and its move in this battle (+6).
        const BattleState state = ReadBattle(sceneManager);
        if (!state.valid)
            return "foemoves: not in a battle";
        const u32 BlockLen = 4 * MoveStride, HeapStart = 0x30000000, HeapEnd = 0x30080000;
        int records = 0, copies = 0;
        for (u32 r = 0; r < 6; r++)
        {
            const BattleMon &m = state.clients[client & 1][r];
            if (m.address == 0 || m.species == 0)
                continue;
            u8 block[BlockLen];
            // The plugin runs in the game's process: battle memory reads directly.
            std::memcpy(block, reinterpret_cast<const void *>(m.address + MonMoves), BlockLen);
            records++;
            static u8 chunk[0x1000 + BlockLen];
            for (u32 base = HeapStart; base < HeapEnd; base += 0x1000)
            {
                if (!Process::CheckAddress(base, MEMPERM_READ) || !Process::CheckAddress(base + 0x1000 + BlockLen - 1, MEMPERM_READ))
                    continue;
                std::memcpy(chunk, reinterpret_cast<const void *>(base), 0x1000 + BlockLen);
                for (u32 off = 0; off < 0x1000; off += 2)
                {
                    if (std::memcmp(chunk + off, block, BlockLen) != 0)
                        continue;
                    for (u32 i = 0; i < 4; i++)
                    {
                        const u32 at = base + off + i * MoveStride;
                        for (u32 half = 0; half < 2; half++)
                        {
                            Process::Write16(at + half * 6, moves[i]);
                            Process::Write8(at + half * 6 + 2, moves[i] ? 20 : 0);
                            Process::Write8(at + half * 6 + 3, moves[i] ? 20 : 0);
                        }
                    }
                    copies++;
                }
            }
        }
        return Utils::Format("foemoves: %d foe(s), %d cop%s set to %u %u %u %u", records, copies, copies == 1 ? "y" : "ies",
                             moves[0], moves[1], moves[2], moves[3]);
    }

    // Test only (`movelist`): the game's move list entries raw, our record's move block, and every
    // heap copy of the record's original moves (+6 of each slot) with its current moves.
    std::string MoveListDumpForTest(u32 sceneManager)
    {
        const BattleState state = ReadBattle(sceneManager);
        if (!state.valid) return "movelist: not in a battle";
        std::string out = Utils::Format("movelist: menu %d list %08X count %u", (int)state.menu, state.listAddress, state.listCount);
        for (u32 i = 0; i < 4 && state.listAddress && i < state.listCount; i++)
        {
            out += Utils::Format("\n  entry %u:", i);
            for (u32 b = 0; b < ListStride; b++) out += Utils::Format(" %02X", Read8(state.listAddress + ListFirst + i * ListStride + b));
        }
        const BattleMon &m = state.player;
        out += Utils::Format("\n  record %08X species %u:", m.address, m.species);
        for (u32 b = 0; b < 4 * MoveStride; b++) out += Utils::Format(" %02X", Read8(m.address + MonMoves + b));
        // Heap copies that share the record's original moves (slot +6).
        const u32 HeapStart = 0x30000000, HeapEnd = 0x30080000;
        u8 orig[6]; for (u32 b = 0; b < 6; b++) orig[b] = Read8(m.address + MonMoves + 6 + b);
        int shown = 0;
        static u8 chunk[0x1000 + 64];
        for (u32 base = HeapStart; base < HeapEnd && shown < 6; base += 0x1000)
        {
            if (!Process::CheckAddress(base, MEMPERM_READ) || !Process::CheckAddress(base + 0x1000 + 63, MEMPERM_READ)) continue;
            std::memcpy(chunk, reinterpret_cast<const void *>(base), 0x1000 + 64);
            for (u32 off = 0; off < 0x1000 && shown < 6; off += 2)
                if (std::memcmp(chunk + off, orig, 6) == 0 && base + off - 6 != m.address + MonMoves)
                {
                    const u32 at = base + off - 6;
                    out += Utils::Format("\n  copy %08X:", at);
                    for (u32 b = 0; b < 4 * MoveStride; b++) out += Utils::Format(" %02X", Read8(at + b));
                    shown++;
                }
        }
        return out;
    }

    BattleState ReadBattle(u32 sceneManager)
    {
        BattleState state;
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        const u32 module = scene ? CroModuleOf(Read32(scene)) : 0;
        if (module == 0 || CroModuleName(module) != "Battle")
            return state;
        state.module = module;

        const u32 view = Read32(scene + SceneView);
        state.debugScene = scene;
        state.debugManager = manager;
        state.debugView = view;
        state.debugViewVt = view ? Read32(view) - module : 0;
        u32 pokecon = 0;
        bool demo = false;
        if (view != 0 && Read32(view) == module + VtView)
            pokecon = Read32(view + ViewPokeCon);
        else if (view != 0 && Process::CheckAddress(view + DemoViewMons + 8, MEMPERM_READ))
        {
            // The catch tutorial (Kukui on Route 1): its view is another class with no poke
            // container; it holds the two battlers directly at +0x348 (Kukui's Pokemon) and +0x34C
            // (the wild one) (found from a heap dump, 28 Nov). No menus there: plates only.
            BattleMon mine, foe;
            if (ReadMon(Read32(view + DemoViewMons), mine) && ReadMon(Read32(view + DemoViewMons + 4), foe)
                && mine.species >= 1 && mine.species <= 807 && foe.species >= 1 && foe.species <= 807
                && mine.level >= 1 && mine.level <= 100 && foe.level >= 1 && foe.level <= 100
                && mine.maxHp != 0 && mine.hp <= mine.maxHp && foe.maxHp != 0 && foe.hp <= foe.maxHp)
            {
                demo = true;
                state.clients[0][0] = mine;
                state.clients[1][0] = foe;
                state.partyCount[0] = state.partyCount[1] = 1;
                state.player = mine;
                state.opponent = foe;
                state.party[0] = mine;
                state.kind = BattleKind::Wild;
                state.valid = true;
                state.debugViewOff = 0x40000000 | DemoViewMons;
            }
        }
        state.debugScene = scene;
        state.debugManager = manager;
        state.debugView = view;
        state.debugViewVt = view ? Read32(view) - module : 0;
        if (demo)
            return state;
        state.debugPokecon = pokecon;
        if (pokecon == 0)
            return state;

        // Static path: Battle+0x3E0FC view ctor, +0x93D98 type getter,
        // +0xF440 format copy, +0x92C84 Run refusal classifier.
        // No message-ID heuristic: that work remains stale during Run refusal.
        const u32 context = Read32(view + 4);
        const u32 setup = context && Process::CheckAddress(context + 0x0C, MEMPERM_READ)
                          ? Read32(context + 0x0C) : 0;
        if (setup && Process::CheckAddress(setup, MEMPERM_READ)
            && Process::CheckAddress(setup + 1, MEMPERM_READ))
        {
            if (Process::Read8(setup, state.battleType) && Process::Read8(setup + 1, state.battleFormat))
                state.kind = DecodeBattleKind(state.battleType, state.battleFormat);
        }

        for (u32 client = 0; client < 4; client++)
        {
            const u32 party = pokecon + PokeConParty + client * PartyStride;
            const u8 count = Read8(party + 0x18);
            if (count > 6) continue;
            state.partyCount[client] = count;
            for (u32 slot = 0; slot < count; slot++)
                ReadMon(Read32(party + slot * 4), state.clients[client][slot]);
        }
        state.player = state.clients[0][0];
        state.opponent = state.clients[1][0];
        for (u32 slot = 0; slot < 6; slot++) state.party[slot] = state.clients[0][slot];
        state.valid = state.player.address != 0 && state.opponent.address != 0;

        for (u32 i = 0; i < ManagerSlots; i++)
        {
            const u32 object = Read32(manager + i * 4);
            if (object == 0)
                break;
            state.menuObject = object;
            if (Read32(object) == module + VtBusy)
                state.wordSet = Read32(object + BusyWordSet);
        }
        const u32 top = state.menuObject;
        const u32 vtable = top ? Read32(top) : 0;
        const u32 vtModule = CroModuleOf(vtable);
        const std::string vtModuleName = vtModule == module ? "Battle" : CroModuleName(vtModule);
        state.menuVtable = vtModule ? vtable - vtModule : vtable;

        if (top == scene || (vtModuleName == "Battle" && state.menuVtable == VtBusy))
            state.menu = BattleMenu::None;
        else if (vtModuleName == "Battle" && state.menuVtable == VtMenuCommand)
        {
            state.menu = BattleMenu::Command;
            state.cursor = Read8(top + CommandCursor);
            state.listCount = 4;
        }
        else if (vtModuleName == "Battle" && state.menuVtable == VtMenuTarget)
            state.menu = BattleMenu::Target;
        else if (vtModuleName == "Battle" && state.menuVtable == VtMenuMoves)
        {
            state.menu = BattleMenu::Moves;
            state.listCount = Read8(top + ListCount);
            state.listAddress = top;
            state.cursor = Read8(top + ListCursor);
            u16 listed[4] = {};
            for (u32 i = 0; i < 4 && i < state.listCount; i++)
            {
                const u32 entry = top + ListFirst + i * ListStride;
                listed[i] = Read16(entry);
                state.listedMoves[i] = listed[i];
                state.moveEffect[i] = Read8(entry + 2);
                state.moveType[i] = Read8(entry + 0x15);
                // The game fills +8 with the slot's Z-Move (Inferno Overdrive for Flare Blitz with
                // Firium Z, the move itself for a status move) and leaves it 0 when it has none.
                if (Read16(entry + 8) != 0) state.listZ |= (u8)(1u << i);
            }
            // Doubles: the game asks each of our two active Pokémon in turn, and the list is
            // the one being asked (its move IDs at entry +0). The first record is not always
            // it: take the active Pokémon whose moves are the ones listed (the HD list showed
            // Decidueye's moves while Blastoise was choosing).
            const auto same = [&](const BattleMon &m) {
                if (!m.address) return false;
                for (u32 i = 0; i < 4 && i < state.listCount; i++)
                    if (m.moves[i] != listed[i]) return false;
                return state.listCount > 0;
            };
            if (!same(state.player))
                for (u32 r = 1; r < 6; r++)
                    if (same(state.clients[0][r]) && LiveBattleRecord(state.clients[0][r]))
                    {
                        state.player = state.clients[0][r];
                        state.choosing = (u8)r;
                        break;
                    }
        }
        else if (vtModule == 0 && vtable == VtPokeList)
        {
            state.menu = BattleMenu::Pokemon;
            const u32 param = Read32(top + PokeListParam);
            if (param != 0 && Read32(param) == VtPokeListParam)
            {
                state.listCount = Read8(param + ParamCount);
                state.cursor = Read8(param + ParamCursor);
            }
        }
        else if (vtModuleName == "Battle" && state.menuVtable == VtPokemonPage)
            state.menu = BattleMenu::PokemonPage;
        else if (vtModuleName == "Battle" && state.menuVtable == VtQuestion && Read32(top + QuestionCount) == 2)
        {
            state.menu = BattleMenu::Question;
            state.questionCursor = (u8)Read32(top + QuestionCursor);
            state.listCount = 2;
            const u32 work = Read32(view + ViewMessage);
            if (work != 0 && Process::CheckAddress(work + MessageId, MEMPERM_READ))
                state.question = Read16(work + MessageId);
        }
        else if (vtModuleName == "Bag" && state.menuVtable == VtBagFrame)
        {
            state.menu = BattleMenu::Bag;
            state.bagItemPage = Read8(top + BagFrameListShown) == 0;
            const u32 link = Read32(top + BagChildLink);
            const u32 child = link ? link - 4 : 0;
            if (child != 0 && Read32(child) == vtModule + VtBagChild)
            {
                state.bagPocket = Read8(child + BagPocket);
                const u32 bagView = Read32(child + BagView);
                const u32 list = bagView != 0 && Read32(bagView) == VtBagView ? Read32(bagView + BagViewList) : 0;
                if (list != 0)
                {
                    state.listCount = Read8(list + ItemListCount);
                    state.cursor = Read8(list + ItemListCursor);
                }
                state.bagPick = Read8(child + BagChildPick) != 0;

                // The open pocket's own list; trusted only if it has as many
                // entries as the game's list shows.
                const u32 pockets = Read32(child + BagChildPockets);
                if (state.bagPocket < BattlePockets && pockets != 0
                    && Process::CheckAddress(pockets + PocketsFirst + BattlePockets * PocketStride, MEMPERM_READ))
                {
                    const u32 entry = pockets + PocketsFirst + state.bagPocket * PocketStride;
                    // The count byte alone: the bytes above it hold the place
                    // the game remembers, not the count (see PocketStride).
                    const u32 items = Read32(entry), count = Read8(entry + 4);
                    if (count <= MaxBagItems && count == state.listCount
                        && (count == 0 || Process::CheckAddress(items + count * 4 - 1, MEMPERM_READ)))
                    {
                        for (u32 i = 0; i < count; i++)
                        {
                            const BagSlot slot = DecodeBagSlot(Read32(items + i * 4));
                            state.bagItems[i].item = slot.item;
                            state.bagItems[i].count = slot.count;
                        }
                        state.bagItemCount = (u8)count;
                    }
                }

                const u32 work = Read32(child + BagChildWork);
                if (work != 0 && Read32(work) == vtModule + VtBagWork)
                {
                    state.bagPageIndex = Read8(work + WorkPageIndex);
                    const u32 party = Read32(work + WorkParty);
                    if (party != 0 && Read32(party) == vtModule + VtBagParty)
                    {
                        const u8 cursor = Read8(party + PartyCursor);
                        state.bagPickCursor = cursor < 6 ? cursor : 0xFF;
                    }
                }
            }
        }
        else
            state.menu = BattleMenu::Other;
        return state;
    }

    std::string MoveName(const BattleState &state, u16 move)
    {
        if (state.wordSet == 0 || move == 0 || move >= MoveNameLines
            || !Process::CheckAddress(state.wordSet, MEMPERM_READ))
            return "";
        const u32 loader = Read32(state.wordSet + WordSetLoader);
        if (loader == 0 || !Process::CheckAddress(loader, MEMPERM_READ))
            return "";
        const u32 count = Read32(loader + LoaderCount), entries = Read32(loader + LoaderEntries);
        if (count > 16 || entries == 0 || !Process::CheckAddress(entries, MEMPERM_READ))
            return "";
        for (u32 i = 0; i < count; i++)
        {
            const u32 entry = entries + i * LoaderStride;
            if (Read32(entry + EntryDat) != MoveNameDat)
                continue;
            // Loaded from the loader's buffer, so the MsgData's own dat field is 0.
            const u32 msg = Read32(entry + EntryMsg);
            const u32 header = Read32(msg + 0x14);
            if (header == 0 || Read16(header + 2) != MoveNameLines)
                return "";
            return MsgLine(msg, 0, move);
        }
        return "";
    }

    static std::string DescribeMon(const char *who, const BattleMon &mon, u8 count)
    {
        std::string out = Utils::Format("%s %08lX sp %u L%u hp %u/%u st %u ab %u party %u moves", who, mon.address,
                                        mon.species, mon.level, mon.hp, mon.maxHp, (unsigned)mon.status, mon.ability, count);
        for (u32 i = 0; i < 4; i++)
            out += Utils::Format(" %u:%u/%u", mon.moves[i], mon.pp[i], mon.maxPp[i]);
        out += Utils::Format(" param %08lX", mon.pokemonParam);
        return out;
    }

    std::string DescribeBattle(const BattleState &state)
    {
        if (state.module == 0)
            return "battle: not in a battle";
        const std::string viewNote = state.debugViewOff ? Utils::Format(" (view found at %lX)", state.debugViewOff) : std::string();
        if (!state.valid)
        {
            std::string out = Utils::Format("battle: Battle module at %08lX, objects not found (scene %08lX scene-vt %08lX view %08lX view-vt +%lX want +%lX pokecon %08lX)",
                                            state.module, state.debugScene, state.debugScene ? Read32(state.debugScene) - state.module : 0,
                                            state.debugView, state.debugViewVt, VtView, state.debugPokecon);
            if (state.debugView)
            {
                const u32 pc = Read32(state.debugView + ViewPokeCon);
                out += Utils::Format(" view+D0=%08lX", pc);
                for (u32 client = 0; pc && client < 4; client++)
                {
                    const u32 party = pc + PokeConParty + client * PartyStride;
                    const u32 mon = Read32(party);
                    out += Utils::Format(" c%lu n%u mon %08lX sp %u lv %u hp %u/%u", client, (unsigned)Read8(party + 0x18), mon,
                                         mon ? (unsigned)Read16(mon + MonSpecies) : 0, mon ? (unsigned)Read8(mon + MonLevel) : 0,
                                         mon ? (unsigned)Read16(mon + MonHp) : 0, mon ? (unsigned)Read16(mon + MonMaxHp) : 0);
                }
            }
            for (u32 i = 0; i < ManagerSlots; i++)
            {
                const u32 object = state.debugManager ? Read32(state.debugManager + i * 4) : 0;
                if (object == 0) break;
                const u32 vt = Read32(object);
                out += Utils::Format(" slot%lu=%08lX vt %08lX(+%lX)", i, object, vt, vt - state.module);
            }
            return out;
        }

        static const char *const menus[] = {"none", "command", "moves", "pokemon", "bag", "other", "pokemon page",
                                            "question", "target"};
        std::string out = Utils::Format("battle: menu %s (%08lX vt %08lX)", menus[(int)state.menu],
                                        state.menuObject, state.menuVtable);
        out += viewNote;
        out += Utils::Format(" rules type %u format %u kind %u", state.battleType, state.battleFormat,
                             (unsigned)state.kind);
        if (state.menu != BattleMenu::None && state.menu != BattleMenu::Other)
            out += Utils::Format(" cursor %u of %u", state.cursor, state.listCount);
        if (state.menu == BattleMenu::Bag)
        {
            out += Utils::Format(" pocket %u%s", state.bagPocket, state.bagItemPage ? " item page" : "");
            if (state.bagItemPage)
                out += Utils::Format(" (item %u)", state.bagPageIndex);
            if (state.bagPick)
                out += Utils::Format(" pick, cursor %u", state.bagPickCursor);
            out += " [";
            for (u32 i = 0; i < state.bagItemCount; i++)
                out += Utils::Format(i ? " %u x%u" : "%u x%u", state.bagItems[i].item, state.bagItems[i].count);
            out += "]";
        }
        if (state.menu == BattleMenu::Question)
            out += Utils::Format(" message 0x%X", state.question);
        if (state.menu == BattleMenu::Moves)
        {
            out += " [type/eff";
            for (u32 i = 0; i < state.listCount && i < 4; i++)
                out += Utils::Format(" %u/%u", state.moveType[i], state.moveEffect[i]);
            out += "]";
        }
        out += "\n  " + DescribeMon("player", state.player, state.partyCount[0]);
        out += "\n  " + DescribeMon("opponent", state.opponent, state.partyCount[1]);
        out += "\n  battle order (slot:party index/species hp):";
        for (u32 i = 0; i < 6 && i < state.partyCount[0]; i++)
            out += Utils::Format(" %lu:%u/%u %u/%u", i, state.party[i].partyIndex, state.party[i].species,
                                 state.party[i].hp, state.party[i].maxHp);
        std::string names;
        for (u32 i = 0; i < 4; i++)
            if (state.player.moves[i] != 0)
                names += (names.empty() ? "" : ", ") + MoveName(state, state.player.moves[i]);
        out += "\n  player move names: " + (names.empty() ? std::string("(none)") : names);
        return out;
    }

    std::string MemoryMap(void)
    {
        std::string out = "memmap:";
        u32 address = 0x00100000;
        while (address < 0x40000000)
        {
            MemInfo info = {};
            PageInfo page = {};
            if (R_FAILED(svcQueryMemory(&info, &page, address)) || info.size == 0)
                break;
            if (info.state != MEMSTATE_FREE && (info.perm & MEMPERM_READ) != 0)
                out += Utils::Format(" %08lX-%08lX/%lX", info.base_addr, info.base_addr + info.size, info.perm);
            address = info.base_addr + info.size;
        }
        return out;
    }

    std::string DumpMemory(u32 address, u32 size, const std::string &name)
    {
        File file;
        const std::string path = "/usum-dump-" + name + ".bin";
        if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE) != File::SUCCESS)
            return "dump: can't open " + path;

        std::vector<u8> zeros(0x1000, 0);
        u32 written = 0;
        for (u32 at = address; at < address + size; at += 0x1000)
        {
            const u32 chunk = address + size - at < 0x1000 ? address + size - at : 0x1000;
            if (Process::CheckAddress(at, MEMPERM_READ))
            {
                file.Write((const void *)at, chunk);
                written += chunk;
            }
            else
                file.Write(zeros.data(), chunk);
        }
        file.Close();
        return Utils::Format("dump %s: %08lX+%lX (%lX readable)", name.c_str(), address, size, written);
    }
}
