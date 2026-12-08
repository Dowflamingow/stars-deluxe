// Host tests for the native battle menu's pure logic (Sources/Screens/
// BattleMenu.cpp, BattleMenuDraw.cpp): pages follow the game's menu, input,
// settling, PP checks, move rows, effectiveness labels, the native Pokémon
// list, Bag and "Use next Pokémon?" against a fake game, and drawing inside
// each page's area. Build and run: make -C tests.

#include "hires_screen_smoke.hpp"
#include "Screens/BattleMenu.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ActionQueue.hpp"
#include "QuickSaveRules.hpp"
#include "UI/Text.hpp"
#include "RomfsText.hpp"

using namespace OneScreen;
using namespace OneScreen::Screens;

static int s_failures = 0;
static const char *s_previewDir = nullptr;    // argv[1]: write PPM previews there

static void WritePreview(const std::vector<u8> &bgr, const std::string &path)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (f == nullptr)
        return;
    std::fprintf(f, "P6\n%d %d\n255\n", UI::ScreenW, UI::ScreenH);
    for (size_t i = 0; i + 2 < bgr.size(); i += 3)
    {
        const u8 rgb[3] = { bgr[i + 2], bgr[i + 1], bgr[i] };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}

#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

static BattleSnapshot CommandSnap(void)
{
    BattleSnapshot snap;
    snap.inBattle = true;
    snap.menu = GameMenu::Command;
    snap.activeName = "Torracat";
    return snap;
}

static BattleSnapshot MovesSnap(void)
{
    BattleSnapshot snap = CommandSnap();
    snap.menu = GameMenu::Moves;
    const u16 moves[4] = { 10, 424, 24, 122 };
    const u8 pp[4] = { 35, 15, 30, 30 }, maxPp[4] = { 35, 15, 30, 30 };
    const u8 type[4] = { 0, 9, 1, 7 }, effect[4] = { 1, 1, 2, 0 };
    snap.moveCount = BuildMoveRows(snap.moves, moves, pp, maxPp, type, effect, 4);
    const char *names[4] = { "Scratch", "Fire Fang", "Double Kick", "Lick" };
    const u8 power[4] = { 40, 65, 30, 30 }, accuracy[4] = { 100, 95, 100, 100 };
    for (u8 i = 0; i < snap.moveCount; i++)
    {
        snap.moves[i].name = names[i];
        snap.moves[i].power = power[i];
        snap.moves[i].accuracy = accuracy[i];
        snap.moves[i].category = 1;
    }
    return snap;
}

// Runs `frames` frames with no input; returns the first action asked for.
static const char *Idle(BattleMenu &menu, const BattleSnapshot &snap, u32 frames)
{
    const char *action = nullptr;
    for (u32 i = 0; i < frames; i++)
    {
        const BattleMenuOutput out = menu.Update(snap, 0);
        if (action == nullptr)
            action = out.action;
    }
    return action;
}

static void TestPages(void)
{
    BattleMenu menu;
    BattleSnapshot snap;
    CHECK(!menu.Update(snap, BattleKeys::A).capture);
    CHECK(menu.Page() == BattlePage::Hidden);
    CHECK(menu.Area().Empty());

    snap.inBattle = true;   // intro, messages: nothing to choose
    CHECK(!menu.Update(snap, 0).capture);
    CHECK(menu.Page() == BattlePage::Hidden);

    snap = CommandSnap();
    CHECK(menu.Update(snap, 0).capture);
    CHECK(menu.Page() == BattlePage::Command && menu.Cursor() == 0);

    snap.menu = GameMenu::Bag;  // native pages, with their keys
    CHECK(menu.Update(snap, 0).capture && menu.Page() == BattlePage::Bag);
    snap.menu = GameMenu::Pokemon;
    CHECK(menu.Update(snap, 0).capture && menu.Page() == BattlePage::Party);
    snap.menu = GameMenu::PokemonPage;  // same page
    CHECK(menu.Page() == BattlePage::Party);
    snap.menu = GameMenu::Question;
    snap.question = QuestionNextPokemon;
    CHECK(menu.Update(snap, 0).capture && menu.Page() == BattlePage::Question);
    snap.question = 0x99;   // a question the menu doesn't know: the helper
    CHECK(!menu.Update(snap, 0).capture && menu.Page() == BattlePage::Game);
    snap.question = 0;
    snap.menu = GameMenu::Other;
    CHECK(!menu.Update(snap, 0).capture && menu.Page() == BattlePage::Game);

    // After a catch (Pokédex scene, nickname question): helper, no capture.
    BattleSnapshot caught;
    caught.afterCatch = true;
    BattleMenu after;
    CHECK(!after.Update(caught, BattleKeys::B).capture && after.Page() == BattlePage::Game && after.Visible());
    CHECK(after.Status(caught).find("after catch") != std::string::npos);
    // ...drawn at the top: the question is along the bottom of the screen.
    CHECK(after.Area().Bottom() <= 120 && !after.Area().Empty());

    // Other screens not reached from the Bag / Pokémon list: before the
    // first command menu (the intro's objects) nothing; after it (the
    // battle's questions) a helper at the top, only once it stays.
    BattleMenu intro;
    CHECK(!intro.Update(snap, 0).capture && intro.Prompt() && !intro.Visible());
    Idle(intro, snap, BattleMenu::PromptShowFrames * 2);
    CHECK(!intro.Visible());
    intro.Update(CommandSnap(), 0);
    intro.Update(snap, 0);
    CHECK(!intro.Visible());
    Idle(intro, snap, BattleMenu::PromptShowFrames);
    CHECK(intro.Visible() && intro.Area().Bottom() <= 120);
    CHECK(intro.Status(snap).find("prompt") != std::string::npos);
    // From the Pokémon list (a game screen it opened): at once.
    BattleMenu fromList;
    BattleSnapshot list = snap;
    list.menu = GameMenu::Pokemon;
    fromList.Update(list, 0);
    fromList.Update(snap, 0);
    CHECK(!fromList.Prompt() && fromList.Visible());

    // The command bar shows after ShowFrames (the game flashes its command
    // menu between a move and the turn).
    BattleMenu shown;
    const BattleSnapshot command = CommandSnap();
    shown.Update(command, 0);
    CHECK(!shown.Visible());
    Idle(shown, command, BattleMenu::ShowFrames);
    CHECK(shown.Visible());

    // At the start of a turn the bar shows almost at once; right after a move the long
    // wait is back (the flash), until the turn has played out.
    BattleMenu quick;
    quick.Update(command, 0);
    Idle(quick, command, BattleMenu::QuickShowFrames);
    CHECK(quick.Visible());
    {
        BattleMenu turn;
        BattleSnapshot moves = MovesSnap();
        turn.Update(moves, 0);
        Idle(turn, moves, BattleMenu::MovesSettleFrames);
        turn.Update(moves, BattleKeys::A);
        Idle(turn, moves, BattleMenu::MovesSettleFrames);
        turn.Update(command, 0);                  // the flash
        Idle(turn, command, BattleMenu::QuickShowFrames);
        CHECK(!turn.Visible());
        BattleSnapshot played = command;
        played.menu = GameMenu::None;
        Idle(turn, played, BattleMenu::TurnPlayedFrames);
        turn.Update(command, 0);                  // the next turn
        Idle(turn, command, BattleMenu::QuickShowFrames);
        CHECK(turn.Visible());
    }

    // Fight: the move list is drawn at once (on the last move used), while the game's own
    // list slides in; then it is the game's.
    {
        BattleMenu fight;
        BattleSnapshot cmd = MovesSnap();
        cmd.menu = GameMenu::Command;
        fight.Update(cmd, 0);
        Idle(fight, cmd, BattleMenu::QuickShowFrames);
        fight.Update(cmd, BattleKeys::A);
        CHECK(fight.Page() == BattlePage::Command && fight.ViewPage() == BattlePage::Moves);
        CHECK(fight.Cursor() == 0 && !fight.Pending());
        CHECK(fight.Area().w == menu.Area().w || !fight.Area().Empty());
        const char *sent = Idle(fight, cmd, BattleMenu::CommandSettleFrames);
        CHECK(sent != nullptr && std::strcmp(sent, "battle-fight") == 0);
        CHECK(fight.ViewPage() == BattlePage::Moves);
        BattleSnapshot list = MovesSnap();
        fight.Update(list, 0);
        CHECK(fight.Page() == BattlePage::Moves && fight.ViewPage() == BattlePage::Moves);
        // A Fight the game never answers: back to the commands.
        BattleMenu lostFight;
        lostFight.Update(cmd, 0);
        Idle(lostFight, cmd, BattleMenu::CommandSettleFrames);
        lostFight.Update(cmd, BattleKeys::A);
        Idle(lostFight, cmd, BattleMenu::PendingFrames + 2);
        CHECK(lostFight.ViewPage() == BattlePage::Command);
    }

    // Pokémon (with the host drawing): the party at once, on the first one that could come
    // in; then the game's list.
    {
        UI::Record::BlockForTest().hostFlags = UI::Record::HostDraws;
        BattleMenu poke;
        BattleSnapshot cmd = CommandSnap();
        cmd.partyCount = 3;
        cmd.party[0].hp = 10;
        cmd.party[1].hp = 0;     // fainted
        cmd.party[2].hp = 20;
        poke.Update(cmd, 0);
        Idle(poke, cmd, BattleMenu::QuickShowFrames);
        poke.Update(cmd, BattleKeys::DLeft);   // the diamond: left is Pokémon
        if (poke.Cursor() != (u8)BattleCommand::Pokemon)
        {
            poke.Update(cmd, BattleKeys::DDown);
            poke.Update(cmd, BattleKeys::DDown);
        }
        CHECK(poke.Cursor() == (u8)BattleCommand::Pokemon);
        poke.Update(cmd, BattleKeys::A);
        CHECK(poke.ViewPage() == BattlePage::Party && poke.Cursor() == 2);
        BattleSnapshot list = cmd;
        list.menu = GameMenu::Pokemon;
        poke.Update(list, 0);
        CHECK(poke.Page() == BattlePage::Party && !poke.Peeking());

        // Bag: only once it has been open this battle (drawn as it was).
        BattleMenu bag;
        bag.Update(cmd, 0);
        Idle(bag, cmd, BattleMenu::QuickShowFrames);
        bag.Update(cmd, BattleKeys::DRight);
        if (bag.Cursor() != (u8)BattleCommand::Bag)
            bag.Update(cmd, BattleKeys::DDown);
        bag.Update(cmd, BattleKeys::A);
        CHECK(bag.ViewPage() == BattlePage::Command);     // nothing known yet
        BattleSnapshot open = cmd;
        open.menu = GameMenu::Bag;
        open.bagPocket = 3;
        open.bagItemCount = 2;
        open.bagItems[0].id = 1;
        open.bagItems[0].count = 5;
        open.bagItems[1].id = 4;
        open.bagItems[1].count = 9;
        bag.Update(open, 0);
        bag.Update(cmd, 0);                               // closed again
        Idle(bag, cmd, BattleMenu::QuickShowFrames);
        bag.Update(cmd, BattleKeys::DRight);
        if (bag.Cursor() != (u8)BattleCommand::Bag)
            bag.Update(cmd, BattleKeys::DDown);
        bag.Update(cmd, BattleKeys::A);
        CHECK(bag.ViewPage() == BattlePage::Bag && bag.BagCursor() == 0);
        // The game's own transition (no menu for a moment): the Bag stays drawn.
        BattleSnapshot between = cmd;
        between.menu = GameMenu::None;
        Idle(bag, between, 20);
        CHECK(bag.ViewPage() == BattlePage::Bag && bag.Visible());
        bag.Update(open, 0);
        CHECK(bag.Page() == BattlePage::Bag && !bag.Peeking());
        UI::Record::BlockForTest().hostFlags = 0;
    }

    snap = MovesSnap();
    snap.gameCursor = 2;    // the game's list remembers the last move
    menu.Update(snap, 0);
    CHECK(menu.Page() == BattlePage::Moves && menu.Cursor() == 2);
}

static void TestCommand(void)
{
    BattleMenu menu;
    const BattleSnapshot snap = CommandSnap();
    menu.Update(snap, 0);
    menu.Update(snap, BattleKeys::DDown);
    CHECK(menu.Cursor() == 1);
    menu.Update(snap, BattleKeys::CPadDown);
    CHECK(menu.Cursor() == 2);
    menu.Update(snap, BattleKeys::DDown);
    menu.Update(snap, BattleKeys::DDown);   // wraps
    CHECK(menu.Cursor() == 0);
    menu.Update(snap, BattleKeys::DUp);
    CHECK(menu.Cursor() == 3);

    // A before the game's menu has settled waits for it, then sends once.
    CHECK(menu.Update(snap, BattleKeys::A).action == nullptr);
    const char *action = Idle(menu, snap, BattleMenu::CommandSettleFrames);
    CHECK(action != nullptr && std::strcmp(action, "battle-flee") == 0);
    CHECK(menu.Pending());
    // While the choice is on its way, input is ignored and nothing is resent.
    CHECK(menu.Update(snap, BattleKeys::DUp).action == nullptr);
    CHECK(menu.Cursor() == 3);
    CHECK(Idle(menu, snap, 50) == nullptr);

    // The game's menu goes (the run message) and comes back: a fresh menu.
    BattleSnapshot busy = snap;
    busy.menu = GameMenu::None;
    menu.Update(busy, 0);
    CHECK(menu.Page() == BattlePage::Hidden && !menu.Pending());
    // The command menu stays hidden for a moment after a choice was sent (the game shows it
    // for a few frames before its message), then comes back fresh.
    menu.Update(snap, 0);
    CHECK(menu.Page() == BattlePage::Hidden);
    Idle(menu, snap, 61);
    CHECK(menu.Page() == BattlePage::Command && menu.Cursor() == 0);

    // Each command's action, after the menu has settled.
    const char *expect[] = { "battle-fight", "battle-bag", "battle-pokemon", "battle-flee" };
    for (u8 i = 0; i < 4; i++)
    {
        BattleMenu m;
        m.Update(snap, 0);
        Idle(m, snap, BattleMenu::CommandSettleFrames);
        for (u8 k = 0; k < i; k++)
            m.Update(snap, BattleKeys::DDown);
        const BattleMenuOutput out = m.Update(snap, BattleKeys::A);
        CHECK(out.action != nullptr && std::strcmp(out.action, expect[i]) == 0);
    }

    // An action running (the player's choice, or a test command) blocks input.
    BattleMenu m;
    BattleSnapshot running = snap;
    running.actionRunning = true;
    Idle(m, running, 40);
    CHECK(m.Update(running, BattleKeys::A).action == nullptr);
    CHECK(Idle(m, snap, 5) == nullptr);

    // A choice the game never answers is given up on.
    BattleMenu lost;
    lost.Update(snap, 0);
    Idle(lost, snap, BattleMenu::CommandSettleFrames);
    CHECK(lost.Update(snap, BattleKeys::A).action != nullptr);
    Idle(lost, snap, BattleMenu::PendingFrames + 1);
    CHECK(!lost.Pending() && lost.Note() == "No answer from the game, try again");
    CHECK(lost.Update(snap, BattleKeys::A).action != nullptr);

    // Run the game ignores (trapped by Wrap, seen with Ekans): said so.
    BattleMenu trapped;
    trapped.Update(snap, 0);
    Idle(trapped, snap, BattleMenu::CommandSettleFrames);
    trapped.Update(snap, BattleKeys::DUp);
    CHECK(trapped.Update(snap, BattleKeys::A).action != nullptr);
    Idle(trapped, snap, BattleMenu::PendingFrames + 1);
    CHECK(trapped.Note() == "You can't escape!");
}

static void TestMoves(void)
{
    BattleSnapshot snap = MovesSnap();
    BattleMenu menu;
    menu.Update(snap, 0);
    Idle(menu, snap, BattleMenu::MovesSettleFrames);
    menu.Update(snap, BattleKeys::DDown);
    const BattleMenuOutput out = menu.Update(snap, BattleKeys::A);
    CHECK(out.action != nullptr && std::strcmp(out.action, "battle-move2") == 0);

    // A refused move (Disable): the list stays, the note says so.
    BattleMenu refused;
    refused.Update(snap, 0);
    Idle(refused, snap, BattleMenu::MovesSettleFrames);
    CHECK(refused.Update(snap, BattleKeys::A).action != nullptr);
    Idle(refused, snap, BattleMenu::PendingFrames + 1);
    CHECK(!refused.Pending() && refused.Note() == "The game refused that move, pick another");

    // B goes back to the commands.
    BattleMenu back;
    back.Update(snap, 0);
    Idle(back, snap, BattleMenu::MovesSettleFrames);
    const BattleMenuOutput b = back.Update(snap, BattleKeys::B);
    CHECK(b.action != nullptr && std::strcmp(b.action, "battle-moves-back") == 0);

    // A move without PP isn't sent while another has some.
    snap.moves[0].pp = 0;
    BattleMenu nopp;
    nopp.Update(snap, 0);
    Idle(nopp, snap, BattleMenu::MovesSettleFrames);
    CHECK(nopp.Update(snap, BattleKeys::A).action == nullptr);
    CHECK(nopp.Note() == "Scratch has no PP left");
    nopp.Update(snap, BattleKeys::DDown);
    CHECK(nopp.Note().empty());

    // With no PP anywhere the game uses Struggle: the tap goes through.
    for (u8 i = 0; i < 4; i++)
        snap.moves[i].pp = 0;
    BattleMenu struggle;
    struggle.Update(snap, 0);
    Idle(struggle, snap, BattleMenu::MovesSettleFrames);
    CHECK(struggle.Update(snap, BattleKeys::A).action != nullptr);

    // Fewer moves: the cursor stays on them.
    BattleSnapshot two = MovesSnap();
    two.moveCount = 2;
    BattleMenu m;
    m.Update(two, 0);
    m.Update(two, BattleKeys::DDown);
    m.Update(two, BattleKeys::DDown);
    CHECK(m.Cursor() == 0);
}

static void TestMoveRows(void)
{
    MoveRow rows[4];
    const u16 moves[4] = { 33, 43, 0, 0 };
    const u8 pp[4] = { 35, 29, 0, 0 }, maxPp[4] = { 35, 30, 0, 0 };
    const u8 type[4] = { 0, 0, 0, 0 }, effect[4] = { 3, 1, 0, 0 };
    rows[3].name = "stale";
    CHECK(BuildMoveRows(rows, moves, pp, maxPp, type, effect, 2) == 2);
    CHECK(rows[0].move == 33 && rows[0].pp == 35 && rows[0].effect == 3 && rows[0].type == 0);
    CHECK(rows[1].move == 43 && rows[1].pp == 29 && rows[1].maxPp == 30);
    CHECK(rows[3].name.empty() && rows[3].move == 0);

    // Without the game's list, type and effectiveness are unknown.
    CHECK(BuildMoveRows(rows, moves, pp, maxPp, type, effect, 0) == 2);
    CHECK(rows[0].type == 0xFF && rows[0].effect == 0xFF);
    CHECK(std::strcmp(TypeName(rows[0].type), "?") == 0);
}

static void TestLabels(void)
{
    CHECK(std::strcmp(TypeName(0), "Normal") == 0);
    CHECK(std::strcmp(TypeName(9), "Fire") == 0);
    CHECK(std::strcmp(TypeName(17), "Fairy") == 0);
    CHECK(std::strcmp(EffectLabel(0), "No effect") == 0);
    CHECK(std::strcmp(EffectLabel(1), "") == 0);
    CHECK(std::strcmp(EffectLabel(2), "Super effective") == 0);
    CHECK(std::strcmp(EffectLabel(3), "Not very effective") == 0);
    CHECK(std::strcmp(EffectLabel(0xFF), "") == 0);
    CHECK(std::strcmp(BattlePocketName(BattlePocketBalls), "Pok\xC3\xA9 Balls") == 0);
    CHECK(StepCursor(0, 4, -1) == 3 && StepCursor(3, 4, 1) == 0 && StepCursor(0, 0, 1) == 0);
}

static void TestItems(void)
{
    CHECK(IsBallItem(4) && IsBallItem(851) && IsBallItem(492) && !IsBallItem(17) && !IsBallItem(0));
    CHECK(IsHpOnlyItem(17) && IsHpOnlyItem(155) && !IsHpOnlyItem(28) && !IsHpOnlyItem(4));
    for (u8 p = 0; p < BattlePocketCount; p++)
        CHECK(BattlePocketButton(p) != nullptr && FindLayoutButton(BattlePocketButton(p)) != nullptr);
    CHECK(BattlePocketButton(BattlePocketCount) == nullptr);
}

// --- A fake game for the Pokémon list, Bag and question ---

// The game as the menu sees it: taps land after the action (18 frames)
// and change the screen as the real one did in instance w71 (docs/BATTLE-UI.md).
struct FakeGame
{
    BattleSnapshot snap;
    u32 busy = 0;               // frames left of the running step
    std::vector<std::string> taps;
    int switchedTo = -1;        // slot sent in
    int usedOn = -1;            // pick slot an item was used on
    u16 usedItem = 0;
    bool thrown = false, left = false, answered = false;
    int answer = -1;
    u32 gap = 0;                // frames of "no screen" then the command menu between list and page
    int pageFor = -1;
    bool ignoreTaps = false;

    FakeGame()
    {
        snap.inBattle = true;
        snap.activeName = "Torracat";
        const char *names[6] = { "Torracat", "Zorua", "Pikipek", "Pichu", "Ledyba", "Buneary" };
        const u16 hp[6] = { 51, 20, 35, 0, 37, 37 };
        snap.partyCount = 6;
        for (u8 i = 0; i < 6; i++)
        {
            snap.party[i].name = names[i];
            snap.party[i].species = names[i];
            snap.party[i].level = 12;
            snap.party[i].hp = hp[i];
            snap.party[i].maxHp = i == 0 ? 51 : 37;
        }
    }

    void Pocket(u8 pocket)
    {
        snap.bagPocket = pocket;
        static const BattleBagItem pockets[5][4] = {
            { { 958, 2, "Roto Boost" } },
            { { 17, 9, "Potion" }, { 26, 2, "Super Potion" }, { 30, 1, "Fresh Water" }, { 155, 7, "Oran Berry" } },
            { { 22, 5, "Paralyze Heal" }, { 28, 8, "Revive" } },
            { { 4, 37, "Pok\xC3\xA9 Ball" }, { 3, 5, "Great Ball" }, { 14, 1, "Heal Ball" } },
            {},
        };
        static const u8 counts[5] = { 1, 4, 2, 3, 0 };
        snap.bagItemCount = counts[pocket];
        for (u8 i = 0; i < counts[pocket]; i++)
            snap.bagItems[i] = pockets[pocket][i];
    }

    void Apply(const BattleMenuOutput &out)
    {
        if (out.tap == nullptr && out.press == 0)
            return;
        CHECK(busy == 0);
        busy = 18;
        const std::string tap = out.tap ? out.tap : "press";
        if (out.tap != nullptr)
        {
            const LayoutButton *button = FindLayoutButton(out.tap);
            CHECK(button != nullptr);
            taps.push_back(tap);
        }
        else
            taps.push_back("press B");
        if (ignoreTaps)
            return;
        BattleSnapshot &s = snap;
        if (s.menu == GameMenu::Pokemon)
        {
            if (tap.compare(0, 10, "party.slot") == 0)
            {
                pageFor = tap[10] - '1';
                gap = 6;
                s.menu = GameMenu::None;
            }
            else if (tap == "battle_party.back")
            {
                s.menu = GameMenu::Command;
                left = true;
            }
        }
        else if (s.menu == GameMenu::PokemonPage)
        {
            if (tap == "battle_party_page.switch")
            {
                switchedTo = pageFor;
                s.menu = GameMenu::None;
            }
            else if (tap == "battle_party_page.back")
                s.menu = GameMenu::Pokemon;
        }
        else if (s.menu == GameMenu::Bag)
        {
            for (u8 p = 0; p < BattlePocketCount; p++)
                if (tap == BattlePocketButton(p))
                    Pocket(p);
            if (s.bagPick)
            {
                if (tap == "press")
                    s.bagPick = false;
                else if (tap.compare(0, 14, "bag_party.slot") == 0)
                {
                    const u8 slot = (u8)(tap[14] - '1');
                    if (s.bagPickCursor != slot)
                        s.bagPickCursor = slot;     // a tap off the cursor only moves it
                    else
                    {
                        usedOn = slot;
                        usedItem = s.bagItems[s.bagPageIndex].id;
                        s.bagPick = false;
                        s.menu = GameMenu::None;
                    }
                }
            }
            else if (s.bagItemPage)
            {
                if (tap == "battle_bag_item_page.next_item")
                    s.bagPageIndex = (u8)((s.bagPageIndex + 1) % s.bagItemCount);
                else if (tap == "battle_bag_item_page.prev_item")
                    s.bagPageIndex = (u8)((s.bagPageIndex + s.bagItemCount - 1) % s.bagItemCount);
                else if (tap == "battle_bag_item_page.back")
                    s.bagItemPage = false;
                else if (tap == "battle_bag_item_page.use")
                {
                    s.bagItemPage = false;
                    if (IsBallItem(s.bagItems[s.bagPageIndex].id))
                    {
                        thrown = true;
                        usedItem = s.bagItems[s.bagPageIndex].id;
                        s.menu = GameMenu::None;
                    }
                    else
                    {
                        s.bagPick = true;
                        s.bagPickCursor = 0;
                    }
                }
            }
            else if (tap == "bag.item_row1" && s.bagItemCount > 0)
            {
                s.bagItemPage = true;
                s.bagPageIndex = 0;
            }
            else if (tap == "battle_bag.back")
            {
                s.menu = GameMenu::Command;
                left = true;
            }
        }
        else if (s.menu == GameMenu::Question)
        {
            answered = true;
            answer = tap == "battle_ask.first" ? 0 : tap == "battle_ask.second" ? 1 : -1;
            s.menu = answer == 0 ? GameMenu::Pokemon : GameMenu::None;
        }
    }

    // One frame: the menu, then the game.
    void Frame(BattleMenu &menu, u32 pressed = 0)
    {
        snap.actionRunning = busy > 0;
        const BattleMenuOutput out = menu.Update(snap, pressed);
        if (busy > 0)
            busy--;
        if (gap > 0 && --gap == 0)
            snap.menu = GameMenu::PokemonPage;
        else if (gap == 2)
            snap.menu = GameMenu::Other; // Royal forced send-out transition
        else if (gap == 3)
            snap.menu = GameMenu::Command;  // the game's command menu, for a moment
        Apply(out);
    }

    void Run(BattleMenu &menu, u32 frames)
    {
        for (u32 i = 0; i < frames; i++)
            Frame(menu);
    }
};

static void TestParty(void)
{
    // Pokémon from the command bar: the list, cursor on the first that could
    // come in; A, Switch: tap the slot, then Switch on its page, through the
    // game's gap between them.
    FakeGame game;
    BattleMenu menu;
    game.snap.menu = GameMenu::Command;
    game.Run(menu, BattleMenu::CommandSettleFrames);
    menu.Update(game.snap, BattleKeys::DDown);
    menu.Update(game.snap, BattleKeys::DDown);
    const BattleMenuOutput out = menu.Update(game.snap, BattleKeys::A);
    CHECK(out.action != nullptr && std::strcmp(out.action, "battle-pokemon") == 0);
    game.snap.menu = GameMenu::None;
    game.Run(menu, 3);
    game.snap.menu = GameMenu::Pokemon;
    game.Frame(menu);
    CHECK(menu.Page() == BattlePage::Party && !menu.Forced() && menu.Cursor() == 1);
    CHECK(menu.Status(game.snap).find("Zorua") != std::string::npos);

    // In battle, fainted, and moves: Right/Left in the row, Down a row.
    game.Frame(menu, BattleKeys::DLeft);
    game.Frame(menu, BattleKeys::A);
    CHECK(menu.Note() == "Torracat is already in battle!" && !menu.PopupOpen());
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::DRight);
    CHECK(menu.Cursor() == 3);
    game.Frame(menu, BattleKeys::A);
    CHECK(menu.Note() == "Pichu has no energy left to battle!");
    game.Frame(menu, BattleKeys::DUp);
    CHECK(menu.Cursor() == 1 && menu.Note().empty());
    game.Frame(menu, BattleKeys::A);
    CHECK(menu.PopupOpen() && menu.PopupCursor() == 0);
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::A);   // Cancel
    CHECK(!menu.PopupOpen() && !menu.Busy());
    game.Frame(menu, BattleKeys::A);
    game.Frame(menu, BattleKeys::A);   // Switch
    CHECK(menu.Busy());
    game.Run(menu, 200);
    CHECK(game.switchedTo == 1);
    CHECK(game.taps.size() == 2 && game.taps[0] == "party.slot2" && game.taps[1] == "battle_party_page.switch");
    CHECK(menu.Page() == BattlePage::Hidden && !menu.Busy());

    // B goes back (the list's back button).
    FakeGame back;
    BattleMenu backMenu;
    back.snap.menu = GameMenu::Command;
    back.Run(backMenu, BattleMenu::CommandSettleFrames);
    backMenu.Update(back.snap, BattleKeys::DDown);
    backMenu.Update(back.snap, BattleKeys::DDown);
    backMenu.Update(back.snap, BattleKeys::A);
    back.snap.menu = GameMenu::Pokemon;
    back.Frame(backMenu, BattleKeys::B);
    back.Run(backMenu, 100);
    CHECK(back.left && back.taps.size() == 1 && back.taps[0] == "battle_party.back");

    // After a faint (no Pokémon command): no way back, B says so.
    FakeGame forced;
    BattleMenu forcedMenu;
    forced.snap.party[0].hp = 0;
    forced.snap.menu = GameMenu::Pokemon;
    forced.Frame(forcedMenu);
    CHECK(forcedMenu.Forced());
    forced.Frame(forcedMenu, BattleKeys::B);
    CHECK(!forcedMenu.Busy() && forcedMenu.Note() == "Choose a Pok\xC3\xA9mon to send out");
    CHECK(forcedMenu.Status(forced.snap).find("forced") != std::string::npos);

    forced.Frame(forcedMenu, BattleKeys::A);
    forced.Frame(forcedMenu, BattleKeys::A);
    CHECK(forcedMenu.BusyText() == "Go, Zorua!");
    forced.Run(forcedMenu, 200);
    CHECK(forced.switchedTo == 1 && forced.taps.size() == 2);

    // A game that never answers: the goal gives up with a note.
    FakeGame deaf;
    BattleMenu deafMenu;
    deaf.ignoreTaps = true;
    deaf.snap.menu = GameMenu::Pokemon;
    deaf.Frame(deafMenu);
    deaf.Frame(deafMenu, BattleKeys::A);
    deaf.Frame(deafMenu, BattleKeys::A);
    deaf.Run(deafMenu, BattleMenu::GoalFrames + 10);
    CHECK(!deafMenu.Busy() && deafMenu.Note() == "The game didn't answer, try again");
    CHECK(deaf.taps.size() <= 3);
}

static void TestBag(void)
{
    FakeGame game;
    BattleMenu menu;
    game.snap.menu = GameMenu::Bag;
    game.Pocket(0);
    game.Frame(menu);
    CHECK(menu.Page() == BattlePage::Bag && menu.BagCursor() == 0);

    // Right: the HP/PP tab (a tap on it).
    game.Frame(menu, BattleKeys::DRight);
    CHECK(menu.WantPocket() == 1);
    game.Run(menu, 120);
    CHECK(game.snap.bagPocket == 1 && !menu.Busy() && menu.WantPocket() == -1);
    CHECK(game.taps.back() == "battle_bag.pocket_hp_pp");
    // L wraps to the left of it: Rotom Powers; R back.
    game.Frame(menu, BattleKeys::L);
    game.Run(menu, 120);
    CHECK(game.snap.bagPocket == 0);
    game.Frame(menu, BattleKeys::R);
    game.Run(menu, 120);
    CHECK(game.snap.bagPocket == 1);

    // A press while the pocket is changing is kept, not dropped: R then Down at once ends on
    // the next pocket with the cursor one down; two R presses go two pockets on.
    {
        FakeGame fast;
        BattleMenu fastMenu;
        fast.snap.menu = GameMenu::Bag;
        fast.Pocket(0);
        fast.Frame(fastMenu);
        fast.Frame(fastMenu, BattleKeys::R);
        CHECK(fastMenu.Busy());
        fast.Frame(fastMenu, BattleKeys::DDown);     // during the change
        fast.Run(fastMenu, 200);
        CHECK(fast.snap.bagPocket == 1 && fastMenu.BagCursor() == 1 && !fastMenu.Busy());
        fast.Frame(fastMenu, BattleKeys::R);
        fast.Frame(fastMenu, BattleKeys::R);        // during the change
        fast.Run(fastMenu, 300);
        CHECK(fast.snap.bagPocket == 3 && !fastMenu.Busy());
    }

    // Fresh Water (the third): its page through the arrows, Use, then
    // "Which Pokémon...?": native pick; full HP and fainted are refused,
    // Zorua (20/37) gets it with two taps (the first only moves the cursor).
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::DDown);
    CHECK(menu.BagCursor() == 2);
    game.taps.clear();
    game.Frame(menu, BattleKeys::A);
    game.Run(menu, 300);
    CHECK(game.snap.bagPick && !menu.Busy());
    CHECK(game.taps.size() == 4 && game.taps[0] == "bag.item_row1" && game.taps[1] == "battle_bag_item_page.next_item"
          && game.taps[3] == "battle_bag_item_page.use");
    // The cursor starts on the first Pokémon it would help (Zorua).
    CHECK(menu.Status(game.snap).find("pick 1 of 6 (Zorua 20/37)") != std::string::npos);
    game.Frame(menu, BattleKeys::DUp);
    game.Frame(menu, BattleKeys::A);
    CHECK(menu.Note() == "It won't have any effect." && !menu.Busy());
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::DDown);
    game.Frame(menu, BattleKeys::A);   // Pichu, fainted
    CHECK(menu.Note() == "It won't have any effect.");
    game.Frame(menu, BattleKeys::DUp);
    game.Frame(menu, BattleKeys::DUp);
    CHECK(menu.PickCursor() == 1);
    game.taps.clear();
    game.Frame(menu, BattleKeys::A);
    CHECK(menu.Busy() && menu.BusyText() == "Using Fresh Water on Zorua...");
    game.Run(menu, 200);
    CHECK(game.usedOn == 1 && game.usedItem == 30);
    CHECK(game.taps.size() == 2 && game.taps[0] == "bag_party.slot2" && game.taps[1] == "bag_party.slot2");
    CHECK(menu.Page() == BattlePage::Hidden);

    // A ball: the Poké Balls tab, Great Ball (second), thrown.
    FakeGame ball;
    BattleMenu ballMenu;
    ball.snap.menu = GameMenu::Bag;
    ball.Pocket(1);
    ball.Frame(ballMenu);
    ball.Frame(ballMenu, BattleKeys::DRight);
    ball.Run(ballMenu, 100);
    ball.Frame(ballMenu, BattleKeys::DRight);
    ball.Run(ballMenu, 100);
    CHECK(ball.snap.bagPocket == BattlePocketBalls);
    ball.Frame(ballMenu, BattleKeys::CPadDown);
    ball.Frame(ballMenu, BattleKeys::A);
    CHECK(ballMenu.BusyText() == "Throwing Great Ball...");
    ball.Run(ballMenu, 300);
    CHECK(ball.thrown && ball.usedItem == 3);

    // Party and PC boxes full: the game ignores Use on a ball, so the Bag
    // says so and taps nothing; other items are used as ever.
    FakeGame full;
    BattleMenu fullMenu;
    full.snap.menu = GameMenu::Bag;
    full.snap.bagNoRoom = true;
    full.Pocket(BattlePocketBalls);
    full.Frame(fullMenu);
    full.Run(fullMenu, BattleMenu::ListSettleFrames);
    full.Frame(fullMenu, BattleKeys::A);
    full.Run(fullMenu, 100);
    CHECK(!fullMenu.Busy() && fullMenu.Note() == "Your party and PC Boxes are full!");
    CHECK(full.taps.empty() && !full.thrown && !full.snap.bagItemPage);
    full.Frame(fullMenu, BattleKeys::DDown);
    CHECK(fullMenu.Note().empty());
    full.Pocket(1);
    full.Frame(fullMenu);
    full.Run(fullMenu, BattleMenu::ListSettleFrames);
    full.Frame(fullMenu, BattleKeys::A);
    CHECK(fullMenu.Busy());
    full.Run(fullMenu, 300);
    CHECK(full.snap.bagPick && !full.taps.empty() && full.taps[0] == "bag.item_row1");

    // B from the pick goes back to the list; B there leaves the Bag.
    FakeGame out;
    BattleMenu outMenu;
    out.snap.menu = GameMenu::Bag;
    out.Pocket(1);
    out.snap.bagPick = true;
    out.snap.bagPickCursor = 0;
    out.snap.bagPageIndex = 0;
    out.Frame(outMenu);
    out.Run(outMenu, BattleMenu::ListSettleFrames);
    out.Frame(outMenu, BattleKeys::B);
    out.Run(outMenu, 100);
    CHECK(!out.snap.bagPick && out.snap.menu == GameMenu::Bag && out.taps.back() == "press B");
    out.Frame(outMenu, BattleKeys::B);
    out.Run(outMenu, 100);
    CHECK(out.left && out.taps.back() == "battle_bag.back");

    // The Bag changing under a choice: nothing is used.
    FakeGame changed;
    BattleMenu changedMenu;
    changed.snap.menu = GameMenu::Bag;
    changed.Pocket(3);
    changed.Frame(changedMenu);
    changed.Frame(changedMenu, BattleKeys::A);
    changed.snap.bagItems[0].id = 3;
    changed.Run(changedMenu, 200);
    CHECK(!changed.thrown && changedMenu.Note() == "The Bag changed, choose again");

    // Scrolling: the window follows the cursor, BagRows at a time.
    FakeGame many;
    BattleMenu manyMenu;
    many.snap.menu = GameMenu::Bag;
    many.snap.bagItemCount = 9;
    for (u8 i = 0; i < 9; i++)
        many.snap.bagItems[i] = { (u16)(17 + i), 1, "Item" };
    many.Frame(manyMenu);
    for (int i = 0; i < 7; i++)
        many.Frame(manyMenu, BattleKeys::DDown);
    CHECK(manyMenu.BagCursor() == 7 && manyMenu.BagTop() == 7 - BattleMenu::BagRows + 1);
    many.Frame(manyMenu, BattleKeys::DUp);
    many.Frame(manyMenu, BattleKeys::DDown);
    many.Frame(manyMenu, BattleKeys::DDown);
    many.Frame(manyMenu, BattleKeys::DDown);   // wraps to the top
    CHECK(manyMenu.BagCursor() == 0 && manyMenu.BagTop() == 0);
}

static void TestQuestion(void)
{
    // "Use next Pokémon?": Use Next Pokémon opens the (forced) list.
    FakeGame game;
    BattleMenu menu;
    game.snap.menu = GameMenu::Question;
    game.snap.question = QuestionNextPokemon;
    game.Frame(menu);
    CHECK(menu.Page() == BattlePage::Question && menu.Visible());
    game.Frame(menu, BattleKeys::A);
    game.Run(menu, 100);
    CHECK(game.answered && game.answer == 0 && menu.Page() == BattlePage::Party && menu.Forced());

    // Run: the second entry.
    FakeGame run;
    BattleMenu runMenu;
    run.snap.menu = GameMenu::Question;
    run.snap.question = QuestionNextPokemon;
    run.Frame(runMenu);
    run.Frame(runMenu, BattleKeys::DDown);
    CHECK(runMenu.Status(run.snap).find("(Run)") != std::string::npos);
    run.Frame(runMenu, BattleKeys::A);
    run.Run(runMenu, 100);
    CHECK(run.answer == 1);
}

// The target choice (never seen in the game: no double or SOS battle in
// the save): a game screen right after a move is the target screen; its
// buttons are only measured, so a choice says to use the bottom screen.
static void TestTarget(void)
{
    BattleSnapshot target = MovesSnap();
    target.menu = GameMenu::Other;
    target.otherVtable = TargetVtable;
    target.targets[1] = { "Original", true, true, false };
    BattleMenu menu;
    menu.Update(target, 0); // recognized even with no recent move
    CHECK(menu.Page() == BattlePage::Target && menu.Cursor() == 1);
    CHECK(menu.Visible());
    for (u32 key : { BattleKeys::DUp, BattleKeys::DDown, BattleKeys::DLeft, BattleKeys::DRight }) {
        menu.Update(target, key);
        CHECK(menu.Cursor() == 1); // empty ally/helper and self never selected
    }
    target.targets[0] = { "Helper", true, true, false };
    target.targets[2] = { "Self", true, false, true };
    target.targets[3] = { "Ally", true, false, false };
    menu.Update(target, BattleKeys::DLeft);
    CHECK(menu.Cursor() == 0);
    Idle(menu, target, 40);
    CHECK(menu.Update(target, BattleKeys::A).tap != nullptr);
    // A target can disappear while the step is settling: recheck before tapping.
    BattleMenu stale;
    stale.Update(target, 0);
    stale.Update(target, BattleKeys::A);
    target.targets[0].live = false;
    Idle(stale, target, 40);
    CHECK(!stale.Busy() && stale.Note() == "Target changed, choose again");
    target.otherVtable = 0x10C000;
    BattleMenu unknown;
    unknown.Update(target, 0);
    CHECK(unknown.Page() == BattlePage::Game);
    // Move -> command flash -> target; the four-frame flash cannot erase recognition.
    BattleSnapshot move = MovesSnap();
    move.moves[0].spread = true;
    BattleMenu spread;
    spread.Update(move, 0);
    Idle(spread, move, 15);
    spread.Update(move, BattleKeys::A);
    move.menu = GameMenu::Command;
    Idle(spread, move, 4);
    target.menu = GameMenu::Target;
    spread.Update(target, 0);
    CHECK(spread.Page() == BattlePage::Target && spread.Spread());
    CHECK(spread.Cursor() == 1 && IsSpreadMove(57) && !IsSpreadMove(85));
    CHECK(FirstTarget(target.targets) == 1);
    Idle(spread, target, 40);
    CHECK(spread.Update(target, BattleKeys::A).tap != nullptr);
    target.menu = GameMenu::None;
    for (u32 i = 0; i < 40; i++) CHECK(spread.Update(target, 0).tap == nullptr);
    CHECK(!spread.Busy());
    target.menu = GameMenu::Target;
    target.targets[1].live = false;
    CHECK(FirstTarget(target.targets) == 0xFF);
    CHECK(spread.Update(target, BattleKeys::A).tap == nullptr && !spread.Busy());
    for (u8 i = 0; i < TargetCount; i++)
        CHECK(FindLayoutButton(TargetButton(i))->verified == LayoutVerified::Tap);
}

// SOS battle (tester, beta.7): Rowlet's self move had "You" greyed and nothing else to pick.
static void TestMoveTargetKinds(void)
{
    TargetSlot slots[4];
    slots[0].live = slots[0].foe = true;                    // Yungoos
    slots[1].live = slots[1].foe = true;                    // Gumshoos
    slots[2].live = true; slots[2].self = true;             // Rowlet, "You"
    slots[3].live = false;                                  // no ally in SOS
    CHECK(FirstTarget(slots, TargetSelf) == 2 && NextTarget(slots, 2, 1, TargetSelf) == 2);
    CHECK(!TargetSelectable(slots[0], TargetSelf) && SelfOnlyTarget(TargetSelf));
    CHECK(FirstTarget(slots) == 0 && !TargetSelectable(slots[2]));       // unknown: foes only
    CHECK(FirstTarget(slots, TargetAdjacent) == 0 && !TargetSelectable(slots[2], TargetAdjacent));
    CHECK(TargetSelectable(slots[1], TargetAllFoes) && SpreadTarget(TargetAllFoes));
    CHECK(TargetSelectable(slots[2], TargetField) && TargetSelectable(slots[0], TargetField));
    CHECK(FirstTarget(slots, TargetAlly) == 0xFF);                     // no ally to help
    CHECK(FirstTarget(slots, TargetAllyOrSelf) == 2);
    slots[3].live = true;                                   // a double: the ally is there
    CHECK(TargetSelectable(slots[3], TargetAlly) && TargetSelectable(slots[3], TargetAdjacent));
    CHECK(!TargetSelectable(slots[3], TargetAllFoes) && !TargetSelectable(slots[3], TargetSelf));
    slots[2].live = false;
    CHECK(FirstTarget(slots, TargetSelf) == 0xFF);
}

static void TestFoeRules(void)
{
    struct Record { u32 address; u16 species, hp, maxHp; u8 stages[7]; u8 level = 5; };
    Record foes[6] = {{10, 546, 20, 20, {6,6,6,6,6,6,6}},
                      {20, 546, 20, 20, {6,12,6,6,6,6,6}},
                      {30, 546, 0, 20, {6,6,6,6,6,6,6}}};
    CHECK(LiveFoeRecord(foes, 0) == 0);
    CHECK(LiveFoeRecord(foes, 20) == 1);
    std::swap(foes[0], foes[2]); // fainted record 0; live helper has Def +6
    CHECK(LiveFoeRecord(foes, 30) == 1);
    CHECK(StatStagesText(foes[LiveFoeRecord(foes, 30)].stages) == "Def+6");
    std::swap(foes[0], foes[1]);
    CHECK(LiveFoeRecord(foes, 20) == 0); // follows identity through reorder
    foes[0].hp = 0;
    CHECK(LiveFoeRecord(foes, 20) == 2); // selected foe fainted: use other live foe
    foes[2].hp = 0;
    CHECK(LiveFoeRecord(foes, 20) == 0xFF);
    Record bench{40, 9, 100, 100, {6,6,6,6,6,6,6}};
    TargetSlot empty = MakeTargetSlot(BattleKind::Wild, 0, 3, bench, "Blastoise");
    CHECK(empty.name.empty() && !empty.live && !TargetSelectable(empty));
    CHECK(MakeTargetSlot(BattleKind::Trainer, 0, 3, bench, "Blastoise").name.empty());
    CHECK(MakeTargetSlot(BattleKind::Trainer, 1, 3, bench, "Blastoise").live);
    CHECK(MakeTargetSlot(BattleKind::Royal, 2, 3, bench, "Blastoise").name == "Blastoise");
    CHECK(TargetRecord(BattleKind::Wild, 0).client == 1 && TargetRecord(BattleKind::Wild, 0).record == 1);
    CHECK(TargetRecord(BattleKind::Wild, 1).record == 0);
    CHECK(TargetRecord(BattleKind::Royal, 0).client == 3 && TargetRecord(BattleKind::Royal, 3).client == 1);
    CHECK(DecodeBattleKind(0, 0) == BattleKind::Wild);
    CHECK(DecodeBattleKind(1, 0) == BattleKind::Trainer);
    CHECK(DecodeBattleKind(2, 1) == BattleKind::Trainer);   // Battle Tree doubles
    CHECK(DecodeBattleKind(1, 2) == BattleKind::Royal);
    CHECK(DecodeBattleKind(255, 255) == BattleKind::Unknown);
    for (BattleKind kind : { BattleKind::Trainer, BattleKind::Royal }) {
        BattleSnapshot snap = CommandSnap(); snap.kind = kind;
        BattleMenu menu; Idle(menu, snap, 40);
        menu.Update(snap, BattleKeys::DUp);
        CHECK(menu.Cursor() == (u8)BattleCommand::Run);
        CHECK(menu.Update(snap, BattleKeys::A).action == nullptr);
        CHECK(menu.Note() == "Can't run from a trainer");
        CHECK(HiResScreenSmoke::Run(menu.Area(), menu.Radius(), [&](UI::Canvas &hi) { menu.Draw(hi, snap); }));
        if (kind == BattleKind::Trainer && s_previewDir) {
            std::vector<u8> pixels(400 * 240 * 3, 0);
            UI::Surface surface{pixels.data(), 3, 400 * 3, UI::PixelFormat::BGR8, 400, 240};
            UI::Canvas canvas(surface);
            menu.Draw(canvas, snap);
            WritePreview(pixels, std::string(s_previewDir) + "/battle-trainer-run.ppm");
        }
    }
    BattleSnapshot royal = CommandSnap(); royal.kind = BattleKind::Royal;
    BattleMenu menu; Idle(menu, royal, 40);
    menu.Update(royal, BattleKeys::DDown);
    CHECK(menu.Cursor() == (u8)BattleCommand::Pokemon && !BattleHasBag(royal.kind));
    // Battle Tree (type 2): no Bag on the game's screen, none in the menu; trainers (type 1) keep it.
    CHECK(BattleHasBag(BattleKind::Trainer, 1) && BattleHasBag(BattleKind::Wild, 0));
    CHECK(!BattleHasBag(BattleKind::Trainer, 2) && !BattleHasBag(BattleKind::Trainer, 3));
    {
        BattleSnapshot tree = CommandSnap(); tree.kind = BattleKind::Trainer; tree.battleType = 2;
        BattleMenu treeMenu; Idle(treeMenu, tree, 40);
        treeMenu.Update(tree, BattleKeys::DDown);
        CHECK(treeMenu.Cursor() == (u8)BattleCommand::Pokemon);
        // Doubles, the second Pokemon: B goes back to the first one's commands (the game's arrow).
        tree.choosing = 1;
        BattleMenu second; Idle(second, tree, 40);
        const char *act = second.Update(tree, BattleKeys::B).action;
        if (!act) act = Idle(second, tree, 60);
        CHECK(act && std::string(act) == "battle-command-back");
    }
    u8 stages[] = {6, 5, 7, 4, 12, 0, 255};
    CHECK(StatStagesText(stages) == "Def-1 SpA+1 SpD-2 Spe+6 Acc-6");
    CHECK(!CaughtBit(0, 255) && !CaughtBit(808, 255));
    CHECK(CaughtByte(1) == 0 && CaughtMask(1) == 1);
    CHECK(CaughtByte(8) == 0 && CaughtMask(8) == 128);
    CHECK(CaughtByte(9) == 1 && CaughtMask(9) == 1);
    const u8 types[] = {9, 9, 18};
    const u8 three[] = {1, 12, 13};
    CHECK(BattlerTypesText(types) == "Fire");
    CHECK(BattlerTypesText(three) == "Fighting / Electric / Psychic");
    CHECK(CaughtBit(807, 64) && !CaughtBit(807, 32));
    for (BattleLayout layout : {BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail}) {
        const UI::Rect r = BattleInfoArea(layout);
        CHECK(r.x >= 0 && r.y >= 0 && r.Right() <= 400 && r.Bottom() <= 240);
        CHECK(r.Right() <= 240 || r.y >= 36);
        CHECK(r.x >= 166 || r.Bottom() <= 180);
    }
    BattleSnapshot panel;
    panel.foeInfo.name = "Hypno";
    panel.foeInfo.types[0] = 1; panel.foeInfo.types[1] = 12; panel.foeInfo.types[2] = 13;
    panel.foeInfo.caught = true;
    for (u8 i = 0; i < 7; i++) { panel.foeInfo.stages[i] = 12; panel.playerInfo.stages[i] = 0; }
    std::vector<u8> pixels(400 * 240 * 3, 0);
    UI::Surface surface{ pixels.data(), 3, 400 * 3, UI::PixelFormat::BGR8, 400, 240 };
    for (BattleLayout layout : {BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail}) {
        std::fill(pixels.begin(), pixels.end(), 0);
        UI::Canvas canvas(surface);
        DrawBattleInfo(canvas, panel, layout);
        const UI::Rect r = BattleInfoArea(layout);
        CHECK(HiResScreenSmoke::Run(r, 8, [&](UI::Canvas &hi) { DrawBattleInfo(hi, panel, layout); }));
        for (s32 y = 0; y < 240; y++) for (s32 x = 0; x < 400; x++) {
            if (x >= r.x && x < r.Right() && y >= r.y && y < r.Bottom()) continue;
            const size_t at = (y * 400 + x) * 3;
            CHECK(pixels[at] == 0 && pixels[at+1] == 0 && pixels[at+2] == 0);
        }
        if (s_previewDir) WritePreview(pixels, std::string(s_previewDir) + "/battle-foe-info.ppm");
    }
    BattleSnapshot snap = CommandSnap();
    menu = BattleMenu(); Idle(menu, snap, 40);
    const std::string before = menu.DrawKey(snap);
    snap.foeInfo.stages[0] = 7;
    CHECK(menu.DrawKey(snap) != before);
    CHECK(menu.DrawKey(snap) == menu.DrawKey(snap));
}

static void TestTargetDrawing(void)
{
    BattleSnapshot snap = MovesSnap();
    snap.menu = GameMenu::Target;
    snap.targets[0] = {"Cottonee", true, true, false};
    snap.targets[1] = {"Blastoise", false, true, false}; // fainted: keep name, dim plate
    snap.targets[2] = {"Decidueye", true, false, true};
    snap.targets[3] = {}; // SOS own ally must display Empty
    BattleMenu menu;
    menu.Update(snap, 0);
    for (float scale : {1.f, 2.5f}) {
        const s32 w = (s32)(400 * scale), h = (s32)(240 * scale);
        const auto render = [&](const BattleSnapshot &state) {
            std::vector<u8> pixels(w * h * 3, 0);
            UI::Surface surface{pixels.data(), 3, w * 3, UI::PixelFormat::BGR8, w, h};
            UI::Canvas canvas(surface, 0, 0, scale);
            menu.Draw(canvas, state);
            return pixels;
        };
        const auto pixels = render(snap);
        // All unavailable categories have a neutral, darker fill; live foe stays blue.
        for (u8 plate = 0; plate < 4; plate++) {
            const s32 x = (s32)((194 + (plate % 2) * 101 + 45) * scale);
            const s32 y = (s32)((86 + (plate / 2) * 56 + 6) * scale);
            const size_t p = (y * w + x) * 3;
            if (plate) CHECK(pixels[p] == pixels[p+1] && pixels[p+1] == pixels[p+2] && pixels[p] < 160);
            else CHECK(pixels[p] != pixels[p+2]);
        }
        // Last letters must affect pixels: these names fit the real plate width.
        // This fails if a standard row's cursor insets truncate them to 5-6 letters.
        for (u8 plate = 0; plate < 3; plate++) {
            BattleSnapshot changed = snap;
            changed.targets[plate].name.back() = 'X';
            CHECK(render(changed) != pixels);
        }
        BattleSnapshot explicitEmpty = snap;
        explicitEmpty.targets[3].name = "Empty";
        CHECK(render(explicitEmpty) == pixels);
        if (scale == 1 && s_previewDir)
            WritePreview(pixels, std::string(s_previewDir) + "/battle-target-sos.ppm");
    }
    CHECK(HiResScreenSmoke::Run(menu.Area(), menu.Radius(), [&](UI::Canvas &hi) { menu.Draw(hi, snap); }));
}

// Every step the menu can send is a known, verified button (one, Run,
// is measured only: docs/LAYOUTS.md).
static void TestButtons(void)
{
    const char *buttons[] = { "party.slot1", "party.slot6", "battle_party.back", "battle_party_page.switch",
                              "battle_party_page.back", "bag.item_row1", "battle_bag_item_page.use",
                              "battle_bag_item_page.next_item", "battle_bag_item_page.prev_item",
                              "battle_bag_item_page.back", "battle_bag.back", "bag_party.slot1", "bag_party.slot6",
                              "battle_ask.first" };
    for (const char *name : buttons)
    {
        const LayoutButton *b = FindLayoutButton(name);
        CHECK(b != nullptr && b->verified == LayoutVerified::Tap);
    }
    CHECK(FindLayoutButton("battle_ask.second") != nullptr);
}

// Every page draws inside its own area and nowhere else.
static void TestDrawing(void)
{
    std::vector<u8> pixels(UI::ScreenW * UI::ScreenH * 3, 0);
    UI::Surface surface = {};
    surface.origin = pixels.data();
    surface.format = UI::PixelFormat::BGR8;
    surface.stepX = 3;
    surface.stepY = UI::ScreenW * 3;
    surface.width = UI::ScreenW;
    surface.height = UI::ScreenH;

    FakeGame fake;
    BattleSnapshot snaps[6] = { CommandSnap(), MovesSnap(), fake.snap, fake.snap, fake.snap, fake.snap };
    snaps[2].menu = GameMenu::Bag;
    fake.Pocket(BattlePocketBalls);
    snaps[2].bagPocket = BattlePocketBalls;
    snaps[2].bagItemCount = fake.snap.bagItemCount;
    for (u8 i = 0; i < fake.snap.bagItemCount; i++)
        snaps[2].bagItems[i] = fake.snap.bagItems[i];
    snaps[3].menu = GameMenu::Bag;
    snaps[3].bagPick = true;
    snaps[3].bagPickCursor = 2;
    snaps[4].menu = GameMenu::Pokemon;
    snaps[5].menu = GameMenu::Question;
    snaps[5].question = QuestionNextPokemon;
    const char *previews[6] = { "battle-command", "battle-moves", "battle-bag", "battle-pick", "battle-party",
                                "battle-question" };
    for (int n = 0; n < 6; n++)
    {
        const BattleSnapshot &snap = snaps[n];
        std::fill(pixels.begin(), pixels.end(), 0);
        BattleMenu menu;
        menu.Update(snap, 0);
        const UI::Rect area = menu.Area();
        CHECK(!area.Empty());
        CHECK(area.Right() <= UI::ScreenW && area.Bottom() <= UI::ScreenH);
        // The command bar, moves and question leave the HP boxes clear.
        if (n == 0 || n == 1 || n == 5)
            CHECK(area.y >= 36 && area.x >= 166);
        UI::Canvas canvas(surface);
        menu.Draw(canvas, snap);
        CHECK(HiResScreenSmoke::Run(area, menu.Radius(), [&](UI::Canvas &hi) { menu.Draw(hi, snap); }));
        u32 inside = 0, outside = 0;
        for (s32 y = 0; y < UI::ScreenH; y++)
            for (s32 x = 0; x < UI::ScreenW; x++)
            {
                const u8 *p = &pixels[(y * UI::ScreenW + x) * 3];
                const bool lit = p[0] | p[1] | p[2];
                const bool in = x >= area.x && x < area.Right() && y >= area.y && y < area.Bottom();
                (in ? inside : outside) += lit ? 1 : 0;
            }
        CHECK(inside > 1000);
        if (outside != 0)
            std::printf("%s: %u pixels outside Area()\n", previews[n], outside);
        CHECK(outside == 0);
        if (s_previewDir != nullptr)
            WritePreview(pixels, std::string(s_previewDir) + "/" + previews[n] + ".ppm");
    }

    // The draw key changes with what is shown, and only then.
    BattleSnapshot snap = MovesSnap();
    BattleMenu menu;
    menu.Update(snap, 0);
    const std::string key = menu.DrawKey(snap);
    CHECK(menu.DrawKey(snap) == key);
    snap.moves[1].pp = 14;
    CHECK(menu.DrawKey(snap) != key);
}


static bool SameRect(const UI::Rect &a, const UI::Rect &b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void TestLayouts(void)
{
    for (BattleLayout layout : { BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail })
    {
        BattleMenu menu;
        CHECK(menu.Layout() == BattleLayout::Classic);
        menu.SetLayout(layout); // works before entering battle
        CHECK(menu.Layout() == layout);
        BattleSnapshot snap = CommandSnap();
        Idle(menu, snap, BattleMenu::CommandSettleFrames);
        const std::string firstStatus = menu.Status(snap);
        CHECK(firstStatus == "battle-ui: page command, cursor 0 of 4 (Fight)");
        menu.Update(snap, BattleKeys::DDown);
        menu.Update(snap, BattleKeys::CPadDown);
        CHECK(menu.Cursor() == 2); // native-wild-battle: down, down = Pokemon
        menu.Update(snap, BattleKeys::DUp);
        menu.Update(snap, BattleKeys::CPadUp);
        menu.Update(snap, BattleKeys::DUp);
        CHECK(menu.Cursor() == 3); // up wraps to Run
        menu.Update(snap, BattleKeys::DDown);
        menu.Update(snap, BattleKeys::DLeft);
        CHECK(menu.Cursor() == (layout == BattleLayout::Bar ? 3 : 0));
        menu.Update(snap, BattleKeys::CPadRight);
        CHECK(menu.Cursor() == 0);
        if (layout == BattleLayout::Bar)
        {
            for (u8 i = 1; i <= 4; i++)
            {
                menu.Update(snap, BattleKeys::DRight);
                CHECK(menu.Cursor() == i % 4);
            }
        }
        const char *fight = menu.Update(snap, BattleKeys::A).action;
        CHECK(fight != nullptr && std::strcmp(fight, "battle-fight") == 0);

        for (u8 count = 1; count <= 4; count++)
        {
            BattleMenu moves;
            moves.SetLayout(layout);
            snap = MovesSnap();
            snap.moveCount = count;
            Idle(moves, snap, BattleMenu::MovesSettleFrames);
            if (layout == BattleLayout::Bar)
            {
                // A 2-column grid: Up and Down stay in the column and wrap between its rows.
                const u8 below = count > 2 ? 2 : 0;
                moves.Update(snap, BattleKeys::DDown);
                CHECK(moves.Cursor() == below);
                moves.Update(snap, BattleKeys::DDown);
                CHECK(moves.Cursor() == 0);
                moves.Update(snap, BattleKeys::DUp);
                CHECK(moves.Cursor() == below);
                moves.Update(snap, BattleKeys::DUp);
                CHECK(moves.Cursor() == 0);
                if (count == 4)
                {
                    moves.Update(snap, BattleKeys::DRight);
                    moves.Update(snap, BattleKeys::DDown);
                    CHECK(moves.Cursor() == 3);   // top right -> bottom right
                    moves.Update(snap, BattleKeys::DUp);
                    moves.Update(snap, BattleKeys::DLeft);
                    CHECK(moves.Cursor() == 0);
                }
                if (count == 3)
                {
                    moves.Update(snap, BattleKeys::DRight);
                    moves.Update(snap, BattleKeys::DDown);
                    CHECK(moves.Cursor() == 1);   // nothing below the top right: stays
                    moves.Update(snap, BattleKeys::DLeft);
                }
            }
            else
            {
                for (u8 i = 1; i <= count; i++)
                {
                    moves.Update(snap, BattleKeys::DDown);
                    CHECK(moves.Cursor() == i % count);
                }
                moves.Update(snap, BattleKeys::DUp);
                CHECK(moves.Cursor() == count - 1);
                moves.Update(snap, BattleKeys::DDown);
            }
            moves.Update(snap, BattleKeys::DRight);
            const u8 right = layout == BattleLayout::Bar && count > 1 ? 1 : 0;
            CHECK(moves.Cursor() == right);
            moves.Update(snap, BattleKeys::DLeft);
            CHECK(moves.Cursor() == 0);
            if (layout == BattleLayout::Bar && count >= 3)
            {
                moves.Update(snap, BattleKeys::DDown);   // to the second row
                moves.Update(snap, BattleKeys::CPadRight);
                CHECK(moves.Cursor() == (count == 4 ? 3 : 2));
                moves.Update(snap, BattleKeys::CPadLeft);
                CHECK(moves.Cursor() == 2);
            }
            const BattleMenuOutput back = moves.Update(snap, BattleKeys::B);
            CHECK(back.action != nullptr && std::strcmp(back.action, "battle-moves-back") == 0);
        }
        // Changing a visible menu preserves its selection and scenario log,
        // changes the draw key and area, and survives leaving/reentering battle.
        BattleMenu changing;
        changing.Update(CommandSnap(), 0);
        changing.Update(CommandSnap(), BattleKeys::DDown);
        const std::string key = changing.DrawKey(CommandSnap());
        const std::string status = changing.Status(CommandSnap());
        const UI::Rect area = changing.Area();
        changing.SetLayout(layout);
        CHECK((changing.DrawKey(CommandSnap()) == key) == (layout == BattleLayout::Classic));
        CHECK(SameRect(changing.Area(), area) == (layout == BattleLayout::Classic));
        CHECK(changing.Status(CommandSnap()) == status && changing.Cursor() == 1);
        changing.Update(BattleSnapshot{}, 0);
        changing.Update(CommandSnap(), 0);
        CHECK(changing.Layout() == layout);
    }
}

// Full frames show the protected HUD regions in context. Check every pixel
// outside Area() against its original background, without clipping Draw().
static void TestLayoutDrawing(void)
{
    std::vector<u8> pixels(UI::ScreenW * UI::ScreenH * 3, 0);
    UI::Surface surface = {};
    surface.origin = pixels.data();
    surface.format = UI::PixelFormat::BGR8;
    surface.stepX = 3;
    surface.stepY = UI::ScreenW * 3;
    surface.width = UI::ScreenW;
    surface.height = UI::ScreenH;
    UI::Canvas canvas(surface);
    for (BattleLayout layout : { BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail })
    {
        for (bool moves : { false, true })
        {
            BattleSnapshot snap = moves ? MovesSnap() : CommandSnap();
            snap.activeShiny = snap.activeHiddenAbility = true;
            snap.foeShiny = snap.foeHiddenAbility = true;
            // Only the new composition previews use these effects; keep the
            // established Classic preview fixtures byte-for-byte unchanged.
            if (layout != BattleLayout::Classic)
            {
                snap.moves[1].effect = 2;
                snap.moves[2].effect = 3;
                snap.moves[3].effect = 1;
            }
            BattleMenu menu;
            menu.SetLayout(layout);
            Idle(menu, snap, BattleMenu::CommandSettleFrames);
            const UI::Rect area = menu.Area();
            CHECK(area.x >= 0 && area.y >= 0 && area.Right() <= 400 && area.Bottom() <= 240);
            CHECK(UI::Intersect(area, UI::Rect{ 240, 0, 160, 36 }).Empty());
            CHECK(UI::Intersect(area, UI::Rect{ 0, 180, 166, 60 }).Empty());
            for (u8 cursor = 0; cursor < 6; cursor++)
            {
                if (cursor == 4 && moves)
                {
                    snap.moves[0].pp = 0;
                    snap.moves[0].effect = 0; // exercise the no-effect X
                    CHECK(menu.Update(snap, BattleKeys::A).action == nullptr);
                    CHECK(!menu.Note().empty());
                }
                if (cursor == 5)
                {
                    if (moves)
                        for (MoveRow &row : snap.moves) row.pp = 0;
                    CHECK(menu.Update(snap, BattleKeys::A).action != nullptr);
                    CHECK(menu.Pending());
                }
                canvas.FillRect(UI::Rect{ 0, 0, 400, 240 }, UI::Rgb(105, 124, 125));
                canvas.FillRoundRect(UI::Rect{ 240, 2, 158, 32 }, 5, UI::Rgb(230, 236, 223));
                canvas.FillRect(UI::Rect{ 258, 23, 116, 5 }, UI::Rgb(60, 180, 70));
                canvas.FillRoundRect(UI::Rect{ 4, 182, 158, 34 }, 5, UI::Rgb(230, 236, 223));
                canvas.FillRect(UI::Rect{ 30, 204, 112, 5 }, UI::Rgb(60, 180, 70));
                canvas.FillRect(UI::Rect{ 4, 220, 158, 16 }, UI::Rgb(55, 60, 54));
                const std::vector<u8> before = pixels;
                menu.Draw(canvas, snap);
                u32 outside = 0;
                s32 firstX = -1, firstY = -1;
                for (s32 y = 0; y < 240; y++)
                    for (s32 x = 0; x < 400; x++)
                        if (x < area.x || x >= area.Right() || y < area.y || y >= area.Bottom())
                        {
                            const size_t p = (y * 400 + x) * 3;
                            if (std::memcmp(&pixels[p], &before[p], 3) != 0)
                            {
                                outside++;
                                if (firstX < 0) { firstX = x; firstY = y; }
                            }
                        }
                if (outside)
                    std::printf("layout %u moves %u cursor %u: %u pixels outside, first %d,%d\n",
                                (unsigned)layout, moves ? 1u : 0u, cursor, outside, firstX, firstY);
                CHECK(outside == 0);
                if (cursor == 0 && s_previewDir != nullptr)
                {
                    const std::string name = layout == BattleLayout::Bar ? "battle-bar-"
                                             : layout == BattleLayout::Rail ? "battle-rail-" : "battle-classic-";
                    WritePreview(pixels, std::string(s_previewDir) + "/" + name + (moves ? "moves" : "command") + ".ppm");
                }
                menu.Update(snap, BattleKeys::DDown);
            }
        }
        // All other pages keep exactly the same area and pixels.
        FakeGame fake;
        BattleSnapshot other[7] = { fake.snap, fake.snap, fake.snap, {}, CommandSnap(), fake.snap, CommandSnap() };
        other[0].menu = GameMenu::Pokemon;
        other[1].menu = GameMenu::Bag;
        other[2].menu = GameMenu::Question;
        other[2].question = QuestionNextPokemon;
        other[3].afterCatch = true;
        other[4].menu = GameMenu::Other;
        other[5].menu = GameMenu::Bag;
        other[5].bagPick = true;
        other[5].bagPickCursor = 1;
        other[6].menu = GameMenu::Target;
        other[6].targets[1] = { "Original", true, true, false };   // a target to pick (none: the game's page)
        for (const BattleSnapshot &snap : other)
        {
            BattleMenu classic, styled;
            styled.SetLayout(layout);
            if (&snap == &other[6])
            {
                const BattleSnapshot moves = MovesSnap();
                Idle(classic, moves, BattleMenu::MovesSettleFrames);
                Idle(styled, moves, BattleMenu::MovesSettleFrames);
                classic.Update(moves, BattleKeys::A);
                styled.Update(moves, BattleKeys::A);
            }
            classic.Update(snap, 0);
            styled.Update(snap, 0);
            if (&snap == &other[6])
                CHECK(classic.Page() == BattlePage::Target && styled.Page() == BattlePage::Target);
            CHECK(SameRect(classic.Area(), styled.Area()));
            canvas.FillRect(UI::Rect{ 0, 0, 400, 240 }, UI::Rgb(0, 0, 0));
            classic.Draw(canvas, snap);
            const std::vector<u8> expected = pixels;
            canvas.FillRect(UI::Rect{ 0, 0, 400, 240 }, UI::Rgb(0, 0, 0));
            styled.Draw(canvas, snap);
            CHECK(pixels == expected);
        }
    }
}

static void TestMoveDetails(void)
{
    const char *expected[] = { "Power 40  Acc 100", "Power 65  Acc 95", "Power 30  Acc 100", "Power 30  Acc 100" };
    for (BattleLayout layout : { BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail })
    {
        BattleSnapshot snap = MovesSnap();
        BattleMenu menu;
        menu.SetLayout(layout);
        menu.Update(snap, 0);
        const UI::Rect area = menu.Area();
        CHECK(area.x >= 166 && area.y >= 36 && area.Right() <= 400 && area.Bottom() <= 238);
        for (u8 i = 0; i < 4; i++)
        {
            CHECK(menu.Cursor() == i);
            CHECK(MoveDetailsText(snap.moves[menu.Cursor()]) == expected[i]);
            CHECK(std::strcmp(BattleCategoryName(snap.moves[i].category), "Physical") == 0);
            const std::string key = menu.DrawKey(snap);
            snap.moves[i].power++;
            CHECK(menu.DrawKey(snap) != key);
            snap.moves[i].power--;
            snap.moves[i].accuracy = 101;
            CHECK(menu.DrawKey(snap) != key);
            snap.moves[i].accuracy = i == 1 ? 95 : 100;
            snap.moves[i].category = 2;
            CHECK(menu.DrawKey(snap) != key);
            snap.moves[i].category = 1;
            if (layout != BattleLayout::Bar)
                menu.Update(snap, BattleKeys::DDown);
            else if (i == 1)   // the bar layout is a grid: 1 -> 2 is left, then down
            {
                menu.Update(snap, BattleKeys::DLeft);
                menu.Update(snap, BattleKeys::DDown);
            }
            else               // 0 -> 1 and 2 -> 3 are to the right; 3 -> 0 does not matter
                menu.Update(snap, BattleKeys::DRight);
            CHECK(menu.DrawKey(snap) != key);
        }
    }
    MoveRow row;
    CHECK(MoveDetailsText(row) == "Power \xE2\x80\x94  Acc \xE2\x80\x94");
    row.category = 0;
    row.power = 80; // status category suppresses power even if supplied
    row.accuracy = 101;
    CHECK(MoveDetailsText(row) == "Power \xE2\x80\x94  Acc \xE2\x80\x94");
    row.category = 1;
    row.power = 0;
    row.accuracy = 100;
    CHECK(MoveDetailsText(row) == "Power \xE2\x80\x94  Acc 100");
    row.power = 40;
    row.accuracy = 0;
    CHECK(MoveDetailsText(row) == "Power 40  Acc \xE2\x80\x94");
    CHECK(std::strcmp(BattleCategoryName(0), "Status") == 0);
    CHECK(std::strcmp(BattleCategoryName(2), "Special") == 0);
}

static void TestDescriptions(void)
{
    UI::TextStyle text;
    text.font = UI::Font::Small;
    CHECK(UI::WrapText("", 100, text).empty());
    CHECK(UI::WrapText("word", 0, text).empty());
    const auto words = UI::WrapText("one two three", 42, text);
    CHECK(words.size() == 2 && words[0] == "one two" && words[1] == "three");
    const auto explicitLines = UI::WrapText("one\ntwo\n\nthree", 100, text);
    CHECK(explicitLines.size() == 4 && explicitLines[2].empty());
    const std::string unicode = "\xC3\xA9\xC3\xA9\xC3\xA9";
    const auto split = UI::WrapText(unicode, 6, text);
    CHECK(split.size() == 3);
    for (const auto &line : split) CHECK(line == "\xC3\xA9");
    const auto longWord = UI::WrapText("abcdefgh", 18, text);
    CHECK(longWord.size() == 3 && longWord[0] == "abc" && longWord[2] == "gh");
    for (BattleLayout layout : { BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail })
    {
        BattleSnapshot snap = MovesSnap();
        // Synthetic long text, no shipped game descriptions.
        snap.moves[0].description = std::string(8, 'a') + " " + std::string(40, 'b')
            + "\nThis deliberately long synthetic description tests multiple wrapped lines without clipping.";
        BattleMenu menu;
        menu.SetLayout(layout);
        const auto capture = menu.Update(snap, BattleKeys::L);
        if (s_previewDir != nullptr)
        {
            std::vector<u8> pixels(400 * 240 * 3, 90);
            UI::Surface surface{ pixels.data(), 3, 400 * 3, UI::PixelFormat::BGR8, 400, 240 };
            UI::Canvas canvas(surface);
            const auto before = pixels;
            menu.Draw(canvas, snap);
            const UI::Rect area = menu.Area();
            for (int y = 0; y < 240; y++)
                for (int x = 0; x < 400; x++)
                    if (x < area.x || x >= area.Right() || y < area.y || y >= area.Bottom())
                        CHECK(std::memcmp(&pixels[(y * 400 + x) * 3], &before[(y * 400 + x) * 3], 3) == 0);
            WritePreview(pixels, std::string(s_previewDir) + "/battle-description-" + std::to_string((unsigned)layout) + ".ppm");
        }
        CHECK(menu.DescriptionOpen());
        CHECK(HiResScreenSmoke::Run(menu.Area(), menu.Radius(), [&](UI::Canvas &canvas) { menu.Draw(canvas, snap); }));
        CHECK(capture.capture && (capture.keys & BattleKeys::L));
        const UI::Rect body = BattleDescriptionArea(layout), area = menu.Area();
        CHECK(body.x >= area.x && body.y >= area.y && body.Right() <= area.Right() && body.Bottom() <= area.Bottom());
        CHECK(body.x >= 166 && body.y >= 36 && body.Right() <= 400 && body.Bottom() <= 240);
        const auto lines = UI::WrapText(snap.moves[0].description, body.w, text);
        CHECK((int)lines.size() * (UI::LineHeight(text) + 2) <= body.h);
        for (const auto &line : lines) CHECK(UI::MeasureText(line, text) <= body.w);
        auto key = menu.DrawKey(snap);
        snap.moves[0].description += " changed";
        CHECK(key != menu.DrawKey(snap));
        CHECK(menu.Update(snap, BattleKeys::A).action == nullptr);
        menu.Update(snap, BattleKeys::DDown);
        CHECK(menu.Cursor() == 1 && menu.DescriptionOpen());
        CHECK(menu.DrawKey(snap) != key);
        menu.Update(snap, BattleKeys::B);
        CHECK(!menu.DescriptionOpen() && !menu.Pending());
        menu.Update(snap, BattleKeys::L);
        CHECK(menu.DescriptionOpen());
        menu.Update(snap, BattleKeys::L);
        CHECK(!menu.DescriptionOpen());
        menu.Update(snap, BattleKeys::L);
        snap.menu = GameMenu::None;
        menu.Update(snap, 0);
        CHECK(!menu.DescriptionOpen());
        snap.menu = GameMenu::Moves;
        menu.Update(snap, 0);
        CHECK(!menu.DescriptionOpen());
        key = menu.DrawKey(snap);
        snap.activeShiny = true;
        CHECK(menu.DrawKey(snap) != key);
        snap = BattleSnapshot();
        snap.inBattle = true;
        snap.menu = GameMenu::Pokemon;
        snap.partyCount = 1;
        menu.Update(snap, 0);
        key = menu.DrawKey(snap);
        snap.party[0].shiny = true;
        snap.party[0].hiddenAbility = true;
        CHECK(menu.DrawKey(snap) != key);
    }
}

// Optional user's own text GARC, never required or copied into the repo.
static void TestDescriptionArchive(const char *path)
{
    FILE *file = std::fopen(path, "rb");
    CHECK(file != nullptr);
    if (!file) return;
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::rewind(file);
    std::vector<u8> bytes(size > 0 ? (size_t)size : 0);
    CHECK(std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size());
    std::fclose(file);
    const RomfsRead read = [&](uint64_t at, void *dst, u32 count) {
        if (at > bytes.size() || count > bytes.size() - at) return false;
        std::memcpy(dst, bytes.data() + at, count);
        return true;
    };
    uint64_t at = 0;
    u32 count = 0;
    std::string error;
    CHECK(GarcEntry(read, 0, 117, at, count, error));
    if (at > bytes.size() || count > bytes.size() - at) return;
    const std::vector<u8> message(bytes.begin() + at, bytes.begin() + at + count);
    std::vector<std::string> descriptions;
    CHECK(MsgFileLines(message, descriptions, error));
    CHECK(descriptions.size() == 730);
    UI::TextStyle text;
    text.font = UI::Font::Small;
    for (BattleLayout layout : { BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail })
    {
        const UI::Rect body = BattleDescriptionArea(layout);
        for (const auto &description : descriptions)
        {
            const auto lines = UI::WrapText(description, body.w, text);
            CHECK((int)lines.size() * (UI::LineHeight(text) + 2) <= body.h);
        }
    }
    std::printf("description GARC: %u entries decoded, all fit each layout\n", (unsigned)descriptions.size());
}

// RGB fixtures extracted from Azahar shots of the Mega and Z buttons in English and Spanish
// (mega-en/es, zm-en/es, 7 Dec). Keep measured samples, not values copied from the references.
static void TestAnimatedPowerEvidence(void)
{
    CHECK(((WorldBattleMega | WorldBattleZ | WorldBattleZList | WorldBattleZSlotMask)
           & (WorldSaveAsk | WorldSaveDone | WorldSaveIdle)) == 0);
    const BattlePowerPixel frames0[18][8] = {
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-1-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-2-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-3-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-4-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-5-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-6-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-7-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-8-bottom.png
        {{255,255,235},{255,253,251},{249,249,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-en-bottom.png
        {{255,255,235},{255,255,251},{253,254,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-1-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-2-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-3-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-4-bottom.png
        {{255,255,235},{255,255,251},{253,254,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-5-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-6-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-7-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-8-bottom.png
        {{255,255,235},{255,255,251},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}}, // mega-es-bottom.png
    };
    for (const auto &frame : frames0) {
        BattlePowerPixel pixels[16] = {};
        for (unsigned i=0; i<8; ++i) pixels[0+i] = frame[i];
        CHECK(ProbeBattlePower(pixels) == BattlePower::Mega);
    }
    const BattlePowerPixel absentMega[8][8] = {
        {{255,255,90},{252,244,62},{251,243,53},{255,247,81},{255,255,76},{243,222,76},{225,190,15},{227,203,62}}, // zm-en-bottom.png
        {{255,255,90},{252,244,62},{255,255,142},{255,255,115},{255,255,103},{255,255,132},{255,255,56},{255,255,100}}, // zm-en-7-bottom.png
        {{255,255,90},{252,244,62},{251,243,53},{255,247,81},{255,255,76},{243,222,76},{220,187,14},{227,203,62}}, // zm-es-bottom.png
        {{255,255,90},{255,246,63},{255,255,160},{255,255,140},{255,255,101},{255,255,146},{237,201,21},{255,255,111}}, // zm-es-4-bottom.png
        {{255,255,90},{252,244,62},{255,255,138},{255,255,114},{255,255,98},{255,255,101},{255,255,46},{255,255,94}}, // zfix-es1-bottom.png
        {{72,138,196},{69,122,194},{255,255,255},{59,51,51},{59,51,51},{253,253,254},{59,51,51},{72,138,196}}, // 220516-bottom.png
        {{69,122,194},{69,122,194},{236,255,250},{59,51,51},{59,51,51},{253,253,254},{59,51,51},{72,138,196}}, // 204929-bottom.png
        {{255,255,220},{216,183,35},{222,205,65},{110,228,10},{132,215,0},{240,224,108},{246,213,81},{234,226,126}}, // xm-es-p2-bottom.png
    };
    for (const auto &frame : absentMega) {
        BattlePowerPixel pixels[16] = {};
        for (unsigned i=0; i<8; ++i) pixels[i]=frame[i];
        CHECK(ProbeBattlePower(pixels)==BattlePower::None);
    }
    const BattlePowerPixel frames1[18][8] = {
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-1-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-2-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-3-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-4-bottom.png
        {{234,209,52},{229,204,47},{118,94,0},{244,218,40},{255,255,194},{255,255,207},{255,245,170},{244,235,165}}, // zm-en-5-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-6-bottom.png
        {{234,209,52},{240,214,47},{205,181,85},{255,255,107},{255,255,221},{255,255,230},{255,252,176},{243,233,165}}, // zm-en-7-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-8-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-en-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-1-bottom.png
        {{234,209,52},{236,211,47},{203,179,86},{255,255,107},{255,255,218},{255,255,229},{255,251,173},{243,233,165}}, // zm-es-2-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-3-bottom.png
        {{240,214,54},{255,255,69},{221,195,90},{255,255,117},{255,251,173},{255,255,206},{255,255,179},{240,232,164}}, // zm-es-4-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-5-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-6-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-7-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-8-bottom.png
        {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}}, // zm-es-bottom.png
    };
    // Z: plate and emblem points, the same in English and Spanish ("Z-POWER" / "PODER Z"); shine
    // frames (en-5, en-7, es-2, es-4) keep a Z already seen, still frames find it from nothing.
    unsigned still = 0;
    for (const auto &frame : frames1) {
        BattlePowerPixel pixels[16] = {};
        for (unsigned i=0; i<8; ++i) pixels[8+i] = frame[i];
        CHECK(ProbeBattlePower(pixels, BattlePower::Z) == BattlePower::Z);
        const bool full = BattleZScore(pixels) == 8;
        still += full;
        if (full) CHECK(ProbeBattlePower(pixels) == BattlePower::Z);
    }
    CHECK(still == 14);
    // Pixel-format quantisation stays within tolerance; a missing label does not.
    for (unsigned kind=0; kind<2; ++kind) {
        BattlePowerPixel pixels[16] = {};
        for (unsigned i=0; i<8; ++i) {
            const auto &p = BattlePowerReference[kind][i];
            pixels[kind*8+i] = {u8(p.r & 0xF0),u8(p.g & 0xF0),u8(p.b & 0xF0)};
        }
        CHECK(ProbeBattlePower(pixels) == (kind == 0 ? BattlePower::Mega : BattlePower::Z));
    }
    const BattlePowerPixel rows[][12] = {
        {{97,112,93},{62,77,57},{62,35,51},{99,112,92},{110,104,102},{62,36,51},{91,112,86},{62,40,22},{62,58,20},{255,231,46},{255,200,29},{255,185,27}}, // mz-decZ-bottom.png
        {{97,112,93},{62,77,57},{62,35,51},{99,112,92},{110,104,102},{62,36,51},{91,112,86},{62,40,22},{62,58,20},{255,255,53},{255,238,41},{255,237,47}}, // mz-manZ-bottom.png
        {{97,112,93},{62,77,57},{62,35,51},{99,112,92},{110,104,102},{62,36,51},{91,112,86},{62,40,22},{62,58,20},{255,248,47},{255,231,36},{255,231,42}}, // mz-manZ2-bottom.png
        {{109,113,93},{115,116,98},{78,37,51},{255,196,25},{255,176,13},{255,173,17},{88,103,97},{68,41,51},{58,46,35},{106,112,94},{58,76,62},{60,26,31}}, // mz-pikaZ-bottom.png
        {{109,113,93},{115,116,98},{78,37,51},{255,253,51},{255,235,39},{255,235,44},{88,103,97},{68,41,51},{58,46,35},{106,112,94},{58,76,62},{60,26,31}}, // mz-pikaZlist2-bottom.png
        {{240,243,238},{93,122,69},{44,96,2},{240,243,238},{255,255,255},{44,96,2},{240,243,238},{44,96,2},{44,96,2},{242,241,244},{255,255,255},{80,50,115}}, // mz-dec-moves-bottom.png
        {{244,244,238},{255,255,255},{108,102,0},{244,244,238},{129,125,68},{108,102,0},{240,241,241},{83,95,103},{28,48,63},{244,244,238},{129,125,68},{108,102,0}}, // mz-pikaMoves-bottom.png
        {{238,243,244},{70,116,127},{4,85,104},{238,243,244},{4,85,104},{4,85,104},{238,243,244},{4,85,104},{4,85,104},{238,243,244},{4,85,104},{4,85,104}}, // mz-megaGone1-bottom.png
    };
    const u8 expected[] = {8,8,8,2,2,0,0,0};
    for (unsigned i=0; i<sizeof(expected); ++i) CHECK(ProbeBattleZSlots(rows[i]) == expected[i]);
    CHECK(ProbeBattleZSlots(nullptr) == 0);
    BattlePowerPixel multi[12] = {};
    for (unsigned row : {0u,2u,3u}) for (unsigned col=0; col<3; ++col)
        multi[row*3+col] = {255,210,30};
    multi[1] = {255,255,255}; // one sparkle must not hide an eligible row
    CHECK(ProbeBattleZSlots(multi) == 13);
    multi[2] = {90,90,90}; // only one gold sample left: row 0 no longer confirmed
    CHECK(ProbeBattleZSlots(multi) == 12);
}

static void TestZRowsAndBack(void)
{
    for (u8 mask : {u8(2),u8(8),u8(5),u8(15)}) {
        for (u8 slot=0; slot<4; ++slot) {
            BattleMenu menu; auto snap = MovesSnap(); snap.zSlots = mask; snap.gameCursor = slot;
            Idle(menu,snap,40);
            const auto out = menu.Update(snap,BattleKeys::A);
            if (mask & (1u<<slot)) CHECK(out.action && std::string(out.action) == "battle-z-move" + std::to_string(slot+1));
            else CHECK(!out.action && !out.tap && menu.Note().find("No Z-Power") != std::string::npos);
            const auto *def = FindAction("battle-z-move" + std::to_string(slot+1));
            CHECK(def && CheckAction(*def).empty());
            ActionWorld world{SceneBattle,WorldBattleMoves | WorldBattleZList | WorldBattleZSlot(slot)};
            std::vector<std::string> log; ActionRunner runner;
            CHECK(runner.Start(*def,world,log));
            world.flags = WorldBattleMoves; // bar disappears before input
            CHECK(!runner.Update(world,log).touching && !runner.Running());
        }
    }
    {
        // Touch can open Z while its native toggle is only locally armed.
        BattleMenu manual; auto state = MovesSnap(); state.power = BattlePower::Z;
        Idle(manual,state,40); manual.Update(state,BattleKeys::R);
        state.power=BattlePower::None; state.zSlots=1;
        const auto out=manual.Update(state,BattleKeys::A);
        CHECK(out.action && std::string(out.action)=="battle-z-move1" && !out.tap);
    }
    // Queueing an ineligible base move must stop after opening Z, never use it normally.
    BattleMenu menu; auto snap = MovesSnap(); snap.power = BattlePower::Z;
    Idle(menu,snap,40); menu.Update(snap,BattleKeys::R); menu.Update(snap,BattleKeys::A);
    snap.power = BattlePower::None; snap.zSlots = 8; snap.powerStepSucceeded = true;
    CHECK(Idle(menu,snap,40) == nullptr);
    CHECK(menu.Note().find("No Z-Power") != std::string::npos);
    const auto zBack = menu.Update(snap,BattleKeys::B);
    CHECK(zBack.action && std::string(zBack.action) == "battle-z-back");
    snap.actionRunning = true; Idle(menu,snap,10);
    snap.zSlots=0; snap.power=BattlePower::Z; snap.actionRunning=false;
    Idle(menu,snap,30);
    CHECK(!menu.Pending() && !menu.ZMode() && menu.PowerSelected() == BattlePower::None);
    const auto back = menu.Update(snap,BattleKeys::B);
    CHECK(back.action && std::string(back.action) == "battle-moves-back");

    const auto *def=FindAction("battle-z-back");
    CHECK(def && CheckAction(*def).empty());
    ActionWorld world{SceneBattle,WorldBattleMoves | WorldBattleZList | WorldBattleZSlot(1)};
    std::vector<std::string> log; ActionRunner runner;
    CHECK(runner.Start(*def,world,log));
    unsigned touches=0;
    for (unsigned frame=0; frame<80; ++frame) {
        if (frame==10) world.flags=WorldBattleMoves | WorldBattleZ;
        const auto out=runner.Update(world,log);
        if (out.touching) { ++touches; CHECK(out.x==15 && out.y==224); }
    }
    CHECK(touches==ActionHoldFrames && !runner.Running() && runner.Succeeded());
    // A failed Back never retries into Command either.
    CHECK(runner.Start(*def,world,log)); touches=0;
    world.flags=WorldBattleMoves | WorldBattleZList | WorldBattleZSlot(1);
    for (unsigned frame=0; frame<200; ++frame) if (runner.Update(world,log).touching) ++touches;
    CHECK(touches==ActionHoldFrames && !runner.Running() && !runner.Succeeded());

    if (s_previewDir) for (BattleLayout layout : {BattleLayout::Classic,BattleLayout::Bar,BattleLayout::Rail}) {
        for (u8 mask : {u8(2),u8(8),u8(5)}) {
            BattleMenu preview; preview.SetLayout(layout); auto state=MovesSnap(); state.zSlots=mask;
            state.gameCursor=(mask & 1) ? 0 : (mask & 2) ? 1 : 3;
            Idle(preview,state,40);
            std::vector<u8> pixels(400*240*3,90);
            UI::Surface surface{pixels.data(),3,400*3,UI::PixelFormat::BGR8,400,240};
            UI::Canvas canvas(surface); preview.Draw(canvas,state);
            const auto area=preview.Area();
            for (int y=0;y<240;++y) for (int x=0;x<400;++x)
                if (x<area.x || x>=area.Right() || y<area.y || y>=area.Bottom()) {
                    const auto at=(y*400+x)*3;
                    CHECK(pixels[at]==90 && pixels[at+1]==90 && pixels[at+2]==90);
                }
            WritePreview(pixels,std::string(s_previewDir)+"/battle-z-rows-"+std::to_string(mask)+"-"+std::to_string((unsigned)layout)+".ppm");
        }
    }
}

static void TestZListNoticeGrace(void)
{
    // Missing rows never authorize input, even while their warning is suppressed.
    BattleMenu menu; auto snap=MovesSnap(); snap.power=BattlePower::Z;
    Idle(menu,snap,40); menu.Update(snap,BattleKeys::R);
    CHECK(menu.Update(snap,BattleKeys::A).tap != nullptr);
    snap.actionRunning=true;
    Idle(menu,snap,20);
    snap.actionRunning=false; snap.powerStepSucceeded=true; snap.power=BattlePower::None;
    for (u32 frame=1; frame<BattleMenu::ZListNoticeFrames; ++frame) {
        const auto out=menu.Update(snap,0);
        CHECK(!out.action && !out.tap && menu.Note().empty());
    }
    const auto stalled=menu.Update(snap,0);
    CHECK(!stalled.action && !stalled.tap && menu.Note().find("unconfirmed")!=std::string::npos);
    CHECK(menu.Update(snap,BattleKeys::B).action != nullptr); // Back still works

    BattleMenu cancel; snap=MovesSnap(); snap.power=BattlePower::Z;
    Idle(cancel,snap,40); cancel.Update(snap,BattleKeys::R); cancel.Update(snap,BattleKeys::A);
    snap.power=BattlePower::None; snap.powerStepSucceeded=true;
    Idle(cancel,snap,5);
    const auto back=cancel.Update(snap,BattleKeys::B);
    CHECK(back.action && std::string(back.action)=="battle-z-back" && cancel.Note().empty());

    // Gold evidence resolves immediately after settling; the grace is not an input delay.
    BattleMenu ready; snap=MovesSnap(); snap.power=BattlePower::Z;
    Idle(ready,snap,40); ready.Update(snap,BattleKeys::R); ready.Update(snap,BattleKeys::A);
    snap.power=BattlePower::None; snap.powerStepSucceeded=true;
    for (u32 frame=1; frame<=BattleMenu::ListSettleFrames+3; ++frame) {
        const auto out=ready.Update(snap,0);
        CHECK(!out.action && !out.tap && ready.Note().empty());
    }
    snap.zSlots=1;
    const auto chosen=ready.Update(snap,0);
    CHECK(chosen.action && std::string(chosen.action)=="battle-z-move1" && ready.Note().empty());
}

static void TestBattlePower(void)
{
    CHECK(ProbeBattlePower(nullptr) == BattlePower::None);
    BattlePowerPixel pixels[16] = {};
    CHECK(ProbeBattlePower(pixels) == BattlePower::None);
    for (unsigned kind = 0; kind < 2; ++kind) {
        std::memset(pixels, 0, sizeof(pixels));
        const BattlePower power = kind == 0 ? BattlePower::Mega : BattlePower::Z;
        for (unsigned i = 0; i < 8; ++i) pixels[kind * 8 + i] = BattlePowerReference[kind][i];
        CHECK(ProbeBattlePower(pixels) == power);
        for (unsigned i = 0; i < 8; ++i) {
            const auto saved = pixels[kind * 8 + i]; pixels[kind * 8 + i] = {0,0,0};
            // Mega needs every point; Z tolerates a shine over two of them.
            CHECK(ProbeBattlePower(pixels) == (kind == 0 ? BattlePower::None : BattlePower::Z));
            pixels[kind * 8 + i] = saved;
        }
        if (kind == 1) {
            for (unsigned i = 0; i < 3; ++i) pixels[8 + i] = {0,0,0};
            CHECK(ProbeBattlePower(pixels) == BattlePower::None);       // 5 of 8: not from nothing
            CHECK(ProbeBattlePower(pixels, BattlePower::Z) == BattlePower::Z); // but held through a shine
            for (unsigned i = 3; i < 6; ++i) pixels[8 + i] = {0,0,0};
            CHECK(ProbeBattlePower(pixels, BattlePower::Z) == BattlePower::None); // 2 of 8: gone
            for (unsigned i = 0; i < 8; ++i) pixels[8 + i] = BattlePowerReference[1][i];
        }
        const char *button = kind == 0 ? "battle_moves.mega" : "battle_moves.z_power";
        const auto *rect = FindLayoutButton(button);
        CHECK(rect && rect->x0 == 0 && rect->y0 == 15 && rect->x1 == 126 && rect->y1 == 209);
        CHECK(rect && rect->tapX == 55 && rect->tapY == 118 && rect->verified == LayoutVerified::Measured);
        ActionDef def{"power-test", "", InScene(SceneBattle), {StepBattlePower(kind == 1)}};
        CHECK(CheckAction(def).empty());
        ActionWorld world{SceneBattle, WorldBattleMoves | (kind == 0 ? WorldBattleMega : WorldBattleZ)};
        std::vector<std::string> log;
        ActionRunner runner;
        CHECK(runner.Start(def, world, log));
        const auto tap = runner.Update(world, log);
        CHECK(tap.touching && tap.x == 55 && tap.y == 118);
        runner.Cancel(log);
        // Visibility disappears between scheduling and the first input frame.
        CHECK(runner.Start(def, world, log));
        world.flags = WorldBattleMoves;
        CHECK(!runner.Update(world, log).touching);
        CHECK(!runner.Running());
        def.steps = {StepTap(button)};
        CHECK(!CheckAction(def).empty()); // measured does not become globally tappable
        def.steps = {StepBattlePower(kind == 1)};
        def.steps[0].button = "battle_command.quick_ball";
        CHECK(!CheckAction(def).empty());

        for (u8 slot = 0; slot < 4; ++slot) {
            BattleMenu menu;
            auto snap = MovesSnap(); snap.power = power; snap.gameCursor = slot;
            Idle(menu, snap, 40);
            const auto key = menu.DrawKey(snap);
            CHECK(menu.Update(snap, BattleKeys::R).tap == nullptr);
            CHECK(menu.PowerSelected() == power && menu.DrawKey(snap) != key);
            auto out = menu.Update(snap, BattleKeys::A);
            CHECK(out.tap && std::string(out.tap) == button && !out.action);
            snap.actionRunning = true;
            for (int i = 0; i < 20; ++i) CHECK(!menu.Update(snap, 0).action);
            snap.actionRunning = false; snap.powerStepSucceeded = true;
            if (kind == 1) {
                for (u32 i = 0; i < BattleMenu::ZListNoticeFrames; ++i) CHECK(!menu.Update(snap, 0).action);
                CHECK(menu.Note().find("unconfirmed") != std::string::npos);
                // Confirm the same row with a gold bar.
                snap.zSlots = 1u << slot;
            }
            const char *action = Idle(menu, snap, 40);
            CHECK(action && std::string(action) == (kind == 0 ? "battle-move" : "battle-z-move") + std::to_string(slot + 1));
        }
        // A selected power disappearing must not silently submit an ordinary move.
        BattleMenu missing; auto snap = MovesSnap(); snap.power = power;
        Idle(missing, snap, 40); missing.Update(snap, BattleKeys::R);
        snap.power = BattlePower::None;
        auto out = missing.Update(snap, BattleKeys::A);
        CHECK(!out.tap && !out.action && missing.Note().find("unavailable") != std::string::npos);
        // A failed power action cannot advance to a move.
        BattleMenu failed; snap.power = power; Idle(failed, snap, 40);
        failed.Update(snap, BattleKeys::R); failed.Update(snap, BattleKeys::A);
        CHECK(Idle(failed, snap, 50) == nullptr);
        CHECK(failed.Note().find("failed") != std::string::npos);
        // Local toggle off does not tap anything.
        BattleMenu cancel; Idle(cancel, snap, 40);
        cancel.Update(snap, BattleKeys::R);
        CHECK(!cancel.Update(snap, BattleKeys::R).tap && cancel.PowerSelected() == BattlePower::None);
        // Battle/page boundaries clear selected powers.
        cancel.Update(snap, BattleKeys::R); snap.menu = GameMenu::Command;
        cancel.Update(snap, 0); CHECK(cancel.PowerSelected() == BattlePower::None);
        if (s_previewDir) {
            for (BattleLayout layout : {BattleLayout::Classic, BattleLayout::Bar, BattleLayout::Rail}) {
                BattleMenu menu; menu.SetLayout(layout);
                snap = MovesSnap(); snap.power = power;
                Idle(menu, snap, 40); menu.Update(snap, BattleKeys::R);
                std::vector<u8> bgr(400 * 240 * 3, 90);
                UI::Surface surface{bgr.data(), 3, 400 * 3, UI::PixelFormat::BGR8, 400, 240};
                UI::Canvas canvas(surface); menu.Draw(canvas, snap);
                const auto area = menu.Area();
                for (int y = 0; y < 240; ++y) for (int x = 0; x < 400; ++x)
                    if (x < area.x || x >= area.Right() || y < area.y || y >= area.Bottom()) {
                        const auto at = (y * 400 + x) * 3;
                        CHECK(bgr[at] == 90 && bgr[at+1] == 90 && bgr[at+2] == 90);
                    }
                WritePreview(bgr, std::string(s_previewDir) + "/battle-power-" + (kind == 0 ? "mega-" : "z-")
                    + std::to_string((unsigned)layout) + ".ppm");
            }
        }
    }
    {
        BattleMenu menu; auto snap = MovesSnap(); snap.power = BattlePower::Z;
        Idle(menu, snap, 40); menu.Update(snap, BattleKeys::R); menu.Update(snap, BattleKeys::A);
        snap.menu = GameMenu::Other; menu.Update(snap, 0);
        snap.menu = GameMenu::Moves; snap.power = BattlePower::None; Idle(menu, snap, 40);
        auto out = menu.Update(snap, BattleKeys::A);
        CHECK(!out.action && !out.tap && menu.Note().find("unconfirmed") != std::string::npos);
        out = menu.Update(snap, BattleKeys::B);
        CHECK(out.action && std::string(out.action) == "battle-z-back");
    }
    {
        BattleMenu menu; auto snap = MovesSnap(); snap.power = BattlePower::Mega;
        Idle(menu, snap, 40); menu.Update(snap, BattleKeys::L);
        CHECK(!menu.Update(snap, BattleKeys::R).tap && menu.PowerSelected() == BattlePower::None);
        menu.Update(snap, BattleKeys::B); menu.Update(snap, BattleKeys::R);
        snap.moves[0].pp = 0;
        const auto out = menu.Update(snap, BattleKeys::A);
        CHECK(!out.tap && !out.action && menu.Note().find("PP") != std::string::npos);
    }
    BattleMenu unavailable; auto snap = MovesSnap(); Idle(unavailable, snap, 40);
    const auto out = unavailable.Update(snap, BattleKeys::R);
    CHECK(!out.tap && !out.action && unavailable.PowerSelected() == BattlePower::None);
    CHECK(unavailable.Note().find("not confirmed") != std::string::npos);
    CHECK((out.keys & BattleKeys::R) != 0);
}

// Z-Crystals: type crystals match their type, signature crystals one move (item IDs checked
// on the Thor: Decidium Z 798, Firium Z 777, Lycanium Z 925, Pikashunium Z 836).
// With the host drawing, gold Z rows on a plain move list (no Z-Power sent) are a probe
// false positive: the move list stays a move list (soak 66 refused Spirit Shackle).
static void TestZProbeFalsePositive(void)
{
    UI::Record::BlockForTest().hostFlags = UI::Record::HostDraws;
    BattleMenu menu;
    menu.SetLayout(BattleLayout::Bar);       // the HD diamond: left is move 4
    BattleSnapshot snap = MovesSnap();
    snap.zSlots = 2;
    menu.Update(snap, 0);
    Idle(menu, snap, BattleMenu::MovesSettleFrames);
    CHECK(!menu.ZMode());
    menu.Update(snap, BattleKeys::DLeft);
    const BattleMenuOutput out = menu.Update(snap, BattleKeys::A);
    const char *sent = out.action != nullptr ? out.action : Idle(menu, snap, BattleMenu::MovesSettleFrames);
    CHECK(sent != nullptr && std::strcmp(sent, "battle-move4") == 0);
    CHECK(menu.Note().empty());
    UI::Record::BlockForTest().hostFlags = 0;
}

static void TestTypeEffect(void)
{
    const u8 ground[3] = { 4, 4, 0xFF }, normalFlying[3] = { 0, 2, 0xFF }, ghost[3] = { 7, 0xFF, 0xFF };
    const u8 waterGround[3] = { 10, 4, 0xFF }, none[3] = { 0xFF, 0xFF, 0xFF };
    CHECK(TypeEffect(11, ground) == 2);          // Grass on Mudbray: super effective (as the game)
    CHECK(TypeEffect(12, ground) == 0);          // Electric on Ground: no effect
    CHECK(TypeEffect(4, normalFlying) == 0);     // Ground on Flying
    CHECK(TypeEffect(12, normalFlying) == 2);    // Electric on Pikipek
    CHECK(TypeEffect(0, ghost) == 0);            // Normal on Ghost
    CHECK(TypeEffect(11, waterGround) == 2);     // Grass on Water/Ground: 4x is still "super"
    CHECK(TypeEffect(9, waterGround) == 3);      // Fire on Water/Ground: 1/2 x 1
    CHECK(TypeEffect(0, none) == 1);
}

static void TestZCrystals(void)
{
    CHECK(IsZCrystal(798) && IsZCrystal(777) && IsZCrystal(925) && IsZCrystal(836));
    CHECK(!IsZCrystal(661) && !IsZCrystal(0) && !IsZCrystal(769));        // mega stones, none
    CHECK(ZCrystalMatches(798, 662, 7));      // Decidium Z: Spirit Shackle
    CHECK(!ZCrystalMatches(798, 348, 11));    // not Leaf Blade
    CHECK(ZCrystalMatches(777, 53, 9));       // Firium Z: any Fire move (Flamethrower)
    CHECK(!ZCrystalMatches(777, 57, 10));     // not a Water move
    CHECK(ZCrystalMatches(780, 348, 11));     // Grassium Z: Leaf Blade
    CHECK(ZCrystalMatches(925, 444, 5));      // Lycanium Z: Stone Edge
    CHECK(ZCrystalMatches(836, 85, 12));      // Pikashunium Z: Thunderbolt
    CHECK(!ZCrystalMatches(661, 85, 12));     // not a crystal
    // The Z-Move each becomes.
    CHECK(ZMoveFor(798, 662, 7, 1) == 695);   // Sinister Arrow Raid
    CHECK(ZMoveFor(777, 53, 9, 2) == 640);    // Inferno Overdrive (622 + 2 x Fire)
    CHECK(ZMoveFor(780, 348, 11, 1) == 644);  // Bloom Doom
    CHECK(ZMoveFor(836, 85, 12, 2) == 719);   // 10,000,000 Volt Thunderbolt
    CHECK(ZMoveFor(777, 261, 9, 0) == 0);     // Will-O-Wisp: a status move stays Z-Will-O-Wisp
    CHECK(ZMoveFor(777, 57, 10, 2) == 0);     // no match
    CHECK(ZMoveFor(777, 53, 9, 0xFF) == 0);   // category unknown
}

int main(int argc, char **argv)
{
    TestZCrystals();
    TestZProbeFalsePositive();
    TestTypeEffect();
    TestMoveTargetKinds();
    if (argc > 1)
        s_previewDir = argv[1];
    TestZListNoticeGrace();
    TestAnimatedPowerEvidence();
    TestZRowsAndBack();
    TestBattlePower();
    TestPages();
    TestCommand();
    TestMoves();
    TestMoveRows();
    TestLabels();
    TestItems();
    TestParty();
    TestBag();
    TestQuestion();
    TestTarget();
    TestFoeRules();
    TestTargetDrawing();
    TestButtons();
    TestDrawing();
    TestLayouts();
    TestLayoutDrawing();
    TestMoveDetails();
    TestDescriptions();
    if (argc > 2) TestDescriptionArchive(argv[2]);
    if (s_failures != 0)
    {
        std::printf("battle_menu_test: %d failure(s)\n", s_failures);
        return 1;
    }
    std::printf("battle_menu_test: ok\n");
    return 0;
}
