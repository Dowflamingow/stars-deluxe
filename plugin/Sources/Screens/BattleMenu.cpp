#include "UI/Record.hpp"
#include "Screens/BattleMenu.hpp"
#include <initializer_list>

#include <cstdio>

#include "ActionQueue.hpp"
#include "Screens/PartyMenu.hpp"

namespace OneScreen
{
namespace Screens
{
    // Tester (beta.7, SOS battle): the page only offered foes, so a self move (Growth) had its
    // own Pokemon greyed out as "You" and could not be used.
    bool TargetSelectable(const TargetSlot &slot, u8 moveTarget)
    {
        if (!slot.live)
            return false;
        bool self = false, ally = false, foe = true;
        switch (moveTarget)
        {
        case TargetAdjacent: case TargetAllAdjacent: case TargetAny: ally = true; break;
        case TargetAllyOrSelf: self = ally = true; foe = false; break;
        case TargetAlly: ally = true; foe = false; break;
        case TargetOwnParty: case TargetSelf: case TargetOwnSide: self = true; foe = false; break;
        case TargetEveryone: case TargetField: self = ally = true; break;
        case TargetVaries: self = true; break;
        default: break;   // foes: one or all of them, a side, random, unknown
        }
        return slot.self ? self : slot.foe ? foe : ally;
    }
    u8 FirstTarget(const TargetSlot slots[4], u8 moveTarget)
    {
        for (u8 i = 0; i < 4; i++) if (TargetSelectable(slots[i], moveTarget)) return i;
        return 0xFF;
    }
    u8 NextTarget(const TargetSlot slots[4], u8 cursor, int delta, u8 moveTarget)
    {
        if (cursor >= 4) return FirstTarget(slots, moveTarget);
        for (int i = 0; i < 4; i++) {
            cursor = StepCursor(cursor, 4, delta);
            if (TargetSelectable(slots[cursor], moveTarget)) return cursor;
        }
        return 0xFF;
    }
    bool SpreadTarget(u8 moveTarget)
    {
        return moveTarget == TargetAllAdjacent || moveTarget == TargetAllFoes || moveTarget == TargetEveryone
            || moveTarget == TargetField || moveTarget == TargetFoeSide || moveTarget == TargetOwnSide
            || moveTarget == TargetOwnParty;
    }
    bool SelfOnlyTarget(u8 moveTarget)
    {
        return moveTarget == TargetSelf || moveTarget == TargetOwnParty || moveTarget == TargetOwnSide;
    }
    std::string StatStagesText(const u8 stages[7])
    {
        static const char *const names[] = { "Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva" };
        std::string text;
        for (u8 i = 0; i < 7; i++) {
            if (stages[i] > 12 || stages[i] == 6) continue;
            if (!text.empty()) text += " ";
            const int stage = (int)stages[i] - 6;
            text += names[i];
            text += stage > 0 ? "+" : "";
            text += std::to_string(stage);
        }
        return text;
    }
    // Z-Crystals (item IDs, USUM): the type crystals Normalium Z .. Fairium Z, in item order,
    // and the signature crystals with the one move each unlocks.
    static const u8 TypeCrystalTypes[18] = { 0, 9, 10, 12, 11, 14, 1, 3, 4, 2, 13, 6, 5, 7, 15, 16, 8, 17 };
    static const struct { u16 item, move, zMove; } SignatureCrystals[] = {
        { 794, 344, 658 },   // Pikanium Z: Volt Tackle -> Catastropika
        { 798, 662, 695 },   // Decidium Z: Spirit Shackle -> Sinister Arrow Raid
        { 799, 663, 696 },   // Incinium Z: Darkest Lariat -> Malicious Moonsault
        { 800, 664, 697 },   // Primarium Z: Sparkling Aria -> Oceanic Operetta
        { 801, 717, 698 },   // Tapunium Z: Nature's Madness -> Guardian of Alola
        { 802, 712, 699 },   // Marshadium Z: Spectral Thief -> Soul-Stealing 7-Star Strike
        { 803, 85, 700 },    // Aloraichium Z: Thunderbolt -> Stoked Sparksurfer
        { 804, 416, 701 },   // Snorlium Z: Giga Impact -> Pulverizing Pancake
        { 805, 387, 702 },   // Eevium Z: Last Resort -> Extreme Evoboost
        { 806, 94, 703 },    // Mewnium Z: Psychic -> Genesis Supernova
        { 836, 85, 719 },    // Pikashunium Z: Thunderbolt -> 10,000,000 Volt Thunderbolt
        { 921, 713, 724 },   // Solganium Z: Sunsteel Strike -> Searing Sunraze Smash
        { 922, 714, 725 },   // Lunalium Z: Moongeist Beam -> Menacing Moonraze Maelstrom
        { 923, 722, 723 },   // Ultranecrozium Z: Photon Geyser -> Light That Burns the Sky
        { 924, 583, 726 },   // Mimikium Z: Play Rough -> Let's Snuggle Forever
        { 925, 444, 727 },   // Lycanium Z: Stone Edge -> Splintered Stormshards
        { 926, 691, 728 },   // Kommonium Z: Clanging Scales -> Clangorous Soulblaze
    };

    bool IsZCrystal(u16 item)
    {
        if (item >= 776 && item <= 793)
            return true;
        for (const auto &c : SignatureCrystals)
            if (c.item == item)
                return true;
        return false;
    }

    bool ZCrystalMatches(u16 item, u16 move, u8 type)
    {
        if (item >= 776 && item <= 793)
            return type == TypeCrystalTypes[item - 776];
        for (const auto &c : SignatureCrystals)
            if (c.item == item)
                return move == c.move;
        return false;
    }

    u16 ZMoveFor(u16 item, u16 move, u8 type, u8 category)
    {
        if (!ZCrystalMatches(item, move, type))
            return 0;
        for (const auto &c : SignatureCrystals)
            if (c.item == item)
                return c.zMove;
        // Type crystals: damaging moves become the type's Z-Move (physical and special share
        // the name); status moves stay themselves as Z- moves.
        return (category != 1 && category != 2) || type >= 18 ? 0 : (u16)(622 + 2 * type);
    }

    std::string BattlerTypesText(const u8 types[3])
    {
        std::string text;
        for (u8 i = 0; i < 3; i++) {
            if (types[i] >= 18) continue;
            bool duplicate = false;
            for (u8 j = 0; j < i; j++) duplicate = duplicate || types[i] == types[j];
            if (duplicate) continue;
            if (!text.empty()) text += " / ";
            text += TypeName(types[i]);
        }
        return text;
    }

    const char *TypeName(u8 type)
    {
        static const char *const names[] = {
            "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
            "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy",
        };
        return type < 18 ? names[type] : "?";
    }

    const char *BattleCategoryName(u8 category)
    {
        static const char *const names[] = { "Status", "Physical", "Special" };
        return category < 3 ? names[category] : "\xE2\x80\x94";
    }

    std::string MoveDetailsText(const MoveRow &row)
    {
        const char *dash = "\xE2\x80\x94";
        const std::string power = row.category == 0 || row.power == 0 ? dash : std::to_string(row.power);
        const std::string accuracy = row.accuracy == 0 || row.accuracy > 100 ? dash : std::to_string(row.accuracy);
        return "Power " + power + "  Acc " + accuracy;
    }

    UI::Color TypeColor(u8 type)
    {
        using UI::Rgb;
        static const UI::Color colors[] = {
            Rgb(168, 168, 120), Rgb(192, 48, 40),   Rgb(168, 144, 240), Rgb(160, 64, 160),
            Rgb(224, 192, 104), Rgb(184, 160, 56),  Rgb(168, 184, 32),  Rgb(112, 88, 152),
            Rgb(184, 184, 208), Rgb(240, 128, 48),  Rgb(104, 144, 240), Rgb(120, 200, 80),
            Rgb(248, 208, 48),  Rgb(248, 88, 136),  Rgb(152, 216, 216), Rgb(112, 56, 248),
            Rgb(112, 88, 72),   Rgb(238, 153, 172),
        };
        return type < 18 ? colors[type] : Rgb(110, 110, 110);
    }

    u8 TypeEffect(u8 move, const u8 types[3])
    {
        // The Gen 7 type chart, attacking type -> defending type (game order Normal .. Fairy).
        enum : u8 { No = 0, Half = 1, One = 2, Double = 4 };
        static u8 table[18][18];
        static bool built = false;
        if (!built)
        {
            for (int a = 0; a < 18; a++)
                for (int d = 0; d < 18; d++)
                    table[a][d] = One;
            const auto set = [](int a, std::initializer_list<int> ds, u8 v) { for (int d : ds) table[a][d] = v; };
            enum { NOR, FIG, FLY, POI, GRO, ROC, BUG, GHO, STE, FIR, WAT, GRA, ELE, PSY, ICE, DRA, DAR, FAI };
            set(NOR, { ROC, STE }, Half); set(NOR, { GHO }, No);
            set(FIG, { NOR, ROC, STE, ICE, DAR }, Double); set(FIG, { FLY, POI, BUG, PSY, FAI }, Half); set(FIG, { GHO }, No);
            set(FLY, { FIG, BUG, GRA }, Double); set(FLY, { ROC, STE, ELE }, Half);
            set(POI, { GRA, FAI }, Double); set(POI, { POI, GRO, ROC, GHO }, Half); set(POI, { STE }, No);
            set(GRO, { POI, ROC, STE, FIR, ELE }, Double); set(GRO, { BUG, GRA }, Half); set(GRO, { FLY }, No);
            set(ROC, { FLY, BUG, FIR, ICE }, Double); set(ROC, { FIG, GRO, STE }, Half);
            set(BUG, { GRA, PSY, DAR }, Double); set(BUG, { FIG, FLY, POI, GHO, STE, FIR, FAI }, Half);
            set(GHO, { GHO, PSY }, Double); set(GHO, { DAR }, Half); set(GHO, { NOR }, No);
            set(STE, { ROC, ICE, FAI }, Double); set(STE, { STE, FIR, WAT, ELE }, Half);
            set(FIR, { BUG, STE, GRA, ICE }, Double); set(FIR, { ROC, FIR, WAT, DRA }, Half);
            set(WAT, { GRO, ROC, FIR }, Double); set(WAT, { WAT, GRA, DRA }, Half);
            set(GRA, { GRO, ROC, WAT }, Double); set(GRA, { FLY, POI, BUG, STE, FIR, GRA, DRA }, Half);
            set(ELE, { FLY, WAT }, Double); set(ELE, { GRA, ELE, DRA }, Half); set(ELE, { GRO }, No);
            set(PSY, { FIG, POI }, Double); set(PSY, { STE, PSY }, Half); set(PSY, { DAR }, No);
            set(ICE, { FLY, GRO, GRA, DRA }, Double); set(ICE, { STE, FIR, WAT, ICE }, Half);
            set(DRA, { DRA }, Double); set(DRA, { STE }, Half); set(DRA, { FAI }, No);
            set(DAR, { GHO, PSY }, Double); set(DAR, { FIG, DAR, FAI }, Half);
            set(FAI, { FIG, DRA, DAR }, Double); set(FAI, { POI, STE, FIR }, Half);
            built = true;
        }
        if (move >= 18)
            return 1;
        int num = 1, den = 1;   // the product of the multipliers, as halves
        bool any = false;
        for (int i = 0; i < 3; i++)
        {
            if (types[i] >= 18 || (i > 0 && types[i] == types[0]) || (i == 2 && types[2] == types[1]))
                continue;
            any = true;
            const u8 v = table[move][types[i]];
            if (v == No) return 0;
            num *= v;
            den *= 2;
        }
        if (!any)
            return 1;
        return num > den ? 2 : num < den ? 3 : 1;
    }

    const char *EffectLabel(u8 effect)
    {
        switch (effect)
        {
        case 0:  return "No effect";
        case 2:  return "Super effective";
        case 3:  return "Not very effective";
        default: return "";
        }
    }

    const char *BattlePocketName(u8 pocket)
    {
        static const char *const names[] = {
            "Rotom Powers", "HP/PP Restore", "Status Restore", "Pok\xC3\xA9 Balls", "Battle Items",
        };
        return pocket < BattlePocketCount ? names[pocket] : "?";
    }

    const char *BattlePocketButton(u8 pocket)
    {
        static const char *const buttons[] = {
            "battle_bag.pocket_rotom_powers", "battle_bag.pocket_hp_pp", "battle_bag.pocket_status",
            "battle_bag.pocket_balls", "battle_bag.pocket_battle_items",
        };
        return pocket < BattlePocketCount ? buttons[pocket] : nullptr;
    }

    const char *TargetButton(u8 slot)
    {
        static const char *const buttons[] = { "battle_target.top_left", "battle_target.top_right",
                                               "battle_target.bottom_left", "battle_target.bottom_right" };
        return slot < TargetCount ? buttons[slot] : nullptr;
    }

    const char *TargetLabel(u8 slot)
    {
        static const char *const labels[] = { "Top left", "Top right", "Bottom left", "Bottom right" };
        return slot < TargetCount ? labels[slot] : "?";
    }

    bool IsBallItem(u16 item)
    {
        // Master .. Cherish, Fast .. Park, Dream, Beast.
        return (item >= 1 && item <= 16) || (item >= 492 && item <= 500) || item == 576 || item == 851;
    }

    bool IsHpOnlyItem(u16 item)
    {
        // Max / Hyper / Super Potion, Potion; Fresh Water, Soda Pop,
        // Lemonade, Moomoo Milk, Energy Powder, Energy Root; Berry Juice;
        // Oran, Sitrus Berry.
        switch (item)
        {
        case 17: case 24: case 25: case 26:
        case 30: case 31: case 32: case 33: case 34: case 35:
        case 43: case 155: case 158:
            return true;
        default:
            return false;
        }
    }

    const char *CommandLabel(BattleCommand command)
    {
        static const char *const names[] = { "Fight", "Bag", "Pok\xC3\xA9mon", "Run" };
        return (u8)command < (u8)BattleCommand::Count ? names[(u8)command] : "?";
    }

    u8 BuildMoveRows(MoveRow rows[4], const u16 moves[4], const u8 pp[4], const u8 maxPp[4], const u8 type[4],
                     const u8 effect[4], u8 listCount)
    {
        u8 count = 0;
        for (u8 i = 0; i < 4 && moves[i] != 0; i++)
        {
            MoveRow &row = rows[count++];
            row = MoveRow();
            row.move = moves[i];
            row.pp = pp[i];
            row.maxPp = maxPp[i];
            if (i < listCount)
            {
                row.type = type[i];
                row.effect = effect[i];
            }
        }
        for (u8 i = count; i < 4; i++)
            rows[i] = MoveRow();
        return count;
    }

    u8 StepCursor(u8 cursor, u8 count, s32 delta)
    {
        if (count == 0)
            return 0;
        return (u8)(((s32)cursor + delta % count + count) % count);
    }

    static std::string Format(const char *fmt, unsigned a, unsigned b = 0)
    {
        char buf[48];
        std::snprintf(buf, sizeof(buf), fmt, a, b);
        return buf;
    }

    static const char *const CommandActions[] = { "battle-fight", "battle-bag", "battle-pokemon", "battle-flee" };
    static const char *const MoveActions[] = { "battle-move1", "battle-move2", "battle-move3", "battle-move4" };
    static const char *const MoveBack = "battle-moves-back";
    // Doubles, the second Pokemon's commands: the game's back arrow (where Run is for the
    // first) returns to the first Pokemon's commands.
    static const char *const CommandBack = "battle-command-back";
    static const char *const PartySlots[] = { "party.slot1", "party.slot2", "party.slot3",
                                              "party.slot4", "party.slot5", "party.slot6" };
    static const char *const PickSlots[] = { "bag_party.slot1", "bag_party.slot2", "bag_party.slot3",
                                             "bag_party.slot4", "bag_party.slot5", "bag_party.slot6" };

    // Which page shows for the game's screen. Other screens (intro objects,
    // questions the menu doesn't know) get the helper; one not reached from
    // the Bag or Pokémon list shows only once it has stayed (Visible).
    static BattlePage PageFor(const BattleSnapshot &snap, u8 moveTarget)
    {
        if (snap.afterCatch)
            return BattlePage::Game;
        if (!snap.inBattle)
            return BattlePage::Hidden;
        switch (snap.menu)
        {
        case GameMenu::Command:     return BattlePage::Command;
        case GameMenu::Moves:       return BattlePage::Moves;
        case GameMenu::Pokemon:
        case GameMenu::PokemonPage: return BattlePage::Party;
        case GameMenu::Bag:         return BattlePage::Bag;
        case GameMenu::Question:
            return snap.question == QuestionNextPokemon ? BattlePage::Question : BattlePage::Game;
        // The HD target page only when it has a target it can vouch for: in battles whose
        // slots it cannot verify (a partner on either side) every slot is marked not live, and
        // the HD page then held A with nothing to pick (26 Nov, Route 5 double: stuck 10 min).
        // The game's own target screen takes those.
        case GameMenu::Target:
            return FirstTarget(snap.targets, moveTarget) < 4 ? BattlePage::Target : BattlePage::Game;
        case GameMenu::Other:
            return snap.otherVtable == TargetVtable && FirstTarget(snap.targets, moveTarget) < 4 ? BattlePage::Target
                                                                                     : BattlePage::Game;
        default:                    return BattlePage::Hidden;
        }
    }

    void BattleMenu::Enter(BattlePage page, const BattleSnapshot &snap)
    {
        m_fromGame = (m_page == BattlePage::Game && m_menu != GameMenu::Other) || m_page == BattlePage::Party
                     || m_page == BattlePage::Bag;
        // The Pokémon list without the Pokémon command: the game asks for
        // the next Pokémon (a faint), so there is no way back.
        // The game's own "Will you switch your Pok�mon?" (after a foe faints) opens the list too,
        // but B goes back from it (tester, 4 Dec: B did nothing); only "Use next Pok�mon?" and a
        // faint with no question force a choice.
        if (page == BattlePage::Party)
            m_forced = !m_sentPokemon && !(m_page == BattlePage::Game && m_menu == GameMenu::Question
                                           && m_lastQuestion != QuestionNextPokemon);
        if (page != BattlePage::Hidden)
            m_sentPokemon = false;
        m_description = false;
        m_power = BattlePower::None;
        m_powerSent = false;
        m_powerWait = 0;
        m_zBackPending = false;
        if (page != BattlePage::Command)
            m_peek = BattlePage::Hidden;
        // A key kept for the move list belongs to that one Fight press: leaving the command and
        // move pages drops it. (This was checked only on those pages, so it never ran: a kept A
        // survived the turn or the battle and picked a move the moment Fight was next chosen.
        // Kichou, PC with a controller, beta.13.)
        if (page != BattlePage::Command && page != BattlePage::Moves)
            m_peekHeld = 0;
        if (page == BattlePage::Hidden && m_pending && (m_page == BattlePage::Moves || m_page == BattlePage::Command
                                                        || m_page == BattlePage::Target))
            m_sentHold = 60;
        m_page = page;
        m_menu = snap.menu;
        m_afterCatch = snap.afterCatch;
        m_stable = 0;
        m_pending = false;
        m_pendingFrames = 0;
        m_queued = nullptr;
        m_note.clear();
        m_popup = false;
        m_popupCursor = 0;
        m_goal = Goal::None;
        m_busyText.clear();
        m_stepSent = false;
        // Fight first every turn; the move list starts where the game's does
        // (it remembers the last move used).
        m_cursor = page == BattlePage::Moves && snap.gameCursor < snap.moveCount ? snap.gameCursor : 0;
        if (page == BattlePage::Party)
        {
            // The first Pokémon that could come in.
            for (u8 i = 1; i < snap.partyCount; i++)
                if (snap.party[i].hp > 0 && !snap.party[i].egg)
                {
                    m_cursor = i;
                    break;
                }
        }
        if (page == BattlePage::Target) m_cursor = FirstTarget(snap.targets, m_moveTarget);
        m_bagCursor = 0;
        m_bagTop = 0;
        m_wantPocket = -1;
        m_seenPocket = snap.bagPocket;
        m_seenPick = false;
        m_pickCursor = 0;
    }

    void BattleMenu::StartGoal(Goal goal, int arg, const std::string &busy, u16 item)
    {
        m_goal = goal;
        if (goal == Goal::Use || goal == Goal::Switch || goal == Goal::Pick || goal == Goal::Target)
            m_turnSent = true;
        m_goalArg = arg;
        m_goalItem = item;
        m_goalFrames = 0;
        m_goalSteps = 0;
        m_tries = 0;
        m_lastTap = nullptr;
        m_stepSent = false;
        m_used = false;
        m_busyText = busy;
        m_note.clear();
    }

    void BattleMenu::EndGoal(const std::string &note)
    {
        m_goal = Goal::None;
        m_busyText.clear();
        m_note = note;
    }

    u32 BattleMenu::GameSignature(const BattleSnapshot &snap) const
    {
        u32 sig = (u32)snap.menu;
        sig = sig * 31 + snap.bagPocket;
        sig = sig * 31 + (snap.bagItemPage ? 1 : 0) + (snap.bagPick ? 2 : 0);
        sig = sig * 31 + snap.bagPickCursor;
        sig = sig * 31 + snap.bagPageIndex;
        sig = sig * 31 + snap.bagItemCount;
        sig = sig * 31 + snap.question;
        sig = sig * 31 + snap.partyCount;
        return sig;
    }

    void BattleMenu::Tap(BattleMenuOutput &out, const char *button, u32 limit)
    {
        // The action layer refuses a button nobody has tapped yet; say so
        // instead of waiting for it.
        const LayoutButton *known = button != nullptr ? FindLayoutButton(button) : nullptr;
        if (known == nullptr || known->verified != LayoutVerified::Tap)
        {
            EndGoal("Not tried in the game yet: use the bottom screen");
            return;
        }
        m_tries = button == m_lastTap ? m_tries + 1 : 1;
        m_lastTap = button;
        if (m_tries > limit)
        {
            EndGoal("The game didn't answer, try again");
            return;
        }
        out.tap = button;
        m_stepSent = true;
        m_goalSteps++;
    }

    void BattleMenu::PressB(BattleMenuOutput &out)
    {
        static const char *const pressB = "press B";
        m_tries = m_lastTap == pressB ? m_tries + 1 : 1;
        m_lastTap = pressB;
        if (m_tries > 3)
        {
            EndGoal("The game didn't answer, try again");
            return;
        }
        out.press = BattleKeys::B;
        m_stepSent = true;
        m_goalSteps++;
    }

    static std::string MonName(const BattleSnapshot &snap, u8 slot);

    void BattleMenu::Drive(const BattleSnapshot &snap, BattleMenuOutput &out)
    {
        if (m_goal == Goal::None)
            return;
        if (++m_goalFrames > GoalFrames || m_goalSteps > GoalSteps)
        {
            EndGoal("The game didn't answer, try again");
            return;
        }
        if (snap.actionRunning)
            return;
        if (m_stepSent)
        {
            // Our step is done: look again once the game has settled.
            m_stepSent = false;
            m_gameStable = 0;
            return;
        }
        if (m_gameStable < StepSettleFrames || m_stable < ListSettleFrames || m_gapFrames > 0)
            return;

        switch (m_goal)
        {
        case Goal::Switch:
            // The game refuses a switch only when the Pokemon in battle can't leave (Wrap, Bind,
            // Mean Look, Shadow Tag, ...): it says so on its own (hidden) screen and stays. Say it
            // here at once instead of retrying into "The game didn't answer" (tester, Mac alpha.8,
            // trapped by Wrap). The fainted / already-in-battle cases never get here.
            if (snap.menu == GameMenu::Pokemon)
            {
                if (m_used)
                    EndGoal(MonName(snap, 0) + " can't be switched out (trapped)");
                else if (m_goalArg >= 0 && m_goalArg < 6)
                    Tap(out, PartySlots[m_goalArg]);
            }
            else if (snap.menu == GameMenu::PokemonPage)
            {
                // Two taps on Switch (a first one can be lost), then the game's refusal.
                if (m_used && m_tries >= 2)
                    EndGoal(MonName(snap, 0) + " can't be switched out (trapped)");
                else
                {
                    Tap(out, "battle_party_page.switch", 2);
                    m_used = true;
                }
            }
            else
                EndGoal("");
            break;
        case Goal::PartyBack:
            if (snap.menu == GameMenu::Pokemon)
            {
                Tap(out, "battle_party.back");
                m_used = true;
            }
            else if (snap.menu == GameMenu::PokemonPage)
                Tap(out, "battle_party_page.back");
            else
                EndGoal("");
            break;
        case Goal::Tab:
            if (snap.menu != GameMenu::Bag)
                EndGoal("");
            else if (snap.bagPick)
                PressB(out);
            else if (snap.bagItemPage)
                Tap(out, "battle_bag_item_page.back");
            else if (snap.bagPocket == m_goalArg)
                EndGoal("");
            else
                Tap(out, BattlePocketButton((u8)m_goalArg));
            break;
        case Goal::Use:
            if (snap.menu != GameMenu::Bag || snap.bagPick)
                EndGoal("");    // used (a ball, the Bag closed), or the game asks for a Pokémon
            else if (!snap.bagItemPage)
            {
                if (m_used)
                    EndGoal("The game didn't use it");
                else if (m_goalArg >= snap.bagItemCount || snap.bagItems[m_goalArg].id != m_goalItem)
                    EndGoal("The Bag changed, choose again");
                else
                    Tap(out, "bag.item_row1");  // its page; the arrows then go to the item
            }
            else if (snap.bagPageIndex >= snap.bagItemCount)
                EndGoal("The game didn't answer, try again");
            else if (snap.bagPageIndex != m_goalArg)
                Tap(out, snap.bagPageIndex < m_goalArg ? "battle_bag_item_page.next_item"
                                                       : "battle_bag_item_page.prev_item",
                    snap.bagItemCount + 1u);
            else if (snap.bagItems[m_goalArg].id != m_goalItem)
                EndGoal("The Bag changed, choose again");
            else
            {
                Tap(out, "battle_bag_item_page.use", 2);
                m_used = true;
            }
            break;
        case Goal::Pick:
            // A tap on a slot off the game's cursor only moves the cursor;
            // the next tap uses the item.
            if (snap.menu != GameMenu::Bag || !snap.bagPick)
                EndGoal("");
            else if (m_goalArg >= 0 && m_goalArg < 6)
            {
                Tap(out, PickSlots[m_goalArg], 3);
                m_used = true;
            }
            break;
        case Goal::BagList:
        case Goal::BagBack:
            if (snap.menu != GameMenu::Bag)
                EndGoal("");
            else if (snap.bagPick)
                PressB(out);
            else if (snap.bagItemPage)
                Tap(out, "battle_bag_item_page.back");
            else if (m_goal == Goal::BagBack)
            {
                Tap(out, "battle_bag.back");
                m_used = true;
            }
            else
                EndGoal("");
            break;
        case Goal::Target:
        case Goal::TargetBack:
            if (PageFor(snap, m_moveTarget) != BattlePage::Target)
                EndGoal("");
            else if (m_goal == Goal::Target && m_used)
                EndGoal("The game didn't answer, try again");
            else if (m_goal == Goal::Target && (m_goalArg < 0 || m_goalArg >= 4
                     || !TargetSelectable(snap.targets[m_goalArg], m_moveTarget)))
                EndGoal("Target changed, choose again");
            else
            {
                Tap(out, m_goal == Goal::Target ? TargetButton((u8)m_goalArg) : "battle_target.back", 2);
                m_used = true;
            }
            break;
        case Goal::Answer:
            if (snap.menu != GameMenu::Question)
                EndGoal("");
            else
            {
                Tap(out, m_goalArg == 0 ? "battle_ask.first" : "battle_ask.second");
                m_used = true;
            }
            break;
        default:
            EndGoal("");
            break;
        }
    }

    static std::string MonName(const BattleSnapshot &snap, u8 slot)
    {
        if (slot >= snap.partyCount)
            return "?";
        return snap.party[slot].name.empty() ? std::string("that Pok\xC3\xA9mon") : snap.party[slot].name;
    }

    void BattleMenu::UpdateParty(const BattleSnapshot &snap, u32 pressed)
    {
        const int count = snap.partyCount;
        if (m_cursor >= count && count > 0)
            m_cursor = (u8)(count - 1);
        if (m_popup)
        {
            if (pressed & (BattleKeys::Up | BattleKeys::Down))
                m_popupCursor ^= 1;
            else if (pressed & BattleKeys::B)
                m_popup = false;
            else if (pressed & BattleKeys::A)
            {
                m_popup = false;
                if (m_popupCursor == 0)
                    StartGoal(Goal::Switch, m_cursor, (m_forced ? "Go, " : "Come back! Go, ") + MonName(snap, m_cursor) + "!");
            }
            return;
        }

        int dx = 0, dy = 0;
        if (pressed & BattleKeys::Left)
            dx = -1;
        else if (pressed & BattleKeys::Right)
            dx = 1;
        else if (pressed & BattleKeys::Up)
            dy = -1;
        else if (pressed & BattleKeys::Down)
            dy = 1;
        if (dx != 0 || dy != 0)
        {
            m_cursor = (u8)(PartyDocked() ? PartyListMove(m_cursor, dx, dy, count) : PartyMove(m_cursor, dx, dy, count));
            m_note.clear();
        }
        else if ((pressed & BattleKeys::A) && m_cursor < count)
        {
            const BattlePartyMon &mon = snap.party[m_cursor];
            if (mon.egg)
                m_note = "An Egg can't battle!";
            else if (mon.hp == 0)
                m_note = MonName(snap, m_cursor) + " has no energy left to battle!";
            else if (m_cursor == 0)
                m_note = MonName(snap, m_cursor) + " is already in battle!";
            else
            {
                m_popup = true;
                m_popupCursor = 0;
                m_note.clear();
            }
        }
        else if (pressed & BattleKeys::B)
        {
            if (m_forced)
                m_note = "Choose a Pok\xC3\xA9mon to send out";
            else
                StartGoal(Goal::PartyBack, 0, "");
        }
    }

    void BattleMenu::UpdateBag(const BattleSnapshot &snap, u32 pressed)
    {
        if (snap.bagPocket != m_seenPocket)
        {
            m_seenPocket = snap.bagPocket;
            m_bagCursor = 0;
            m_bagTop = 0;
        }
        if (m_wantPocket == (s32)snap.bagPocket || m_goal != Goal::Tab)
            m_wantPocket = -1;
        if (snap.bagPick && !m_seenPick)
        {
            // Where the game's cursor is, or for an HP item the first
            // Pokémon it would help.
            m_pickCursor = snap.bagPickCursor < snap.partyCount ? snap.bagPickCursor : 0;
            const u16 item = snap.bagPageIndex < snap.bagItemCount ? snap.bagItems[snap.bagPageIndex].id : 0;
            const BattlePartyMon &on = snap.party[m_pickCursor];
            if (IsHpOnlyItem(item) && (on.hp == 0 || on.hp >= on.maxHp))
                for (u8 i = 0; i < snap.partyCount; i++)
                    if (snap.party[i].hp > 0 && snap.party[i].hp < snap.party[i].maxHp && !snap.party[i].egg)
                    {
                        m_pickCursor = i;
                        break;
                    }
        }
        m_seenPick = snap.bagPick;
        const u8 count = snap.bagItemCount;
        if (m_bagCursor >= count)
            m_bagCursor = count > 0 ? (u8)(count - 1) : 0;
        // A press while a pocket is changing is kept (the latest one) and applied once the new
        // pocket is up, instead of being dropped (roadmap bug 5). Only list keys: A, B and
        // the pick list wait for a settled screen.
        const u32 listKeys = BattleKeys::Up | BattleKeys::Down | BattleKeys::Left | BattleKeys::Right
                             | BattleKeys::L | BattleKeys::R;
        if (Busy() || snap.actionRunning)
        {
            if (pressed & listKeys)
                m_bagHeldPress = pressed & listKeys;
            return;
        }
        if (m_bagHeldPress != 0 && !snap.bagPick && (pressed & ~listKeys) == 0)
        {
            pressed |= m_bagHeldPress;
            if ((pressed & (BattleKeys::Up | BattleKeys::Down)) && (pressed & (BattleKeys::Left | BattleKeys::Right | BattleKeys::L | BattleKeys::R)))
                pressed &= ~(BattleKeys::Up | BattleKeys::Down);   // one thing at a time: the pocket first
        }
        m_bagHeldPress = 0;

        if (snap.bagPick)
        {
            if (pressed & BattleKeys::Up)
                m_pickCursor = StepCursor(m_pickCursor, snap.partyCount, -1);
            else if (pressed & BattleKeys::Down)
                m_pickCursor = StepCursor(m_pickCursor, snap.partyCount, 1);
            else if (pressed & BattleKeys::B)
                StartGoal(Goal::BagList, 0, "");
            else if ((pressed & BattleKeys::A) && m_pickCursor < snap.partyCount)
            {
                const BattlePartyMon &mon = snap.party[m_pickCursor];
                const u16 item = snap.bagPageIndex < count ? snap.bagItems[snap.bagPageIndex].id : 0;
                if (IsHpOnlyItem(item) && (mon.hp == 0 || mon.hp >= mon.maxHp))
                    m_note = "It won't have any effect.";
                else
                    StartGoal(Goal::Pick, m_pickCursor,
                              "Using " + (snap.bagPageIndex < count ? snap.bagItems[snap.bagPageIndex].name : std::string("it"))
                              + " on " + MonName(snap, m_pickCursor) + "...");
            }
            if (pressed & (BattleKeys::Up | BattleKeys::Down))
                m_note.clear();
            return;
        }

        if (pressed & (BattleKeys::Left | BattleKeys::L | BattleKeys::Right | BattleKeys::R))
        {
            const s32 delta = (pressed & (BattleKeys::Left | BattleKeys::L)) ? -1 : 1;
            m_wantPocket = StepCursor(snap.bagPocket, BattlePocketCount, delta);
            StartGoal(Goal::Tab, m_wantPocket, "");
        }
        else if (pressed & (BattleKeys::Up | BattleKeys::Down))
        {
            m_bagCursor = StepCursor(m_bagCursor, count, (pressed & BattleKeys::Up) ? -1 : 1);
            if (m_bagCursor < m_bagTop)
                m_bagTop = m_bagCursor;
            else if (m_bagCursor >= m_bagTop + BagRows)
                m_bagTop = (u8)(m_bagCursor - BagRows + 1);
            m_note.clear();
        }
        else if ((pressed & BattleKeys::A) && m_bagCursor < count)
        {
            const BattleBagItem &item = snap.bagItems[m_bagCursor];
            const std::string name = item.name.empty() ? std::string("it") : item.name;
            // With no room for another Pokémon the game ignores Use on a
            // ball without a word: the goal would end on the ball's page
            // with "The game didn't answer". Say why instead.
            if (IsBallItem(item.id) && snap.bagNoRoom)
                m_note = "Your party and PC Boxes are full!";
            else
                StartGoal(Goal::Use, m_bagCursor, (IsBallItem(item.id) ? "Throwing " : "Using ") + name + "...", item.id);
        }
        else if (pressed & BattleKeys::B)
            StartGoal(Goal::BagBack, 0, "");
    }

    void BattleMenu::UpdateQuestion(const BattleSnapshot &, u32 pressed)
    {
        if (pressed & (BattleKeys::Up | BattleKeys::Down))
            m_cursor ^= 1;
        else if (pressed & BattleKeys::A)
            StartGoal(Goal::Answer, m_cursor, "");
    }

    void BattleMenu::UpdateTarget(const BattleSnapshot &snap, u32 pressed)
    {
        if (m_cursor >= 4 || !TargetSelectable(snap.targets[m_cursor], m_moveTarget)) m_cursor = FirstTarget(snap.targets, m_moveTarget);
        if (pressed & (BattleKeys::Left | BattleKeys::Up))
            m_cursor = NextTarget(snap.targets, m_cursor, -1, m_moveTarget);
        else if (pressed & (BattleKeys::Right | BattleKeys::Down))
            m_cursor = NextTarget(snap.targets, m_cursor, 1, m_moveTarget);
        else if ((pressed & BattleKeys::A) && m_cursor < 4 && TargetSelectable(snap.targets[m_cursor], m_moveTarget))
            StartGoal(Goal::Target, m_cursor, "");
        else if (pressed & BattleKeys::B)
            StartGoal(Goal::TargetBack, 0, "");
    }

    BattleMenuOutput BattleMenu::Update(const BattleSnapshot &snap, u32 pressed)
    {
        BattleMenuOutput out;
        BattlePage page = PageFor(snap, m_moveTarget);
        if (!snap.inBattle) { m_spread = false; m_zMode = false; m_moveTarget = TargetUnknown; }
        if (page == BattlePage::Command)
            m_seenCommand = true;
        else if (!snap.inBattle)
            m_seenCommand = false;
        // Between the Pokémon list and a Pokémon's page the game shows no
        // screen, then its command menu, for a few frames: until a goal's
        // last tap is sent, the page stays through that.
        const bool steps = m_page == BattlePage::Party || m_page == BattlePage::Bag || m_page == BattlePage::Question
                           || m_page == BattlePage::Target;
        if ((page == BattlePage::Hidden || page == BattlePage::Command
             || (page == BattlePage::Game && snap.menu == GameMenu::Other)) && steps && Busy() && !m_used && snap.inBattle
            && m_gapFrames < GapFrames)
        {
            m_gapFrames++;
            page = m_page;
        }
        else
            m_gapFrames = 0;
        // A page drawn ahead of the game's stays through the game's own transition (it shows
        // no menu, or a message, for a moment before its Bag or list is up).
        if (Peeking() && snap.inBattle && m_peekGap < GapFrames
            && (page == BattlePage::Hidden || (page == BattlePage::Game && snap.menu == GameMenu::Other)))
        {
            m_peekGap++;
            page = m_page;
        }
        else
            m_peekGap = 0;
        if (snap.menu == GameMenu::Question)
            m_lastQuestion = snap.question;
        if (m_sentHold > 0)
        {
            if ((page == BattlePage::Command || page == BattlePage::Moves) && snap.inBattle && !snap.afterCatch)
                page = BattlePage::Hidden;
            m_sentHold--;
        }
        if (!snap.inBattle)
            m_sentHold = 0;
        if (page != m_page || snap.afterCatch != m_afterCatch || (page == BattlePage::Game && snap.menu != m_menu))
            Enter(page, snap);
        m_menu = snap.menu;
        if (m_stable < 0xFFFF)
            m_stable++;
        m_hiddenFrames = m_page == BattlePage::Hidden ? m_hiddenFrames + 1 : 0;
        if (m_page == BattlePage::Bag && !snap.bagItemPage && !snap.bagPick && snap.bagItemCount > 0)
        {
            m_bagCached = true;
            m_bagCachePocket = snap.bagPocket;
            m_bagCacheCount = snap.bagItemCount;
            for (u8 i = 0; i < snap.bagItemCount && i < 64; i++)
            {
                m_bagCacheItems[i] = snap.bagItems[i];
                m_bagCacheItems[i].icon = nullptr;   // the icon cache may drop it meanwhile
            }
        }
        if (!snap.inBattle)
            m_bagCached = false;
        if (m_hiddenFrames >= TurnPlayedFrames || !snap.inBattle)
            m_turnSent = false;
        if (m_page == BattlePage::Command && m_stable >= CommandSettleFrames) m_zMode = false;
        const u32 sig = GameSignature(snap);
        if (sig != m_gameSig)
        {
            m_gameSig = sig;
            m_gameStable = 0;
        }
        else if (m_gameStable < 0xFFFF)
            m_gameStable++;

        switch (m_page)
        {
        case BattlePage::Party:
        case BattlePage::Bag:
        case BattlePage::Question:
        case BattlePage::Target:
            out.capture = true;
            out.keys = m_page == BattlePage::Bag ? BattleBagKeys : BattleMenuKeys;
            if (!Busy() && !snap.actionRunning)
            {
                if (m_page == BattlePage::Party)
                    UpdateParty(snap, pressed);
                else if (m_page == BattlePage::Question)
                    UpdateQuestion(snap, pressed);
                else if (m_page == BattlePage::Target)
                    UpdateTarget(snap, pressed);
            }
            if (m_page == BattlePage::Bag)
                UpdateBag(snap, pressed);
            Drive(snap, out);
            return out;
        case BattlePage::Command:
        case BattlePage::Moves:
            break;
        default:
            return out;
        }
        out.capture = true;
        out.keys = BattleMenuKeys | (m_page == BattlePage::Moves ? BattleKeys::L | BattleKeys::R : 0);

        // The move list is drawn (peeked) as soon as Fight is chosen, but the game's own list comes
        // up a moment later; a key pressed on the drawn list meanwhile was dropped, so a move took
        // two presses of A on a slower PC (tester, Windows beta.10). The latest such key is kept
        // and applied once the game's list is up.
        {
            const u32 heldKeys = BattleKeys::A | BattleKeys::B | BattleKeys::Up | BattleKeys::Down
                                 | BattleKeys::Left | BattleKeys::Right;
            if (m_page == BattlePage::Command && Peeking() && m_peek == BattlePage::Moves
                && (m_queued != nullptr || m_pending || snap.actionRunning) && (pressed & heldKeys))
            {
                m_peekHeld = pressed & heldKeys;
                m_peekHeldAge = 0;
            }
            // A key of the player's own on the game's list wins over a kept one (it was a press
            // they repeated because the first seemed lost).
            else if (m_peekHeld != 0 && m_page == BattlePage::Moves && (pressed & heldKeys))
                m_peekHeld = 0;
            else if (m_peekHeld != 0 && ++m_peekHeldAge > 120)
                m_peekHeld = 0;
        }

        if (m_page == BattlePage::Moves && m_zMode && !snap.actionRunning && !snap.zSlots
            && snap.power == BattlePower::Z && (m_zBackPending || m_queued == nullptr)) {
            m_zMode = false;
            m_zBackPending = false;
            m_power = BattlePower::None;
            m_powerSent = false;
            m_pending = false;
            m_note.clear();
        }
        // A Run the game refused (trapped) is known once its single tap has had its 90 frames.
        const bool runRefused = m_pendingRun && !snap.actionRunning && m_pendingFrames > 100;
        if (m_pending && (++m_pendingFrames > PendingFrames || runRefused))
        {
            // The action gave up (it logs why); let the player choose again.
            m_pending = false;
            m_peek = BattlePage::Hidden;
            // Still on the move list: the game refused the move (seen with
            // Disable; a Taunt or Encore would do the same). Elsewhere the
            // taps were lost.
            m_note = m_page == BattlePage::Moves ? "The game refused that move, pick another"
                     : m_cursor == (u8)BattleCommand::Run ? "You can't escape!"
                                                          : "No answer from the game, try again";
        }
        if (snap.actionRunning || m_pending)
            return out;
        if (m_peekHeld != 0 && m_page == BattlePage::Moves && m_queued == nullptr)
        {
            pressed |= m_peekHeld;
            m_peekHeld = 0;
        }

        // The game's Z list, opened by hand on the bottom screen (without the host). With the
        // host drawing the Z list only opens through R (m_powerSent): the gold-bar probe gave a
        // false positive on a plain move list (soak 66: a Ghost move's row), which turned on Z
        // mode and refused the move.
        if (m_page == BattlePage::Moves && snap.zSlots && (m_powerSent || !UI::Record::HostActive())) {
            m_zMode = true;
            if (!m_powerSent) m_power = BattlePower::None; // also accept a manually opened Z list
        }
        if (m_page == BattlePage::Moves && !m_description && (pressed & BattleKeys::B) && m_zMode) {
            m_queued = nullptr;
            m_power = BattlePower::None;
            m_powerSent = false;
            m_zBackPending = true;
            m_pending = true;
            m_pendingFrames = 0;
            m_note.clear();
            out.action = "battle-z-back";
            return out;
        }
        if (m_page == BattlePage::Moves && m_powerSent && m_queued != nullptr)
        {
            if (++m_powerWait < ListSettleFrames) return out;
            if (!snap.powerStepSucceeded) {
                m_queued = nullptr;
                m_power = BattlePower::None;
                m_powerSent = false;
                m_zMode = snap.zSlots != 0;
                m_note = "Power tap failed; choose again";
                return out;
            }
            if (m_power == BattlePower::Z) {
                if (!snap.zSlots) {
                    if (m_powerWait >= ZListNoticeFrames)
                        m_note = "Z rows unconfirmed: panel / B";
                    return out;
                }
                if (!(snap.zSlots & (1u << m_cursor))) {
                    m_queued = nullptr;
                    m_note = "No Z-Power in this slot";
                    return out;
                }
            }
            m_note.clear();
        }
        if (m_page == BattlePage::Moves && m_queued == nullptr && !m_description && (pressed & BattleKeys::R))
        {
            if (m_zMode) m_note = "B returns to normal moves";
            else if (snap.power == BattlePower::None) m_note = "Power button not confirmed";
            else {
                m_power = m_power == snap.power ? BattlePower::None : snap.power;
                m_note.clear();
            }
            return out;
        }
        if (m_page == BattlePage::Moves && m_queued == nullptr && (pressed & BattleKeys::L))
        {
            m_description = !m_description;
            return out;
        }
        if (m_description && (pressed & BattleKeys::B))
        {
            m_description = false;
            return out;
        }
        if (m_description)
            pressed &= ~BattleKeys::A; // reading cannot accidentally send a move
        if (m_queued == nullptr)
        {
            if (pressed & (BattleKeys::Up | BattleKeys::Down)
                || (m_layout == BattleLayout::Bar && (pressed & (BattleKeys::Left | BattleKeys::Right))))
                m_note.clear();
            if (m_page == BattlePage::Command && m_layout == BattleLayout::Bar && UI::Record::HostActive()
                && (pressed & (BattleKeys::Up | BattleKeys::Down | BattleKeys::Left | BattleKeys::Right)))
            {
                // Stars Deluxe: the commands as a 2 x 2 block (Fight Bag / Pokemon Run): the
                // d-pad moves by position.
                // A diamond (BattleMenuDraw.cpp): up Fight, right Bag, down Run, left Pokemon.
                const u8 next = (pressed & BattleKeys::Up) ? (u8)BattleCommand::Fight
                              : (pressed & BattleKeys::Right) ? (u8)BattleCommand::Bag
                              : (pressed & BattleKeys::Down) ? (u8)BattleCommand::Run : (u8)BattleCommand::Pokemon;
                if (next < (u8)BattleCommand::Count && (BattleHasBag(snap.kind, snap.battleType) || next != (u8)BattleCommand::Bag))
                    m_cursor = next;
            }
            else if (m_page == BattlePage::Command)
            {
                const u8 count = (u8)BattleCommand::Count;
                if (pressed & BattleKeys::Up
                    || (m_layout == BattleLayout::Bar && (pressed & BattleKeys::Left)))
                {
                    m_cursor = StepCursor(m_cursor, count, -1);
                    if (!BattleHasBag(snap.kind, snap.battleType) && m_cursor == (u8)BattleCommand::Bag)
                        m_cursor = StepCursor(m_cursor, count, -1);
                }
                else if (pressed & BattleKeys::Down
                         || (m_layout == BattleLayout::Bar && (pressed & BattleKeys::Right)))
                {
                    m_cursor = StepCursor(m_cursor, count, 1);
                    if (!BattleHasBag(snap.kind, snap.battleType) && m_cursor == (u8)BattleCommand::Bag)
                        m_cursor = StepCursor(m_cursor, count, 1);
                }
                else if ((pressed & BattleKeys::B) && snap.choosing == 1)
                    m_queued = CommandBack;
                else if (pressed & BattleKeys::A)
                {
                    if (m_cursor == (u8)BattleCommand::Run && snap.choosing == 1)
                        m_queued = CommandBack;
                    else if (m_cursor == (u8)BattleCommand::Run && !BattleCanRun(snap.kind))
                        m_note = "Can't run from a trainer";
                    else if (m_cursor == (u8)BattleCommand::Bag && !BattleHasBag(snap.kind, snap.battleType))
                        m_note = snap.kind == BattleKind::Royal ? "No Bag in a Battle Royal" : "No items in this battle";
                    else
                    {
                        m_queued = CommandActions[m_cursor];
                        if (m_cursor == (u8)BattleCommand::Fight && snap.moveCount > 0)
                        {
                            m_peek = BattlePage::Moves;
                            m_peekCursor = m_lastMove < snap.moveCount ? m_lastMove : 0;
                            m_peekHeld = 0;   // only keys pressed after this Fight press are kept
                            m_peekHeldAge = 0;
                        }
                        else if (m_cursor == (u8)BattleCommand::Bag && m_bagCached && UI::Record::HostActive())
                        {
                            m_peek = BattlePage::Bag;
                            m_bagCursor = 0;
                            m_bagTop = 0;
                            m_wantPocket = -1;
                        }
                        else if (m_cursor == (u8)BattleCommand::Pokemon && snap.partyCount > 0 && UI::Record::HostActive())
                        {
                            // As the game's list will open: on the first Pokémon that could come in.
                            m_peek = BattlePage::Party;
                            m_forced = false;
                            m_popup = false;
                            m_peekCursor = 0;
                            for (u8 i = 1; i < snap.partyCount; i++)
                                if (snap.party[i].hp > 0 && !snap.party[i].egg)
                                {
                                    m_peekCursor = i;
                                    break;
                                }
                        }
                    }
                }
            }
            else
            {
                if (m_layout == BattleLayout::Bar && !m_description && UI::Record::HostActive()
                    && (pressed & (BattleKeys::Up | BattleKeys::Down | BattleKeys::Left | BattleKeys::Right)))
                {
                    // Stars Deluxe HUD: the moves are on a diamond (BattleMenuDraw.cpp), so a
                    // direction goes straight to the move drawn there: up, right, down, left.
                    const u8 target = (pressed & BattleKeys::Up) ? 0 : (pressed & BattleKeys::Right) ? 1
                                    : (pressed & BattleKeys::Down) ? 2 : 3;
                    if (target < snap.moveCount)
                        m_cursor = target;
                }
                else if (m_layout == BattleLayout::Bar && !m_description && (pressed & (BattleKeys::Up | BattleKeys::Down)))
                {
                    // Stars Deluxe: the bar layout shows the moves as a 2-column grid, so Up and
                    // Down stay in the column (wrapping between its two rows) instead of walking
                    // the list, which sent Down from the top right to the bottom left. (With a
                    // move's description open there is no grid on screen: list order.)
                    const u8 other = m_cursor < 2 ? m_cursor + 2 : m_cursor - 2;
                    if (other < snap.moveCount)
                        m_cursor = other;
                }
                else if (pressed & BattleKeys::Up)
                    m_cursor = StepCursor(m_cursor, snap.moveCount, -1);
                else if (pressed & BattleKeys::Down)
                    m_cursor = StepCursor(m_cursor, snap.moveCount, 1);
                else if (m_layout == BattleLayout::Bar && (pressed & (BattleKeys::Left | BattleKeys::Right)))
                {
                    // Horizontal movement stays in the grid row; an odd final
                    // row with a single move stays put.
                    const u8 adjacent = m_cursor ^ 1;
                    if (adjacent < snap.moveCount)
                        m_cursor = adjacent;
                }
                else if (pressed & BattleKeys::B)
                    m_queued = MoveBack;
                else if ((pressed & BattleKeys::A) && m_cursor < snap.moveCount)
                {
                    // A move without PP isn't sent while another has some;
                    // with none left the game uses Struggle whichever is tapped.
                    bool anyPp = false;
                    for (u8 i = 0; i < snap.moveCount; i++)
                        anyPp = anyPp || snap.moves[i].pp > 0;
                    const MoveRow &row = snap.moves[m_cursor];
                    if (m_zMode && !(snap.zSlots & (1u << m_cursor)))
                        m_note = snap.zSlots ? "No Z-Power in this slot" : "Z rows unconfirmed: panel / B";
                    else if (row.pp == 0 && anyPp)
                        m_note = (row.name.empty() ? std::string("That move") : row.name) + " has no PP left";
                    else {
                        m_spread = row.spread || SpreadTarget(row.target);
                        m_moveTarget = row.target;
                        m_queued = MoveActions[m_cursor];
                        m_lastMove = m_cursor;
                    }
                }
            }
        }

        const u32 settle = m_page == BattlePage::Command ? CommandSettleFrames : MovesSettleFrames;
        if (m_queued != nullptr && m_stable >= settle)
        {
            if (m_page == BattlePage::Moves && m_queued != MoveBack && m_power != BattlePower::None && !m_powerSent)
            {
                if (snap.power != m_power) {
                    m_queued = nullptr;
                    m_power = BattlePower::None;
                    m_note = "Power unavailable: no button";
                    return out;
                }
                out.tap = m_power == BattlePower::Z ? "battle_moves.z_power" : "battle_moves.mega";   // Ultra Burst: Mega's spot
                m_powerSent = true;
                if (m_power == BattlePower::Z) m_zMode = true;
                m_powerWait = 0;
                return out;
            }
            if (m_page == BattlePage::Moves && m_zMode && m_queued != MoveBack) {
                if (!(snap.zSlots & (1u << m_cursor))) {
                    m_queued = nullptr;
                    m_note = "No Z-Power in this slot";
                    return out;
                }
                static const char *const zActions[] = {"battle-z-move1", "battle-z-move2", "battle-z-move3", "battle-z-move4"};
                m_queued = zActions[m_cursor];
            }
            out.action = m_queued;
            if (m_queued == CommandBack)
            {
                // The game stays on its command menu (now the first Pokemon's): nothing to
                // wait for, the snapshot's chooser follows.
                m_queued = nullptr;
                return out;
            }
            if (m_page == BattlePage::Moves && m_queued != MoveBack)
                m_turnSent = true;
            if (m_queued == CommandActions[(int)BattleCommand::Pokemon])
                m_sentPokemon = true;
            if (m_page == BattlePage::Command && m_queued == CommandActions[(int)BattleCommand::Run] && !BattleCanRun(snap.kind)) {
                out.action = nullptr;
                m_note = "Can't run from a trainer";
                m_queued = nullptr;
                return out;
            }
            m_pendingRun = m_page == BattlePage::Command && m_queued == CommandActions[(int)BattleCommand::Run];
            m_queued = nullptr;
            m_pending = true;
            m_pendingFrames = 0;
        }
        return out;
    }

    bool BattleMenu::Visible(void) const
    {
        // Before the first command menu only the intro's objects come up.
        if (Prompt())
            return m_seenCommand && m_stable >= PromptShowFrames;
        return m_page != BattlePage::Hidden
               && (m_page != BattlePage::Command || m_stable >= (m_turnSent ? ShowFrames : QuickShowFrames));
    }

    bool BattleMenu::Prompt(void) const
    {
        return m_page == BattlePage::Game && (m_menu == GameMenu::Other || m_menu == GameMenu::Question) && !m_fromGame
               && !m_afterCatch;
    }

    std::string BattleMenu::Status(const BattleSnapshot &snap) const
    {
        static const char *const pages[] = { "hidden", "command", "moves", "game", "party", "bag", "question", "target" };
        std::string out = std::string("battle-ui: page ") + pages[(int)m_page];
        if (m_page == BattlePage::Command)
            out += Format(", cursor %u of %u (", m_cursor, (unsigned)BattleCommand::Count)
                   + CommandLabel((BattleCommand)m_cursor) + ")";
        else if (m_page == BattlePage::Moves && m_cursor < snap.moveCount)
        {
            const MoveRow &row = snap.moves[m_cursor];
            out += Format(", cursor %u of %u (", m_cursor, snap.moveCount) + row.name + ", " + TypeName(row.type);
            const char *effect = EffectLabel(row.effect);
            out += std::string(effect[0] ? ", " : "") + effect + Format(", PP %u/%u)", row.pp, row.maxPp);
        }
        else if (m_page == BattlePage::Party)
        {
            out += Format(", cursor %u of %u", m_cursor, snap.partyCount);
            if (m_cursor < snap.partyCount)
            {
                const BattlePartyMon &mon = snap.party[m_cursor];
                out += " (" + mon.name + Format(" Lv%u %u/", mon.level, mon.hp) + Format("%u)", mon.maxHp);
            }
            if (m_forced)
                out += ", forced";
            if (m_popup)
                out += m_popupCursor == 0 ? ", menu Switch" : ", menu Cancel";
        }
        else if (m_page == BattlePage::Bag)
        {
            out += std::string(", ") + BattlePocketName(snap.bagPocket);
            if (snap.bagPick)
                out += Format(", pick %u of %u", m_pickCursor, snap.partyCount)
                       + (m_pickCursor < snap.partyCount
                          ? " (" + snap.party[m_pickCursor].name
                            + Format(" %u/%u)", snap.party[m_pickCursor].hp, snap.party[m_pickCursor].maxHp)
                          : std::string());
            else
            {
                out += Format(", cursor %u of %u", m_bagCursor, snap.bagItemCount);
                if (m_bagCursor < snap.bagItemCount)
                    out += " (" + snap.bagItems[m_bagCursor].name + Format(" x%u)", snap.bagItems[m_bagCursor].count);
            }
            if (snap.bagItemPage)
                out += ", item page";
            if (snap.bagNoRoom)
                out += ", no room for a catch";
        }
        else if (m_page == BattlePage::Question)
            out += Format(", cursor %u (", m_cursor) + (m_cursor == 0 ? "Use next Pok\xC3\xA9mon)" : "Run)");
        else if (m_page == BattlePage::Target)
            out += Format(", cursor %u (", m_cursor) + TargetLabel(m_cursor) + Format("), vt %08X", snap.otherVtable);
        else if (m_page == BattlePage::Game)
        {
            static const char *const menus[] = { "none", "command", "moves", "pokemon", "bag", "other",
                                                 "pokemon page", "question", "target" };
            out += snap.afterCatch ? std::string(", after catch") : std::string(", game ") + menus[(int)snap.menu];
            if (Prompt())
                out += Format(", prompt, vt %08X", snap.otherVtable) + (snap.menu == GameMenu::Question
                                                                         ? Format(", message 0x%X", snap.question)
                                                                         : std::string());
        }
        if (m_pending)
            out += ", sent";
        if (Busy())
            out += ", busy" + (m_busyText.empty() ? std::string() : ": " + m_busyText);
        if (!m_note.empty())
            out += ", note: " + m_note;
        return out;
    }
}
}
