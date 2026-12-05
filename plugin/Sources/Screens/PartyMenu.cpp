#include "Screens/PartyMenu.hpp"
#include "UI/Text.hpp"
#include "UI/IconService.hpp"

#include <cstdio>

#include "UI/GameAssets.hpp"
#include "UI/Layout.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using UI::Rgb;
    namespace Theme = UI::Theme;

    const char *const SceneTeach = "WazaOshie";

    // HID key bits (same values as CTRPF's Key::), for the actions.
    static const u32 KeyA = 1u << 0;
    static const u32 KeyUp = 1u << 6, KeyDown = 1u << 7;

    // The game's item menu entries (docs/BAG.md). The Party screen's Bag
    // has its own Use 0x06 and Give 0x07 (Escape Rope: 06 07 11; TM: 06 11),
    // the field Bag Use 0x00 and Give 0x03.
    static const u8 CmdGive = 0x03, CmdPartyGive = 0x07, CmdFreeSpace = 0x04, CmdCancel = 0x11, CmdYes = 0x12,
                    CmdNo = 0x13;

    const char *PartyStatusName(u32 status)
    {
        static const char *const names[] = { "", "PAR", "SLP", "FRZ", "BRN", "PSN" };
        return status < 6 ? names[status] : "?";
    }

    static u32 s_marksStatus = 0xFF, s_marksPokerus = 0xFF;
    void SetMarksTest(u32 status, u32 pokerus) { s_marksStatus = status; s_marksPokerus = pokerus; }
    void ApplyMarksTest(u32 &status, u8 &pokerus)
    {
        if (s_marksStatus != 0xFF) status = s_marksStatus;
        if (s_marksPokerus != 0xFF) pokerus = (u8)s_marksPokerus;
    }

    const char *PartyPocketName(PartyPocket pocket)
    {
        static const char *const names[] = { "Medicine", "Items", "TMs", "Berries" };
        return (u32)pocket < (u32)PartyPocket::Count ? names[(u32)pocket] : "?";
    }

    const char *PartyPocketButton(PartyPocket pocket)
    {
        static const char *const buttons[] = { "bag.pocket_medicine", "bag.pocket_items", "bag.pocket_tms",
                                               "bag.pocket_berries" };
        return buttons[(u32)pocket < (u32)PartyPocket::Count ? (u32)pocket : 0];
    }

    bool PartyPocketAllowed(PartyPocket pocket, bool give)
    {
        return (u32)pocket < (u32)PartyPocket::Count && !(give && pocket == PartyPocket::TMs);
    }

    PartyPocket PartyNextPocket(PartyPocket pocket, int dir, bool give)
    {
        const int n = (int)PartyPocket::Count;
        int p = (int)pocket;
        for (int i = 0; i < n; i++)
        {
            p = (p + (dir < 0 ? n - 1 : 1)) % n;
            if (PartyPocketAllowed((PartyPocket)p, give))
                return (PartyPocket)p;
        }
        return pocket;
    }

    bool PartyUseViaRestore(PartyPocket pocket)
    {
        return pocket == PartyPocket::Medicine || pocket == PartyPocket::Berries;
    }

    const char *PartyMenuLabel(PartyMenuItem item)
    {
        static const char *const labels[] = { "Summary", "Use item", "Give item", "Take item", "Move", "Cancel" };
        return (u32)item < (u32)PartyMenuItem::Count ? labels[(u32)item] : "?";
    }

    std::vector<PartyMenuItem> PartyMenuEntries(bool holding, int count)
    {
        std::vector<PartyMenuItem> entries = { PartyMenuItem::Summary, PartyMenuItem::UseItem, PartyMenuItem::GiveItem };
        if (holding)
            entries.push_back(PartyMenuItem::TakeItem);
        if (count > 1)
            entries.push_back(PartyMenuItem::Move);
        entries.push_back(PartyMenuItem::Cancel);
        return entries;
    }

    int PartyMove(int from, int dx, int dy, int count)
    {
        if (count <= 0)
            return 0;
        if (from < 0 || from >= count)
            return 0;
        int to = from;
        if (dx != 0)
        {
            const int col = from % 2;
            if ((dx > 0 && col == 0) || (dx < 0 && col == 1))
                to = from + (dx > 0 ? 1 : -1);
        }
        else if (dy != 0)
            to = from + 2 * (dy > 0 ? 1 : -1);
        return to >= 0 && to < count ? to : from;
    }

    int PartyListMove(int from, int dx, int dy, int count)
    {
        (void)dx;
        if (count <= 0 || from < 0 || from >= count)
            return 0;
        return dy == 0 ? from : (from + (dy > 0 ? 1 : -1) + count) % count;
    }

    // --- State ---

    void PartyMenuState::Reset(int count)
    {
        m_page = PartyPage::List;
        m_swapFrom = -1;
        SetCursor(m_cursor, count);
    }

    void PartyMenuState::SetCursor(int pos, int count)
    {
        m_cursor = count <= 0 ? 0 : pos < 0 ? 0 : pos >= count ? count - 1 : pos;
    }

    void PartyMenuState::Ask(int cursor)
    {
        m_page = PartyPage::Ask;
        m_ask = cursor < 0 ? 0 : cursor;
    }

    void PartyMenuState::EndAsk(void)
    {
        if (m_page == PartyPage::Ask)
            m_page = PartyPage::List;
    }

    u32 PartyMenuState::Keys(void) const
    {
        const u32 common = PartyKey::A | PartyKey::Up | PartyKey::Down | PartyKey::Left | PartyKey::Right
                         | PartyKey::X | PartyKey::Y | PartyKey::L | PartyKey::R | PartyKey::Start;
        return m_page == PartyPage::List ? common : common | PartyKey::B;
    }

    static int Direction(u32 keys, int &dx, int &dy)
    {
        dx = dy = 0;
        if (keys & PartyKey::Up)         dy = -1;
        else if (keys & PartyKey::Down)  dy = 1;
        else if (keys & PartyKey::Left)  dx = -1;
        else if (keys & PartyKey::Right) dx = 1;
        return dx != 0 || dy != 0;
    }

    PartyCommand PartyMenuState::TapCard(int pos, const PartyMenuInput &in)
    {
        // The list, or Move's second step (Swap: the Pokemon to trade places with).
        if ((m_page != PartyPage::List && m_page != PartyPage::Swap) || pos < 0 || pos >= in.count)
            return PartyCommand();
        m_cursor = pos;
        return Press(PartyKey::A, in);
    }

    PartyCommand PartyMenuState::TapOption(int index, const PartyMenuInput &in)
    {
        if (m_page != PartyPage::Menu || index < 0)
            return PartyCommand();
        m_menu = index;
        return Press(PartyKey::A, in);
    }

    PartyCommand PartyMenuState::Press(u32 keys, const PartyMenuInput &in)
    {
        PartyCommand cmd;
        const int count = in.count;
        if (count <= 0)
            return cmd;
        if (m_cursor >= count)
            m_cursor = count - 1;
        int dx, dy;
        const bool moved = Direction(keys, dx, dy);

        switch (m_page)
        {
        case PartyPage::List:
            if (moved)
                m_cursor = PartyDocked() ? PartyListMove(m_cursor, dx, dy, count) : PartyMove(m_cursor, dx, dy, count);
            else if (keys & PartyKey::A)
            {
                m_page = PartyPage::Menu;
                m_menu = 0;
            }
            else if ((keys & PartyKey::Y) && count > 1)
            {
                m_page = PartyPage::Swap;
                m_swapFrom = m_cursor;
            }
            break;

        case PartyPage::Menu:
        {
            const std::vector<PartyMenuItem> entries = PartyMenuEntries(in.holding, count);
            const int n = (int)entries.size();
            if (m_menu >= n)
                m_menu = n - 1;
            if (dy != 0)
                m_menu = (m_menu + dy + n) % n;
            else if (keys & PartyKey::B)
                m_page = PartyPage::List;
            else if (keys & PartyKey::A)
            {
                switch (entries[m_menu])
                {
                case PartyMenuItem::Summary:
                    m_page = PartyPage::List;
                    cmd.kind = PartyCommand::Summary;
                    cmd.pos = m_cursor;
                    break;
                case PartyMenuItem::UseItem:
                case PartyMenuItem::GiveItem:
                    m_give = entries[m_menu] == PartyMenuItem::GiveItem;
                    if (!PartyPocketAllowed(m_pocket, m_give))
                        m_pocket = PartyPocket::Medicine;
                    m_page = PartyPage::Items;
                    m_item = 0;
                    break;
                case PartyMenuItem::TakeItem:
                    m_page = PartyPage::List;
                    cmd.kind = PartyCommand::TakeItem;
                    cmd.pos = m_cursor;
                    break;
                case PartyMenuItem::Move:
                    m_page = PartyPage::Swap;
                    m_swapFrom = m_cursor;
                    break;
                default:
                    m_page = PartyPage::List;
                    break;
                }
            }
            break;
        }

        case PartyPage::Swap:
            if (moved)
                m_cursor = PartyDocked() ? PartyListMove(m_cursor, dx, dy, count) : PartyMove(m_cursor, dx, dy, count);
            else if (keys & PartyKey::B)
            {
                m_page = PartyPage::List;
                m_cursor = m_swapFrom;
                m_swapFrom = -1;
            }
            else if (keys & (PartyKey::A | PartyKey::Y))
            {
                if (m_cursor != m_swapFrom)
                {
                    cmd.kind = PartyCommand::Swap;
                    cmd.pos = m_swapFrom;
                    cmd.other = m_cursor;
                }
                m_page = PartyPage::List;
                m_swapFrom = -1;
            }
            break;

        case PartyPage::Items:
        {
            const int n = in.items != nullptr ? (int)in.items->size() : 0;
            if (dy != 0 && n > 0)
                m_item = (m_item + dy + n) % n;
            else if ((keys & (PartyKey::L | PartyKey::R)) || dx != 0)
            {
                m_pocket = PartyNextPocket(m_pocket, (keys & PartyKey::L) || dx < 0 ? -1 : 1, m_give);
                m_item = 0;
            }
            else if (keys & PartyKey::B)
                m_page = PartyPage::Menu;
            else if ((keys & PartyKey::A) && n > 0)
            {
                if (m_item >= n)
                    m_item = n - 1;
                cmd.kind = m_give ? PartyCommand::GiveItem : PartyCommand::UseItem;
                cmd.pos = m_cursor;
                cmd.pocket = m_pocket;
                cmd.item = m_item;
                m_page = PartyPage::List;
            }
            break;
        }

        case PartyPage::Ask:
        {
            const int n = in.choices;
            if (dy != 0 && n > 0)
                m_ask = (m_ask + dy + n) % n;
            else if ((keys & PartyKey::A) && n > 0)
            {
                cmd.kind = PartyCommand::Answer;
                cmd.choice = m_ask < n ? m_ask : n - 1;
                cmd.pos = m_cursor;
                m_page = PartyPage::List;
            }
            else if ((keys & PartyKey::B) && in.cancelChoice >= 0)
            {
                cmd.kind = PartyCommand::Answer;
                cmd.choice = in.cancelChoice;
                cmd.pos = m_cursor;
                m_page = PartyPage::List;
            }
            break;
        }
        }
        return cmd;
    }

    // --- Actions ---

    static const char *const SlotButtons[6] =
    {
        "party.slot1", "party.slot2", "party.slot3", "party.slot4", "party.slot5", "party.slot6",
    };
    static const char *const RowButtons[7] =
    {
        "bag.item_row1", "bag.item_row2", "bag.item_row3", "bag.item_row4",
        "bag.item_row5", "bag.item_row6", "bag.item_row7",
    };
    static const char *const MenuButtons[5] =
    {
        "party_bag_menu.from_bottom1", "party_bag_menu.from_bottom2", "party_bag_menu.from_bottom3",
        "party_bag_menu.from_bottom4", "party_bag_menu.from_bottom5",
    };
    static const char *const TeachButtons[5] =
    {
        "learn_moves.move1", "learn_moves.move2", "learn_moves.move3", "learn_moves.move4", "learn_moves.new",
    };

    static const char *Slot(int pos)
    {
        return SlotButtons[pos < 0 ? 0 : pos > 5 ? 5 : pos];
    }

    static void Begin(PartyAction &out, const std::string &name, const std::string &summary, const ActionCond &needs)
    {
        out.name = name;
        out.summary = summary;
        out.def.name = out.name.c_str();
        out.def.summary = out.summary.c_str();
        out.def.needs = needs;
        out.def.steps.clear();
    }

    static ActionCond PartyList(void)
    {
        return InScene(SceneParty).With(WorldPartyList);
    }

    // Tap a slot and wait for its menu ("What would you like to do with
    // ...?"), which dims the bottom bar.
    static void OpenSlotMenu(std::vector<ActionStep> &s, int pos)
    {
        s.push_back(StepTap(Slot(pos)));
        s.push_back(StepWaitFor(InScene(SceneParty).Without(WorldPartyList), 30).Retry(0, 1));
        s.push_back(StepWait(12));      // the menu slides in
    }

    // Slot menu -> Held Item: its submenu (Use/Give, Take, Move, Back).
    static void OpenHeldMenu(std::vector<ActionStep> &s, int pos)
    {
        OpenSlotMenu(s, pos);
        s.push_back(StepTap("party_slot_menu.held_item"));
        s.push_back(StepWait(15));
    }

    // Into the Bag, then the pocket's tab (the Bag reopens on the pocket it
    // showed last).
    static void EnterBag(std::vector<ActionStep> &s, PartyPocket pocket)
    {
        s.push_back(StepWaitFor(InScene(SceneBag), 180));
        s.push_back(StepWait(30));      // the Bag slides in
        s.push_back(StepTap(PartyPocketButton(pocket)));
        s.push_back(StepWait(20));
    }

    void MakePartySummaryAction(PartyAction &out, int pos)
    {
        Begin(out, "party-summary", "Party: tap the slot, Summary", PartyList());
        std::vector<ActionStep> &s = out.def.steps;
        OpenSlotMenu(s, pos);
        s.push_back(StepTap("party_slot_menu.summary"));
        s.push_back(StepWaitFor(InScene(SceneStatus), 180));
    }

    void MakePartySwapAction(PartyAction &out, int from, int to, int gameCursor)
    {
        Begin(out, "party-swap", "Party: Y button, cursor to the first, A, tap the second, B", PartyList());
        std::vector<ActionStep> &s = out.def.steps;
        s.push_back(StepTap("party.move_pokemon"));
        // "Which Pokémon do you want to move?" covers the bar.
        s.push_back(StepWaitFor(InScene(SceneParty).Without(WorldPartyList), 30).Retry(0, 1));
        s.push_back(StepWait(10));
        // In move mode a tap only moves the game's cursor; A picks.
        if (gameCursor != from)
        {
            s.push_back(StepTap(Slot(from)));
            s.push_back(StepWait(8));
        }
        s.push_back(StepPress(KeyA));
        s.push_back(StepWait(12));
        // "Where do you want to move it to?": a tap swaps at once.
        s.push_back(StepTap(Slot(to)));
        s.push_back(StepWait(45));
        // Back to "Which Pokémon...?"; B leaves move mode. No retry: a B
        // too many would close the Party screen.
        s.push_back(StepPress(ActionKeyB));
        s.push_back(StepWaitFor(PartyList(), 90));
    }

    void MakePartyRestoreAction(PartyAction &out, int pos, PartyPocket pocket)
    {
        Begin(out, "party-restore", "Party: tap the slot, Restore, the pocket's tab", PartyList());
        std::vector<ActionStep> &s = out.def.steps;
        OpenSlotMenu(s, pos);
        s.push_back(StepTap("party_slot_menu.restore"));
        EnterBag(s, pocket);
    }

    void MakePartyHeldBagAction(PartyAction &out, int pos, PartyPocket pocket)
    {
        Begin(out, "party-held-bag", "Party: tap the slot, Held Item, Use/Give, the pocket's tab", PartyList());
        std::vector<ActionStep> &s = out.def.steps;
        OpenHeldMenu(s, pos);
        s.push_back(StepTap("party_held_menu.use_give"));
        EnterBag(s, pocket);
    }

    void MakePartyTakeAction(PartyAction &out, int pos)
    {
        Begin(out, "party-take", "Party: tap the slot, Held Item, Take, B through the message", PartyList());
        std::vector<ActionStep> &s = out.def.steps;
        OpenHeldMenu(s, pos);
        s.push_back(StepTap("party_held_menu.take"));
        // "You received the X from Y." stays until B (the bar under it
        // doesn't read as the plain list meanwhile).
        s.push_back(StepWait(40));
        const s8 press = (s8)s.size();
        s.push_back(StepPress(ActionKeyB));
        // Only pressed again if the list didn't come back: one B too many
        // would close the Party screen.
        s.push_back(StepWaitFor(PartyList(), 60).Retry(press, 1));
    }

    void MakePartyBagRowAction(PartyAction &out, int row)
    {
        Begin(out, "party-bag-row", "Party's Bag: tap a shown row (item menu)", InScene(SceneBag));
        out.def.steps.push_back(StepTap(RowButtons[row < 0 ? 0 : row > 6 ? 6 : row]));
        out.def.steps.push_back(StepWait(20));
    }

    void MakePartyBagStepAction(PartyAction &out, bool up)
    {
        Begin(out, up ? "party-bag-up" : "party-bag-down", "Party's Bag: one D-pad step", InScene(SceneBag));
        out.def.steps.push_back(StepPress(up ? KeyUp : KeyDown));
        out.def.steps.push_back(StepWait(10));
    }

    void MakePartyBagTabAction(PartyAction &out, PartyPocket pocket)
    {
        Begin(out, "party-bag-tab", "Party's Bag: tap the pocket's tab", InScene(SceneBag));
        out.def.steps.push_back(StepTap(PartyPocketButton(pocket)));
        out.def.steps.push_back(StepWait(20));
    }

    void MakePartyBagMenuAction(PartyAction &out, int fromBottom)
    {
        const int i = fromBottom < 1 ? 0 : fromBottom > 5 ? 4 : fromBottom - 1;
        char name[32];
        std::snprintf(name, sizeof(name), "party-bag-menu%d", i + 1);
        Begin(out, name, "Party's Bag: tap a menu entry (counted from the bottom)", InScene(SceneBag));
        out.def.steps.push_back(StepTap(MenuButtons[i]));
        out.def.steps.push_back(StepWait(20));
    }

    void MakePartyYesNoAction(PartyAction &out, bool yes)
    {
        Begin(out, yes ? "party-bag-yes" : "party-bag-no", "Party's Bag: answer the question", InScene(SceneBag));
        out.def.steps.push_back(StepTap(yes ? "bag_yes_no.yes" : "bag_yes_no.no"));
        out.def.steps.push_back(StepWait(20));
    }

    void MakePartyMessageAction(PartyAction &out, bool bag)
    {
        Begin(out, bag ? "party-message-a" : "party-message-b", "A / B through a message",
              InScene(bag ? SceneBag : SceneParty));
        out.def.steps.push_back(StepPress(bag ? KeyA : ActionKeyB));
        out.def.steps.push_back(StepWait(15));
    }

    void MakePartyTeachAction(PartyAction &out, int row)
    {
        const int i = row < 0 ? 0 : row > 4 ? 4 : row;
        char name[32];
        std::snprintf(name, sizeof(name), i == 4 ? "party-teach-skip" : "party-teach-forget%d", i + 1);
        Begin(out, name, "Teaching screen: tap the row, then Forget this move / Give up", InScene(SceneTeach));
        std::vector<ActionStep> &s = out.def.steps;
        s.push_back(StepTap(TeachButtons[i]));
        s.push_back(StepWait(30));      // the move's page slides in
        s.push_back(StepTap("learn_confirm.yes"));
        // The screen goes; the Bag prints the result.
        s.push_back(StepWaitFor(NotInScene(SceneTeach), 240));
    }

    // B until the Bag is gone (a message, then the list), then the list.
    static void LeaveBag(std::vector<ActionStep> &s)
    {
        const s8 press = (s8)s.size();
        s.push_back(StepPress(ActionKeyB));
        s.push_back(StepWaitFor(NotInScene(SceneBag), 45).Retry(press, 4));
        s.push_back(StepWaitFor(PartyList(), 180));
    }

    void MakePartyBagBackAction(PartyAction &out)
    {
        Begin(out, "party-bag-back", "Party's Bag: B back to Party", InScene(SceneBag));
        LeaveBag(out.def.steps);
    }

    int PartyItemMenuEntry(const std::vector<u8> &commands, bool give)
    {
        const int n = (int)commands.size();
        for (int k = 0; k < n; k++)
        {
            const u8 c = commands[k];
            const bool isGive = c == CmdGive || c == CmdPartyGive;
            const bool match = give ? isGive : !isGive && c != CmdFreeSpace && c != CmdCancel && c != CmdYes && c != CmdNo;
            if (match)
                return n - k;
        }
        return 0;
    }

    PartyBagPlan PlanPartyBag(int target, int scroll, int rows, int count)
    {
        PartyBagPlan plan;
        if (target < 0 || target >= count || rows <= 0)
            return plan;
        if (target >= scroll && target < scroll + rows)
            plan.row = target - scroll;
        else
            plan.dir = target < scroll ? -1 : 1;
        return plan;
    }

    PartyFollowDo PartyFollow(PartyGame game, u32 stable)
    {
        // Frames each kind of screen must hold before acting: messages and
        // lists can flicker between two messages.
        switch (game)
        {
        case PartyGame::PartyList:  return stable >= 10 ? PartyFollowDo::Done : PartyFollowDo::Wait;
        case PartyGame::PartyOther: return stable >= 15 ? PartyFollowDo::Advance : PartyFollowDo::Wait;
        case PartyGame::BagList:    return stable >= 20 ? PartyFollowDo::LeaveBag : PartyFollowDo::Wait;
        case PartyGame::BagMessage: return stable >= 12 ? PartyFollowDo::Advance : PartyFollowDo::Wait;
        case PartyGame::BagYesNo:
        case PartyGame::BagMenu:    return stable >= 8 ? PartyFollowDo::Ask : PartyFollowDo::Wait;
        case PartyGame::Teach:      return stable >= 20 ? PartyFollowDo::Teach : PartyFollowDo::Wait;
        default:                    return PartyFollowDo::Wait;
        }
    }

    // --- Drawing ---

    // Party and summary backdrop: the game's green waves, as a gradient.
    static constexpr UI::Color BackTop     = Rgb(0x9A, 0xE8, 0x5A);
    static constexpr UI::Color BackBottom  = Rgb(0x2E, 0xB0, 0x3C);
    static constexpr UI::Color BackLine    = Rgb(0x14, 0x6E, 0x1C);
    static constexpr UI::Color DimVeil     = Rgb(0x00, 0x00, 0x00, 0x60);
    static constexpr UI::Color SwapColor   = Rgb(0x11, 0xB6, 0xFF);
    static constexpr UI::Color LabelBar    = Rgb(0x14, 0x6E, 0x1C);   // summary label column
    static constexpr UI::Color ValueTop    = Rgb(0xE2, 0xFA, 0xB8);
    static constexpr UI::Color ValueBottom = Rgb(0xC6, 0xF8, 0x8D);
    static constexpr UI::Color MoveFill    = Rgb(0xF2, 0xFF, 0xF2);
    static constexpr UI::Color DimText     = Rgb(0x50, 0x60, 0x50);

    // Stars Deluxe: the summary's rows in the shared style when the host draws (a light card
    // with a navy label column; values in ocean blue), the game's greens otherwise.
    // Stars Deluxe: the summary in the same navy rows as the Party focus card, with white
    // names and light blue values (the light cards and dark text are the native look).
    static UI::Color RowLow(const UI::Canvas &c)  { return Theme::Modern(c) ? Rgb(0x1B, 0x2C, 0x47) : ValueBottom; }
    static UI::Color RowHigh(const UI::Canvas &c) { return Theme::Modern(c) ? Rgb(0x1F, 0x32, 0x50) : ValueTop; }
    static UI::Color RowLabel(const UI::Canvas &c) { return Theme::Modern(c) ? Rgb(0x0B, 0x16, 0x27) : LabelBar; }
    static UI::Color CardEdge(const UI::Canvas &c) { return Theme::Modern(c) ? Rgb(0x34, 0x4A, 0x6C) : BackLine; }
    static UI::Color CardBody(const UI::Canvas &c) { return Theme::Modern(c) ? Rgb(0x1B, 0x2C, 0x47) : MoveFill; }
    static UI::Color ValueText(const UI::Canvas &c) { return Theme::Modern(c) ? Rgb(0x8C, 0xD2, 0xFF) : Theme::AccentText; }
    static UI::Color NameText(const UI::Canvas &c) { return Theme::Modern(c) ? Theme::WindowText : Theme::ListText; }

    static const int Pad = 6, ColGap = 6, RowGap = 4, FooterH = Theme::PromptHeight, FooterGap = 4;
    static const int CardW = (PartyArea.w - 2 * Pad - ColGap) / 2;
    static const int CardH = (PartyArea.h - 2 * Pad - FooterH - FooterGap - 2 * RowGap) / 3;

    static bool s_dock = false;
    static bool s_wideFooter = false;   // dock: Items / Ask pages use the whole layer's footer
    void PartySetDock(bool dock) { s_dock = dock; }
    bool PartyDocked(void) { return s_dock; }
    UI::Rect PartyListArea(void) { return s_dock ? PartyDockLayer : PartyArea; }

    UI::Rect PartyCardRect(int pos)
    {
        if (pos < 0 || pos > 5)
            pos = 0;
        if (s_dock)
            return UI::Rect{ PartyDock.x + 5, PartyDock.y + 5 + pos * 33, PartyDock.w - 10, 31 };
        // The right column sits a little lower, as on the game's screen.
        return UI::Rect{ PartyArea.x + Pad + (pos % 2) * (CardW + ColGap),
                         PartyArea.y + Pad + (pos / 2) * (CardH + RowGap) + (pos % 2) * 4, CardW, CardH - 4 };
    }

    static UI::Rect FooterRect(void)
    {
        if (s_dock && !s_wideFooter)
            return UI::Rect{ PartyDock.x + 6, PartyDock.Bottom() - 4 - FooterH, PartyDock.w - 12, FooterH };
        if (s_dock)
            return UI::Rect{ PartyDockLayer.x + Pad, PartyDockLayer.Bottom() - 4 - FooterH, PartyDockLayer.w - 2 * Pad, FooterH };
        return UI::Rect{ PartyArea.x + Pad, PartyArea.Bottom() - Pad - FooterH, PartyArea.w - 2 * Pad, FooterH };
    }

    static std::string Format(const char *fmt, int a, int b = 0)
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), fmt, a, b);
        return buf;
    }

    static void Backdrop(UI::Canvas &canvas, const UI::Rect &area)
    {
        if (Theme::Modern(canvas))
        {
            Theme::DrawSolidSurface(canvas, area, PartyRadius);   // solid: the game's page showed through
            return;
        }
        canvas.FillRoundRect(area, PartyRadius, BackLine);
        const UI::Rect in = UI::Inset(area, 2);
        for (int y = 0; y < in.h; y++)
        {
            const int t = in.h > 1 ? y * 255 / (in.h - 1) : 0;
            const UI::Color c = Rgb((u8)(BackTop.r + (BackBottom.r - BackTop.r) * t / 255),
                                    (u8)(BackTop.g + (BackBottom.g - BackTop.g) * t / 255),
                                    (u8)(BackTop.b + (BackBottom.b - BackTop.b) * t / 255));
            // Rounded corners: skip the corner pixels outside the radius.
            int inset = 0;
            const int r = PartyRadius - 2;
            const int dy = y < r ? r - y : y >= in.h - r ? y - (in.h - r - 1) : 0;
            while (inset < r && (r - inset) * (r - inset) + dy * dy > r * r)
                inset++;
            if (dy == 0)
                inset = 0;
            canvas.HLine(in.x + inset, in.y + y, in.w - 2 * inset, c);
        }
        // A few soft diagonal bands for the game's waves.
        // Their round ends extend past the endpoints; keep them inside the backdrop.
        const UI::Rect clip = canvas.GetClip();
        canvas.SetClip(UI::Intersect(clip, in));
        for (int k = 0; k < 6; k++)
            canvas.Line((float)(in.x + k * 70), (float)in.Bottom(), (float)(in.x + k * 70 + 90), (float)in.y, 10.0f,
                        Rgb(0xFF, 0xFF, 0xFF, 0x14));
        canvas.SetClip(clip);
    }

    static Theme::TextStyle Style(Theme::TextSize size, UI::Color color, UI::Align align = UI::Align::Left)
    {
        Theme::TextStyle s;
        s.size = size;
        s.color = color;
        s.align = align;
        return s;
    }

    // Fainted (0 HP) shows as a status of its own: an empty bar and "0/63" alone didn't say it.
    static const u32 FaintedStatus = 0x100;
    static u32 StatusOf(const PartyMonView &mon)
    {
        return mon.maxHp > 0 && mon.hp == 0 ? FaintedStatus : mon.status;
    }
    static const char *StatusLabel(u32 status)
    {
        return status == FaintedStatus ? "FNT" : PartyStatusName(status);
    }

    // A status badge ending at `right`; returns its left edge.
    // Its status pill (the game's colour, letters inside, 13 tall, centred on `midY`) and the
    // Pokérus mark, left to right from `x`; returns where the next thing starts (x if none).
    static int DrawStatus(UI::Canvas &canvas, const PartyMonView &mon, int x, int midY, bool pokerus = false)
    {
        const int py = midY - 13 / 2;
        const char *label = StatusLabel(StatusOf(mon));
        if (label[0] != '\0')
            x += Theme::DrawStatusPill(canvas, label, x, py) + 4;
        if (pokerus)
            if (const int pk = Theme::DrawPokerusMark(canvas, mon.pokerus, x, py))
                x += pk + 4;
        return x;
    }

    // The Pokérus mark on a name line (as the game shows it by the name), when it fits before
    // `limit`; returns its width with a gap (0 if none drawn).
    static int DrawPokerusByName(UI::Canvas &canvas, const PartyMonView &mon, int x, int midY, int limit)
    {
        const int pk = Theme::PokerusMarkWidth(mon.pokerus);
        if (pk == 0 || x + pk > limit)
            return 0;
        return Theme::DrawPokerusMark(canvas, mon.pokerus, x, midY - 13 / 2) + 4;
    }

    // A plate as on the game's Party screen: a green list-row plate, name
    // and gender, Lv., the HP bar with its numbers, the held item.
    static void DrawCard(UI::Canvas &canvas, const PartyMonView &mon, const UI::Rect &r, bool selected, bool source)
    {
        Theme::DrawRowBackground(canvas, r, Theme::RowKind::List);
        if (source)
            canvas.StrokeRoundRect(UI::Inset(r, -2), Theme::RowRadius + 2, SwapColor, 3);
        if (selected && !Theme::Modern(canvas))   // modern: one gliding frame (DrawParty)
        {
            Theme::DrawHighlightFrame(canvas, UI::Inset(r, -1), Theme::RowRadius + 1);
            Theme::DrawHighlightFrame(canvas, UI::Inset(r, -3), Theme::RowRadius + 3);
        }

        const Theme::TextStyle text = Style(Theme::TextSize::Body, Theme::RowText(canvas));
        const Theme::TextStyle small = Style(Theme::TextSize::Small, Theme::RowText(canvas));
        const int line = Theme::LineHeight(Theme::TextSize::Body);
        const int smallLine = Theme::LineHeight(Theme::TextSize::Small);
        UI::Rect inner = UI::Inset(r, 14, 4, 12, 4);
        // Stars Deluxe: the Pokemon's own pixel icon at the left of its card.
        if (mon.iconReady && Theme::Modern(canvas))
        {
            UI::Icons::Lock();
            if (const UI::PokeIcon *icon = UI::Icons::Find(mon.icon))
            {
                const UI::Rect tile = { r.x + 6, r.y + (r.h - 34) / 2, 42, 34 };
                canvas.FillRoundRect(tile, 8, Rgb(0x0E, 0x1B, 0x2E, 0x26));
                UI::DrawPokeIcon(canvas, *icon, tile.x + 1, tile.y + 2);
                inner = UI::Inset(r, 54, 4, 12, 4);
            }
            UI::Icons::Unlock();
        }

        if (!mon.valid || mon.egg)
        {
            Theme::DrawText(canvas, mon.valid ? std::string("Egg") : std::string("?"),
                            UI::Rect{ inner.x, inner.y, inner.w, line }, text);
            return;
        }

        // Line 1: name and gender (as the game: the gender sign at the
        // right end).
        const int haW = mon.hiddenAbility ? Theme::MeasureText("HA", Theme::TextSize::Small) + 6 : 0;
        const int nameRoom = inner.w - 16 - (mon.shiny ? 14 : 0) - (haW ? haW + 4 : 0);
        const int nameW = Theme::DrawText(canvas, mon.name, UI::Rect{ inner.x, inner.y, nameRoom, line }, text);
        if (mon.shiny)
            Theme::DrawShiny(canvas, inner.x + nameW + 2, inner.y + (line - 10) / 2);
        if (haW)
        {
            const UI::Rect pill = { inner.Right() - 20 - haW, inner.y + 3, haW, line - 6 };
            canvas.FillRoundRect(pill, 3, Theme::AccentText);
            Theme::DrawPillText(canvas, "HA", pill, Style(Theme::TextSize::Small, Theme::WindowLine, UI::Align::Center));
        }
        if (mon.gender < 2)
            Theme::DrawGender(canvas, inner.Right() - 12, inner.y + (line - 12) / 2, mon.gender == 1);

        // Line 2: Lv. (and status), the HP bar.
        const int y2 = inner.y + line;
        const std::string lv = UI::Tr("Lv.") + std::to_string(mon.level);
        int x2 = inner.x + Theme::DrawText(canvas, lv, UI::Rect{ inner.x, y2, inner.w / 2, smallLine }, small) + 6;
        x2 = DrawStatus(canvas, mon, x2, y2 + smallLine / 2);
        Theme::DrawHpBar(canvas, UI::Rect{ x2, y2 + (smallLine - Theme::GaugeHeight - 3) / 2, inner.Right() - x2,
                                           Theme::GaugeHeight + 3 }, mon.hp, mon.maxHp);

        // Line 3: held item, HP numbers.
        const int y3 = y2 + smallLine;
        const std::string hp = Format("%d/%d", mon.hp, mon.maxHp);
        const int hpW = Theme::MeasureText(hp, Theme::TextSize::Small);
        Theme::DrawText(canvas, hp, UI::Rect{ inner.Right() - hpW, y3, hpW, smallLine }, small);
        Theme::DrawText(canvas, mon.item.empty() ? std::string("No item") : mon.item,
                        UI::Rect{ inner.x, y3, inner.w - hpW - 6, smallLine },
                        Style(Theme::TextSize::Small, mon.item.empty() ? DimText : Theme::ListText));
    }

    // The game's question window: white text on the dark window, up to two
    // lines ('\n' between).
    static void DrawQuestion(UI::Canvas &canvas, const UI::Rect &r, const std::string &text)
    {
        Theme::DrawWindow(canvas, r);
        const size_t nl = text.find('\n');
        // The game's text is narrower than the system font: a line that
        // doesn't fit goes down to the small size.
        const int room = r.w - 2 * Theme::WindowPad - 4;
        const bool fits = Theme::MeasureText(text.substr(0, nl), Theme::TextSize::Body) <= room
                          && (nl == std::string::npos || Theme::MeasureText(text.substr(nl + 1), Theme::TextSize::Body) <= room);
        const Theme::TextSize size = fits ? Theme::TextSize::Body : Theme::TextSize::Small;
        const Theme::TextStyle white = Style(size, Theme::WindowText);
        const int line = Theme::LineHeight(size);
        const int lines = nl == std::string::npos ? 1 : 2;
        int y = r.y + (r.h - lines * line) / 2;
        Theme::DrawText(canvas, text.substr(0, nl), UI::Rect{ r.x + Theme::WindowPad + 2, y, r.w - 2 * Theme::WindowPad - 4, line },
                        white);
        if (lines == 2)
            Theme::DrawText(canvas, text.substr(nl + 1),
                            UI::Rect{ r.x + Theme::WindowPad + 2, y + line, r.w - 2 * Theme::WindowPad - 4, line }, white);
    }

    // Option pills stacked from `top`, the cursor on `cursor`.
    static volatile int s_optX = 0, s_optY = 0, s_optW = 0, s_optN = 0;
    int PartyOptionAt(int x, int y)
    {
        if (s_optN <= 0 || x < s_optX || x >= s_optX + s_optW || y < s_optY || y >= s_optY + s_optN * Theme::RowPitch)
            return -1;
        return (y - s_optY) / Theme::RowPitch;
    }

    static void DrawOptions(UI::Canvas &canvas, int x, int top, int w, const std::vector<std::string> &labels, int cursor)
    {
        s_optX = x; s_optY = top; s_optW = w; s_optN = (int)labels.size();
        for (int i = 0; i < (int)labels.size(); i++)
            Theme::DrawRow(canvas, UI::Rect{ x, top + i * Theme::RowPitch, w, Theme::OptionHeight },
                           Theme::RowKind::Option, labels[i], i == cursor);
    }

    static std::string MoveName(u16 move, const std::string &known)
    {
        if (!known.empty())
            return known;
        const UI::GameAssets *assets = UI::GetGameAssets();
        const std::string name = assets != nullptr ? assets->MoveName(move) : std::string();
        return name.empty() ? Format("Move %d", move) : name;
    }

    // A move as a light row: type plate, name, PP (max from the move table
    // when it is loaded).
    static void DrawMoveRow(UI::Canvas &canvas, const UI::Rect &r, u16 move, const std::string &name, u8 pp, bool selected)
    {
        Theme::DrawRowBackground(canvas, r, Theme::RowKind::List);
        const UI::GameAssets *assets = UI::GetGameAssets();
        const UI::MoveInfo info = assets != nullptr ? assets->Move(move) : UI::MoveInfo();
        int x = r.x + Theme::RowTextInset;
        if (info.valid)
        {
            Theme::DrawTypePlate(canvas, UI::Rect{ x, r.y + (r.h - Theme::TypePlateH) / 2, Theme::TypePlateW, Theme::TypePlateH },
                                 info.type, Theme::Upper(assets->TypeName(info.type)));
            x += Theme::TypePlateW + 6;
        }
        // Only the current PP is known here; never show a maximum below it (PP Ups).
        const std::string ppText = info.valid && info.pp ? Format("%d/%d", pp, pp > info.pp ? pp : info.pp) : Format("PP %d", pp);
        const int ppW = Theme::MeasureText("88/88", Theme::TextSize::Small) + 4;
        Theme::TextStyle ppStyle = Style(Theme::TextSize::Small, Theme::RowText(canvas), UI::Align::Right);
        Theme::DrawText(canvas, ppText, UI::Rect{ r.Right() - 12 - ppW, r.y, ppW, r.h }, ppStyle);
        Theme::DrawText(canvas, name, UI::Rect{ x, r.y, r.Right() - 16 - ppW - x, r.h },
                        Style(Theme::TextSize::Body, Theme::RowText(canvas)));
        if (selected)
            Theme::DrawCursor(canvas, r.x + 14, r.y + r.h / 2);
    }

    // The prompts fit the footer: a tighter gap first, then the middle prompts lose their
    // words (the first and last keep theirs). The dock's "B" was cut off at its edge.
    static void DrawPrompts(UI::Canvas &canvas, std::vector<std::pair<Theme::Button, std::string>> prompts)
    {
        const UI::Rect f = FooterRect();
        const auto width = [&](int gap) {
            int w = 0;
            for (const auto &p : prompts)
                w += Theme::PromptWidth(p.first, p.second) + gap;
            return w - gap;
        };
        int gap = 4;
        if (width(gap) > f.w)
            gap = 2;
        // Too wide: B's "Close"/"Back" goes first (B always backs out), then the others' words
        // from the right. A lone button with no word (a bare "Y") told the player nothing.
        if (width(gap) > f.w && !prompts.empty() && prompts.back().first == Theme::Button::B)
            prompts.back().second.clear();
        for (size_t i = prompts.size(); i-- > 1 && width(gap) > f.w;)
            prompts[i].second.clear();
        int x = f.x;
        for (const auto &p : prompts)
            x += Theme::DrawButtonPrompt(canvas, x, f.y, p.first, p.second) + gap;
    }

    // A message along the bottom, in the game's window.
    static void DrawFooterMessage(UI::Canvas &canvas, const std::string &text)
    {
        const UI::Rect f = FooterRect();
        const UI::Rect r = { f.x, f.Bottom() - 26, f.w, 26 };
        Theme::DrawWindow(canvas, r);
        // Shrunk to fit ("Tweet is now holding the Awa..." was cut short).
        Theme::TextStyle st = Style(Theme::TextSize::Small, Theme::WindowText);
        st.fit = true;
        Theme::DrawText(canvas, text, UI::Inset(r, Theme::WindowPad + 2, 0, Theme::WindowPad, 0), st);
    }

    static const int ItemRowsShown = 5;

    // Stars Deluxe dock: one Pokemon per compact row (icon, name, level, HP).
    static void DrawDockRow(UI::Canvas &canvas, const PartyMonView &mon, const UI::Rect &r, bool source)
    {
        canvas.FillRoundRect(r, 9, Theme::SurfaceRaised);
        canvas.StrokeRoundRect(r, 9, source ? Theme::Coral : Theme::SurfaceEdge, source ? 2 : 1);
        if (mon.iconReady)
        {
            UI::Icons::Lock();
            if (const UI::PokeIcon *icon = UI::Icons::Find(mon.icon))
                UI::DrawPokeIcon(canvas, *icon, r.x + 2, r.y + (r.h - UI::PokeIconH) / 2);
            UI::Icons::Unlock();
        }
        const int x = r.x + 44, right = r.Right() - 7;
        if (mon.itemId != 0)
            canvas.FillRoundRect(UI::Rect{ r.x + 4, r.y + 4, 5, 5 }, 2, Theme::SunGold);
        if (!mon.valid || mon.egg)
        {
            Theme::DrawText(canvas, mon.valid ? std::string("Egg") : std::string("?"), UI::Rect{ x, r.y + 7, right - x, 16 },
                            Style(Theme::TextSize::Small, Theme::WindowText));
            return;
        }
        const std::string lv = UI::Tr("Lv.") + std::to_string(mon.level);
        const int lvW = Theme::MeasureText(lv, Theme::TextSize::Small);
        Theme::DrawText(canvas, lv, UI::Rect{ right - lvW, r.y + 1, lvW, 15 }, Style(Theme::TextSize::Small, Rgb(0xB8, 0xC4, 0xD6)));
        const int nameW = Theme::DrawText(canvas, mon.name, UI::Rect{ x, r.y + 1, right - lvW - 18 - x, 15 },
                                          Style(Theme::TextSize::Small, Theme::WindowText));
        if (mon.gender < 2)
            Theme::DrawText(canvas, mon.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80", UI::Rect{ x + nameW + 2, r.y + 1, 12, 15 },
                            Style(Theme::TextSize::Small, mon.gender == 0 ? Rgb(0x5A, 0xB4, 0xFF) : Rgb(0xFF, 0x7A, 0xA8)));
        DrawPokerusByName(canvas, mon, x + nameW + (mon.gender < 2 ? 16 : 4), r.y + 9, right - lvW - 4);
        const std::string hp = Format("%d/%d", mon.hp, mon.maxHp);
        const int hpW = Theme::MeasureText(hp, Theme::TextSize::Small);
        Theme::DrawText(canvas, hp, UI::Rect{ right - hpW, r.y + 15, hpW, 15 }, Style(Theme::TextSize::Small, Theme::WindowText));
        const int barX = DrawStatus(canvas, mon, x, r.y + 23);
        Theme::DrawHpBar(canvas, UI::Rect{ barX, r.y + 21, right - hpW - 6 - barX, 5 }, mon.hp, mon.maxHp);
    }

    // Stars Deluxe: in the field the Party scene has no world behind it, so the space left
    // of the dock shows the highlighted Pokemon: name, level, HP, item and its moves.
    static constexpr UI::Rect FocusCard = { 14, 24, 190, 192 };
    static constexpr int FocusPlateW = 58;
    static void DrawFocusCard(UI::Canvas &canvas, const PartyMonView &mon)
    {
        const UI::Rect c = FocusCard;
        Theme::DrawSurface(canvas, c, 14);   // the lagoon panel, as the Party list beside it
        const int x = c.x + 10, right = c.Right() - 10;
        if (mon.iconReady)
        {
            UI::Icons::Lock();
            if (const UI::PokeIcon *icon = UI::Icons::Find(mon.icon))
                UI::DrawPokeIcon(canvas, *icon, x - 4, c.y + 6);
            UI::Icons::Unlock();
        }
        const int tx = x + 40;
        if (!mon.valid || mon.egg)
        {
            Theme::DrawText(canvas, mon.valid ? std::string("Egg") : std::string("?"), UI::Rect{ tx, c.y + 13, right - tx, 16 },
                            Style(Theme::TextSize::Body, Theme::WindowText));
            return;
        }
        // Name row: name, gender, gold level chip at the right.
        const std::string lv = UI::Tr("Lv.") + std::to_string(mon.level);
        const int lvW = Theme::MeasureText(lv, Theme::TextSize::Small) + 10;
        const UI::Rect chip = { right - lvW, c.y + 8, lvW, 14 };
        canvas.FillRoundRect(chip, 7, Theme::SunGold);
        Theme::DrawText(canvas, lv, UI::Rect{ chip.x, chip.y - 1, chip.w, 15 },
                        Style(Theme::TextSize::Small, Rgb(0x0E, 0x1B, 0x2E), UI::Align::Center));
        const int nameW = Theme::DrawText(canvas, mon.name, UI::Rect{ tx, c.y + 6, chip.x - 16 - tx, 17 },
                                          Style(Theme::TextSize::Body, Theme::WindowText));
        if (mon.gender < 2)
            Theme::DrawText(canvas, mon.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80", UI::Rect{ tx + nameW + 2, c.y + 7, 12, 15 },
                            Style(Theme::TextSize::Small, mon.gender == 0 ? Rgb(0x5A, 0xB4, 0xFF) : Rgb(0xFF, 0x7A, 0xA8)));
        // Pokérus under the name row's right end, beside the species line.
        if (const int pk = Theme::PokerusMarkWidth(mon.pokerus))
            Theme::DrawPokerusMark(canvas, mon.pokerus, right - pk, c.y + 23);
        if (mon.shiny)
            Theme::DrawText(canvas, "\xE2\x98\x85", UI::Rect{ chip.x - 13, c.y + 7, 12, 15 }, Style(Theme::TextSize::Small, Theme::SunGold));
        // The species under a nickname.
        if (!mon.species.empty() && mon.species != mon.name)
            Theme::DrawText(canvas, mon.species, UI::Rect{ tx, c.y + 22, right - tx, 14 },
                            Style(Theme::TextSize::Small, Rgb(0x9A, 0xA6, 0xB8)));
        // HP: bar and numbers.
        int y = c.y + 40;
        const std::string hp = Format("%d/%d", mon.hp, mon.maxHp);
        const int hpW = Theme::MeasureText(hp, Theme::TextSize::Small);
        Theme::DrawText(canvas, "HP", UI::Rect{ x, y, 18, 15 }, Style(Theme::TextSize::Small, Theme::Accent(canvas)));
        const int barX = DrawStatus(canvas, mon, x + 20, y + 8);
        Theme::DrawHpBar(canvas, UI::Rect{ barX, y + 5, right - hpW - 8 - barX, 6 }, mon.hp, mon.maxHp);
        Theme::DrawText(canvas, hp, UI::Rect{ right - hpW, y, hpW, 15 }, Style(Theme::TextSize::Small, Theme::WindowText));
        // Held item.
        y += 18;
        canvas.FillRoundRect(UI::Rect{ x + 1, y + 5, 6, 6 }, 3, mon.itemId != 0 ? Theme::SunGold : Rgb(0x5A, 0x68, 0x80));
        Theme::DrawText(canvas, mon.itemId != 0 ? mon.item : std::string("No item"), UI::Rect{ x + 12, y, right - x - 12, 15 },
                        Style(Theme::TextSize::Small, mon.itemId != 0 ? Theme::WindowText : Rgb(0x9A, 0xA6, 0xB8)));
        y += 20;
        canvas.FillRect(UI::Rect{ x, y, right - x, 1 }, Theme::SurfaceEdge);
        y += 6;
        // Moves: type plate, name, PP.
        const UI::GameAssets *assets = UI::GetGameAssets();
        for (int i = 0; i < 4; i++, y += 23)
        {
            const UI::Rect r = { x - 4, y, right - x + 8, 21 };
            canvas.FillRoundRect(r, 8, Theme::SurfaceRaised);
            if (mon.moves[i] == 0)
            {
                Theme::DrawText(canvas, "-", UI::Rect{ r.x + 8, r.y + 3, 20, 15 }, Style(Theme::TextSize::Small, Rgb(0x9A, 0xA6, 0xB8)));
                continue;
            }
            const UI::MoveInfo info = assets != nullptr ? assets->Move(mon.moves[i]) : UI::MoveInfo();
            int nx = r.x + 4;
            if (info.valid)
            {
                // A little wider than the usual plate: ELECTRIC and FIGHTING fit whole.
                Theme::DrawTypePlate(canvas, UI::Rect{ nx, r.y + (r.h - Theme::TypePlateH) / 2, FocusPlateW, Theme::TypePlateH },
                                     info.type, Theme::Upper(assets->TypeName(info.type)));
                nx += FocusPlateW + 4;
            }
            const int maxPp = info.valid ? info.pp * (5 + (mon.ppUps[i] > 3 ? 3 : mon.ppUps[i])) / 5 : 0;
            const std::string pp = maxPp > 0 ? Format("%d/%d", mon.pp[i], maxPp) : Format("%d", mon.pp[i]);
            const int ppW = Theme::MeasureText(pp, Theme::TextSize::Small);
            Theme::DrawText(canvas, pp, UI::Rect{ r.Right() - 5 - ppW, r.y + 3, ppW, 15 },
                            Style(Theme::TextSize::Small, maxPp > 0 && mon.pp[i] * 4 <= maxPp ? Theme::SunGold : Rgb(0xB8, 0xC4, 0xD6)));
            Theme::DrawText(canvas, MoveName(mon.moves[i], mon.moveNames[i]), UI::Rect{ nx, r.y + 3, r.Right() - 8 - ppW - nx, 15 },
                            Style(Theme::TextSize::Small, Theme::WindowText));
        }
    }

    void DrawParty(UI::Canvas &canvas, const PartyView &view)
    {
        canvas.Page(1);
        const bool dock = s_dock && Theme::Modern(canvas);
        s_wideFooter = dock && (view.page == PartyPage::Items || view.page == PartyPage::Ask);
        const UI::Rect PartyArea = dock ? PartyDockLayer : OneScreen::PartyArea;   // the pages below
        if (dock)
        {
            // The game's Party scene shows a plain pattern behind the menu (not the world):
            // a frosted navy veil over it, then the dock.
            // (Not in battle: there the battlefield is behind it and stays in view. The
            // after-catch swap picker, 3, is like the field's: the one shown is the one that would go
            // to a Box.)
            if (view.battlePrompts == 0 || view.battlePrompts >= 3)
            {
                canvas.FillRoundRect(UI::Rect{ PartyDockLayer.x, PartyDockLayer.y, PartyDock.x - PartyDockLayer.x + 14, PartyDockLayer.h },
                                     14, Rgb(0x0E, 0x1B, 0x2E, 0xC8));
                // The focus card while choosing (the action pop-out takes this side otherwise).
                if ((view.page == PartyPage::List || view.page == PartyPage::Swap) && view.busy.empty()
                    && view.cursor >= 0 && view.cursor < (int)view.mons.size())
                {
                    canvas.Group((u16)(70 + view.cursor));
                    DrawFocusCard(canvas, view.mons[view.cursor]);
                    canvas.Group(0);
                }
            }
            Backdrop(canvas, PartyDock);
        }
        else
            Backdrop(canvas, PartyArea);

        const bool popup = view.page == PartyPage::Menu || view.page == PartyPage::Items || view.page == PartyPage::Ask;
        for (int i = 0; i < (int)view.mons.size() && i < 6; i++)
        {
            if (dock)
            {
                canvas.Group((u16)(10 + i));
                DrawDockRow(canvas, view.mons[i], PartyCardRect(i), view.page == PartyPage::Swap && i == view.swapFrom);
                canvas.Group(0);
            }
            else
            DrawCard(canvas, view.mons[i], PartyCardRect(i), i == view.cursor && view.busy.empty() && view.page != PartyPage::Ask,
                     view.page == PartyPage::Swap && i == view.swapFrom);
        }
        if (Theme::Modern(canvas) && view.cursor >= 0 && view.cursor < (int)view.mons.size()
            && view.busy.empty() && view.page != PartyPage::Ask)
        {
            canvas.Tag(530, 110);
            Theme::DrawHighlightFrame(canvas, UI::Inset(PartyCardRect(view.cursor), -2), dock ? 11 : Theme::RowRadius + 2);
        }
        if (view.mons.empty())
            Theme::DrawText(canvas, "Reading the party...", PartyCardRect(0),
                            Style(Theme::TextSize::Body, Theme::ListText, UI::Align::Center));
        if (dock && (popup || !view.busy.empty()))
            canvas.FillRoundRect(UI::Inset(PartyDock, 2), PartyRadius - 2, Rgb(0x05, 0x0C, 0x18, 0x90));
        else if (popup || !view.busy.empty())
            canvas.FillRoundRect(UI::Inset(PartyArea, 2), PartyRadius - 2, DimVeil);

        const std::string name = view.cursor >= 0 && view.cursor < (int)view.mons.size()
                                 ? view.mons[view.cursor].name : std::string();
        const bool holding = view.cursor >= 0 && view.cursor < (int)view.mons.size() && view.mons[view.cursor].itemId != 0;
        const int qx = PartyArea.x + Pad, qw = PartyArea.w - 2 * Pad;
        const UI::Rect question = { qx, PartyArea.y + Pad, qw, 48 };

        if (view.page == PartyPage::Menu)
        {
            // As the game's: the question on top, the options down the
            // right, touching (28 px pitch), no prompts under them.
            const UI::Rect q = { qx, question.y, qw, 44 };
            std::vector<std::string> labels;
            for (PartyMenuItem item : PartyMenuEntries(holding, (int)view.mons.size()))
                labels.push_back(PartyMenuLabel(item));
            const int w = 160;
            if (Theme::Modern(canvas))
            {
                // Stars Deluxe: a context panel on the right with the Pokémon's name as its
                // heading, instead of a question bar across the party cards.
                const int ow = dock ? 124 : w;
                const int pw = ow + 16, ph = 30 + (int)labels.size() * Theme::RowPitch + 6;
                UI::Rect panel = { PartyArea.Right() - Pad - pw, PartyArea.y + (PartyArea.h - ph) / 2, pw, ph };
                if (dock)
                {
                    // Pops out to the left of the dock, level with the chosen row.
                    const UI::Rect row = PartyCardRect(view.cursor < 0 ? 0 : view.cursor);
                    panel.x = PartyDock.x - 4 - pw;
                    panel.y = std::max<int>(PartyDockLayer.y, std::min<int>(row.y + row.h / 2 - ph / 2, PartyDockLayer.Bottom() - ph));
                }
                Theme::DrawSurface(canvas, panel, 14);
                Theme::DrawText(canvas, name, UI::Rect{ panel.x + 8, panel.y + 7, panel.w - 16, 18 },
                                Style(Theme::TextSize::Small, Theme::SunGold, UI::Align::Center));
                DrawOptions(canvas, panel.x + 8, panel.y + 30, ow, labels, view.menuCursor);
            }
            else
            {
                DrawQuestion(canvas, q, "What would you like to do\nwith " + name + "?");
                DrawOptions(canvas, PartyArea.Right() - Pad - w, q.Bottom() + 4, w, labels, view.menuCursor);
            }
        }
        else if (view.page == PartyPage::Items)
        {
            if (dock) Theme::DrawSurface(canvas, PartyDockLayer, PartyRadius);
            DrawQuestion(canvas, question, std::string(view.giving ? "Give " : "Use ") + "an item " +
                                           (view.giving ? "to " : "on ") + name + "\n< " +
                                           PartyPocketName(view.pocket) + " >");
            int first = view.itemCursor - ItemRowsShown / 2;
            if (first > (int)view.items.size() - ItemRowsShown)
                first = (int)view.items.size() - ItemRowsShown;
            if (first < 0)
                first = 0;
            // The rows take the panel's width (room for the scroll marks at the left): at 230 px
            // they left the left part of the panel empty.
            const int w = PartyArea.w - 2 * Pad - 16, x = PartyArea.Right() - Pad - w;
            int y = question.Bottom() + 4;
            if (view.items.empty())
                Theme::DrawRow(canvas, UI::Rect{ x, y, w, Theme::RowHeight }, Theme::RowKind::List, "(nothing here)", false);
            for (int i = first; i < (int)view.items.size() && i < first + ItemRowsShown; i++, y += Theme::RowPitch)
            {
                const UI::Rect row = { x, y, w, Theme::RowHeight };
                Theme::DrawRow(canvas, row, Theme::RowKind::List, view.items[i].name, i == view.itemCursor);
                Theme::DrawText(canvas, Format("x%d", view.items[i].count), UI::Rect{ row.x, row.y, row.w - 14, row.h },
                                Style(Theme::TextSize::Small, Theme::ListText, UI::Align::Right));
            }
            if (first > 0)
                Theme::DrawText(canvas, "^", UI::Rect{ x - 14, question.Bottom() + 4, 12, 19 },
                                Style(Theme::TextSize::Body, Theme::WindowText));
            if (first + ItemRowsShown < (int)view.items.size())
                Theme::DrawText(canvas, "v", UI::Rect{ x - 14, y - 20, 12, 19 }, Style(Theme::TextSize::Body, Theme::WindowText));
        }
        else if (view.page == PartyPage::Ask)
        {
            if (dock) Theme::DrawSurface(canvas, PartyDockLayer, PartyRadius);
            const bool two = view.ask.title.find('\n') != std::string::npos;
            const UI::Rect q = { qx, PartyArea.y + Pad, qw, two ? 48 : 30 };
            DrawQuestion(canvas, q, Theme::FormatPanelHint(view.ask.title));
            if (view.ask.moves)
            {
                const int w = std::min<int>(300, PartyArea.w - 2 * Pad), x = PartyArea.Right() - Pad - w, h = 28;
                for (int i = 0; i < (int)view.ask.choices.size(); i++)
                {
                    const PartyChoice &c = view.ask.choices[i];
                    const UI::Rect row = { x, q.Bottom() + 4 + i * (h + 2) + (i == 4 ? 4 : 0), w, h };
                    if (c.move != 0)
                        DrawMoveRow(canvas, row, c.move, c.label, c.pp, i == view.askCursor);
                    else
                        Theme::DrawRow(canvas, row, Theme::RowKind::Option, c.label, i == view.askCursor);
                }
            }
            else
            {
                std::vector<std::string> labels;
                for (const PartyChoice &c : view.ask.choices)
                    labels.push_back(c.label);
                const int w = 160;
                DrawOptions(canvas, PartyArea.Right() - Pad - w, q.Bottom() + 8, w, labels, view.askCursor);
            }
        }

        if (!view.busy.empty())
            DrawFooterMessage(canvas, view.busy);
        else if (!view.note.empty() && view.page == PartyPage::List)
            DrawFooterMessage(canvas, Theme::FormatPanelHint(view.note));
        else
            switch (view.page)
            {
            case PartyPage::List:
                if (view.battlePrompts == 3)        // the after-catch swap picker
                    DrawPrompts(canvas, { { Theme::Button::A, "Swap" }, { Theme::Button::B, "Back" } });
                else if (view.battlePrompts == 4)   // the same game picker opened elsewhere
                    DrawPrompts(canvas, { { Theme::Button::A, "Choose" }, { Theme::Button::B, "Back" } });
                else if (view.battlePrompts == 2)
                    DrawPrompts(canvas, { { Theme::Button::A, "Send out" } });
                else if (view.battlePrompts == 1)
                    DrawPrompts(canvas, { { Theme::Button::A, "Switch" }, { Theme::Button::B, "Back" } });
                else
                    DrawPrompts(canvas, { { Theme::Button::A, "Choose" }, { Theme::Button::Y, "Move" }, { Theme::Button::B, "Close" } });
                break;
            case PartyPage::Menu:
                break;
            case PartyPage::Swap:
                // Button prompts like the other pages: the sentence form ("Move Tweet where?  A here,
                // B cancel") didn't fit the footer and ended in "...". The row being moved keeps its
                // coral outline, and the list says "Moved <name>" afterwards.
                DrawPrompts(canvas, { { Theme::Button::A, "Move here" }, { Theme::Button::B, "Cancel" } });
                break;
            case PartyPage::Items:
                DrawPrompts(canvas, { { Theme::Button::A, view.giving ? "Give" : "Use" }, { Theme::Button::L, "" }, { Theme::Button::R, "Pocket" },
                                      { Theme::Button::B, "Back" } });
                break;
            case PartyPage::Ask:
                // The move list reaches the bottom (and B isn't an answer there).
                if (!view.ask.moves && !view.ask.choices.empty())
                    DrawPrompts(canvas, { { Theme::Button::A, "Choose" }, { Theme::Button::B, view.ask.choices.back().label } });
                break;
            }
    }

    // A summary row: the label in a dark green bar, the value on light green.
    static void DrawInfoRow(UI::Canvas &canvas, const UI::Rect &r, const std::string &label, const std::string &value,
                            UI::Color valueColor)
    {
        const int labelW = 62;
        canvas.FillRoundRect(r, 4, RowLow(canvas));
        canvas.FillRoundRect(UI::Rect{ r.x, r.y, r.w, r.h / 2 }, 4, RowHigh(canvas));
        canvas.FillRoundRect(UI::Rect{ r.x, r.y, labelW, r.h }, 4, RowLabel(canvas));
        Theme::DrawText(canvas, label, UI::Rect{ r.x + 6, r.y, labelW - 8, r.h }, Style(Theme::TextSize::Small, Theme::WindowText));
        const Theme::TextSize size = Theme::MeasureText(value, Theme::TextSize::Body) <= r.w - labelW - 10
                                     ? Theme::TextSize::Body : Theme::TextSize::Small;
        Theme::DrawText(canvas, value, UI::Rect{ r.x + labelW + 6, r.y, r.w - labelW - 10, r.h }, Style(size, valueColor));
    }

    const char *JudgeWord(u8 iv, bool hyperTrained)
    {
        if (hyperTrained) return "Hyper trained";
        if (iv == 31) return "Best";
        if (iv == 30) return "Fantastic";
        if (iv >= 26) return "Very good";
        if (iv >= 16) return "Pretty good";
        if (iv >= 1) return "Decent";
        return "No good";
    }

    static u16 s_summaryGroup = 200;     // first group id of the summary page being drawn

    static void DrawJudge(UI::Canvas &canvas, const PartyMonView &mon, int x, int y, int w)
    {
        static const char *const stats[6] = { "HP", "Atk", "Def", "SpA", "SpD", "Spe" };
        const int labelW = Theme::MeasureText("SpA", Theme::TextSize::Small) + 12;
        const int evW = Theme::MeasureText("252", Theme::TextSize::Small) + 8;
        const int barW = 46, gap = 6;
        const int barX = x + w - barW - gap;
        const int evX = barX - gap - evW;
        const int ivX = x + labelW + gap;
        Theme::DrawText(canvas, "Judge / IV", UI::Rect{ ivX, y, evX - ivX, 18 },
                        Style(Theme::TextSize::Small, Theme::WindowText));
        Theme::DrawText(canvas, "EV / 252", UI::Rect{ evX, y, x + w - evX, 18 },
                        Style(Theme::TextSize::Small, Theme::WindowText));
        y += 18;
        int total = 0;
        for (int i = 0; i < 6; i++, y += 19)
        {
            const UI::Rect r = { x, y, w, 18 };
            canvas.Group((u16)(s_summaryGroup + 20 + i));   // the rows come in one after another
            canvas.FillRoundRect(r, 4, RowLow(canvas));
            canvas.FillRoundRect(UI::Rect{ x, y, labelW, r.h }, 4, RowLabel(canvas));
            Theme::DrawText(canvas, stats[i], UI::Rect{ x + 5, y, labelW - 6, r.h },
                            Style(Theme::TextSize::Small, Theme::WindowText));
            Theme::DrawText(canvas, Format("%d ", mon.ivs[i]) + JudgeWord(mon.ivs[i], mon.hyperTrained[i]),
                            UI::Rect{ ivX, y, evX - gap - ivX, r.h }, Style(Theme::TextSize::Small, ValueText(canvas)));
            Theme::DrawText(canvas, Format("%d", mon.evs[i]), UI::Rect{ evX, y, evW, r.h },
                            Style(Theme::TextSize::Small, ValueText(canvas), UI::Align::Right));
            // Gauge geometry is the theme's, with a fixed per-stat EV limit.
            {
                // EVs in one calm colour (lagoon; gold at the 252 cap): the HP colours made a low
                // EV a red "danger" dot, though it is only a stat not trained yet.
                const UI::Rect bar = { barX, y + 4, barW, Theme::GaugeHeight + 3 };
                if (Theme::Modern(canvas))
                {
                    canvas.FillRoundRect(bar, bar.h / 2, Rgb(0x05, 0x0C, 0x18, 0xD0));
                    const int fill = mon.evs[i] * bar.w / 252;
                    if (fill > 0)
                        canvas.FillRoundRect(UI::Rect{ bar.x, bar.y, std::max(fill, (int)bar.h), bar.h }, bar.h / 2,
                                             mon.evs[i] >= 252 ? Theme::SunGold : Theme::Lagoon);
                }
                else
                    Theme::DrawHpBar(canvas, bar, mon.evs[i], 252);
            }
            total += mon.evs[i];
        }
        Theme::DrawText(canvas, Format("EV total: %d / 510", total), UI::Rect{ x + 4, y, w - 8, 18 },
                        Style(Theme::TextSize::Small, Theme::WindowText));
    }

    void DrawSummary(UI::Canvas &canvas, const SummaryView &view)
    {
        // The summary is full width: its footer is not the dock's.
        struct Undock { bool was; Undock() : was(s_dock) { s_dock = false; } ~Undock() { s_dock = was; } } undock;
        // A page per Pokemon and per view (details / judge): moving between them cross-fades.
        canvas.Page((u16)(100 + view.pos * 2 + (view.judge ? 1 : 0)));
        // Group ids per page, so a new Pokemon's or view's rows enter again.
        s_summaryGroup = (u16)(200 + (view.pos * 2 + (view.judge ? 1 : 0)) * 32);
        Backdrop(canvas, Theme::Modern(canvas) ? SummaryArea : PartyArea);
        const PartyMonView &mon = view.mon;
        const Theme::TextStyle white = Style(Theme::TextSize::Body, Theme::WindowText);
        const Theme::TextStyle whiteSmall = Style(Theme::TextSize::Small, Theme::WindowText);
        const int x = PartyArea.x + Pad, w = PartyArea.w - 2 * Pad;
        int y = PartyArea.y + Pad;

        // Header window: name, gender, species, Lv., position.
        const UI::Rect head = { x, y, w, 32 };
        Theme::DrawWindow(canvas, head);
        UI::Rect hin = UI::Inset(head, Theme::WindowPad + 2, 0, Theme::WindowPad + 2, 0);
        // Stars Deluxe: the Pokemon's pixel icon at the left of the header.
        if (mon.iconReady && Theme::Modern(canvas))
        {
            UI::Icons::Lock();
            if (const UI::PokeIcon *icon = UI::Icons::Find(mon.icon))
            {
                UI::DrawPokeIcon(canvas, *icon, head.x + 6, head.y + (head.h - UI::PokeIconH) / 2);
                hin = UI::Inset(head, 50, 0, Theme::WindowPad + 2, 0);
            }
            UI::Icons::Unlock();
        }
        // A summary from elsewhere (the Battle Tree) has no place in the party: no "1/1".
        const std::string where = view.count > 1 ? Format("%d/%d", view.pos + 1, view.count) : std::string();
        const int whereW = Theme::MeasureText(where, Theme::TextSize::Small);
        Theme::DrawText(canvas, where, UI::Rect{ hin.Right() - whereW, hin.y, whereW, hin.h }, whiteSmall);
        int hx = hin.x;
        hx += Theme::DrawText(canvas, mon.valid ? (mon.egg ? std::string("Egg") : mon.name) : std::string("?"),
                              UI::Rect{ hx, hin.y, mon.shiny && !mon.egg ? 136 : 150, hin.h }, white);
        if (mon.valid && !mon.egg && mon.shiny)
        {
            Theme::DrawShiny(canvas, hx + 2, hin.y + (hin.h - 10) / 2);
            hx += 14;
        }
        if (mon.valid && !mon.egg && mon.gender < 2)
        {
            Theme::DrawGender(canvas, hx + 4, hin.y + (hin.h - 12) / 2, mon.gender == 1);
            hx += 18;
        }
        if (mon.valid && !mon.egg)
        {
            hx += 8;
            hx += Theme::DrawText(canvas, UI::Tr("Lv.") + std::to_string(mon.level), UI::Rect{ hx, hin.y, 60, hin.h }, whiteSmall);
            if (Theme::PokerusMarkWidth(mon.pokerus) != 0)
                hx += 8 + Theme::DrawPokerusMark(canvas, mon.pokerus, hx + 8, hin.y + (hin.h - 13) / 2);
            if (mon.species != mon.name)
                Theme::DrawText(canvas, mon.species, UI::Rect{ hx + 10, hin.y, hin.Right() - whereW - 10 - hx - 10, hin.h },
                                Style(Theme::TextSize::Small, ValueText(canvas)));
        }
        y = head.Bottom() + 6;
        if (mon.valid && mon.egg)
        {
            // An egg has no stats to judge: how close it is to hatching (its cycles left), in our
            // own words, and no X Judge (the game has no judge for eggs either).
            const char *const watch = mon.hatchCycles > 40 ? "It will take a long time to hatch."
                                    : mon.hatchCycles > 10 ? "It doesn't seem close to hatching yet."
                                    : mon.hatchCycles > 5  ? "It moves now and then. Hatching soon!"
                                                           : "It's about to hatch!";
            canvas.Group((u16)(s_summaryGroup + 1));
            DrawInfoRow(canvas, UI::Rect{ x, y, w, 24 }, "Hatch", watch, ValueText(canvas));
            canvas.Group(0);
            DrawPrompts(canvas, { { Theme::Button::Y, "Game page" }, { Theme::Button::B, "Back" } });
            return;
        }
        if (!mon.valid)
        {
            DrawPrompts(canvas, { { Theme::Button::X, view.judge ? "Details" : "Judge" },
                                  { Theme::Button::Y, "Game page" }, { Theme::Button::B, "Back" } });
            return;
        }
        if (view.judge)
        {
            DrawJudge(canvas, mon, x, y, w);
            canvas.Group(0);
            DrawPrompts(canvas, { { Theme::Button::X, "Details" }, { Theme::Button::Y, "Game page" }, { Theme::Button::B, "Back" } });
            return;
        }

        // Left: HP, status, item, ability, nature.
        const int leftW = 196, rowH = 24, gap = 4;
        {
            const UI::Rect r = { x, y, leftW, rowH };
            canvas.FillRoundRect(r, 4, RowLow(canvas));
            canvas.FillRoundRect(UI::Rect{ r.x, r.y, 62, r.h }, 4, RowLabel(canvas));
            Theme::DrawText(canvas, "HP", UI::Rect{ r.x + 6, r.y, 30, r.h }, whiteSmall);
            DrawStatus(canvas, mon, r.x + 66, r.y + r.h / 2);
            Theme::DrawText(canvas, Format("%d/%d", mon.hp, mon.maxHp), UI::Rect{ r.x + 66, r.y, r.w - 72, r.h },
                            Style(Theme::TextSize::Body, ValueText(canvas), UI::Align::Right));
            Theme::DrawHpBar(canvas, UI::Rect{ r.x, r.Bottom() + 2, leftW, Theme::GaugeHeight + 3 }, mon.hp, mon.maxHp);
        }
        y += rowH + Theme::GaugeHeight + 3 + 2 + gap;
        const std::string rows[3][2] =
        {
            { "Item", mon.item.empty() ? std::string("None") : mon.item },
            { "Ability", mon.ability.empty() ? std::string("-") : mon.ability },
            { "Nature", mon.nature.empty() ? std::string("-") : mon.nature },
        };
        u16 rowGroup = (u16)(s_summaryGroup + 1);
        for (const auto &row : rows)
        {
            canvas.Group(rowGroup++);   // the rows come in one after another
            const bool ha = mon.hiddenAbility && row[0] == "Ability";
            const int pillW = ha ? Theme::MeasureText("HA", Theme::TextSize::Small) + 6 : 0;
            DrawInfoRow(canvas, UI::Rect{ x, y, leftW - (ha ? pillW + 2 : 0), rowH }, row[0], row[1], ValueText(canvas));
            if (ha)
            {
                const int px = x + leftW - pillW;
                canvas.FillRoundRect(UI::Rect{ px, y + 3, pillW, rowH - 6 }, 6, RowLabel(canvas));
                Theme::DrawPillText(canvas, "HA", UI::Rect{ px, y + 3, pillW, rowH - 6 },
                                Style(Theme::TextSize::Small, Theme::WindowText, UI::Align::Center));
            }
            y += rowH + gap;
        }

        // Right: the four moves with type plate, category icon and PP.
        const UI::GameAssets *assets = UI::GetGameAssets();
        const int mx = x + leftW + 8, mw = w - leftW - 8, mh = 40;
        int my = PartyArea.y + Pad + 32 + 6;
        for (int i = 0; i < 4; i++, my += mh + 3)
        {
            const UI::Rect r = { mx, my, mw, mh };
            canvas.Group((u16)(s_summaryGroup + 10 + i));   // then the moves
            canvas.FillRoundRect(r, 8, CardEdge(canvas));
            canvas.FillRoundRect(UI::Inset(r, 2), 6, CardBody(canvas));
            if (mon.moves[i] == 0)
            {
                Theme::DrawText(canvas, "-", UI::Inset(r, 12, 0, 8, 0), Style(Theme::TextSize::Body, DimText));
                continue;
            }
            const UI::MoveInfo info = assets != nullptr ? assets->Move(mon.moves[i]) : UI::MoveInfo();
            const int top = r.y + 3, bottom = r.y + 21;
            int nx = r.x + 8;
            if (info.valid)
            {
                Theme::DrawTypePlate(canvas, UI::Rect{ nx, top + 2, Theme::TypePlateW, Theme::TypePlateH }, info.type,
                                     Theme::Upper(assets->TypeName(info.type)));
                nx += Theme::TypePlateW + 6;
            }
            {
                // A long name ("Disarming Voice" beside its type plate) shrinks to fit, not "Vo...".
                Theme::TextStyle ns = Style(Theme::TextSize::Body, NameText(canvas));
                const std::string mname = MoveName(mon.moves[i], mon.moveNames[i]);
                ns.fit = Theme::MeasureText(mname, Theme::TextSize::Body) > r.Right() - 8 - nx;
                Theme::DrawText(canvas, mname, UI::Rect{ nx, top, r.Right() - 8 - nx, 19 }, ns);
            }
            if (info.valid)
                // Under the type plate, the same size, inside the card (the game's 42 x 20 icon hung
                // past the card's bottom edge: owner, 4 Dec).
                Theme::DrawCategoryPill(canvas, UI::Rect{ r.x + 8, r.Bottom() - 4 - Theme::TypePlateH, Theme::TypePlateW,
                                                          Theme::TypePlateH }, info.category);
            // The move table has the base PP; PP Ups raise the maximum by a fifth each.
            const int maxPp = info.pp * (5 + (mon.ppUps[i] > 3 ? 3 : mon.ppUps[i])) / 5;
            const std::string pp = info.valid && info.pp ? Format("PP %d/%d", mon.pp[i], maxPp) : Format("PP %d", mon.pp[i]);
            Theme::DrawText(canvas, pp, UI::Rect{ r.x + 8, bottom, r.w - 16, 17 },
                            Style(Theme::TextSize::Small, ValueText(canvas), UI::Align::Right));
        }

        // Keep the details prompts below the left column: short labels, so
        // they don't run into the fourth move's category / PP.
        canvas.Group(0);
        DrawPrompts(canvas, { { Theme::Button::X, "Judge" }, { Theme::Button::Y, "Game page" }, { Theme::Button::B, "Back" } });
    }

    static std::string MonKey(const PartyMonView &m)
    {
        std::string k = m.valid ? "v" : "-";
        k += m.egg ? Format("e%d", m.hatchCycles) : std::string();
        k += m.shiny ? "*" : "";
        k += m.hiddenAbility ? "ha" : "";
        for (int i = 0; i < 6; i++)
            k += Format("/%d:%d", m.ivs[i], m.evs[i]) + (m.hyperTrained[i] ? "t" : "");
        k += m.name + "|" + m.species + "|" + m.item + "|" + m.ability + "|" + m.nature;
        k += Format("|%d|%d", m.level, m.hp) + Format("|%d|%d", m.maxHp, (int)m.status) + Format("|%d|%d", m.gender, m.itemId);
        for (int i = 0; i < 4; i++)
            k += Format("|%d:%d", m.moves[i], m.pp[i]) + m.moveNames[i];
        return k;
    }

    std::string PartyViewKey(const PartyView &v)
    {
        std::string k = Format("%d/%d", (int)v.page, v.cursor) + Format("/%d/%d", v.menuCursor, v.swapFrom)
                      + Format("/%d/%d", (int)v.pocket, v.itemCursor) + Format("/%d/%d", v.giving, v.askCursor)
                      + "/" + v.busy + "/" + v.note + "/" + v.ask.title + (v.ask.moves ? "m" : "")
                      + Format("/p%d", v.battlePrompts);
        for (const PartyMonView &m : v.mons)
            k += "#" + MonKey(m) + (m.iconReady ? "i" : "");
        for (const PartyBagItem &i : v.items)
            k += Format("@%d:%d", i.id, i.count) + i.name;
        for (const PartyChoice &c : v.ask.choices)
            k += Format("?%d:%d", c.move, c.pp) + c.label;
        return k;
    }

    std::string SummaryViewKey(const SummaryView &v)
    {
        return Format("%d/%d", v.pos, v.count) + (v.hidden ? "h" : "s") + (v.judge ? "j" : "d") + MonKey(v.mon);
    }
}
