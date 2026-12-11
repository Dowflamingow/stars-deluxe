#include "Screens/PartyMenu.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"
#include "Panel.hpp"
#include "UI/Record.hpp"
#include "Cursor.hpp"
#include "CatchScenes.hpp"
#include "UI/IconService.hpp"
#include "Screens/BattleScreen.hpp"
#include "Screens/Keyboard.hpp"


#include <3ds.h>
#include <array>
#include <vector>

#include "ActionQueue.hpp"
#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Battle.hpp"
#include "Box.hpp"
#include "Buttons.hpp"
#include "Party.hpp"
#include "PartyData.hpp"
#include "Settings.hpp"
#include "Screens/BattleMenu.hpp"
#include "Screens/Bag.hpp"
#include "Screens/MoveLearn.hpp"
#include "Screens/ZMoveText.hpp"
#include "UI/Assets.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/ScreenBuffer.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static_assert((u32)BattleMenu::Other == (u32)Screens::GameMenu::Other, "GameMenu mirrors BattleMenu");
    static_assert(Screens::BattleKeys::A == (u32)Key::A && Screens::BattleKeys::DDown == (u32)Key::DPadDown
                  && Screens::BattleKeys::CPadDown == (u32)Key::CPadDown, "battle menu key bits");

    static bool s_enabled = true;
    static bool s_layoutLog = false;
    static Screens::BattleMenu s_menu;
    static Screens::BattleSnapshot s_snap;
    static bool s_powerStepRunning = false, s_powerStepSucceeded = false;
    static u32 s_frames = 0;
    static u32 s_captured = 0;      // keys this screen asked InputCapture to hold
    static std::string s_status;    // last logged Status()

    // Names are looked up once per ID (decrypting a message line each time
    // would cost every frame).
    struct CachedName
    {
        u16 id;
        std::string name;
    };
    static std::vector<CachedName> s_moveNames, s_moveDescriptions, s_speciesNames, s_itemNames;

    // What the OSD callback draws, handed over under s_drawLock: the plugin
    // thread copies the menu and snapshot when what they show changes; the
    // callback re-renders the layer then and copies it every frame.
    static Mutex s_drawLock;
    static Screens::BattleMenu s_drawMenu;
    static Screens::BattleSnapshot s_drawSnap;
    static std::string s_drawKey;
    static volatile bool s_visible = false;
    static bool s_dirty = false;
    static UI::Layer s_layer;
    static UI::Rect s_layerArea = {};
    static UI::Layer s_infoLayer;
    static std::array<u8, 154 * 112 * 4> s_infoPixels;
    static std::string s_infoKey;
    static u16 s_caughtSpecies = 0;
    static bool s_caught = false;
    static u32 s_infoFoe = 0; // last target identity; survives record reordering
    // A single step of the Pokémon list, Bag or question (one tap or press,
    // then a short wait); kept here while the action layer runs it.
    static ActionDef s_step = { nullptr, nullptr, {}, {} };
    static const char *const Owner = "battle";  // UI::ScreenBuffer

    static const std::string &Cached(std::vector<CachedName> &cache, u16 id, std::string (*lookup)(u16, const BattleState &),
                                     const BattleState &state)
    {
        for (const CachedName &entry : cache)
            if (entry.id == id)
                return entry.name;
        static const std::string none;
        const std::string name = lookup(id, state);
        if (name.empty())
            return none;    // not there yet (or never); try again next time
        if (cache.size() >= 64)
            cache.erase(cache.begin());
        cache.push_back({ id, name });
        return cache.back().name;
    }

    static std::string LookupMove(u16 move, const BattleState &state)
    {
        return MoveName(state, move);
    }

    static std::string LookupDescription(u16 move, const BattleState &)
    {
        return UI::AssetMoveDescription(move);
    }

    static std::string LookupSpecies(u16 species, const BattleState &)
    {
        return SpeciesName(species);
    }

    static std::string LookupItem(u16 item, const BattleState &)
    {
        return ItemName(item);
    }

    // Metadata follows the record pointer, not a battle-team/field-party index.
    // Decode battle-owned PokemonParam first; field-party fallback only accepts
    // an unambiguous identity match. Refresh at most once a second, immediately
    // on a record reorder/menu transition, and clear across battle boundaries.
    struct PartyExtra
    {
        u32 record = 0;
        bool valid = false;
        std::string nickname, item;
        u16 itemId = 0;
        u32 status = 0;
        u8 pokerus = 0;
        bool egg = false, shiny = false, hiddenAbility = false;
        u8 gender = 2;
        u8 form = 0;
        // Illusion (Zorua, Zoroark): the Pokemon it shows as, while the record has one (viewSpecies 0
        // none). Only the plates use it; the party list shows the real one, as the game's does.
        u16 viewSpecies = 0;
        std::string viewName;
        u8 viewGender = 2, viewForm = 0;
        bool viewShiny = false;
    };
    static PartyExtra s_extra[6], s_foeExtra, s_foe2Extra;

    static PartyExtra ReadExtra(const BattleMon &battle, const Pk7 field[6])
    {
        PartyExtra extra;
        extra.record = battle.address;
        Pk7 mon = ReadPokemonParam(battle.pokemonParam);
        if (mon.form == Pk7Form::Invalid || mon.species != battle.species)
        {
            const int slot = MatchPartyIdentity(field, 6, battle.species, false, 0);
            if (slot < 0) return extra;
            mon = field[slot];
        }
        // If battle data supplies a PID, a field lookup must use that PID too.
        // Prefer the battle copy's item/status: these may change during a turn.
        const int slot = MatchPartyIdentity(field, 6, battle.species, true, mon.personality);
        const Pk7 &named = slot >= 0 ? field[slot] : mon;
        char nick[64];
        Utf16ToUtf8(named.nickname, 13, nick, sizeof(nick));
        extra.valid = true;
        extra.nickname = nick;
        extra.item = mon.heldItem ? ItemName(mon.heldItem) : std::string();
        extra.itemId = mon.heldItem;
        extra.status = mon.calcValid ? mon.status : 0;
        extra.pokerus = named.pokerus;
        extra.egg = mon.isEgg;
        extra.shiny = mon.shiny;
        extra.hiddenAbility = mon.hiddenAbility;
        extra.gender = mon.gender;
        extra.form = mon.altForm;
        if (battle.fakeParam != 0)
        {
            const Pk7 fake = ReadPokemonParam(battle.fakeParam);
            if (fake.form != Pk7Form::Invalid && fake.species >= 1 && fake.species <= 807 && !fake.isEgg)
            {
                char shown[64];
                Utf16ToUtf8(fake.nickname, 13, shown, sizeof(shown));
                extra.viewSpecies = fake.species;
                extra.viewName = shown;
                extra.viewGender = fake.gender;
                extra.viewForm = fake.altForm;
                extra.viewShiny = fake.shiny;
            }
        }
        return extra;
    }

    // Illusion: the battle record of the Pokemon a disguised one shows as (the same
    // PokemonParam: the last one in its trainer's party), or null.
    static const BattleMon *DisguiseRecord(const BattleState &state, const BattleMon &mon)
    {
        if (mon.fakeParam == 0) return nullptr;
        for (const auto &client : state.clients)
            for (const BattleMon &record : client)
                if (record.address != 0 && record.pokemonParam == mon.fakeParam)
                    return &record;
        return nullptr;
    }

    static void ReadPartyExtra(u32 sceneManager, const BattleState &state)
    {
        const PartyState party = ReadParty(sceneManager);
        Pk7 field[6];
        if (party.valid)
            for (u32 i = 0; i < party.count && i < 6; i++) field[i] = party.slots[i].mon;
        for (u32 i = 0; i < 6; i++)
            s_extra[i] = i < state.partyCount[0] ? ReadExtra(state.party[i], field) : PartyExtra();
        // Never match a foe against the player's field party.
        const Pk7 empty[6] = {};
        s_foeExtra = ReadExtra(state.opponent, empty);
        s_foe2Extra = ReadExtra(state.clients[1][1], empty);   // doubles, SOS: the second foe
    }

    // --- Stars Deluxe: HD battler plates (docs/ROADMAP.md) ---
    // With the host drawing, the game's own HP plates and ball rows are hidden
    // (Widescreen.cpp, SetHiddenPanes) and these replace them: name, level and an HP bar,
    // drawn from the battle state the plugin already reads. Slot 0 the player, 1 the foe.
    struct Plate
    {
        std::string name;
        u8 level = 0;
        u16 hp = 0, maxHp = 0;
        bool valid = false;
        u32 status = 0;         // raw status condition (0 none)
        u8 pokerus = 0;         // the player's side: PK7 0x2B (Theme::DrawPokerusMark)
        u8 gender = 2;          // 0 male, 1 female, 2 none
        bool shiny = false, caught = false, hiddenAbility = false;
        std::string types;      // foe only: "Normal / Flying"
        u8 typeIds[3] = { 0xFF, 0xFF, 0xFF };   // foe only: the same as type ids (0xFF none)
        std::string stages;     // stat changes, "" if none
        u16 species = 0;        // for the icon
        u8 form = 0;
        bool egg = false;
        u16 icon = 0;           // icon index (UI/IconService), 0 none
        bool iconReady = false;
        s16 exp = -1;           // player: EXP to the next level, 0..1000; -1 none
        bool active = false;    // doubles: the player's Pokemon now choosing (outlined in gold)
    };
    // Stars Deluxe: the player's party under the player's plate (as the game's ball row,
    // with icons and HP): in battle order, the active one first.
    struct Strip
    {
        u8 count = 0;
        u16 species[6] = {}, hp[6] = {}, maxHp[6] = {};
        u8 form[6] = {}, gender[6] = {};
        bool egg[6] = {};
        u16 icon[6] = {};
        bool ready[6] = {};
    };
    static Strip s_strip, s_drawStrip;
    // 0 player, 1 foe, 2 the player's second (doubles), 3 the foe's second (doubles, SOS).
    static constexpr int PlateCount = 4;
    static u16 s_shownHp[PlateCount] = {};   // the HP the plates draw (follows the game's bar)
    static Plate s_plates[PlateCount];  // plugin thread
    static bool s_catchQuestion = false;    // the after-catch question is drawn in HD
    static Plate s_drawPlates[PlateCount];  // under s_drawLock
    // Stars Deluxe: after a catch the game shows its Pokedex page and asks about a nickname
    // and where to send it; the caught Pokemon's plate (as it was in battle) shows at the top
    // left meanwhile, under a gold "Caught!" tag.
    static Plate s_lastFoe;                 // plugin thread: the foe's plate in the last battle
    static Plate s_drawCaught;              // under s_drawLock; valid while shown
    static bool s_caughtDirty = false;
    // The level-up card (the game's Plt_Lv panel, drawn in HD): stat totals and gains (-1 none).
    struct LevelCard { bool valid = false; std::string name; u8 level = 0; int total[6] = {}, add[6] = {}; };
    static LevelCard s_drawLevel;           // under s_drawLock
    static bool s_levelDirty = false;
    static UI::Layer s_levelLayer;
    static constexpr UI::Rect LevelArea = { 236, 30, 156, 150 };
    static int s_catchChoices = 0;          // choices the after-catch question offers now
    static UI::Layer s_caughtLayer;
    static constexpr UI::Rect CaughtArea = { 8, 8, 196, 76 };
    static std::string s_plateKey;
    static bool s_platesDirty = false;
    static int s_panesHidden = 0;           // 0 none, 1 the plates, 2 a Royal's message plate only
    // The game's battle message, shown as a strip above the bottom edge (its own window
    // is hidden with the plates).
    static std::string s_msg[2], s_drawMsg[2];
    // Stars Deluxe: the last two messages as toasts, newest on top; the older one slides
    // down and dims. Side: 0 none, 1 the player's, 2 the foe's (named first in the text).
    struct Toast { std::string text; u8 side = 0; u16 icon = 0; u16 id = 0; };
    static Toast s_toasts[2], s_drawToasts[2];
    static bool s_introDone = false;
    // Stars Deluxe: cinematic moves. When a move is used ("X used Y!") the plates and the party
    // strip step aside so the animation plays on a clean screen; they come back as soon as an HP
    // value moves (the damage is still seen) or with the next command menu. A Z-Move (its
    // "Z-Power" / "full-force" lines) also hides the message toasts until its damage lands, or the next
    // message after its cut-scene.
    static bool s_cinema = false, s_zCinema = false, s_zFullForce = false;
    static std::string s_zEndedBy;   // test (battleui): the line that brought the text back after a Z-Move
    static std::string s_cinemaText;
    static u32 s_cinemaGauge = 0, s_cinemaFrames = 0;
    static bool s_cinemaToastsOff = false, s_cinemaMenuWas = false;
    static u32 s_cinemaReveal = 0;
    // Frames since an HP or EXP gauge last moved while the HUD was stepped aside, and the EXP
    // seen then: a new move line hides the HUD only once the bars have been still a moment
    // (tester, Mac: the HP drain and the EXP gain were never seen).
    static u32 s_cinemaStill = 1000;
    static s32 s_cinemaExp = -1;
    static const u32 CinemaSettle = 60;   // 1 s after the bars stop moving
    static u8 s_toastCount = 0, s_drawToastCount = 0;
    static u16 s_toastSeq = 0;
    static bool s_msgDirty = false;
    static UI::Layer s_msgLayer;
    // Stars Deluxe: shown as a toast at the top left, out of the middle of the battlefield
    // and clear of the foe's plate (from x 236), rewrapped to its width, up to three lines.
    static constexpr UI::Rect MsgArea = { 8, 8, 202, 108 };

    // Up to three lines; whatever is left joins the last one (DrawText then cuts it).
    static std::vector<std::string> WrapMessage(const std::string &text, s32 width)
    {
        namespace T = UI::Theme;
        std::vector<std::string> lines = T::WrapText(text, width, T::TextSize::Small, 64);
        if (lines.size() > 3)
        {
            for (size_t i = 3; i < lines.size(); i++) lines[2] += " " + lines[i];
            lines.resize(3);
        }
        return lines;
    }
    // Whether a message has anything to show: the game clears its box to spaces (or a
    // no-break space) between messages, and before the first one the box holds its layout
    // placeholder, full-width "１２３４５６７８…". An empty toast is only a coloured bar.
    static bool HasInk(const std::string &text)
    {
        if (text.compare(0, 9, "\xEF\xBC\x91\xEF\xBC\x92\xEF\xBC\x93") == 0)
            return false;
        // The game's command prompt ("What will Blastoise do?"): the HD commands ask that
        // already; as a message it stayed on screen through the turn (doubles).
        if (text.compare(0, 10, "What will ") == 0)
            return false;
        for (size_t i = 0; i < text.size(); i++)
        {
            const u8 c = (u8)text[i];
            if (c <= 0x20) continue;
            if (c == 0xC2 && i + 1 < text.size() && (u8)text[i + 1] == 0xA0) { i++; continue; }
            if (c == 0xE3 && i + 2 < text.size() && (u8)text[i + 1] == 0x80 && (u8)text[i + 2] == 0x80) { i += 2; continue; }
            return true;
        }
        return false;
    }
    static UI::Layer s_plateLayer[PlateCount];
    static bool s_twoOwn = false;   // doubles with both Pokemon the player's (not Multi or Royal)
    static bool s_plateMinimal[PlateCount] = {};     // the area each layer was set up with
    static UI::Rect s_plateArea[PlateCount] = {};
    // Recording layers never write their buffer (the plates are only drawn while the host
    // draws), so all four share one; Setup only checks its size.
    // The foe's plate also carries its types and both plates their stat changes, so the
    // separate "Foe:" window is not needed in HD.
    // The player's plate carries a portrait and the party strip: wider and taller.
    // The foe's plates are a little wider than before: their icon takes the left end.
    static constexpr UI::Rect PlateArea[PlateCount] = { { 8, 152, 204, 82 }, { 216, 6, 176, 50 },
                                                        { 8, 104, 156, 50 }, { 216, 58, 176, 50 } };

    // [battle] battle_size = small: the layer drawn at 80 % toward its own screen corner (the
    // corner nearest its middle), so plates stay at the edges and nothing grows into the field.
    // Host-drawn layers only (OpScale); the plugin's own 1x drawing stays as it is.
    // Test / footage switch: the old full coloured type badges (`typebadges full|quiet`).
    static volatile bool s_fullTypeBadges = false;
    bool BattleScreenFullTypeBadges(void) { return s_fullTypeBadges; }
    void BattleScreenSetFullTypeBadges(bool on) { s_fullTypeBadges = on; s_platesDirty = true; }
    static constexpr float SmallBattleScale = 0.8f, ExtraSmallBattleScale = 0.65f;
    // The HUD's scale toward each corner: Small 80 %, Extra Small 65 % (owner, 4 Dec); 1 otherwise.
    static float BattleScale(void)
    {
        const BattleSize size = GetSettings().battleSize;
        return size == BattleSize::Small ? SmallBattleScale : size == BattleSize::ExtraSmall ? ExtraSmallBattleScale : 1.0f;
    }

    // Taps on the battle menu (phones, Mac; host flag 8): the game's touch screen spans the
    // picture there, so taps are hidden from the game (its Run button sat under our "Pokemon")
    // and, on the command and move diamond (BattleMenuDraw.cpp: hub at 310,184; up Fight / the
    // first move, right Bag, down Run, left Pokemon), a tap picks the direction it is nearest and
    // then presses A, as the d-pad and A would. battle_size = small draws the layer at 80 %
    // toward its bottom-right corner: the tap is scaled back first.
    static bool s_battleTakesTaps = false;
    bool BattleScreenTakesTaps(void) { return s_battleTakesTaps; }
    // The button prompts the menu drew last ("B Back", "A Use"...), for taps and clicks (testers,
    // 5 Dec: some showed "B Back" but couldn't be clicked). Layer coordinates, before scaling.
    static Mutex s_promptLock;
    static std::vector<UI::Theme::PromptHit> s_battlePrompts;
    // The HD level-up card is up: a tap or click dismisses it, as A does (testers, 5 Dec).
    static volatile bool s_levelCardUp = false;
    static u32 BattleTapKeys(bool inBattle, Screens::BattlePage page, bool bar, bool description, const UI::Rect &area,
                             Screens::BattleMenu &menu, const Screens::BattleSnapshot &snap)
    {
        static bool s_was = false;
        static u32 s_pendingA = 0;
        const bool flag = UI::Record::HostActive() && UI::Record::HostTapsOnPicture();
        const bool diamond = flag && inBattle && bar && !description
                             && (page == Screens::BattlePage::Command || page == Screens::BattlePage::Moves);
        const bool party = flag && inBattle && bar && page == Screens::BattlePage::Party;
        const bool bag = flag && inBattle && bar && page == Screens::BattlePage::Bag;
        const bool target = flag && inBattle && bar && page == Screens::BattlePage::Target;
        const bool level = flag && inBattle && s_levelCardUp;
        s_battleTakesTaps = diamond || party || bag || target || level;
        CursorHideTouch(2, flag && inBattle);
        u32 keys = 0;
        if (s_pendingA > 0 && --s_pendingA == 0 && diamond)
            keys |= Screens::BattleKeys::A;
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!(diamond || party || bag || target || level) || !began || s_pendingA > 0)
            return keys;
        if (level && !(diamond || party || bag || target))
        {
            OneScreen::ButtonsPress(Key::A, 4);   // the game's own level-up panel: A closes it
            return keys;
        }
        float ox, oy;
        TouchToLayer(tx, ty, ox, oy);
        if (BattleScale() < 1.0f)
        {
            const float px = (float)area.x + area.w / 2 < 200 ? (float)area.x : (float)area.Right();
            const float py = (float)area.y + area.h / 2 < 120 ? (float)area.y : (float)area.Bottom();
            ox = px + (ox - px) / BattleScale();
            oy = py + (oy - py) / BattleScale();
        }
        {
            // A drawn button prompt first: B Back, A Use, L / R...
            UI::Theme::Button button;
            s_promptLock.Lock();
            const bool onPrompt = UI::Theme::HitPrompt(s_battlePrompts, (s32)ox, (s32)oy, button);
            s_promptLock.Unlock();
            if (onPrompt)
            {
                using UI::Theme::Button;
                return keys | (button == Button::A ? Screens::BattleKeys::A : button == Button::B ? Screens::BattleKeys::B
                               : button == Button::L ? Screens::BattleKeys::L : button == Button::R ? Screens::BattleKeys::R
                               : button == Button::X ? (1u << 10) : button == Button::Y ? (1u << 11) : 0u);
            }
        }
        if (party)
            return keys | menu.TapParty((s32)ox, (s32)oy, snap);
        if (bag)
            return keys | menu.TapBag((s32)ox, (s32)oy, snap);
        if (target)
            return keys | menu.TapTarget((s32)ox, (s32)oy, snap);
        s32 hubX = 0, hubY = 0;
        Screens::BattleChoiceHub(page == Screens::BattlePage::Moves, hubX, hubY);
        const float dx = ox - hubX, dy = oy - hubY;   // the pills' centre (BattleMenuDraw.cpp PillHubX, PillHubY)
        if (ox < 200.f || dx > 100.f || dy < -70.f || dy > 60.f)
            return keys;
        const float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        keys |= ax > ay ? (dx > 0 ? Screens::BattleKeys::Right : Screens::BattleKeys::Left)
                        : (dy > 0 ? Screens::BattleKeys::Down : Screens::BattleKeys::Up);
        s_pendingA = 3;      // the direction first (it moves the cursor), A a few frames later
        return keys;
    }
    static void ScaleBattleLayer(UI::Canvas &canvas, const UI::Rect &area)
    {
        if (!canvas.Recording() || BattleScale() >= 1.0f)
            return;
        const float px = area.x + area.w / 2 < 200 ? (float)area.x : (float)area.Right();
        const float py = area.y + area.h / 2 < 120 ? (float)area.y : (float)area.Bottom();
        UI::Record::Scale(canvas.RecordSlot(), BattleScale(), px, py);
    }
    static constexpr u16 HpTag = 100, StripTag = 120, ExpTag = 130, HpMs = 750;
    // Battle HUD glass: lighter than menu surfaces, so the battlefield shows through.
    static constexpr UI::Color HudGlass = UI::Rgb(0x0E, 0x1B, 0x2E, 0xA8);

    // Stars Deluxe (4 Dec, owner: Alola-ify the battle UI, cohesive with the X menu): a plate's
    // glass deepens from navy to a deep lagoon, with a soft shine along its top and a faint
    // monstera leaf behind the Pokemon's icon, clipped to the plate (as on the X menu's buttons).
    static void AlolaGlass(UI::Canvas &canvas, const UI::Rect &r, s32 radius)
    {
        namespace T = UI::Theme;
        // Owner, 4 Dec: "more like Alola": the menus' bright lagoon, a hibiscus bleeding in at the
        // right end and a monstera leaf at the left, clipped to the plate, and a shine on top.
        if (!canvas.Gradient(r, radius, UI::Rgb(0x2A, 0xB3, 0xC9, 0xE8), UI::Rgb(0x16, 0x84, 0xBC, 0xEC), UI::Rgb(0x15, 0x4F, 0x99, 0xF0)))
        {
            canvas.FillRoundRect(r, radius, HudGlass);
            return;
        }
        const UI::Rect saved = canvas.GetClip();
        canvas.SetRoundClip(r, radius);
        const float h = (float)r.h;
        T::DrawHibiscus(canvas, r.Right() - h * 0.15f, r.y + h * 0.75f, h * 0.95f, 0.35f, UI::Rgb(0xFF, 0xFF, 0xFF, 0x48), UI::Rgb(0xFF, 0xFF, 0xFF, 0x3A));
        T::DrawMonstera(canvas, r.x - h * 0.10f, r.Bottom() + h * 0.10f, h * 0.95f, -0.85f, UI::Rgb(0xA6, 0xF4, 0xEA, 0x48), UI::Rgb(0, 0, 0, 0));
        canvas.FillRoundRect(UI::Rect{ r.x + radius / 2, r.y + 1, r.w - radius, std::max<s32>(3, r.h * 2 / 5) }, radius / 2, UI::Rgb(0xFF, 0xFF, 0xFF, 0x1C));
        canvas.SetClip(saved);
    }

    // The Pokemon's picture in a round medallion: a white ring, a deep sea centre with a shine.
    static void Medallion(UI::Canvas &canvas, float cx, float cy, float r)
    {
        namespace T = UI::Theme;
        T::FillCircle(canvas, cx, cy + 1.2f, r + 0.5f, UI::Rgb(0x05, 0x0C, 0x18, 0x70));
        T::FillCircle(canvas, cx, cy, r, UI::Rgb(0xFF, 0xFF, 0xFF, 0xF2));
        T::FillCircle(canvas, cx, cy, r - 2.0f, UI::Rgb(0x0E, 0x2E, 0x52));
        T::FillCircle(canvas, cx, cy - r * 0.18f, r - 4.5f, UI::Rgb(0x1B, 0x4E, 0x80));
    }

    // Stat changes as small chips ("SpA-6", "Atk+2"): blue for a rise, coral for a drop; a
    // grey "+N" when more than fit.
    static void DrawStageChips(UI::Canvas &canvas, const std::string &stages, const UI::Rect &r)
    {
        namespace T = UI::Theme;
        std::vector<std::string> tokens;
        size_t at = 0;
        while (at < stages.size())
        {
            size_t end = stages.find(' ', at);
            if (end == std::string::npos) end = stages.size();
            if (end > at) tokens.push_back(stages.substr(at, end - at));
            at = end + 1;
        }
        T::TextStyle text;
        text.size = T::TextSize::Small;
        text.color = T::WindowText;
        text.align = UI::Align::Center;
        s32 x = r.x;
        for (size_t i = 0; i < tokens.size(); i++)
        {
            const s32 w = T::MeasureText(tokens[i], T::TextSize::Small) + 8;
            const std::string more = "+" + std::to_string(tokens.size() - i);
            const s32 moreW = T::MeasureText(more, T::TextSize::Small) + 8;
            const bool last = i + 1 == tokens.size();
            if (x + w > r.Right() || (!last && x + w + 3 + moreW > r.Right()))
            {
                canvas.FillRoundRect(UI::Rect{ x, r.y, moreW, 13 }, 6, UI::Rgb(0x5A, 0x68, 0x80, 0xE0));
                T::DrawPillText(canvas, more, UI::Rect{ x, r.y, moreW, 13 }, text);
                return;
            }
            const bool drop = tokens[i].find('-') != std::string::npos;
            canvas.FillRoundRect(UI::Rect{ x, r.y, w, 13 }, 6, drop ? UI::Rgb(0xC8, 0x4B, 0x4B, 0xE6) : UI::Rgb(0x2E, 0x7D, 0xD1, 0xE6));
            T::DrawPillText(canvas, tokens[i], UI::Rect{ x, r.y, w, 13 }, text);
            x += w + 3;
        }
    }

    static s32 PlateHeight(const Plate &plate, bool player)
    {
        // A status chip under the name pushes the foe's type row down (it ran into the chip and
        // past the plate's edge, seen on the "Caught!" card for a sleeping Necrozma).
        const bool statusRow = !player && PartyStatusName(plate.status)[0] != 0 && !plate.types.empty();
        return (player ? 38 : plate.types.empty() ? 30 : 40) + (statusRow ? 4 : 0) + (plate.stages.empty() ? 0 : 11);
    }

    static void DrawPlate(UI::Canvas &canvas, const Plate &plate, const UI::Rect &area, bool player)
    {
        namespace T = UI::Theme;
        // The player's plate grows upward from the bottom edge, the foe's downward.
        const s32 height = PlateHeight(plate, player);
        const UI::Rect r = { area.x, player ? area.Bottom() - height : area.y, area.w, height };
        canvas.Shadow(r, 10);
        AlolaGlass(canvas, r, 10);
        canvas.StrokeRoundRect(r, 10, plate.active ? T::SunGold : UI::Rgb(0xFF, 0xFF, 0xFF, 0xB0), plate.active ? 2 : 1);
        // Stars Deluxe: the Pokemon's pixel icon at the left, in a round Alola medallion.
        s32 left = r.x + 10;
        if (plate.iconReady)
            if (const UI::PokeIcon *icon = UI::Icons::Find(plate.icon))
            {
                const float mr = std::min(17.0f, r.h / 2.0f - 3.0f);
                Medallion(canvas, r.x + 4 + mr, r.y + r.h / 2.0f, mr);
                UI::DrawPokeIcon(canvas, *icon, (s32)(r.x + 4 + mr) - UI::PokeIconW / 2, r.y + (r.h - UI::PokeIconH) / 2 - 1);
                left = r.x + 42;
            }
        T::TextStyle name;
        name.size = T::TextSize::Small;
        name.color = T::WindowText;
        name.outline = UI::Rgb(0x08, 0x26, 0x46, 0xD0);   // white on the bright lagoon
        const std::string level = "Lv." + std::to_string(plate.level);
        // The level as a gold chip, as on the player's card.
        const s32 lvW = T::MeasureText(level, T::TextSize::Small) + 10;
        const UI::Rect chip = { r.Right() - 8 - lvW, r.y + 3, lvW, 13 };
        canvas.FillRoundRect(chip, 6, T::SunGold);
        T::TextStyle lv = name;
        lv.align = UI::Align::Center;
        lv.color = UI::Rgb(0x0E, 0x1B, 0x2E);
        lv.outline = UI::Rgb(0, 0, 0, 0);
        T::DrawText(canvas, level, UI::Rect{ chip.x, chip.y - 1, chip.w, 14 }, lv);
        s32 x = left;
        if (plate.caught)   // the game's caught mark, as a small ball
        {
            canvas.FillRoundRect(UI::Rect{ x, r.y + 5, 8, 8 }, 4, T::Coral);
            canvas.FillRect(UI::Rect{ x, r.y + 8, 8, 2 }, T::WindowText);
            x += 11;
        }
        // The name first: the HA pill only when the whole name still fits ("Ty..." on a doubles
        // plate otherwise); gender and shiny always.
        const s32 nameRoom = chip.x - 4 - (plate.gender < 2 ? 14 : 0) - (plate.shiny ? 12 : 0) - x;
        const bool showHa = plate.hiddenAbility && T::MeasureText(plate.name, T::TextSize::Small) + 24 <= nameRoom;
        const s32 marks = (plate.gender < 2 ? 14 : 0) + (plate.shiny ? 12 : 0) + (showHa ? 22 : 0);
        // A long name in a small plate ("Blastoise" next to its gender and level) is shrunk to
        // fit, not cut short. (The HD font runs ~10% wider than this measure.)
        const s32 nameBox = chip.x - 4 - marks - x;
        T::TextStyle nameStyle = name;
        nameStyle.fit = T::MeasureText(plate.name, T::TextSize::Small) * 11 / 10 > nameBox;
        const s32 nameW = T::DrawText(canvas, plate.name, UI::Rect{ x, r.y + 2, nameBox, 14 }, nameStyle);
        x += nameW + 4;
        if (plate.gender < 2)
        {
            T::TextStyle g = name;
            g.color = plate.gender == 0 ? UI::Rgb(0x5A, 0xB4, 0xFF) : UI::Rgb(0xFF, 0x7A, 0xA8);
            x += T::DrawText(canvas, plate.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80", UI::Rect{ x, r.y + 2, 12, 14 }, g) + 3;
        }
        if (plate.shiny)
        {
            T::DrawShiny(canvas, x, r.y + 4);
            x += 12;
        }
        if (showHa)
        {
            // Its Hidden Ability, as a small pill (was a marker beside the commands).
            const UI::Rect pill = { x, r.y + 3, 20, 11 };
            canvas.FillRoundRect(pill, 4, T::AccentText);
            T::TextStyle ha;
            ha.size = T::TextSize::Small;
            ha.align = UI::Align::Center;
            ha.color = T::WindowLine;
            T::DrawPillText(canvas, "HA", pill, ha);
        }
        // A status condition takes the left end of the bar's row.
        const char *status = PartyStatusName(plate.status);
        s32 barX = left;
        // The status pill (letters inside, the game's colour), then the Pokérus mark.
        if (status[0] != 0)
            barX += T::DrawStatusPill(canvas, status, barX, r.y + 15) + 4;
        if (const s32 pk = T::DrawPokerusMark(canvas, plate.pokerus, barX, r.y + 15))
            barX += pk + 4;
        const UI::Rect bar = { barX, r.y + 18, r.Right() - 10 - barX, 6 };
        T::DrawHpBar(canvas, bar, plate.hp, plate.maxHp, (u16)(HpTag + (player ? 2 : 1)), HpMs);
        if (player)
        {
            T::TextStyle hp = name;
            hp.align = UI::Align::Right;
            T::DrawText(canvas, std::to_string(plate.hp) + " / " + std::to_string(plate.maxHp),
                        UI::Rect{ r.x + 10, r.y + 24, r.w - 20, 13 }, hp);
        }
        T::TextStyle note = name;
        note.color = UI::Rgb(0xB8, 0xC4, 0xD6);
        s32 y = r.y + (status[0] != 0 && !player ? 29 : 25);
        if (!player && !plate.types.empty())
        {
            // Stars Deluxe: the types, quietly: a small dot in the type's colour and the name in
            // the plate's muted text (full coloured plates made the battle screen busy, a TikTok
            // comment on 28 Nov). The names as plain text when the ids are not known.
            T::TextStyle typeText = note;
            typeText.size = T::TextSize::Small;
            const bool fullBadges = BattleScreenFullTypeBadges();
            s32 tx = left;
            int drawn = 0;
            for (int t = 0; t < 3; t++)
            {
                const u8 type = plate.typeIds[t];
                bool again = false;
                for (int k = 0; k < t; k++) again = again || plate.typeIds[k] == type;
                if (type >= 18 || again)
                    continue;
                const std::string typeName = Screens::TypeName(type);
                if (fullBadges)
                {   // the pre-28 Nov look, kept for before / after footage (`typebadges full`)
                    const UI::Rect plateRect = { tx, y + 1, 44, 12 };
                    T::DrawTypePlate(canvas, plateRect, type, typeName);
                    tx += plateRect.w + 3;
                    drawn++;
                    continue;
                }
                canvas.FillRoundRect(UI::Rect{ tx, y + 4, 6, 6 }, 3, T::TypeColor(type).light);
                const s32 w = T::MeasureText(typeName, T::TextSize::Small);
                T::DrawText(canvas, typeName, UI::Rect{ tx + 9, y - 1, w + 2, 14 }, typeText);
                tx += 9 + w + 9;
                drawn++;
            }
            if (drawn == 0)
                T::DrawText(canvas, plate.types, UI::Rect{ left, y, r.Right() - 10 - left, 13 }, note);
            y += 13;
        }
        else if (player)
            y = r.y + 36;
        if (!plate.stages.empty())
            DrawStageChips(canvas, plate.stages, UI::Rect{ left, y, r.Right() - 10 - left, 13 });
    }

    // Stars Deluxe: the player's Pokemon as a compact card (portrait, level, name, HP) with
    // the party strip under it, in the spirit of a modern HUD but in our navy and gold.
    static void DrawPlayerPlate(UI::Canvas &canvas, const Plate &plate, const Strip &strip, const UI::Rect &area)
    {
        namespace T = UI::Theme;
        const UI::Rect card = { area.x, area.y, area.w, 50 };
        canvas.Shadow(card, 12);
        AlolaGlass(canvas, card, 12);
        canvas.StrokeRoundRect(card, 12, plate.active ? T::SunGold : UI::Rgb(0xFF, 0xFF, 0xFF, 0xB0), plate.active ? 2 : 1);
        // Portrait: the game's own icon, crisp pixels, in a round Alola medallion.
        const UI::Rect frame = { card.x + 4, card.y + 4, 42, 42 };
        Medallion(canvas, frame.x + frame.w / 2.0f, frame.y + frame.h / 2.0f, 20.0f);
        // The icon at its own size (the player prefers it to a 2x crop, 2026-11-21).
        if (plate.iconReady)
            if (const UI::PokeIcon *icon = UI::Icons::Find(plate.icon))
                UI::DrawPokeIcon(canvas, *icon, frame.x + (frame.w - UI::PokeIconW) / 2, frame.y + (frame.h - UI::PokeIconH) / 2 - 1);
        const s32 x = frame.Right() + 6, right = card.Right() - 8;
        T::TextStyle name;
        name.size = T::TextSize::Small;
        name.color = T::WindowText;
        name.outline = UI::Rgb(0x08, 0x26, 0x46, 0xD0);   // white on the bright lagoon
        // Level chip, gold, at the right of the name row.
        const std::string level = "Lv." + std::to_string(plate.level);
        const s32 lvW = T::MeasureText(level, T::TextSize::Small) + 10;
        const UI::Rect chip = { right - lvW, card.y + 4, lvW, 14 };
        canvas.FillRoundRect(chip, 7, T::SunGold);
        T::TextStyle lv = name;
        lv.color = UI::Rgb(0x0E, 0x1B, 0x2E);
        lv.align = UI::Align::Center;
        lv.outline = UI::Rgb(0, 0, 0, 0);
        T::DrawText(canvas, level, UI::Rect{ chip.x, chip.y - 1, chip.w, 15 }, lv);
        s32 nx = x;
        const s32 nameW = T::DrawText(canvas, plate.name, UI::Rect{ nx, card.y + 3, chip.x - 18 - nx, 15 }, name);
        nx += nameW + 3;
        if (plate.gender < 2)
        {
            T::TextStyle g = name;
            g.color = plate.gender == 0 ? UI::Rgb(0x5A, 0xB4, 0xFF) : UI::Rgb(0xFF, 0x7A, 0xA8);
            nx += T::DrawText(canvas, plate.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80", UI::Rect{ nx, card.y + 3, 12, 15 }, g) + 2;
        }
        if (plate.shiny)
            T::DrawShiny(canvas, nx, card.y + 5);
        // Status chip, then the HP bar (drains on the host).
        s32 barX = x;
        const char *status = PartyStatusName(plate.status);
        if (status[0] != 0)
            barX += T::DrawStatusPill(canvas, status, barX, card.y + 21) + 4;
        if (const s32 pk = T::DrawPokerusMark(canvas, plate.pokerus, barX, card.y + 21))
            barX += pk + 4;
        T::DrawHpBar(canvas, UI::Rect{ barX, card.y + 25, right - barX, 6 }, plate.hp, plate.maxHp, HpTag, HpMs);
        // EXP: a thin lagoon line under the HP bar, filling as the game's own gauge does.
        if (plate.exp >= 0 && plate.level < 100)
        {
            const UI::Rect track = { barX, card.y + 32, right - barX - 62, 2 };
            canvas.FillRect(track, UI::Rgb(0x05, 0x0C, 0x18, 0xD0));
            // Tagged: the bar fills smoothly as EXP comes in (the game fills it over a
            // second or so; this glides between the steps it reads).
            canvas.Tag(ExpTag, 400);
            canvas.FillRect(UI::Rect{ track.x, track.y, std::max<s32>(1, track.w * plate.exp / 1000), track.h }, T::Lagoon);
        }
        T::TextStyle hp = name;
        hp.align = UI::Align::Right;
        // Counts down with the bar; a new id per Pokemon, so switching doesn't count across.
        canvas.TagNumber((u16)(400 + plate.species % 400), HpMs);
        T::DrawText(canvas, std::to_string(plate.hp) + " / " + std::to_string(plate.maxHp),
                    UI::Rect{ x, card.y + 33, right - x, 14 }, hp);
        if (!plate.stages.empty())
            DrawStageChips(canvas, plate.stages, UI::Rect{ x, card.y + 35, right - x - 62, 13 });
        // The party strip: icon and HP per Pokemon, the active one framed in gold. No entries
        // means it is hidden ([battle] party_bar, or the HUD stepping aside): no empty outlines.
        for (int i = 0; i < 6 && strip.count > 0; i++)
        {
            const UI::Rect cell = { area.x + i * 34, area.y + 54, 32, 28 };
            canvas.Group((u16)(60 + i));     // the strip comes in tile by tile
            if (i >= strip.count)
            {
                canvas.StrokeRoundRect(cell, 8, UI::Rgb(0xFF, 0xFF, 0xFF, 0x1C), 1);
                continue;
            }
            const bool fainted = strip.hp[i] == 0 && !strip.egg[i];
            // Small lagoon tiles, like the card above them.
            if (!canvas.Gradient(cell, 8, UI::Rgb(0x2A, 0xB3, 0xC9, 0xD8), UI::Rgb(0x16, 0x84, 0xBC, 0xE0), UI::Rgb(0x15, 0x4F, 0x99, 0xE8)))
                canvas.FillRoundRect(cell, 8, HudGlass);
            canvas.StrokeRoundRect(cell, 8, i == 0 ? T::SunGold : UI::Rgb(0xFF, 0xFF, 0xFF, 0x90), i == 0 ? 2 : 1);
            if (strip.ready[i])
                if (const UI::PokeIcon *icon = UI::Icons::Find(strip.icon[i]))
                    UI::DrawPokeIconIn(canvas, *icon, UI::Rect{ cell.x, cell.y, 32, 24 }, fainted ? 90 : 255);
            // Fainted: an empty track (the tagged bar keeps a red sliver at 0 for its drain, which
            // read as "almost out" on a Pokémon that already fainted).
            if (!strip.egg[i])
                T::DrawHpBar(canvas, UI::Rect{ cell.x + 4, cell.Bottom() - 5, cell.w - 8, 3 }, strip.hp[i], strip.maxHp[i],
                             fainted ? (u16)0 : (u16)(StripTag + i), HpMs);
            canvas.Group(0);
        }
    }

    // [battle] battle_size = minimal: one slim strip per Pokemon (name, level, HP bar, a status
    // chip; HP numbers on your own side), no types, stat chips or party bar. The text stays
    // the HUD's Small size, the same as the Lv text on the full plates (readable on a 6" screen).
    // Yours stack up from the bottom-left corner, the foe's down from the top-right.
    // A Battle Royal keeps the game's own four corner bars and its score medallions: the full
    // player card covered the player's bar and the green medallion (seen on the Thor, 28 Nov), so
    // a Royal always uses the slim strip, whatever the size setting.
    static volatile bool s_royalHud = false;
    static bool MinimalHud(void) { return GetSettings().battleSize == BattleSize::Minimal || s_royalHud; }
    static constexpr UI::Rect MinimalArea[PlateCount] = { { 8, 204, 172, 30 }, { 220, 6, 172, 24 },
                                                          { 8, 170, 172, 30 }, { 220, 34, 172, 24 } };
    // In a Royal the strip stops short of the score medallion (bottom middle-left).
    static constexpr UI::Rect RoyalPlayerArea = { 8, 204, 124, 30 };
    static UI::Rect PlateAreaFor(int i)
    {
        if (s_royalHud && i == 0) return RoyalPlayerArea;
        return MinimalHud() ? MinimalArea[i] : PlateArea[i];
    }

    static void DrawMinimalPlate(UI::Canvas &canvas, const Plate &plate, const UI::Rect &r, bool mine, u16 hpTag)
    {
        namespace T = UI::Theme;
        canvas.Shadow(r, 8);
        AlolaGlass(canvas, r, 8);
        canvas.StrokeRoundRect(r, 8, plate.active ? T::SunGold : UI::Rgb(0xFF, 0xFF, 0xFF, 0xB0), plate.active ? 2 : 1);
        T::TextStyle name;
        name.size = T::TextSize::Small;
        name.color = T::WindowText;
        name.outline = UI::Rgb(0x08, 0x26, 0x46, 0xD0);   // white on the bright lagoon
        const s32 left = r.x + 8, right = r.Right() - 8;
        // Level at the right of the name row, in gold text (no chip: the strip stays slim).
        const std::string level = "Lv." + std::to_string(plate.level);
        const s32 lvW = T::MeasureText(level, T::TextSize::Small) * 11 / 10 + 2;
        T::TextStyle lv = name;
        lv.color = T::SunGold;
        lv.align = UI::Align::Right;
        T::DrawText(canvas, level, UI::Rect{ right - lvW, r.y + 1, lvW, 14 }, lv);
        // A status condition as a chip right after the name.
        const char *status = PartyStatusName(plate.status);
        const s32 statusW = (status[0] != 0 ? T::StatusPillWidth(status) + 4 : 0)
                            + (T::PokerusMarkWidth(plate.pokerus) ? T::PokerusMarkWidth(plate.pokerus) + 4 : 0);
        // A shiny keeps its star: the one mark Minimal never drops (shiny hunters rely on it).
        const s32 shinyW = plate.shiny ? 14 : 0;
        const s32 nameBox = right - lvW - 6 - statusW - shinyW - left;
        T::TextStyle nameStyle = name;
        nameStyle.fit = T::MeasureText(plate.name, T::TextSize::Small) * 11 / 10 > nameBox;
        s32 nameW = T::DrawText(canvas, plate.name, UI::Rect{ left, r.y + 1, nameBox, 14 }, nameStyle);
        if (plate.shiny)
        {
            T::DrawShiny(canvas, left + nameW + 3, r.y + 3);
            nameW += shinyW;
        }
        {
            s32 mx = left + nameW + 4;
            if (status[0] != 0)
                mx += T::DrawStatusPill(canvas, status, mx, r.y + 1) + 4;
            T::DrawPokerusMark(canvas, plate.pokerus, mx, r.y + 1);
        }
        if (!mine)
        {
            T::DrawHpBar(canvas, UI::Rect{ left, r.y + 16, right - left, 4 }, plate.hp, plate.maxHp, hpTag, HpMs);
            return;
        }
        // Yours: the bar and the HP numbers beside it (they count down with the bar).
        const std::string hpText = std::to_string(plate.hp) + "/" + std::to_string(plate.maxHp);
        const s32 hpW = T::MeasureText(hpText, T::TextSize::Small) * 11 / 10 + 2;
        T::DrawHpBar(canvas, UI::Rect{ left, r.y + 20, right - hpW - 6 - left, 4 }, plate.hp, plate.maxHp, hpTag, HpMs);
        T::TextStyle hp = name;
        hp.align = UI::Align::Right;
        canvas.TagNumber((u16)(400 + plate.species % 400), HpMs);
        T::DrawText(canvas, hpText, UI::Rect{ right - hpW, r.y + 14, hpW, 14 }, hp);
    }

    // Game thread (OSD callback), top screen. Returns nothing: recording layers do not
    // write to the framebuffer.
    static void PresentPlates(const UI::Surface &fb)
    {
        if (!UI::Record::HostActive())
        {
            for (UI::Layer &layer : s_plateLayer) layer.Hide();
            s_levelLayer.Hide();
            s_msgLayer.Hide();
            s_caughtLayer.Hide();
            return;
        }
        if (!s_drawLock.TryLock())
        {
            // The "Caught!" plate sat on top of the nickname keyboard (its text field and
            // number row): it steps aside while the keyboard is up.
            if (!s_drawCaught.valid || KeyboardShown())
                s_caughtLayer.Hide();
            else
            {
                bool fresh = s_caughtDirty;
                if (!s_caughtLayer.Matches(fb))
                {
                    s_caughtLayer.Setup(fb, CaughtArea, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_caughtLayer.Begin();
                    if (canvas.Recording())
                    {
                        namespace T = UI::Theme;
                        const UI::Rect tag = { CaughtArea.x, CaughtArea.y, 74, 20 };
                        canvas.Group(70);
                        canvas.Shadow(tag, 10);
                        canvas.FillRoundRect(tag, 10, T::SunGold);
                        T::TextStyle text;
                        text.size = T::TextSize::Small;
                        text.color = UI::Rgb(0x0E, 0x1B, 0x2E);
                        text.align = UI::Align::Center;
                        T::DrawText(canvas, "Caught!", UI::Rect{ tag.x, tag.y + 2, tag.w, 16 }, text);
                        canvas.Group(71);
                        UI::Icons::Lock();
                        DrawPlate(canvas, s_drawCaught, UI::Rect{ CaughtArea.x, CaughtArea.y + 24, CaughtArea.w, 50 }, false);
                        UI::Icons::Unlock();
                        canvas.Group(0);
                    }
                }
                s_caughtLayer.Present(fb);
            }
            s_caughtDirty = false;
            if (!s_drawLevel.valid)
                s_levelLayer.Hide();
            else
            {
                bool fresh = s_levelDirty;
                if (!s_levelLayer.Matches(fb))
                {
                    s_levelLayer.Setup(fb, LevelArea, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_levelLayer.Begin();
                    if (canvas.Recording())
                    {
                        namespace T = UI::Theme;
                        const UI::Rect r = LevelArea;
                        canvas.Shadow(r, 12);
                        canvas.FillRoundRect(r, 12, UI::Rgb(0x0E, 0x1B, 0x2E, 0xF0));
                        canvas.StrokeRoundRect(r, 12, T::SurfaceEdge, 1);
                        T::TextStyle head;
                        head.size = T::TextSize::Small;
                        head.color = T::WindowText;
                        T::DrawText(canvas, s_drawLevel.name, UI::Rect{ r.x + 12, r.y + 6, r.w - 70, 16 }, head);
                        const std::string lv = "Lv." + std::to_string(s_drawLevel.level);
                        const s32 lvW = T::MeasureText(lv, T::TextSize::Small) + 10;
                        const UI::Rect chip = { r.Right() - 10 - lvW, r.y + 7, lvW, 14 };
                        canvas.FillRoundRect(chip, 7, T::SunGold);
                        T::TextStyle lvs = head;
                        lvs.align = UI::Align::Center;
                        lvs.color = UI::Rgb(0x0E, 0x1B, 0x2E);
                        T::DrawText(canvas, lv, UI::Rect{ chip.x, chip.y - 1, chip.w, 15 }, lvs);
                        canvas.FillRect(UI::Rect{ r.x + 10, r.y + 26, r.w - 20, 1 }, T::SurfaceEdge);
                        static const char *const names[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
                        const s32 pitch = 19;
                        for (int i = 0; i < 6; i++)
                        {
                            const s32 y = r.y + 31 + i * pitch;
                            if (i % 2 == 0)
                                canvas.FillRoundRect(UI::Rect{ r.x + 6, y - 1, r.w - 12, pitch - 1 }, 6, UI::Rgb(0xFF, 0xFF, 0xFF, 0x10));
                            T::TextStyle label;
                            label.size = T::TextSize::Small;
                            label.color = UI::Rgb(0xA8, 0xB6, 0xCC);
                            T::DrawText(canvas, names[i], UI::Rect{ r.x + 12, y, 70, 16 }, label);
                            T::TextStyle value = label;
                            value.color = T::WindowText;
                            value.align = UI::Align::Right;
                            const bool gains = s_drawLevel.add[i] >= 0;
                            T::DrawText(canvas, std::to_string(s_drawLevel.total[i]), UI::Rect{ r.x + 80, y, gains ? 30 : 64, 16 }, value);
                            if (gains)
                            {
                                T::TextStyle plus = value;
                                plus.color = s_drawLevel.add[i] > 0 ? UI::Rgb(0x6C, 0xE0, 0x8E) : UI::Rgb(0x8A, 0x96, 0xA8);
                                T::DrawText(canvas, "+" + std::to_string(s_drawLevel.add[i]), UI::Rect{ r.Right() - 48, y, 38, 16 }, plus);
                            }
                        }
                    }
                }
                s_levelLayer.Present(fb);
            }
            s_levelDirty = false;
            for (int i = 0; i < PlateCount; i++)
            {
                if (!s_drawPlates[i].valid) { s_plateLayer[i].Hide(); continue; }
                bool fresh = s_platesDirty;
                // The layer's area follows battle_size (minimal strips are smaller, elsewhere).
                const bool minimal = MinimalHud();
                if (!s_plateLayer[i].Matches(fb) || s_plateMinimal[i] != minimal || s_plateArea[i].w != PlateAreaFor(i).w)
                {
                    s_plateLayer[i].Setup(fb, PlateAreaFor(i), 0, nullptr, 0);
                    s_plateMinimal[i] = minimal;
                    s_plateArea[i] = PlateAreaFor(i);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_plateLayer[i].Begin();
                    ScaleBattleLayer(canvas, PlateArea[i]);
                    if (canvas.Recording())
                    {
                        UI::Icons::Lock();
                        if (minimal)
                            DrawMinimalPlate(canvas, s_drawPlates[i], PlateAreaFor(i), i == 0 || i == 2,
                                             (u16)(HpTag + (i == 0 ? 0 : i == 2 ? 2 : 1)));
                        else if (i == 0)
                            DrawPlayerPlate(canvas, s_drawPlates[0], s_drawStrip, PlateArea[0]);
                        else
                            DrawPlate(canvas, s_drawPlates[i], PlateArea[i], i == 2);
                        UI::Icons::Unlock();
                    }
                }
                s_plateLayer[i].Present(fb);
            }
            s_platesDirty = false;

            const bool message = s_drawToastCount > 0;
            if (!message)
                s_msgLayer.Hide();
            else
            {
                bool fresh = s_msgDirty;
                if (!s_msgLayer.Matches(fb))
                {
                    s_msgLayer.Setup(fb, MsgArea, 12, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_msgLayer.Begin();
                    ScaleBattleLayer(canvas, s_msgLayer.Area());
                    if (canvas.Recording())
                    {
                        namespace T = UI::Theme;
                        UI::Icons::Lock();
                        s32 y = MsgArea.y;
                        for (int k = 0; k < s_drawToastCount; k++)
                        {
                            const Toast &t = s_drawToasts[k];
                            const UI::PokeIcon *icon = t.side != 0 ? UI::Icons::Find(t.icon) : nullptr;
                            const s32 textX = icon != nullptr ? 40 : 16;
                            const std::vector<std::string> lines = WrapMessage(t.text, MsgArea.w - textX - 8);
                            const s32 n = (s32)lines.size();
                            if (!HasInk(t.text))
                                continue;
                            const s32 h = std::max<s32>(n * 15 + 10, icon != nullptr ? 30 : 0);
                            if (y + h > MsgArea.Bottom())
                                break;
                            const UI::Rect box = { MsgArea.x, y, MsgArea.w, h };
                            // Seven tags a toast (box, edge, bar, icon, three lines), in the
                            // 300..539 range the toasts have always used.
                            const u16 tag = (u16)(300 + (t.id % 34) * 7);
                            const bool old = k > 0;
                            if (!old) canvas.Shadow(box, 12);
                            canvas.Tag(tag, 180);
                            canvas.FillRoundRect(box, 12, old ? UI::Rgb(0x0E, 0x1B, 0x2E, 0x88) : HudGlass);
                            canvas.Tag((u16)(tag + 1), 180);
                            canvas.StrokeRoundRect(box, 12, T::SurfaceEdge, 1);
                            // Edge colour by side: lagoon yours, coral the foe's, gold news.
                            const UI::Color edge = t.side == 1 ? T::Lagoon : t.side == 2 ? T::Coral : T::SunGold;
                            canvas.Tag((u16)(tag + 2), 180);
                            canvas.FillRoundRect(UI::Rect{ box.x + 5, box.y + 6, 3, box.h - 12 }, 1, edge);
                            if (icon != nullptr)
                            {
                                canvas.Tag((u16)(tag + 3), 180);
                                UI::DrawPokeIcon(canvas, *icon, box.x + 9, box.y + (box.h - UI::PokeIconH) / 2, old ? 150 : 255);
                            }
                            T::TextStyle style;
                            style.size = T::TextSize::Small;
                            style.color = old ? UI::Rgb(0xB8, 0xC4, 0xD6) : T::WindowText;
                            canvas.SetReveal(!old);
                            // Every line the box was sized for: it stopped at two, so a third
                            // line never showed (HXW, beta.9: Kukui's catching tip lost "Ball at it!").
                            for (s32 i = 0; i < n && i < 3; i++)
                            {
                                canvas.Tag((u16)(tag + 4 + i), 180);
                                T::DrawText(canvas, lines[i], UI::Rect{ box.x + textX, box.y + 4 + i * 15, box.w - textX - 8, 16 }, style);
                            }
                            canvas.SetReveal(false);
                            y += h + 4;
                        }
                        UI::Icons::Unlock();
                    }
                }
                s_msgLayer.Present(fb);
            }
            s_msgDirty = false;
            s_drawLock.Unlock();
        }
    }

    // Plugin thread, every update: hand the plates over and hide or show the game's own.
    // Icon indices for the plates and the strip, a few decoded each frame.
    static void UpdateIcons(std::vector<std::string> &log)
    {
        u16 wanted[PlateCount + 6] = {};
        for (int i = 0; i < PlateCount; i++)
        {
            Plate &p = s_plates[i];
            p.icon = p.valid ? UI::Icons::Index(p.species, p.form, p.gender < 2 ? p.gender : 0, p.egg, log) : 0;
            wanted[i] = p.icon;
        }
        for (int i = 0; i < 6; i++)
        {
            s_strip.icon[i] = i < s_strip.count
                ? UI::Icons::Index(s_strip.species[i], s_strip.form[i], s_strip.gender[i] < 2 ? s_strip.gender[i] : 0, s_strip.egg[i], log)
                : 0;
            wanted[PlateCount + i] = s_strip.icon[i];
        }
        UI::Icons::Load(wanted, PlateCount + 6, log);
        UI::Icons::Lock();
        for (int i = 0; i < PlateCount; i++)
            s_plates[i].iconReady = UI::Icons::Find(s_plates[i].icon) != nullptr;
        for (int i = 0; i < 6; i++)
            s_strip.ready[i] = UI::Icons::Find(s_strip.icon[i]) != nullptr;
        UI::Icons::Unlock();
    }

    static void PublishPlates(bool inBattle, std::vector<std::string> &log)
    {
        if (inBattle && UI::Record::HostActive())
        {
            UpdateIcons(log);
            // The battle Pokemon list shows the same icons (battle order, as the strip).
            for (int i = 0; i < 6 && i < s_snap.partyCount; i++)
            {
                s_snap.party[i].icon = i < s_strip.count ? s_strip.icon[i] : 0;
                s_snap.party[i].iconReady = i < s_strip.count && s_strip.ready[i];
            }
        }
        const bool on = inBattle && UI::Record::HostActive() && s_plates[0].valid;
        if (on && s_plates[1].valid)
            s_lastFoe = s_plates[1];
        {
            // The caught card: while the after-catch questions are up in HD.
            // Not with the four-way "send it where?" list, which needs the room.
            const bool want = !inBattle && s_catchQuestion && s_lastFoe.valid && UI::Record::HostActive()
                              && s_catchChoices <= 2;
            if (want != s_drawCaught.valid || (want && s_drawCaught.name != s_lastFoe.name))
            {
                s_drawLock.Lock();
                s_drawCaught = want ? s_lastFoe : Plate();
                s_drawCaught.valid = want;
                // Stat stages end with the battle (PuggyPup: Atk+3 Def+3 Spe-3 on a caught
                // Slowpoke); a status condition stays on the caught Pokemon, so that is kept.
                s_drawCaught.stages.clear();
                s_caughtDirty = true;
                s_drawLock.Unlock();
                if (want)
                    log.push_back("battle-ui: caught card for " + s_lastFoe.name);
            }
        }
        {
            // The level-up panel: the game's own (Plt_Lv) hidden, an HD card in its place.
            LevelCard want;
            int total[6], add[6];
            const bool host = inBattle && UI::Record::HostActive();
            SetLevelUpHidden(host);
            static int s_lvBase[6] = {};
            static bool s_lvWas = false;
            if (host && s_plates[0].valid && BattleLevelUpStats(total, add))
            {
                // Two pages: the old values with the gains, then the new totals (the game fades the
                // gains out there): once the totals change, the gains go.
                if (!s_lvWas)
                    for (int i = 0; i < 6; i++) s_lvBase[i] = total[i];
                s_lvWas = true;
                bool totalsPage = false;
                for (int i = 0; i < 6; i++) totalsPage = totalsPage || total[i] != s_lvBase[i];
                if (totalsPage)
                    for (int i = 0; i < 6; i++) add[i] = -1;
                want.valid = true;
                want.name = s_plates[0].name;
                want.level = s_plates[0].level;
                for (int i = 0; i < 6; i++) { want.total[i] = total[i]; want.add[i] = add[i]; }
            }
            if (!want.valid) s_lvWas = false;
            s_levelCardUp = want.valid;
            bool changed = want.valid != s_drawLevel.valid || want.name != s_drawLevel.name || want.level != s_drawLevel.level;
            for (int i = 0; i < 6 && !changed; i++)
                changed = want.total[i] != s_drawLevel.total[i] || want.add[i] != s_drawLevel.add[i];
            if (changed)
            {
                s_drawLock.Lock();
                s_drawLevel = want;
                s_levelDirty = true;
                s_drawLock.Unlock();
                if (want.valid && !s_drawLevel.name.empty())
                    log.push_back(Utils::Format("battle-ui: level-up card, %s Lv.%u", want.name.c_str(), (unsigned)want.level));
            }
        }
        // Full-screen pages (the Pokémon list, the Bag) cover the battle: no plates over them.
        const Screens::BattlePage page = s_menu.ViewPage();
        const bool covered = s_menu.Visible() && (page == Screens::BattlePage::Party || page == Screens::BattlePage::Bag);
        // What is shown: nothing while covered. s_plates itself stays as read, so `on` (and
        // with it the hiding of the game's own plates) does not flicker.
        // The message: not while the native menu is up (its caption says the same thing).
        std::string lines[2];
        if (!on || s_menu.Visible() || !BattleMessageLines(lines[0], lines[1]))
            lines[0].clear(), lines[1].clear();
        // The HUD enters with the first message (or the command menu), not during the
        // encounter flash, when there is no battlefield to put it over yet.
        if (!inBattle)
            s_introDone = false;
        else if (on && (s_menu.Visible() || (s_snap.kind == BattleKind::Wild && (HasInk(lines[0]) || HasInk(lines[1])))))
            s_introDone = true;   // a trainer's intro (its art, the send-out) stays clear: the plates wait for the commands
        // The HP the plates show follows the game's own bar: the battle data has the new HP as soon
        // as the damage is worked out, before the move's animation, and the plates jumped there at
        // once (tester, Mac: "the hp bar decreases before the attack animation plays", "static
        // rather than animated"). A drop waits for the game's hidden bar to start draining (its
        // gauge panes moving; 4 s at most), then drains over about 0.6 s; healing shows at once.
        {
            static u16 s_dispHp[PlateCount] = {};
            static u16 s_dispMax[PlateCount] = {};
            static std::string s_dispName[PlateCount];
            static u32 s_dropGauge[PlateCount] = {};
            static u32 s_dropWait[PlateCount] = {};
            static bool s_draining[PlateCount] = {};
            for (int i = 0; i < PlateCount; i++)
            {
                const Plate &p = s_plates[i];
                if (!p.valid || !inBattle || p.maxHp == 0 || p.name != s_dispName[i] || p.maxHp != s_dispMax[i])
                {
                    s_dispHp[i] = p.hp; s_dispMax[i] = p.maxHp; s_dispName[i] = p.name;
                    s_draining[i] = false; s_dropWait[i] = 0;
                    continue;
                }
                if (p.hp >= s_dispHp[i])
                {
                    s_dispHp[i] = p.hp;             // healing (or no change): at once
                    s_draining[i] = false; s_dropWait[i] = 0;
                    continue;
                }
                if (!s_draining[i])
                {
                    if (s_dropWait[i] == 0)
                        s_dropGauge[i] = BattleHpGaugeMoves();
                    s_dropWait[i]++;
                    if (BattleHpGaugeMoves() != s_dropGauge[i] || s_dropWait[i] > 240 || s_menu.Visible())
                        s_draining[i] = true;
                }
                if (s_draining[i])
                {
                    const u16 step = (u16)(p.maxHp / 36 > 0 ? p.maxHp / 36 : 1);
                    s_dispHp[i] = s_dispHp[i] - p.hp > step ? (u16)(s_dispHp[i] - step) : p.hp;
                    if (s_dispHp[i] == p.hp) { s_draining[i] = false; s_dropWait[i] = 0; }
                }
            }
            for (int i = 0; i < PlateCount; i++)
                s_shownHp[i] = s_dispHp[i];
        }
        Plate shown[PlateCount];
        for (int i = 0; i < PlateCount; i++)
        {
            shown[i] = s_plates[i];
            if (shown[i].valid && shown[i].maxHp != 0)
                shown[i].hp = s_shownHp[i];
            if (!s_introDone) shown[i].valid = false;
            // The Bag and Pokemon pages are docks on the right: only the foe's plates (also on
            // the right) go under them; the player's stays in view.
            if (!on || (covered && (i == 1 || i == 3))) shown[i].valid = false;
            // The Switch / Cancel popup opens left of the party dock, where the player's plates
            // are (they drew over it, seen 28 Nov in a Battle Tree double): they step aside.
            if (s_menu.Visible() && s_menu.PopupOpen() && (i == 0 || i == 2)) shown[i].valid = false;
        }
        // Doubles: while a menu is up, the Pokemon choosing has its plate outlined in gold (the
        // first plate stayed the "big" one while the second chose, which read as the wrong one).
        if (s_twoOwn && s_menu.Visible() && shown[0].valid && shown[2].valid)
            (s_snap.choosing == 1 ? shown[2] : shown[0]).active = true;
        {
            const std::string all = lines[0] + " " + lines[1];
            const bool zLine = all.find("Z-Power") != std::string::npos || all.find("full-force") != std::string::npos;
            const bool usedLine = all.find(" used ") != std::string::npos;
            // The whole turn is the animations': from the moment the command menu closes (a move
            // was chosen) to the next command menu. When an HP gauge starts to drain, the HUD
            // shows ~2.5 s so the damage is seen, then steps aside again; a new move line (or a
            // Z-Move's) hides it at once.
            const bool menuNow = s_menu.Visible();
            if (!inBattle || !on || menuNow)
            {
                s_cinema = s_zCinema = false;
                s_cinemaText.clear();
                s_cinemaReveal = 0;
            }
            else
            {
                if (s_cinemaMenuWas && !s_cinema)
                {
                    s_cinema = true;
                    s_cinemaFrames = 0;
                    s_cinemaReveal = 0;
                    s_cinemaGauge = BattleHpGaugeMoves();
                }
                u16 expNow = 0;
                const s32 exp = BattleExpShare(expNow) ? (s32)expNow : -1;
                const bool expMoved = s_cinema && exp >= 0 && s_cinemaExp >= 0 && exp != s_cinemaExp;
                s_cinemaExp = exp;
                if ((usedLine || zLine) && all != s_cinemaText)
                {
                    s_cinema = true;
                    if (zLine) s_zCinema = true;
                    s_cinemaText = all;
                    s_cinemaFrames = 0;
                    // Still draining (or just done): the HUD stays until the bars have settled.
                    s_cinemaReveal = s_cinemaReveal > 0 && s_cinemaStill < CinemaSettle && !zLine
                        ? CinemaSettle - s_cinemaStill : 0;
                    s_cinemaGauge = BattleHpGaugeMoves();
                }
                else if (s_cinema && all.find("fainted") != std::string::npos && all != s_cinemaText)
                {
                    // "... fainted!" during the long faint animation: the HUD and the line come back
                    // (it was hidden once the turn ran past 70 frames; tester, Mac alpha.4).
                    s_cinemaText = all;
                    s_cinemaReveal = 150;
                    s_cinemaStill = 0;
                    s_zCinema = false;
                }
                else if (s_cinema && (BattleHpGaugeMoves() != s_cinemaGauge || expMoved))
                {
                    // An HP bar draining or the EXP bar filling: the HUD comes back to show it.
                    s_cinemaGauge = BattleHpGaugeMoves();
                    s_cinemaReveal = 150;
                    s_cinemaStill = 0;
                    s_zCinema = false;
                }
                if (zLine)
                    s_zFullForce = all.find("full-force") != std::string::npos;
                else if (s_zCinema && HasInk(all))
                {
                    const UI::GameAssets *assets = UI::Assets();
                    if (Screens::AfterZCutscene(all, s_zFullForce, assets != nullptr ? &assets->moveNames : nullptr))
                    {
                        s_zCinema = false;
                        s_zEndedBy = Utils::Format("%s (full-force %d)", all.c_str(), s_zFullForce ? 1 : 0);
                    }
                }
            }
            s_cinemaMenuWas = menuNow && inBattle && on;
            if (s_cinema) s_cinemaFrames++;
            if (s_cinemaReveal > 0) s_cinemaReveal--;
            if (s_cinemaStill < 1000) s_cinemaStill++;
            const bool hideNow = s_cinema && s_cinemaReveal == 0;
            // Battle text is only cleared for a Z-Move's cut-scene. It used to go after 70 frames of
            // any turn, which also hid everything after a knockout (EXP, level up, "wants to learn
            // ... forget a move?") while the game waited for A on it: tester, Mac alpha.4, couldn't
            // learn a move.
            s_cinemaToastsOff = hideNow && s_zCinema;
            if (hideNow)
                for (int i = 0; i < PlateCount; i++) shown[i].valid = false;
        }
        const bool hideHud = s_cinema && s_cinemaReveal == 0;
        std::string key = hideHud ? (s_cinemaToastsOff ? "cinema-clear;" : "cinema;") : "";
        for (const Plate &plate : shown)
            key += plate.valid ? plate.name + Utils::Format("|%u|%u|%u|%lu|%u%u%u;", (unsigned)plate.level, (unsigned)plate.hp,
                                                            (unsigned)plate.maxHp, plate.status + ((u32)plate.pokerus << 8), (unsigned)plate.gender,
                                                            plate.shiny ? 1u : 0u, plate.caught ? 1u : 0u)
                                 + (plate.hiddenAbility ? "|HA" : "") + (plate.active ? "|A" : "")
                                 + plate.types + "|" + plate.stages + ";"
                               : std::string("-;");
        for (int i = 0; i < PlateCount; i++)
            key += Utils::Format("i%u%u", (unsigned)s_plates[i].icon, s_plates[i].iconReady ? 1u : 0u);
        {
            u16 share = 0;
            s_plates[0].exp = BattleExpShare(share) ? (s16)share : (s16)-1;
            shown[0].exp = on && !covered ? s_plates[0].exp : (s16)-1;
            key += Utils::Format("e%d", (int)shown[0].exp);
        }
        for (int i = 0; i < s_strip.count; i++)
            key += Utils::Format("|%u.%u/%u.%u", (unsigned)s_strip.icon[i], (unsigned)s_strip.hp[i],
                                 (unsigned)s_strip.maxHp[i], s_strip.ready[i] ? 1u : 0u);
        // [battle] party_bar: always (default), menu (only while choosing a command) or off.
        const PartyBarMode partyBar = GetSettings().partyBar;
        // battle_size = minimal never shows it.
        const bool stripOn = !MinimalHud()
            && (partyBar == PartyBarMode::Always
                || (partyBar == PartyBarMode::Menu && s_menu.Visible() && s_menu.Page() == Screens::BattlePage::Command));
        key += stripOn ? "|S1" : "|S0";
        key += Utils::Format("|z%d%d", (int)GetSettings().battleSize, s_royalHud ? 1 : 0);
        key += s_fullTypeBadges ? "|B1" : "|B0";
        // Out of battle (or the HUD off) no toast stays, even if the message text did not
        // change on the way out (a catch went to the Pokedex with the toasts still up).
        if (!on && (s_toastCount != 0 || s_drawToastCount != 0))
        {
            s_drawLock.Lock();
            s_toastCount = 0;
            s_drawToastCount = 0;
            s_msgDirty = true;
            s_drawLock.Unlock();
        }
        const bool msgChanged = lines[0] != s_msg[0] || lines[1] != s_msg[1];
        if (key != s_plateKey || msgChanged)
        {
            s_drawLock.Lock();
            if (key != s_plateKey)
            {
                for (int i = 0; i < PlateCount; i++) s_drawPlates[i] = shown[i];
                s_drawStrip = s_strip;
                if (hideHud || !stripOn) s_drawStrip.count = 0;
                s_drawToastCount = s_cinemaToastsOff ? 0 : s_toastCount;
                s_msgDirty = true;
                s_platesDirty = true;
            }
            if (msgChanged)
            {
                s_drawMsg[0] = s_msg[0] = lines[0];
                s_drawMsg[1] = s_msg[1] = lines[1];
                std::string all = lines[0];
                if (!lines[1].empty())
                    all += (all.empty() ? "" : " ") + lines[1];
                if (!on || s_menu.Visible())
                    s_toastCount = 0;                     // a new turn: start over
                else if (HasInk(all))
                {
                    Toast &top = s_toasts[0];
                    const bool continues = s_toastCount > 0
                        && (all.compare(0, top.text.size(), top.text) == 0 || top.text.compare(0, all.size(), all) == 0);
                    if (!continues)
                    {
                        s_toasts[1] = s_toasts[0];
                        s_toasts[0] = Toast();
                        s_toasts[0].id = ++s_toastSeq;
                        s_toastCount = (u8)std::min<int>(s_toastCount + 1, 2);
                    }
                    Toast &now = s_toasts[0];
                    now.text = all;
                    // Whose: the plate name that comes first in the text.
                    size_t best = std::string::npos;
                    now.side = 0;
                    now.icon = 0;
                    const int order[3] = { 0, 1, 3 };
                    for (int k : order)
                    {
                        const Plate &p = s_plates[k];
                        if (!p.valid || p.name.empty()) continue;
                        size_t at = all.find(p.name);
                        // While the game is still typing the name: the text so far starts it.
                        if (at == std::string::npos && all.size() < p.name.size() && p.name.compare(0, all.size(), all) == 0)
                            at = 0;
                        if (at != std::string::npos && at < best)
                        {
                            best = at;
                            now.side = k == 0 ? 1 : 2;
                            now.icon = p.icon;
                        }
                    }
                }
                for (int k = 0; k < 2; k++) s_drawToasts[k] = s_toasts[k];
                s_drawToastCount = s_cinemaToastsOff ? 0 : s_toastCount;
                s_msgDirty = true;
            }
            s_drawLock.Unlock();
            s_plateKey = key;
        }
        // A Battle Royal keeps the game's own four corner HP bars (no HD foe plates there): only
        // its message plate is hidden. Hiding the plates' gauges too left those bars empty, a
        // frame with no HP in it (tester, Android beta.10).
        const int hideSet = !on ? 0 : s_royalHud ? 2 : 1;
        if (hideSet != s_panesHidden)
        {
            // The four battler plates (singles use RT and LB), their backs, and the ball rows.
            static const char *const names[] = { "HP_", "BG_HP_", "Ball_", "StarPlate_", "Gauge_0", "Gauge_Exp", "Plt_Msg" };
            static const char *const royal[] = { "Plt_Msg" };
            if (hideSet == 2)
                SetHiddenPanes(royal, 1);
            else
                SetHiddenPanes(names, hideSet == 1 ? 7 : 0);
            s_panesHidden = hideSet;
        }
    }

    static std::string s_allyDebug, s_allyLogged, s_zDebug;
    static void ReadSnapshot(u32 sceneManager)
    {
        Screens::BattleSnapshot snap;
        BattleState state = ReadBattle(sceneManager);
        snap.inBattle = state.valid;
        if (!state.valid)
        {
            s_caughtSpecies = 0;
            s_caught = false;
            s_infoFoe = 0;
            for (PartyExtra &extra : s_extra) extra = PartyExtra();
            s_foeExtra = PartyExtra();
            s_foe2Extra = PartyExtra();
            s_snap = snap;
            return;
        }
        snap.kind = state.kind;
        snap.battleType = state.battleType;
        snap.menu = (Screens::GameMenu)state.menu;
        // Doubles: which of our two Pokemon the game is asking. ReadBattle knows it only on the
        // move list (from the moves listed); on the command menu and the target page it said the
        // first, so the second got the first one's outline, "You", effectiveness and moves
        // (Battle Tree double, 8 Dec: Araquanid's target page marked Incineroar "You" and rated
        // Hobbes's Fire Punch). The game's own (hidden) message names it ("What will Araquanid
        // do?"); the answer holds through the move list and target page that follow.
        {
            static u8 s_chooser = 0;
            const bool twoOwn = state.battleFormat == 1 && state.kind != BattleKind::Royal
                                && state.partyCount[2] == 0 && state.partyCount[3] == 0;
            if (!twoOwn)
                s_chooser = 0;
            else if (state.menu == BattleMenu::Moves)
                s_chooser = state.choosing == 1 ? 1 : 0;
            else if (state.menu == BattleMenu::Command)
            {
                std::string l1, l2;
                if (BattleMessageLines(l1, l2))
                {
                    const std::string text = l1 + " " + l2;
                    int hit = -1, hits = 0;
                    for (int r = 0; r < 2; r++)
                    {
                        const BattleMon &m = state.clients[0][r];
                        const PartyExtra &e = s_extra[r];
                        if (m.address != 0 && e.valid && e.record == m.address && !e.nickname.empty()
                            && text.find(e.nickname) != std::string::npos)
                            hit = r, hits++;
                    }
                    if (hits == 1) s_chooser = (u8)hit;
                }
            }
            if (twoOwn && s_chooser == 1 && (state.menu == BattleMenu::Command || state.menu == BattleMenu::Target)
                && LiveBattleRecord(state.clients[0][1]))
            {
                state.player = state.clients[0][1];
                state.choosing = 1;
            }
        }
        const u32 probes = ActionProbeFlags();
        if (state.menu == BattleMenu::Moves) {
            snap.zSlots = (u8)((probes & WorldBattleZSlotMask) >> 12);
            snap.power = (probes & WorldBattleMega) ? (ActionPowerIsBurst() ? BattlePower::Burst : BattlePower::Mega)
                       : (probes & WorldBattleZ) ? BattlePower::Z : BattlePower::None;
        }
        const auto info = [&](const BattleMon &mon) {
            Screens::BattlerInfo out;
            // Illusion: the name and types of the Pokemon it shows as, as the game shows them.
            const BattleMon *shown = DisguiseRecord(state, mon);
            u16 species = shown ? shown->species : mon.species;
            if (!shown && mon.fakeParam != 0)
            {
                const Pk7 fake = ReadPokemonParam(mon.fakeParam);
                if (fake.form != Pk7Form::Invalid && fake.species >= 1 && fake.species <= 807)
                    species = fake.species;
            }
            out.name = Cached(s_speciesNames, species, LookupSpecies, state);
            const bool unknownTypes = !shown && species != mon.species;
            for (u8 i = 0; i < 3; i++) out.types[i] = unknownTypes ? (u8)18 : (shown ? shown : &mon)->types[i];
            for (u8 i = 0; i < 7; i++) out.stages[i] = mon.stages[i];
            return out;
        };
        snap.playerInfo = info(state.player);
        {
            // The second battler on each side: in doubles, and the foe's ally in an SOS battle
            // (a wild battle whose foe side has a second live record). Trainer singles keep a
            // bench in record 1, so they never show one.
            const bool doubles = state.battleFormat == 1;
            // Multi battles (the Battle Tree's Multi, story tag battles): each side is two
            // trainers. The ally is the partner's (client 2) first record and the second foe the
            // other foe trainer's (client 3); record 1 of clients 0 and 1 is their bench (seen
            // 2026-11-28: the plate showed the player's benched Araquanid as the ally).
            const bool multi = doubles && state.kind != BattleKind::Royal
                               && (state.partyCount[2] != 0 || state.partyCount[3] != 0);
            const BattleMon &foe2 = multi && state.partyCount[3] != 0 ? state.clients[3][0] : state.clients[1][1];
            const BattleMon &mine2 = multi && state.partyCount[2] != 0 ? state.clients[2][0] : state.clients[0][1];
            bool showFoe2 = (doubles || state.kind == BattleKind::Wild) && LiveBattleRecord(foe2);
            const bool showMine2 = doubles && state.kind != BattleKind::Royal && LiveBattleRecord(mine2);
            s_twoOwn = doubles && !multi && state.kind != BattleKind::Royal;
            s_royalHud = state.kind == BattleKind::Royal;
            // The player's first plate is always its first active record (state.player can be the
            // second one, while it chooses a move in doubles).
            const BattleMon *mons[PlateCount] = { &state.clients[0][0], &state.opponent, &mine2, &foe2 };
            // The first foe fainted and its ally fights on (SOS): the ally takes the top plate.
            if (showFoe2 && !LiveBattleRecord(state.opponent))
            {
                mons[1] = &foe2;
                showFoe2 = false;
            }
            for (int i = 0; i < PlateCount; i++)
            {
                s_plates[i].name = info(*mons[i]).name;
                s_plates[i].level = mons[i]->level;
                s_plates[i].hp = mons[i]->hp;
                s_plates[i].maxHp = mons[i]->maxHp;
                s_plates[i].valid = mons[i]->address != 0 && mons[i]->maxHp != 0
                                    && (i < 2 || (i == 2 ? showMine2 : showFoe2));
                // A Battle Royal has three foes and the game keeps its own four HP bars up in the
                // corners: one HD foe plate would show only one of them, so it is left out.
                if (i == 1 && state.kind == BattleKind::Royal)
                    s_plates[i].valid = false;
                // A foe that fainted: its plate leaves once the HP bar has drained (the game's
                // box slides away then; ours stayed up, empty, until the fade). Counted from the HP
                // the plate draws (it follows the game's bar), not the battle data's, which is 0 as
                // soon as the damage is worked out: the plate left before the bar drained and a
                // knockout's drain was never seen (tester, Mac alpha.8, 3 Dec).
                static u16 s_zeroFrames[PlateCount] = {};
                s_zeroFrames[i] = s_plates[i].valid && mons[i]->hp == 0 && s_shownHp[i] == 0
                                  ? (u16)std::min(s_zeroFrames[i] + 1, 1000) : 0;
                if ((i == 1 || i == 3) && s_zeroFrames[i] > 45)
                    s_plates[i].valid = false;
                // The record's own extra (the second plates had none: no gender, shiny mark).
                static const PartyExtra none;
                const PartyExtra *found = &none;
                const PartyExtra *all[8] = { &s_extra[0], &s_foeExtra, &s_extra[1], &s_foe2Extra,
                                             &s_extra[2], &s_extra[3], &s_extra[4], &s_extra[5] };
                for (const PartyExtra *e : all)
                    if (e->valid && e->record == mons[i]->address && mons[i]->address != 0)
                    {
                        found = e;
                        break;
                    }
                const PartyExtra &extra = *found;
                const bool mine = extra.valid && extra.record == mons[i]->address;
                // The battle's own condition (the Pokémon's data has it only after the battle);
                // foes too.
                s_plates[i].status = mons[i]->address != 0 && mons[i]->status ? mons[i]->status
                                     : mine ? extra.status : 0;
                // Pokérus only on the player's side (the game never shows a foe's).
                const bool playerSide = i == 0 || i == 2;
                s_plates[i].pokerus = mine && playerSide ? extra.pokerus : 0;
                if (mine && playerSide) ApplyMarksTest(s_plates[i].status, s_plates[i].pokerus);
                s_plates[i].gender = mine ? extra.gender : 2;
                s_plates[i].shiny = mine && extra.shiny;
                s_plates[i].hiddenAbility = mine && extra.hiddenAbility;
                if (i == 0 && mine && !extra.nickname.empty())
                    s_plates[i].name = extra.nickname;
                s_plates[i].types = i == 1 || i == 3 ? Screens::BattlerTypesText(mons[i]->types) : std::string();
                for (int t = 0; t < 3; t++)
                    s_plates[i].typeIds[t] = i == 1 || i == 3 ? mons[i]->types[t] : (u8)0xFF;
                s_plates[i].species = mons[i]->species;
                s_plates[i].form = mine ? extra.form : 0;
                s_plates[i].egg = mine && extra.egg;
                s_plates[i].stages = Screens::StatStagesText(mons[i]->stages);
                // Illusion: the plate shows what the game shows, the Pokemon it is disguised as
                // (name, icon, gender, shiny; a foe's types), until the disguise breaks. It read
                // the real one (PuggyPup, beta.8: "Larp" and a Zorua icon over a Buneary), which
                // on a foe's Zoroark gave the trick away.
                if (mine && extra.viewSpecies != 0 && mons[i]->fakeParam != 0)
                {
                    s_plates[i].species = extra.viewSpecies;
                    s_plates[i].form = extra.viewForm;
                    s_plates[i].gender = extra.viewGender;
                    s_plates[i].shiny = extra.viewShiny;
                    s_plates[i].hiddenAbility = false;
                    s_plates[i].egg = false;
                    s_plates[i].name = i == 0 && !extra.viewName.empty() ? extra.viewName
                                       : Cached(s_speciesNames, extra.viewSpecies, LookupSpecies, state);
                    if (i == 1 || i == 3)
                    {
                        const BattleMon *shown = DisguiseRecord(state, *mons[i]);
                        s_plates[i].types = shown ? Screens::BattlerTypesText(shown->types) : std::string();
                        for (int t = 0; t < 3; t++)
                            s_plates[i].typeIds[t] = shown ? shown->types[t] : (u8)0xFF;
                    }
                }
            }
        }
        // The party strip, in battle order (slot 0 is the active one).
        {
            Strip strip;
            strip.count = (u8)std::min<u32>(state.partyCount[0], 6);
            for (int i = 0; i < strip.count; i++)
            {
                const BattleMon &mon = state.party[i];
                strip.species[i] = mon.species;
                strip.hp[i] = mon.hp;
                strip.maxHp[i] = mon.maxHp;
                const bool mine = s_extra[i].valid && s_extra[i].record == mon.address;
                strip.form[i] = mine ? s_extra[i].form : 0;
                strip.gender[i] = mine ? s_extra[i].gender : 2;
                strip.egg[i] = mine && s_extra[i].egg;
                // Keep what was looked up already; UpdateIcons refreshes it.
                if (s_strip.species[i] == strip.species[i] && s_strip.form[i] == strip.form[i])
                {
                    strip.icon[i] = s_strip.icon[i];
                    strip.ready[i] = s_strip.ready[i];
                }
            }
            s_strip = strip;
        }
        // Target cursor is meaningful only on the target page. Keep its identity
        // for the next Command panel, then fall back if that foe has fainted.
        if (s_menu.Page() == Screens::BattlePage::Target) {
            const BattleTargetRef ref = TargetRecord(state.kind, s_menu.Cursor());
            const BattleMon &target = state.clients[ref.client][ref.record];
            if (ref.client == 1 && LiveBattleRecord(target)) s_infoFoe = target.address;
        }
        const u8 foeRecord = LiveFoeRecord(state.clients[1], s_infoFoe);
        const BattleMon foe = foeRecord < 6 ? state.clients[1][foeRecord] : BattleMon();
        s_infoFoe = foe.address;
        if (foe.address) snap.foeInfo = info(foe);
        // Read a caught bit once per active species; reset across battle boundaries.
        // Retry failed paths rather than caching a failed read as uncaught.
        if (state.kind == BattleKind::Wild) {
            // The save's Pokédex caught bit for a species (-1 if it can't be read now).
            const auto caughtOf = [](u16 species) -> int {
                if (species < 1 || species > 807) return -1;
                const auto read32 = [](u32 at) { u32 v = 0; Process::Read32(at, v); return v; };
                const u32 manager = read32(0x6A59C4);
                const u32 game = manager ? read32(manager + 0x24) : 0;
                const u32 save = game ? read32(game + 4) : 0;
                if (!save || read32(save) != 0x64F4A0 || read32(save + 0x23DC) != 0x64F550
                    || read32(save + 0x23E0) != 0x2F120F17)
                    return -1;
                u8 byte = 0;
                return Process::Read8(save + 0x23DC + 0x8C + CaughtByte(species), byte) ? (CaughtBit(species, byte) ? 1 : 0) : -1;
            };
            const u16 species = foe.species;
            if (s_caughtSpecies != species)
            {
                const int c = caughtOf(species);
                if (c >= 0)
                {
                    s_caught = c == 1;
                    s_caughtSpecies = species;
                }
            }
            snap.foeInfo.caught = s_caughtSpecies == species && s_caught;
            s_plates[1].caught = snap.foeInfo.caught && snap.kind == BattleKind::Wild;
            // An SOS ally (the second foe plate) shows the caught mark too (seen missing on the
            // Thor: two Pikipek, only the first marked).
            static u16 s_allySpecies = 0;
            static bool s_allyCaught = false;
            if (s_plates[3].valid && s_plates[3].species != s_allySpecies)
            {
                const int c = caughtOf(s_plates[3].species);
                if (c >= 0)
                {
                    s_allyCaught = c == 1;
                    s_allySpecies = s_plates[3].species;
                }
            }
            s_plates[3].caught = s_plates[3].valid && s_plates[3].species == s_allySpecies && s_allyCaught;
            s_allyDebug = Utils::Format("ally plate valid %d species %u cached %u caught %d", (int)s_plates[3].valid,
                                        (unsigned)s_plates[3].species, (unsigned)s_allySpecies, (int)s_plates[3].caught);
        }
        // SOS verified; true-double second active slot still inferred.
        // Restrict choices to opponents; self/ally-target moves use the game.
        for (u8 i = 0; i < 4; i++) {
            const BattleTargetRef ref = TargetRecord(state.kind, i);
            const BattleMon &target = state.clients[ref.client][ref.record];
            // Our own Pokemon by their nicknames, as the game's target buttons ("Hobbes", not
            // "Incineroar"; Battle Tree double, 8 Dec).
            std::string name = info(target).name;   // Illusion: the disguise's name
            if (ref.client == 0 && target.address != 0)
                for (const PartyExtra &e : s_extra)
                    if (e.valid && e.record == target.address && !e.nickname.empty())
                    {
                        name = e.nickname;
                        break;
                    }
            snap.targets[i] = Screens::MakeTargetSlot(state.kind, state.battleFormat, i, target,
                name, state.choosing < 2 ? state.choosing : 0);
            if (state.kind == BattleKind::Unknown || (state.kind != BattleKind::Royal
                && (state.partyCount[2] != 0 || state.partyCount[3] != 0))) snap.targets[i].live = false;
        }
        snap.otherVtable = state.menu == BattleMenu::Other || state.menu == BattleMenu::Question
                           || state.menu == BattleMenu::Target ? state.menuVtable : 0;
        snap.question = state.question;
        snap.gameCursor = state.cursor;
        snap.listCount = state.listCount;
        snap.activeName = Cached(s_speciesNames, state.player.species, LookupSpecies, state);
        snap.choosing = state.choosing < 6 ? state.choosing : 0;

        const BattleMon &mon = state.player;
        snap.moveCount = Screens::BuildMoveRows(snap.moves, mon.moves, mon.pp, mon.maxPp, state.moveType,
                                                state.moveEffect, state.menu == BattleMenu::Moves ? state.listCount : 0);
        for (u8 i = 0; i < snap.moveCount; i++)
        {
            Screens::MoveRow &row = snap.moves[i];
            row.spread = IsSpreadMove(row.move);
            row.name = Cached(s_moveNames, row.move, LookupMove, state);
            row.description = Cached(s_moveDescriptions, row.move, LookupDescription, state);
            // Details always come from the loaded move table; list type and
            // effectiveness still take precedence over the table's type.
            const UI::MoveInfo info = UI::AssetMove(row.move);
            if (info.valid)
            {
                if (row.type == 0xFF)
                    row.type = info.type;
                row.power = info.power;
                row.accuracy = info.accuracy;
                row.category = info.category;
                row.target = info.target;
            }
            if (row.type != 0xFF)
                row.typeName = UI::AssetTypeName(row.type);
        }

        // The battle party, battle order, with the party's nicknames.
        const bool lists = state.menu == BattleMenu::Pokemon || state.menu == BattleMenu::PokemonPage
                           || state.menu == BattleMenu::Bag;
        static bool listsBefore = false;
        static u32 extraFrames = 0;
        bool reordered = s_foeExtra.record != state.opponent.address;
        for (u8 i = 0; i < state.partyCount[0] && i < 6; i++)
            reordered = reordered || s_extra[i].record != state.party[i].address;
        if (reordered || (lists && !listsBefore) || ++extraFrames % 30 == 0)
            ReadPartyExtra(sceneManager, state);
        listsBefore = lists;
        snap.partyCount = state.partyCount[0] < 6 ? state.partyCount[0] : 6;
        for (u8 i = 0; i < snap.partyCount; i++)
        {
            const BattleMon &mon = state.party[i];
            Screens::BattlePartyMon &out = snap.party[i];
            out.species = Cached(s_speciesNames, mon.species, LookupSpecies, state);
            out.name = out.species;
            out.level = mon.level;
            out.hp = mon.hp;
            out.maxHp = mon.maxHp;
            if (s_extra[i].record == mon.address && s_extra[i].valid)
            {
                const PartyExtra &extra = s_extra[i];
                if (!extra.nickname.empty())
                    out.name = extra.nickname;
                out.item = extra.item;
                out.itemId = extra.itemId;
                out.status = extra.status;
                out.egg = extra.egg;
                out.shiny = extra.shiny;
                out.hiddenAbility = extra.hiddenAbility;
            }
        }

        if (snap.partyCount > 0)
        {
            snap.activeShiny = snap.party[0].shiny;
            snap.activeHiddenAbility = snap.party[0].hiddenAbility;
        }
        snap.foeShiny = s_foeExtra.shiny;
        snap.foeHiddenAbility = s_foeExtra.hiddenAbility;

        // The Z list's gold rows are found by a pixel probe; a gold-ish row (a Fire move's
        // orange) gave false positives without the host (Mac, Hala's grand trial: Fire Fang
        // marked "Z" with a Normalium Z, Z mode on). Keep only slots whose move the held
        // crystal can power, which the game's real Z list always is.
        if (snap.zSlots)
        {
            // The game's own move list says which slots have a Z-Move; use it when it is there.
            // The held crystal was the only check before, and when its read failed (no item
            // found for the chooser) every lit row was dropped: the menu waited for Z rows that
            // never came, then gave up (Kichou, beta.14, Arcanine with Firium Z: Fire Fang and
            // Flame Charge, broken after a double battle, even in singles).
            const u16 crystal = snap.choosing < snap.partyCount ? snap.party[snap.choosing].itemId : 0;
            const bool listed = state.menu == BattleMenu::Moves && state.listAddress != 0;
            u8 keep = 0;
            for (u8 i = 0; i < snap.moveCount && i < 4; i++)
                if ((snap.zSlots & (1u << i))
                    && (listed ? (state.listZ & (1u << i)) != 0
                               : crystal != 0 && Screens::ZCrystalMatches(crystal, snap.moves[i].move, snap.moves[i].type)))
                    keep |= (u8)(1u << i);
            static u8 s_dropLogged = 0xFF;
            if (keep != snap.zSlots && s_dropLogged != snap.zSlots)
                s_zDebug = (Utils::Format("battle-ui: Z rows %X kept %X (list %X, listed %d, crystal %u, chooser %u)",
                                         snap.zSlots, keep, state.listZ, listed ? 1 : 0, crystal, snap.choosing));
            s_dropLogged = keep != snap.zSlots ? snap.zSlots : 0xFF;
            snap.zSlots = keep;
        }

        // Looked up once per opening of the Bag (up to 960 Pokémon to decode
        // when the boxes are full): nothing is caught while it is open.
        static bool bagOpen = false, bagNoRoom = false;
        if (state.menu != BattleMenu::Bag)
            bagOpen = false;
        else if (!bagOpen)
        {
            bagOpen = true;
            bagNoRoom = state.partyCount[0] >= 6 && BoxesFull(ReadBoxStorage());
        }
        if (state.menu == BattleMenu::Bag)
        {
            snap.bagNoRoom = bagNoRoom;
            snap.bagPocket = state.bagPocket;
            snap.bagItemPage = state.bagItemPage;
            snap.bagPick = state.bagPick;
            snap.bagPickCursor = state.bagPickCursor;
            snap.bagPageIndex = state.bagPageIndex;
            snap.bagItemCount = state.bagItemCount;
            for (u8 i = 0; i < state.bagItemCount; i++)
            {
                snap.bagItems[i].id = state.bagItems[i].item;
                snap.bagItems[i].count = state.bagItems[i].count;
                snap.bagItems[i].name = Cached(s_itemNames, state.bagItems[i].item, LookupItem, state);
            }
        }
        s_snap = snap;
    }

    static void SetCapture(u32 keys)
    {
        if (keys == s_captured)
            return;
        if (keys != 0)
            InputCaptureBegin(keys, true, false);
        else
            InputCaptureEnd();
        s_captured = keys;
    }

    void BattleScreenUpdate(u32 sceneManager, const std::string &scene, std::vector<std::string> &log)
    {
        if (!s_zDebug.empty())
        {
            log.push_back(s_zDebug);
            s_zDebug.clear();
        }
        if (s_allyDebug != s_allyLogged)
        {
            s_allyLogged = s_allyDebug;
            log.push_back("battle-ui: " + s_allyDebug);
        }
        s_frames++;
        if (s_layoutLog)
        {
            const BattleLayout layout = s_menu.Layout();
            log.push_back(std::string("battle-ui: layout ") + (layout == BattleLayout::Bar ? "bar"
                          : layout == BattleLayout::Rail ? "rail" : "classic"));
            s_layoutLog = false;
        }
        // A catch ends in the Pokédex scene (Zukan) with the nickname
        // question; the helper stays up there until the next scene. After an evolution the
        // catch's Pokédex comes later (CatchScenes.hpp) and counts once its question shows.
        static CatchScenes catchScenes;
        catchScenes.Enter(scene);
        bool afterCatch = catchScenes.afterCatch;
        const bool afterEvolution = catchScenes.afterEvolution;
        // A gift Pokémon (Type: Null, an egg...) registers the same way, straight from the field.
        if (scene == SceneDex && AutoPanelDexRegistration())
            afterCatch = true;
        const bool inBattle = s_enabled && scene == SceneBattle;
        if (inBattle && s_frames % 2 == 0)
            ReadSnapshot(sceneManager);
        else if (!inBattle)
        {
            s_caughtSpecies = 0;
            s_caught = false;
            s_infoFoe = 0;
            for (PartyExtra &extra : s_extra) extra = PartyExtra();
            s_foeExtra = PartyExtra();
            s_foe2Extra = PartyExtra();
            s_snap = Screens::BattleSnapshot();
            s_snap.afterCatch = s_enabled && afterCatch && scene == SceneDex;
            // Stars Deluxe: once the game asks its question (nickname?) and the host draws, the
            // HD dialogue box and choice panel show it (Dialogue.cpp, FieldChoice.cpp): the
            // helper and the bottom-screen window stay off.
            std::string l1, l2, who;
            std::vector<std::string> labels;
            int cursor = -1;
            // Latched from the first question until the after-catch scene ends, so the messages
            // that follow ("... has been sent to a Box!") stay in HD too.
            s_catchQuestion = (s_snap.afterCatch || (s_enabled && afterEvolution && scene == SceneDex))
                              && UI::Record::HostActive()
                              && (s_catchQuestion || (FieldDialogueLines(l1, l2, who) && ButtonChoices(labels, cursor)));
            if (s_catchQuestion)
                s_snap.afterCatch = false;
            // A nickname given on the keyboard: the card still said the species ("Lillipup" after
            // naming it "Pup", Thor). The game's next line names it (English, the supported
            // language; elsewhere the card keeps the species).
            if (s_catchQuestion && s_lastFoe.valid && FieldDialogueLines(l1, l2, who))
            {
                static const std::string pre = "Where do you want to send ", post = " to?";
                if (l1.size() > pre.size() + post.size() && l1.compare(0, pre.size(), pre) == 0
                    && l1.compare(l1.size() - post.size(), post.size(), post) == 0)
                {
                    const std::string name = l1.substr(pre.size(), l1.size() - pre.size() - post.size());
                    if (name != s_lastFoe.name && name.size() <= 24)
                    {
                        log.push_back("battle-ui: caught card name " + s_lastFoe.name + " -> " + name);
                        s_lastFoe.name = name;
                    }
                }
            }
            // How many choices the game offers now: the card stays clear of a long list.
            s_catchChoices = s_catchQuestion && ButtonChoices(labels, cursor) ? (int)labels.size() : 0;
        }
        else
            s_catchQuestion = false;
        s_snap.actionRunning = ActionRunning();
        if (s_powerStepRunning && !s_snap.actionRunning) {
            s_powerStepSucceeded = ActionSucceeded();
            s_powerStepRunning = false;
        }
        s_snap.powerStepSucceeded = s_powerStepSucceeded;
        s_snap.panelKey = KeysToString(GetSettings().panelKey);
        {
            std::string l1, l2;
            s_snap.promptText = BattleMessageLines(l1, l2) ? l1 + (l2.empty() ? "" : " " + l2) : std::string();
        }
        PublishPlates(inBattle && s_snap.inBattle, log);

        // A Pokémon wants a fifth move: the move-learning screen takes it,
        // and the "the game asks" helper stays away.
        // Stars Deluxe: outside battle (a TM or a Rare Candy) the forget screen is its own scene.
        const bool teachScene = s_enabled && scene == "WazaOshie";
        const u32 pressed = inBattle || teachScene ? CaptureRealPressed() : 0;
        const MoveLearnFrame learn = MoveLearnUpdate(sceneManager, inBattle || teachScene, pressed, log);
        {
            // There the HD page replaces the game's screen, shown large by default: the panel
            // goes off while the page is up (and AutoPanel decides again at the next scene).
            static bool teachPanelOff = false;
            if (teachScene && learn.asked && GetPanelMode() != PanelMode::Off)
            {
                SetPanelMode(PanelMode::Off);
                AutoPanelManualOverride();
                teachPanelOff = true;
                log.push_back("move-learn: teaching page up, panel off");
            }
            else if (!teachScene)
                teachPanelOff = false;
        }
        if (learn.asked && (s_snap.menu == Screens::GameMenu::Other || s_snap.menu == Screens::GameMenu::Question))
        {
            s_snap.menu = Screens::GameMenu::None;
            s_snap.otherVtable = 0;
        }

        const Screens::BattlePage before = s_menu.Page();
        const u32 beforeFrames = s_menu.Stable();
        const u32 tapKeys = BattleTapKeys(inBattle && s_snap.inBattle, s_menu.Page(),
                                          s_menu.Layout() == BattleLayout::Bar, s_menu.DescriptionOpen(), s_menu.Area(),
                                          s_menu, s_snap);
        const Screens::BattleMenuOutput out = s_menu.Update(s_snap, pressed | tapKeys);
        // Item icons for the Bag's shown rows (the field Bag's cache; one loads per frame).
        if (s_snap.menu == Screens::GameMenu::Bag && !s_snap.bagPick && s_snap.bagItemCount > 0)
        {
            u16 ids[Screens::BattleMenu::BagRows];
            int n = 0;
            for (u8 row = 0; row < Screens::BattleMenu::BagRows; row++)
            {
                const u8 i = (u8)(s_menu.BagTop() + row);
                if (i < s_snap.bagItemCount && !Screens::IsBallItem(s_snap.bagItems[i].id))
                    ids[n++] = s_snap.bagItems[i].id;
            }
            BagWantIcons(ids, n);
            for (u8 row = 0; row < Screens::BattleMenu::BagRows; row++)
            {
                const u8 i = (u8)(s_menu.BagTop() + row);
                if (i < s_snap.bagItemCount)
                    s_snap.bagItems[i].icon = BagItemIcon(s_snap.bagItems[i].id);
            }
            // The highlighted item's description (tester, beta.10: the battle Bag said nothing
            // about what an item does).
            const u8 at = s_menu.BagCursor();
            s_snap.bagDescription = at < s_snap.bagItemCount ? BagItemDescription(s_snap.bagItems[at].id) : std::string();
        }
        else
            s_snap.bagDescription.clear();
        if (before == Screens::BattlePage::Command && s_menu.Page() != before && beforeFrames < 120)
            log.push_back(Utils::Format("battle-ui: the game's command menu went after %lu frames", beforeFrames));

        // Logged as the player sees it: the command bar isn't shown during
        // the game's brief command-menu flashes (BattleMenu::ShowFrames).
        const std::string status = s_menu.Visible() ? s_menu.Status(s_snap) : "battle-ui: page hidden";
        if (status != s_status)
        {
            s_status = status;
            log.push_back(status);
        }
        if (out.action != nullptr)
        {
            log.push_back(std::string("battle-ui: chose ") + out.action);
            if (!ActionCommand(out.action, sceneManager, log))
                log.push_back(std::string("battle-ui: no action ") + out.action);
        }
        else if (out.tap != nullptr || out.press != 0)
        {
            // One step of the Pokémon list, Bag or question: the menu looks
            // at the game again once it is done.
            s_step.name = "battle-step";
            s_step.summary = "battle: one tap or press for the native menu";
            s_step.needs = InScene(SceneBattle);
            s_step.steps.clear();
            if (out.tap != nullptr)
                s_step.steps.push_back(std::string(out.tap) == "battle_moves.mega" ? StepBattlePower(false)
                    : std::string(out.tap) == "battle_moves.z_power" ? StepBattlePower(true) : StepTap(out.tap));
            else
                s_step.steps.push_back(StepPress(out.press));
            s_step.steps.push_back(StepWait(10));
            log.push_back(std::string("battle-ui: step ") + (out.tap != nullptr ? out.tap : "press B"));
            const bool power = out.tap && (std::string(out.tap) == "battle_moves.mega"
                                          || std::string(out.tap) == "battle_moves.z_power");
            if (power) s_powerStepSucceeded = false;
            const bool started = ActionStart(s_step, sceneManager, log);
            if (power) s_powerStepRunning = started;
            if (!started) log.push_back("battle-ui: step refused");
        }

        // An action captures everything while it runs and then restores the
        // request it found (ours), so only change ours between actions.
        if (!ActionRunning())
            SetCapture(out.capture ? out.keys : learn.capture);

        // Stars Deluxe: a game screen the native menu does not know (the choice of where a
        // caught Pokémon goes, a Pokédex page, any other question) is on the bottom screen
        // only. When the host presents that screen itself, in HD, show it as a corner panel
        // for as long as the question is up, so nothing has to be answered blind.
        {
            static bool panelForGame = false;
            // Not in the Pokédex scene after a catch: its registration animation and page are
            // on the top screen, and its nickname question and keyboard are drawn in HD; the
            // panel only covered the "REGISTERED!" banner (owner's-save playtest, 29 Nov).
            const bool unknown = UI::Record::HostActive() && s_menu.Visible()
                                 && s_menu.Page() == Screens::BattlePage::Game && scene != SceneDex;
            AutoPanelSetBattleGamePage(unknown);   // with [panel] auto = on, AutoPanel decides
            PanelSetBattleCovered(UI::Record::HostActive() && s_menu.Visible()
                                  && s_menu.Page() != Screens::BattlePage::Game
                                  && s_menu.Page() != Screens::BattlePage::Hidden);
            if (unknown && !panelForGame && GetPanelMode() == PanelMode::Off)
            {
                SetPanelMode(PanelMode::Panel);
                panelForGame = true;
                log.push_back("battle-ui: game screen without a native page -> " + PanelStatus());
            }
            else if (!unknown && panelForGame)
            {
                if (GetPanelMode() == PanelMode::Panel)
                    SetPanelMode(PanelMode::Off);
                panelForGame = false;
            }
        }

        const bool visible = s_menu.Visible();
        const std::string key = visible ? s_menu.DrawKey(s_snap) + Utils::Format("|z%d", (int)GetSettings().battleSize)
                                        : std::string();
        if (visible != s_visible)
            log.push_back(UI::ScreenBuffer::HeapLog(visible ? "battle shown" : "battle hidden"));
        if (key != s_drawKey || visible != s_visible)
        {
            s_drawLock.Lock();
            s_drawMenu = s_menu;
            s_drawSnap = s_snap;
            s_drawKey = key;
            s_dirty = true;
            s_visible = visible;
            s_drawLock.Unlock();
        }
    }

    // The game's own picture is black (a fade: the battle ending, a switch to another
    // screen): 12 samples over the screen, all dark. The HUD then steps aside; it stayed on
    // the black after a battle ("gained 10 Exp. Points!", the fainted foe's plate).
    static bool GameScreenBlack(const UI::Surface &fb)
    {
        if (fb.origin == nullptr || fb.width < 16 || fb.height < 16)
            return false;
        for (int iy = 1; iy <= 3; iy++)
            for (int ix = 1; ix <= 4; ix++)
            {
                const s32 x = fb.width * ix / 5, y = fb.height * iy / 4;
                u8 r, g, b;
                UI::ReadPixel(fb.origin + x * fb.stepX + y * fb.stepY, fb.format, r, g, b);
                if (r > 14 || g > 14 || b > 14)
                    return false;
            }
        return true;
    }

    bool BattleScreenOnScreen(const Screen &screen)
    {
        const bool learnDrew = MoveLearnOnScreen(screen);
        if (!screen.IsTop)
            return learnDrew;
        static int s_blackFrames = 0;
        s_blackFrames = GameScreenBlack(SurfaceFromScreen(screen)) ? s_blackFrames + 1 : 0;
        // Not presented: the host lets a layer go once it is not presented for 150 ms, and
        // shows it again as it was when presenting resumes. (Hide() here made the layers come
        // back as black boxes: they were presented again without being set up.)
        if (s_blackFrames >= 2 && UI::Record::HostActive())
            return learnDrew;
        PresentPlates(SurfaceFromScreen(screen));
        if (!s_visible)
        {
            s_layer.Hide();
            s_infoLayer.Hide();
            UI::ScreenBuffer::GiveBack(Owner);
            return learnDrew;
        }
        bool infoDrew = false;
        bool fresh = false;
        u8 *pixels = UI::ScreenBuffer::Borrow(Owner, fresh);
        if (pixels == nullptr)
        {
            s_layer.Hide();
            s_infoLayer.Hide();
            return learnDrew;
        }
        if (fresh)
            s_layerArea = UI::Rect{};   // set up again before anything is presented
        UiInitFont();
        const UI::Surface fb = SurfaceFromScreen(screen);

        // Never wait for the plugin thread here (this is the game's frame):
        // if it is handing over a new state, show the old one this frame.
        if (!s_drawLock.TryLock())
        {
            if (s_visible)
            {
                const UI::Rect area = s_drawMenu.Area();
                if (!s_layer.Matches(fb) || area.x != s_layerArea.x || area.y != s_layerArea.y
                    || area.w != s_layerArea.w || area.h != s_layerArea.h)
                {
                    s_layer.SetupHiRes(fb, area, s_drawMenu.Radius(), UI::MenuSlot, pixels, UI::ScreenBuffer::Bytes);
                    s_layerArea = area;
                    s_dirty = true;
                }
                if (s_dirty)
                {
                    UI::Canvas canvas = s_layer.Begin();
                    ScaleBattleLayer(canvas, area);
                    std::vector<UI::Theme::PromptHit> hits;
                    UI::Theme::CapturePrompts(&hits);
                    s_drawMenu.Draw(canvas, s_drawSnap);
                    UI::Theme::CapturePrompts(nullptr);
                    s_promptLock.Lock();
                    s_battlePrompts = hits;
                    s_promptLock.Unlock();
                    s_dirty = false;
                }
            }
            // In HD the plates carry what this window says.
            const bool infoVisible = s_drawMenu.ViewPage() == Screens::BattlePage::Command && !s_drawSnap.foeInfo.name.empty()
                                     && !UI::Record::HostActive();
            if (infoVisible) {
                const UI::Rect area = Screens::BattleInfoArea(s_drawMenu.Layout());
                const std::string key = Screens::BattleInfoKey(s_drawSnap);
                if (!s_infoLayer.Matches(fb)) {
                    s_infoLayer.SetupHiRes(fb, area, 8, UI::BadgeSlot, s_infoPixels.data(), s_infoPixels.size());
                    s_infoKey.clear();
                }
                if (key != s_infoKey) {
                    UI::Canvas infoCanvas = s_infoLayer.Begin();
                    Screens::DrawBattleInfo(infoCanvas, s_drawSnap, s_drawMenu.Layout());
                    s_infoKey = key;
                }
                infoDrew = s_infoLayer.Present(fb);
            } else {
                s_infoLayer.Hide();
                s_infoKey.clear();
            }
            s_drawLock.Unlock();
        }
        // True only if the CPU wrote to the frame (see UI::Layer::Present).
        const bool battleDrew = s_layerArea.w > 0 && s_visible && s_layer.Present(fb);
        return learnDrew | battleDrew | infoDrew;
    }

    void BattleScreenSetEnabled(bool enabled)
    {
        s_enabled = enabled;
        AutoPanelSetNativeBattle(enabled);
    }

    void BattleScreenSetLayout(BattleLayout layout)
    {
        s_menu.SetLayout(layout);
        s_layoutLog = true;
        // DrawKey hands the updated menu to the OSD callback on the next
        // update; its existing area comparison rebuilds the layer there.
    }

    BattleLayout BattleScreenLayout(void)
    {
        return s_menu.Layout();
    }

    bool BattleScreenCatchQuestion(void) { return s_catchQuestion; }

    bool BattleScreenAfterCatch(void)
    {
        return s_snap.afterCatch;
    }

    bool BattleScreenEnabled(void)
    {
        return s_enabled;
    }

    // Test: what each HD plate shows (name, species/form for the icon, level, HP, stat changes,
    // the foe's types), and the newest message toast.
    std::string BattlePlatesStatus(void)
    {
        std::string out = "plates:";
        for (int i = 0; i < PlateCount; i++)
        {
            const Plate &p = s_plates[i];
            if (!p.valid) continue;
            out += Utils::Format("\n  %d \"%s\" sp %u form %u L%u hp %u/%u st %lu", i, p.name.c_str(), p.species, p.form,
                                 p.level, p.hp, p.maxHp, p.status);
            if (!p.stages.empty()) out += " stages [" + p.stages + "]";
            if (!p.types.empty()) out += " types [" + p.types + "]";
        }
        if (s_toastCount > 0)
            out += "\n  toast \"" + s_toasts[0].text + "\"";
        return out;
    }

    std::string BattleScreenStatus(void)
    {
        return std::string("battle-ui: ") + (s_enabled ? "on" : "off") + Utils::Format(", capture %08lX; ", s_captured)
               + s_menu.Status(s_snap).substr(11) + "; " + MoveLearnStatus()
               + Utils::Format("; cinema %d reveal %lu frames %lu toasts-off %d gauge %lu (moves %lu) exp %ld still %lu",
                               s_cinema ? 1 : 0, s_cinemaReveal, s_cinemaFrames, s_cinemaToastsOff ? 1 : 0,
                               s_cinemaGauge, BattleHpGaugeMoves(), (long)s_cinemaExp, s_cinemaStill)
               + "; z text back on \"" + s_zEndedBy + "\"" + BattleGaugeDebug();
    }
}
