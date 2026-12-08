#pragma once

#include <string>

#include <3ds/types.h>

#include "PartyData.hpp"

namespace OneScreen
{
    // The player's party as the game keeps it (pml::PokeParty), see
    // docs/RE3-party-bag.md. Valid in every scene after the save is loaded.
    struct PartySlot
    {
        u32 address = 0;    // pml::pokepara::PokemonParam
        Pk7 mon;
    };

    struct PartyState
    {
        bool valid = false;
        u32 party = 0;      // pml::PokeParty
        u8  count = 0;
        PartySlot slots[6];
        // While the Party screen (X menu -> Pokémon) is open it shows the
        // party through its own order: screen position i shows slots[order[i]].
        // Moves made there reach slots[] only when the screen closes.
        bool partyScreen = false;
        u8  order[6] = {0, 1, 2, 3, 4, 5};
        // The Party screen's cursor (screen position), -1 if not up.
        s8  screenCursor = -1;
    };

    // The game's cursor (screen position) on its Party screen or the after-catch swap picker
    // (the same PokeList app), straight from its work object; -1 if neither is up.
    int PartyGameCursor(u32 sceneManager);

    // Bag pockets in the order of the game's pocket table (MyItem +0xE2C).
    // The Bag's tabs run Medicine, Items, TMs, Berries, Key Items, Free Space
    // (a view of items with a free-space position), Rotom Powers; the
    // Z-Crystals tab is hidden while that pocket is empty, so where it sits
    // was not seen.
    enum class Pocket : u8 { Medicine, Items, TMs, Berries, KeyItems, ZCrystals, RotomPowers, Count };

    struct BagState
    {
        bool valid = false;
        u32 myItem = 0;                         // Savedata::MyItem
        u32 pocket[(int)Pocket::Count] = {};    // first slot of each pocket
        u16 capacity[(int)Pocket::Count] = {};  // slots per pocket
    };

    Pk7 ReadPokemonParam(u32 param); // checked vtable, readable buffers, PK7 checksum
    PartyState ReadParty(u32 sceneManager);
    BagState ReadBag(void);

    // Slot `index` of a pocket (index < capacity). Empty slots have item 0.
    BagSlot ReadBagSlot(const BagState &bag, Pocket pocket, u32 index);

    const char *PocketName(Pocket pocket);

    // Names from the game's resident message files (docs/RE2-text.md), UTF-8.
    // Empty if the text is not there or does not check out.
    std::string SpeciesName(u16 species);
    std::string StatusParamScan(u32 sceneManager);
    u32 StatusShownParam(u32 sceneManager);
    std::string ItemName(u16 item);

    // Line `line` of the full-load MsgData object at `msg` whose dat ID field
    // (+0xC) is `dat` (0 for files an app loaded from its own buffer), UTF-8.
    // Empty if the object or the line does not check out.
    // `lines` (if not 0) is the line count the file must have.
    std::string MsgLine(u32 msg, u32 dat, u32 line, u32 lines = 0);

    // The item list of the Bag scene (field Bag, and the Party screen's
    // Restore): the shown pocket's items (count-0 slots left out) and where
    // its cursor is. The Bag keeps cursor and scroll per pocket, also across
    // tab changes. See docs/OFFSETS.md.
    struct BagListState
    {
        bool valid = false;
        u32 count = 0;      // items in the list
        u32 rows = 0;       // rows shown (7)
        u32 row = 0;        // cursor row within the shown rows
        float scroll = 0;   // index of the first shown row (animates between whole numbers)
    };

    BagListState ReadBagList(u32 sceneManager);

    // The move-teaching screen (WazaOshie CRO, the same as the battle's
    // forget screen, docs/MOVE-LEARN.md) as a TM used from the Party
    // screen's Bag opens it: its scene is WazaOshie. See docs/OFFSETS.md.
    struct TeachScreenState
    {
        bool valid = false;
        bool confirm = false;   // one move's page ("Forget this move") is up
        u8  pokeId = 0;         // param +1 as the game keeps it (logged; not used)
        u16 newMove = 0;
    };

    TeachScreenState ReadTeachScreen(u32 sceneManager);

    // The summary (Status scene) keeps a WordSet loader with the move (dat
    // 118), ability (101) and nature (92) names. 0 if the current scene is
    // not the summary or the loader doesn't check out.
    u32 SummaryWordLoader(u32 sceneManager);
    static const u32 SummaryMoveDat = 118, SummaryAbilityDat = 101, SummaryNatureDat = 92;
    // Line `line` of the loader's file `dat` (UTF-8), empty if not there.
    std::string LoaderText(u32 loader, u32 dat, u32 line);

    // Log lines for the `party` and `bag` commands.
    std::string DescribeParty(const PartyState &party);
    // Test hook for the `partyedit SLOT SPECIES LEVEL EXP NAME ABILITY` debug command (for example
    // a Lv. 29 Inkay to check its upside-down evolution). Returns a one-line result for the log.
    std::string EditPartyMovesForTest(u32 sceneManager, u32 slot, const u16 *moves, const u8 *pp);
    std::string EditPartyItemForTest(u32 sceneManager, u32 slot, u16 item); // test: held item
    std::string EditPartyHpForTest(u32 sceneManager, u32 slot, u16 hp);     // test: current HP
    std::string EditPartyFormForTest(u32 sceneManager, u32 slot, u8 form);  // test: alternate form
    std::string BagPutForTest(u32 pocket, u16 item, u16 count);           // test: item into a free slot
    std::string ItemNamesForTest(u16 from, u16 to);                       // test: "id name" list
    std::string EditPartyMonForTest(u32 sceneManager, u32 slot, u16 species, u8 level, u32 exp, const char *name, u16 ability);
    std::string DescribeBag(const BagState &bag);
}
