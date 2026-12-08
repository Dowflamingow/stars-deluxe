#include "Party.hpp"

#include <cstring>

#include <3ds.h>
#include <CTRPluginFramework.hpp>

#include "Scene.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // USUM v1.2, main image. Found and checked as described in
    // docs/RE3-party-bag.md.
    static const u32 GameManagerGlobal = 0x6A59C4;  // GameSys::GameManager*
    static const u32 ManagerGameData   = 0x24;      // -> GameSys::GameData
    static const u32 GameDataSaveData  = 0x04;      // -> Savedata::SaveData
    static const u32 GameDataParty     = 0x0C;      // -> pml::PokeParty (player)
    static const u32 VtSaveData        = 0x64F4A0;
    static const u32 VtMyItem          = 0x64F3C4;
    static const u32 VtPokemonParam    = 0x649374;

    // Party screen (scene vtable 0x647FCC): App::PokeList::StaticWork at
    // scene +0xA8 (vtable 0x647F9C; also the battle Pokémon list's param,
    // docs/RE1-battle.md). +8 -> {pml::PokeParty*, ...}; display order u8[6]
    // at +0x53.
    // The after-catch "swap from your party" picker (scene vtable 0x648394) is the same PokeList
    // app with its StaticWork at the same +0xA8 (seen on the Mac, 7 Dec).
    static const u32 VtPartyScene = 0x647FCC, VtStaticWork = 0x647F9C, VtPickScene = 0x648394;
    static const u32 SceneStaticWork = 0xA8, StaticWorkPartyRef = 0x08, StaticWorkOrder = 0x53;
    static const u32 StaticWorkCursor = 0x52;   // u8 screen position (docs/OFFSETS.md)

    // Bag scene (vtable 0x6488C8, field Bag and the Party screen's Restore):
    // +0x88 -> its item list. Found by diffing heap dumps at three cursor
    // positions (docs/OFFSETS.md).
    static const u32 VtBagScene = 0x6488C8, BagSceneList = 0x88;
    static const u32 ListCount = 0x0C, ListRows = 0x14, ListRow = 0x18, ListScroll = 0x1C;

    // Move teaching (WazaOshie CRO object on the scene stack, as in battle,
    // docs/MOVE-LEARN.md): +0xB0 -> param {u8 +1, u16 new move +8}, +0xB5
    // u8 1 while one move's page is up.
    static const u32 VtWaza = 0x76D0, WazaParam = 0xB0, WazaPage = 0xB5;
    static const u32 WazaPokeId = 0x01, WazaMove = 0x08, ManagerSlots = 8;
    static const u16 MoveCount = 729;

    // Summary (Status scene, a CRO): +0x58 -> WordSet loader, +0x10 -> entries
    // {buffer, size, u32 dat, MsgData*} (as the battle's, docs/OFFSETS.md).
    static const u32 StatusLoader = 0x58, LoaderEntries = 0x10, LoaderStride = 0x10;
    static const u32 EntryDat = 0x08, EntryMsg = 0x0C;

    // pml::PokeParty: 6 PokemonParam pointers, u8 count at +0x18.
    static const u32 PartyCount = 0x18;
    // PokemonParam: +4 core data (0xE8), +8 party stats (0x1C).
    static const u32 ParamCore = 0x04, ParamCalc = 0x08;

    // Savedata::MyItem at SaveData +8: pocket pointer table at +0xE2C.
    static const u32 SaveDataMyItem = 0x08, MyItemPockets = 0xE2C;
    static const u16 PocketCapacity[(int)Pocket::Count] = {60, 427, 108, 67, 198, 35, 11};

    // Resident message files (docs/RE2-text.md).
    static const u32 SpeciesMsgGlobal = 0x671088;   // MsgData* (file 60)
    static const u32 MsgCacheTable = 0x6A7368;      // 8 x {.., +8 u16 dat, +0xC MsgData*}
    static const u32 VtMsgData = 0x64B104;
    static const u32 SpeciesDat = 60, ItemDat = 42;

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

    static bool Readable(u32 address, u32 size)
    {
        return address != 0 && Process::CheckAddress(address, MEMPERM_READ)
               && Process::CheckAddress(address + size - 1, MEMPERM_READ);
    }

    static bool ReadBytes(u32 address, u8 *out, u32 size)
    {
        if (!Readable(address, size))
            return false;
        for (u32 i = 0; i < size; i += 4)
        {
            const u32 v = Read32(address + i);
            for (u32 k = 0; k < 4 && i + k < size; k++)
                out[i + k] = (u8)(v >> (k * 8));
        }
        return true;
    }

    static u32 GameData(void)
    {
        const u32 manager = Read32(GameManagerGlobal);
        const u32 data = Readable(manager, ManagerGameData + 4) ? Read32(manager + ManagerGameData) : 0;
        return Readable(data, 0x14) ? data : 0;
    }

    // Fills state.order from the Party screen's work object if that screen
    // is up and the object refers to this party.
    static void ReadPartyScreen(u32 sceneManager, PartyState &state)
    {
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (scene == 0 || (Read32(scene) != VtPartyScene && Read32(scene) != VtPickScene))
            return;
        const u32 work = Read32(scene + SceneStaticWork);
        if (!Readable(work, 0x60) || Read32(work) != VtStaticWork
            || Read32(Read32(work + StaticWorkPartyRef)) != state.party)
            return;
        u8 order[6];
        u32 seen = 0;
        for (u32 i = 0; i < state.count; i++)
        {
            order[i] = Read8(work + StaticWorkOrder + i);
            if (order[i] >= state.count || (seen & (1u << order[i])))
                return;
            seen |= 1u << order[i];
        }
        for (u32 i = 0; i < state.count; i++)
            state.order[i] = order[i];
        state.partyScreen = true;
        const u8 cursor = Read8(work + StaticWorkCursor);
        state.screenCursor = cursor < state.count ? (s8)cursor : -1;
    }

    Pk7 ReadPokemonParam(u32 param)
    {
        if (!Readable(param, 0x10) || Read32(param) != VtPokemonParam)
            return Pk7();
        u8 core[Pk7CoreSize], calc[Pk7CalcSize];
        if (!ReadBytes(Read32(param + ParamCore), core, Pk7CoreSize))
            return Pk7();
        const bool haveCalc = ReadBytes(Read32(param + ParamCalc), calc, Pk7CalcSize);
        return DecodePk7(core, haveCalc ? calc : nullptr);
    }

    int PartyGameCursor(u32 sceneManager)
    {
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (scene == 0 || (Read32(scene) != VtPartyScene && Read32(scene) != VtPickScene))
            return -1;
        const u32 work = Read32(scene + SceneStaticWork);
        if (!Readable(work, 0x60) || Read32(work) != VtStaticWork)
            return -1;
        const u8 cursor = Read8(work + StaticWorkCursor);
        return cursor < 6 ? cursor : -1;
    }

    PartyState ReadParty(u32 sceneManager)
    {
        PartyState state;
        const u32 data = GameData();
        if (data == 0 || Read32(Read32(data + GameDataSaveData)) != VtSaveData)
            return state;
        const u32 party = Read32(data + GameDataParty);
        if (!Readable(party, 0x1C))
            return state;
        state.party = party;
        state.count = Read8(party + PartyCount);
        if (state.count > 6)
            return state;

        for (u32 i = 0; i < state.count; i++)
        {
            PartySlot &slot = state.slots[i];
            const u32 param = Read32(party + i * 4);
            if (!Readable(param, 0x10) || Read32(param) != VtPokemonParam)
                continue;
            slot.address = param;
            slot.mon = ReadPokemonParam(param);
        }
        state.valid = true;
        ReadPartyScreen(sceneManager, state);
        return state;
    }

    BagState ReadBag(void)
    {
        BagState state;
        const u32 data = GameData();
        const u32 save = data ? Read32(data + GameDataSaveData) : 0;
        if (!Readable(save, SaveDataMyItem + MyItemPockets + 0x20) || Read32(save) != VtSaveData)
            return state;
        const u32 myItem = save + SaveDataMyItem;
        if (Read32(myItem) != VtMyItem)
            return state;
        state.myItem = myItem;

        // Each pocket must lie inside MyItem's item area (+4 .. +0xE2C).
        for (u32 p = 0; p < (u32)Pocket::Count; p++)
        {
            const u32 first = Read32(myItem + MyItemPockets + p * 4);
            if (first < myItem + 4 || first + PocketCapacity[p] * 4 > myItem + MyItemPockets)
                return state;
            state.pocket[p] = first;
            state.capacity[p] = PocketCapacity[p];
        }
        state.valid = true;
        return state;
    }

    BagSlot ReadBagSlot(const BagState &bag, Pocket pocket, u32 index)
    {
        const u32 p = (u32)pocket;
        if (!bag.valid || p >= (u32)Pocket::Count || index >= bag.capacity[p])
            return BagSlot();
        return DecodeBagSlot(Read32(bag.pocket[p] + index * 4));
    }

    const char *PocketName(Pocket pocket)
    {
        static const char *const names[] = {"Medicine", "Items", "TMs", "Berries", "Key Items", "Z-Crystals",
                                            "Rotom Powers"};
        return (u32)pocket < (u32)Pocket::Count ? names[(u32)pocket] : "?";
    }

    // One line of a full-load MsgData, checked as docs/RE2-text.md proposes.
    // `lines` (if not 0) is the line count the file must have.
    std::string MsgLine(u32 msg, u32 dat, u32 line, u32 lines)
    {
        if (!Readable(msg, 0x30) || Read32(msg) != VtMsgData || Read8(msg + 0x08) != 1 || Read32(msg + 0x0C) != dat)
            return "";
        const u32 header = Read32(msg + 0x14), section = Read32(msg + 0x18);
        if (!Readable(header, 4) || !Readable(section, 4) || line >= Read16(header + 2)
            || (lines != 0 && Read16(header + 2) != lines))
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

    std::string SpeciesName(u16 species)
    {
        // Form 0 of a species is on line `species` (0x31D290).
        return MsgLine(Read32(SpeciesMsgGlobal), SpeciesDat, species);
    }

    std::string ItemName(u16 item)
    {
        for (u32 i = 0; i < 8; i++)
        {
            const u32 slot = MsgCacheTable + i * 0x10;
            if (Read16(slot + 0x08) == ItemDat)
                return MsgLine(Read32(slot + 0x0C), ItemDat, item);
        }
        return "";
    }

    BagListState ReadBagList(u32 sceneManager)
    {
        BagListState state;
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (!Readable(scene, BagSceneList + 4) || Read32(scene) != VtBagScene)
            return state;
        const u32 list = Read32(scene + BagSceneList);
        if (!Readable(list, ListScroll + 4))
            return state;
        state.count = Read32(list + ListCount);
        state.rows = Read32(list + ListRows);
        state.row = Read32(list + ListRow);
        const u32 bits = Read32(list + ListScroll);
        std::memcpy(&state.scroll, &bits, 4);
        state.valid = state.count <= 427 && state.rows >= 1 && state.rows <= 10 && state.row < state.rows
                      && state.scroll >= 0 && state.scroll <= 427;
        return state;
    }

    TeachScreenState ReadTeachScreen(u32 sceneManager)
    {
        TeachScreenState state;
        const u32 manager = Read32(sceneManager);
        if (!Readable(manager, ManagerSlots * 4))
            return state;
        for (u32 i = 0; i < ManagerSlots; i++)
        {
            const u32 object = Read32(manager + i * 4);
            if (!Readable(object, WazaPage + 1))
                break;
            const u32 vtable = Read32(object);
            const u32 module = CroModuleOf(vtable);
            if (module == 0 || vtable != module + VtWaza || CroModuleName(module) != "WazaOshie")
                continue;
            const u32 param = Read32(object + WazaParam);
            if (!Readable(param, WazaMove + 2))
                return state;
            state.newMove = Read16(param + WazaMove);
            state.pokeId = Read8(param + WazaPokeId);
            state.confirm = Read8(object + WazaPage) == 1;
            state.valid = state.newMove != 0 && state.newMove < MoveCount;
            return state;
        }
        return state;
    }

    // The Pokémon the Status scene shows: scene +0x4C -> +0x58, a PokemonParam (found with
    // `statusscan` on the Battle Tree's pick screen; it follows Up / Down). 0 if none.
    u32 StatusShownParam(u32 sceneManager)
    {
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (scene == 0 || !Readable(scene + 0x4C, 4) || SceneModule(sceneManager) != "Status") return 0;
        const u32 holder = Read32(scene + 0x4C);
        if (holder < 0x08000000 || holder >= 0x40000000 || !Readable(holder + 0x58, 4)) return 0;
        const u32 param = Read32(holder + 0x58);
        if (param < 0x08000000 || param >= 0x40000000 || !Readable(param, 4) || Read32(param) != 0x00649374) return 0;
        return param;
    }

    // Debug (`statusscan`): words in the Status scene object that point at a PokemonParam
    // (vtable 0x649374), directly or through one more pointer.
    std::string StatusParamScan(u32 sceneManager)
    {
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (scene == 0 || SceneModule(sceneManager) != "Status") return "statusscan: not in Status";
        std::string out = Utils::Format("statusscan: scene %08lX", scene);
        int found = 0;
        for (u32 off = 0; off < 0x1000 && found < 24; off += 4)
        {
            if (!Readable(scene + off, 4)) break;
            const u32 p = Read32(scene + off);
            if (p < 0x08000000 || p >= 0x40000000 || !Readable(p, 4)) continue;
            if (Read32(p) == 0x00649374)
            {
                const Pk7 m = ReadPokemonParam(p);
                out += Utils::Format(" | +%lX -> param %08lX species %u lv %u hp %u/%u calc %d", off, p, m.species, m.level, m.hp, m.maxHp, (int)m.calcValid);
                found++; continue;
            }
            for (u32 o2 = 0; o2 < 0x400 && found < 24; o2 += 4)
            {
                if (!Readable(p + o2, 4)) break;
                const u32 q = Read32(p + o2);
                if (q >= 0x08000000 && q < 0x40000000 && Readable(q, 4) && Read32(q) == 0x00649374)
                {
                    const Pk7 m = ReadPokemonParam(q);
                    out += Utils::Format(" | +%lX +%lX -> param %08lX species %u lv %u hp %u/%u calc %d", off, o2, q, m.species, m.level, m.hp, m.maxHp, (int)m.calcValid);
                    found++;
                }
            }
        }
        return out;
    }

    u32 SummaryWordLoader(u32 sceneManager)
    {
        const u32 manager = Read32(sceneManager);
        const u32 scene = manager ? Read32(manager) : 0;
        if (!Readable(scene, StatusLoader + 4) || SceneModule(sceneManager) != "Status")
            return 0;
        const u32 loader = Read32(scene + StatusLoader);
        return Readable(loader, LoaderEntries + 4) && Readable(Read32(loader + LoaderEntries), 4) ? loader : 0;
    }

    std::string LoaderText(u32 loader, u32 dat, u32 line)
    {
        // Line counts of the English files (docs/RE2-text.md); a file with
        // another count is not used.
        const u32 lines = dat == SummaryMoveDat ? 729 : dat == SummaryAbilityDat ? 234 : dat == SummaryNatureDat ? 26 : 0;
        if (loader == 0 || lines == 0 || line >= lines)
            return "";
        const u32 entries = Read32(loader + LoaderEntries);
        for (u32 i = 0; i < 4; i++)
        {
            const u32 entry = entries + i * LoaderStride;
            if (!Readable(entry, LoaderStride) || Read32(entry + EntryDat) != dat)
                continue;
            // Loaded from the loader's buffer, so the MsgData's own dat field is 0.
            return MsgLine(Read32(entry + EntryMsg), 0, line, lines);
        }
        return "";
    }

    static std::string Named(const std::string &name, u32 id)
    {
        return name.empty() ? Utils::Format("#%lu", id) : Utils::Format("%s(%lu)", name.c_str(), id);
    }

    std::string EditPartyItemForTest(u32 sceneManager, u32 slot, u16 item)
    {
        const PartyState state = ReadParty(sceneManager);
        if (!state.valid || slot < 1 || slot > state.count || state.slots[slot - 1].address == 0)
            return "partyitem: no such party slot";
        const u32 coreAt = Read32(state.slots[slot - 1].address + ParamCore);
        u8 core[Pk7CoreSize];
        if (!ReadBytes(coreAt, core, Pk7CoreSize) || !EditPk7ItemForTest(core, item))
            return "partyitem: data does not check out";
        for (u32 i = 0; i < Pk7CoreSize; i += 4)
            if (!Process::Write32(coreAt + i, (u32)core[i] | (u32)core[i + 1] << 8 | (u32)core[i + 2] << 16 | (u32)core[i + 3] << 24))
                return "partyitem: write failed";
        return Utils::Format("partyitem: slot %lu holds %u", slot, item);
    }

    std::string EditPartyHpForTest(u32 sceneManager, u32 slot, u16 hp)
    {
        const PartyState state = ReadParty(sceneManager);
        if (!state.valid || slot < 1 || slot > state.count || state.slots[slot - 1].address == 0)
            return "partyhp: no such party slot";
        const u32 param = state.slots[slot - 1].address;
        const u32 coreAt = Read32(param + ParamCore), calcAt = Read32(param + ParamCalc);
        u8 core[Pk7CoreSize], calc[Pk7CalcSize];
        if (!ReadBytes(coreAt, core, Pk7CoreSize) || !ReadBytes(calcAt, calc, Pk7CalcSize)
            || !EditPk7HpForTest(core, calc, hp))
            return "partyhp: data does not check out";
        for (u32 i = 0; i < Pk7CalcSize; i += 4)
            if (!Process::Write32(calcAt + i, (u32)calc[i] | (u32)calc[i + 1] << 8 | (u32)calc[i + 2] << 16 | (u32)calc[i + 3] << 24))
                return "partyhp: write failed";
        return Utils::Format("partyhp: slot %lu hp %u", slot, hp);
    }

    std::string EditPartyFormForTest(u32 sceneManager, u32 slot, u8 form)
    {
        const PartyState state = ReadParty(sceneManager);
        if (!state.valid || slot < 1 || slot > state.count || state.slots[slot - 1].address == 0)
            return "partyform: no such party slot";
        const u32 coreAt = Read32(state.slots[slot - 1].address + ParamCore);
        u8 core[Pk7CoreSize];
        if (!ReadBytes(coreAt, core, Pk7CoreSize) || !EditPk7FormForTest(core, form))
            return "partyform: data does not check out";
        for (u32 i = 0; i < Pk7CoreSize; i += 4)
            if (!Process::Write32(coreAt + i, (u32)core[i] | (u32)core[i + 1] << 8 | (u32)core[i + 2] << 16 | (u32)core[i + 3] << 24))
                return "partyform: write failed";
        return Utils::Format("partyform: slot %lu form %u", slot, form);
    }

    std::string BagPutForTest(u32 pocket, u16 item, u16 count)
    {
        const BagState bag = ReadBag();
        if (!bag.valid || pocket >= (u32)Pocket::Count)
            return "bagput: no bag or no such pocket";
        for (u32 i = 0; i < bag.capacity[pocket]; i++)
        {
            const BagSlot slot = ReadBagSlot(bag, (Pocket)pocket, i);
            if (slot.item != 0 && slot.item != item)
                continue;
            const u32 word = (u32)(item & 0x3FF) | (u32)(count & 0x3FF) << 10 | (u32)(slot.freeSpace & 0x3FF) << 20;
            if (!Process::Write32(bag.pocket[pocket] + i * 4, word))
                return "bagput: write failed";
            return Utils::Format("bagput: pocket %lu slot %lu item %u x%u", pocket, i, item, count);
        }
        return "bagput: pocket full";
    }

    std::string ItemNamesForTest(u16 from, u16 to)
    {
        std::string out = "itemnames:";
        for (u32 id = from; id <= to && id < 1024; id++)
            out += Utils::Format(" %lu=", id) + ItemName((u16)id);
        return out;
    }

    std::string EditPartyMovesForTest(u32 sceneManager, u32 slot, const u16 *moves, const u8 *pp)
    {
        const PartyState state = ReadParty(sceneManager);
        if (!state.valid || slot < 1 || slot > state.count || state.slots[slot - 1].address == 0)
            return "partymoves: no such party slot";
        const u32 coreAt = Read32(state.slots[slot - 1].address + ParamCore);
        u8 core[Pk7CoreSize];
        if (!ReadBytes(coreAt, core, Pk7CoreSize) || !EditPk7MovesForTest(core, moves, pp))
            return "partymoves: data does not check out";
        for (u32 i = 0; i < Pk7CoreSize; i += 4)
            if (!Process::Write32(coreAt + i, (u32)core[i] | (u32)core[i + 1] << 8 | (u32)core[i + 2] << 16 | (u32)core[i + 3] << 24))
                return "partymoves: write failed";
        return Utils::Format("partymoves: slot %lu moves %u %u %u %u", slot, moves[0], moves[1], moves[2], moves[3]);
    }

    std::string EditPartyMonForTest(u32 sceneManager, u32 slot, u16 species, u8 level, u32 exp, const char *name, u16 ability)
    {
        const PartyState state = ReadParty(sceneManager);
        if (!state.valid || slot < 1 || slot > state.count || state.slots[slot - 1].address == 0)
            return "partyedit: no such party slot";
        const u32 param = state.slots[slot - 1].address;
        const u32 coreAt = Read32(param + ParamCore), calcAt = Read32(param + ParamCalc);
        u8 core[Pk7CoreSize], calc[Pk7CalcSize];
        if (!ReadBytes(coreAt, core, Pk7CoreSize) || !ReadBytes(calcAt, calc, Pk7CalcSize))
            return "partyedit: unreadable";
        u16 name16[13] = {};
        for (u32 i = 0; i < 12 && name[i] != 0; i++)
            name16[i] = (u8)name[i];
        if (!EditPk7ForTest(core, calc, species, level, exp, name16, ability))
            return "partyedit: data does not check out";
        for (u32 i = 0; i < Pk7CoreSize; i += 4)
            if (!Process::Write32(coreAt + i, (u32)core[i] | (u32)core[i + 1] << 8 | (u32)core[i + 2] << 16 | (u32)core[i + 3] << 24))
                return "partyedit: write failed";
        for (u32 i = 0; i < Pk7CalcSize; i += 4)
            if (!Process::Write32(calcAt + i, (u32)calc[i] | (u32)calc[i + 1] << 8 | (u32)calc[i + 2] << 16 | (u32)calc[i + 3] << 24))
                return "partyedit: write failed";
        return Utils::Format("partyedit: slot %lu now species %u L%u exp %lu", slot, species, level, exp);
    }

    std::string DescribeParty(const PartyState &state)
    {
        if (!state.valid)
            return "party: not found (no save loaded?)";
        static const char *const forms[] = {"invalid", "enc", "dec"};
        std::string out = Utils::Format("party: %u (%08lX)", state.count, state.party);
        for (u32 i = 0; i < state.count; i++)
        {
            const PartySlot &slot = state.slots[i];
            const Pk7 &mon = slot.mon;
            out += Utils::Format("\n  %lu %08lX", i + 1, slot.address);
            if (mon.form == Pk7Form::Invalid)
            {
                out += " unreadable";
                continue;
            }
            char nick[3 * 13 + 1];
            Utf16ToUtf8(mon.nickname, 13, nick, sizeof(nick));
            out += " " + Named(SpeciesName(mon.species), mon.species) + " \"" + nick + "\"";
            if (mon.isEgg)
                out += " egg";
            if (mon.calcValid)
                out += Utils::Format(" L%u hp %u/%u status %lX", mon.level, mon.hp, mon.maxHp, mon.status);
            else
                out += " stats?";
            out += " item " + (mon.heldItem ? Named(ItemName(mon.heldItem), mon.heldItem) : std::string("-"));
            out += " moves";
            for (u32 m = 0; m < 4; m++)
                out += Utils::Format(" %u:%u", mon.moves[m], mon.pp[m]);
            out += Utils::Format(" [%s]", forms[(int)mon.form]);
        }
        if (state.partyScreen)
        {
            out += "\n  party screen order (slot per position):";
            for (u32 i = 0; i < state.count; i++)
                out += Utils::Format(" %u", state.order[i] + 1);
            out += Utils::Format(", cursor %d", state.screenCursor + 1);
        }
        return out;
    }

    std::string DescribeBag(const BagState &state)
    {
        if (!state.valid)
            return "bag: not found (no save loaded?)";
        std::string out = Utils::Format("bag: MyItem %08lX", state.myItem);
        for (u32 p = 0; p < (u32)Pocket::Count; p++)
        {
            // Slots left at count 0 (an item used up) keep their ID; the Bag
            // does not show them.
            std::string items, hidden;
            u32 used = 0;
            for (u32 i = 0; i < state.capacity[p]; i++)
            {
                const BagSlot slot = ReadBagSlot(state, (Pocket)p, i);
                if (slot.item == 0)
                    continue;
                if (slot.count == 0)
                {
                    hidden += " " + Named(ItemName(slot.item), slot.item);
                    continue;
                }
                used++;
                items += (used > 1 ? ", " : " ") + Named(ItemName(slot.item), slot.item)
                         + Utils::Format(" x%u", slot.count);
                if (slot.isNew)
                    items += " new";
                if (slot.freeSpace)
                    items += Utils::Format(" free%u", slot.freeSpace);
            }
            out += Utils::Format("\n  %s %lu/%u:", PocketName((Pocket)p), used, state.capacity[p]) + items;
            if (!hidden.empty())
                out += " | count 0:" + hidden;
        }
        return out;
    }
}
