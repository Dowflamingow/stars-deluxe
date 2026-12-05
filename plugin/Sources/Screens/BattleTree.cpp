#include "Screens/BattleTree.hpp"
#include "UI/Text.hpp"

#include <string>
#include <vector>

#include "AutoPanel.hpp"
#include "Box.hpp"
#include "Party.hpp"
#include "UI/IconService.hpp"
#include "UI/PokeIcons.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Layout.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // The game's format select puts the rules of the highlighted format on its top screen and
    // the format buttons on its touch screen, which showed as a window over the rules (owner:
    // Battle Tree menus in HD before launch). Here both are one screen: the formats at the left,
    // the rules card at the right. The game's cursor and keys stay as they are; this follows it.
    struct TreeView
    {
        bool on = false;
        RegulationView v;
        // The game's question after A ("Confirm / Info / Back"), also on its touch screen.
        std::vector<std::string> choices;
        int choice = -1;
        bool operator!=(const TreeView &o) const
        {
            if (choices != o.choices || choice != o.choice) return true;
            if (on != o.on || v.type != o.v.type || v.rule != o.v.rule || v.description != o.v.description
                || v.rows != o.v.rows || v.cursor != o.v.cursor) return true;
            for (int i = 0; i < 5; i++)
                if (v.heads[i] != o.v.heads[i] || v.contents[i] != o.v.contents[i]) return true;
            for (int i = 0; i < v.rows; i++)
                if (v.rowTop[i] != o.v.rowTop[i] || v.rowMain[i] != o.v.rowMain[i]) return true;
            return false;
        }
    };
    // The team select: the team in the middle of the carousel.
    struct TeamMon
    {
        u16 species = 0, icon = 0;
        bool iconReady = false, shiny = false;
        u8 gender = 2;
        std::string name, level;
    };
    struct TeamView
    {
        bool on = false;
        std::string team, message;
        bool unset = false;        // a team slot with no team ("?????")
        TeamMon mons[6];
        int count = 0;
        std::string ask1, ask2;            // the question after A, with Yes / No
        std::vector<std::string> choices;
        int choice = -1;
        bool operator!=(const TeamView &o) const
        {
            if (ask1 != o.ask1 || ask2 != o.ask2 || choices != o.choices || choice != o.choice) return true;
            if (on != o.on || team != o.team || message != o.message || unset != o.unset || count != o.count) return true;
            for (int i = 0; i < count; i++)
                if (mons[i].species != o.mons[i].species || mons[i].name != o.mons[i].name || mons[i].level != o.mons[i].level
                    || mons[i].iconReady != o.mons[i].iconReady || mons[i].gender != o.mons[i].gender) return true;
            return false;
        }
    };
    static TeamView s_teamNow, s_teamDraw;
    // The facility, from the format select (the Battle Royal uses the same screens):
    // "Battle Tree" or "Battle Royal", and whether its formats are ranks.
    static std::string s_facility = "Battle Tree";
    static bool s_ranks = false;
    static TreeView s_now, s_draw;
    static Mutex s_lock;
    static bool s_dirty = false;
    static UI::Layer s_layer;
    static std::string s_lastScene;
    static constexpr UI::Rect Area = { 0, 0, 400, 240 };

    static std::string Nick(const Pk7 &mon)
    {
        std::string out;
        for (int i = 0; i < 13 && mon.nickname[i] != 0; i++)
        {
            const u16 c = mon.nickname[i];
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        }
        return out.empty() ? SpeciesName(mon.species) : out;
    }

    // The six of the team named `team`: the party, or a Battle Box team (Savedata::BOX data:
    // names at 0x440, 0x16 bytes each; slots at 0x4C4, 6 x u16 per team, box << 8 | slot).
    static int ReadTeam(const std::string &team, u32 sceneManager, Pk7 out[6])
    {
        int n = 0;
        if (team == "Party")
        {
            const PartyState party = ReadParty(sceneManager);
            for (int i = 0; party.valid && i < party.count && i < 6; i++)
                if (party.slots[i].mon.species != 0) out[n++] = party.slots[i].mon;
            return n;
        }
        const BoxStorage storage = ReadBoxStorage();
        if (!storage.valid) return 0;
        const u32 data = storage.layout + 4;
        for (int t = 0; t < 6; t++)
        {
            u16 units[12] = {};
            for (int i = 0; i < 11; i++)
            {
                u16 c = 0;
                Process::Read16(data + 0x440 + t * 0x16 + i * 2, c);
                units[i] = c;
            }
            std::string name;
            for (int i = 0; i < 11 && units[i] != 0; i++)
                name += units[i] < 0x80 ? (char)units[i] : '?';
            if (name != team) continue;
            for (int k = 0; k < 6; k++)
            {
                u16 v = 0xFFFF;
                Process::Read16(data + 0x4C4 + t * 12 + k * 2, v);
                if (v == 0xFFFF) continue;
                const Pk7 mon = ReadBoxMon(storage, v >> 8, v & 0xFF);
                if (mon.species != 0) out[n++] = mon;
            }
            return n;
        }
        return 0;
    }

    // The chosen team's six (read on the team select, used again on the pick screen).
    static std::string s_readFor;
    static Pk7 s_mons[6];
    static int s_count = 0;

    // The pick screen: which of the team go in (the game's tiles, in its two columns).
    struct PickDraw
    {
        bool on = false;
        PickView v;
        u16 icon[6] = {};
        bool iconReady[6] = {};
        bool shiny[6] = {};
        u8 gender[6] = { 2, 2, 2, 2, 2, 2 };
        std::string ask1, ask2;
        std::vector<std::string> choices;
        int choice = -1;
        bool operator!=(const PickDraw &o) const
        {
            if (on != o.on || v.count != o.v.count || v.cursor != o.v.cursor || v.picked != o.v.picked
                || v.confirmReady != o.v.confirmReady || ask1 != o.ask1 || ask2 != o.ask2 || choices != o.choices
                || choice != o.choice || v.menuMessage != o.v.menuMessage || v.menuItem != o.v.menuItem || v.menu != o.v.menu
                || v.menuCursor != o.v.menuCursor) return true;
            for (int i = 0; i < 6; i++)
                if (v.tiles[i].name != o.v.tiles[i].name || v.tiles[i].level != o.v.tiles[i].level || v.tiles[i].hp != o.v.tiles[i].hp
                    || v.tiles[i].label != o.v.tiles[i].label || iconReady[i] != o.iconReady[i]) return true;
            return false;
        }
    };
    static PickDraw s_pickNow, s_pickDraw;

    static void UpdatePick(const std::string &scene)
    {
        PickDraw now;
        if (UI::Record::HostActive() && scene == "main:006481A0" && PickScreenRead(now.v))
        {
            now.on = true;
            u16 wanted[6] = {};
            for (int i = 0; i < 6; i++)
            {
                if (!now.v.tiles[i].shown) continue;
                for (int k = 0; k < s_count; k++)
                    if (Nick(s_mons[k]) == now.v.tiles[i].name)
                    {
                        const Pk7 &m = s_mons[k];
                        now.icon[i] = UI::Icons::Index(m.species, m.altForm, m.gender < 2 ? m.gender : 0, m.isEgg);
                        now.shiny[i] = m.shiny;
                        now.gender[i] = m.gender;
                        break;
                    }
                wanted[i] = now.icon[i];
            }
            std::vector<std::string> ignored;
            UI::Icons::LoadAndCheck(wanted, now.iconReady, 6, ignored);
            if (TeamSelectQuestion(now.ask1, now.ask2) && !(ButtonChoices(now.choices, now.choice) && !now.choices.empty()))
            {
                now.choices.clear();
                now.choice = -1;
            }
        }
        if (now != s_pickNow)
        {
            s_lock.Lock();
            s_pickDraw = s_pickNow = now;
            s_dirty = true;
            s_lock.Unlock();
        }
    }

    static void UpdateTeam(const std::string &scene, u32 sceneManager)
    {
        TeamView now;
        std::string levels[6];
        if (UI::Record::HostActive() && scene == "TeamSelect" && TeamSelectRead(now.team, levels, now.message))
        {
            now.on = true;
            now.unset = now.team.find("??") != std::string::npos;
            if (now.team != s_readFor)
            {
                s_count = now.unset ? 0 : ReadTeam(now.team, sceneManager, s_mons);
                s_readFor = now.team;
            }
            now.count = s_count;
            u16 wanted[6] = {};
            for (int i = 0; i < s_count; i++)
            {
                TeamMon &m = now.mons[i];
                m.species = s_mons[i].species;
                m.gender = s_mons[i].gender;
                m.shiny = s_mons[i].shiny;
                m.name = Nick(s_mons[i]);
                m.level = levels[i];
                m.icon = UI::Icons::Index(s_mons[i].species, s_mons[i].altForm, s_mons[i].gender < 2 ? s_mons[i].gender : 0, s_mons[i].isEgg);
                wanted[i] = m.icon;
            }
            bool ready[6] = {};
            std::vector<std::string> ignored;
            UI::Icons::LoadAndCheck(wanted, ready, 6, ignored);
            for (int i = 0; i < s_count; i++) now.mons[i].iconReady = ready[i];
            if (TeamSelectQuestion(now.ask1, now.ask2) && !(ButtonChoices(now.choices, now.choice) && !now.choices.empty()))
            {
                now.choices.clear();
                now.choice = -1;
            }
        }
        else if (scene != "main:006481A0")
            s_readFor.clear();          // kept for the pick screen that follows
        if (now != s_teamNow)
        {
            s_lock.Lock();
            s_teamDraw = s_teamNow = now;
            s_dirty = true;
            s_lock.Unlock();
        }
    }

    void BattleTreeUpdate(const std::string &scene, u32 sceneManager)
    {
        UpdateTeam(scene, sceneManager);
        UpdatePick(scene);
        if (scene != s_lastScene)
        {
            if (scene == "RegulationSelect")
                RegulationSelectReset();     // no rules from an earlier visit
            s_lastScene = scene;
        }
        TreeView now;
        if (UI::Record::HostActive() && scene == "RegulationSelect")
            now.on = RegulationSelectRead(now.v);
        if (now.on && !(FieldChoices(now.choices, now.choice) && !now.choices.empty()))
        {
            now.choices.clear();
            now.choice = -1;
        }
        if (!now.on)
            now = TreeView();
        else if (!now.v.type.empty())
        {
            s_facility = now.v.type;
            s_ranks = now.v.rule.find("Rank") != std::string::npos;
        }
        if (now != s_now)
        {
            s_lock.Lock();
            s_draw = s_now = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        AutoPanelSetNativeScreen(now.on || s_teamNow.on || s_pickNow.on);
    }

    bool BattleTreeShown(void) { return s_now.on || s_teamNow.on || s_pickNow.on; }

    static void DrawQuestion(UI::Canvas &canvas, const std::string &ask1, const std::string &ask2,
                             const std::vector<std::string> &choices, int choice, u16 tag)
    {
        canvas.FillRect(Area, UI::Rgb(0x04, 0x0A, 0x16, 0x90));
        const s32 n = (s32)choices.size();
        const s32 h = 54 + n * 28;
        const UI::Rect card = { 90, (240 - 30 - h) / 2 + 8, 220, h };
        T::DrawSurface(canvas, card, 12);
        T::TextStyle q;
        q.color = T::WindowText;
        q.align = UI::Align::Center;
        T::DrawText(canvas, ask1, UI::Rect{ card.x + 8, card.y + 8, card.w - 16, 20 }, q);
        T::DrawText(canvas, ask2, UI::Rect{ card.x + 8, card.y + 26, card.w - 16, 20 }, q);
        for (s32 i = 0; i < n; i++)
        {
            const UI::Rect r = { card.x + 30, card.y + 50 + i * 28, card.w - 60, 24 };
            canvas.FillRoundRect(r, 9, T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
            if (i == choice)
            {
                canvas.Tag(tag, 110);
                canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
            }
            T::TextStyle text;
            text.color = T::WindowText;
            text.align = UI::Align::Center;
            T::DrawText(canvas, choices[i], UI::Rect{ r.x + 4, r.y + 2, r.w - 8, 20 }, text);
        }
    }

    static void DrawPick(UI::Canvas &canvas, const PickDraw &p)
    {
        canvas.FillRect(Area, UI::Rgb(0x0E, 0x1B, 0x2E));
        T::TextStyle brand;
        brand.color = T::WindowText;
        T::DrawText(canvas, s_facility, UI::Rect{ 16, 10, 200, 20 }, brand);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, "CHOOSE WHO TAKES PART", UI::Rect{ 16, 32, 260, 16 }, head);
        for (int i = 0; i < 6; i++)
        {
            const PickTileView &t = p.v.tiles[i];
            if (!t.shown) continue;
            const UI::Rect r = { 16 + (i / 3) * 186, 52 + (i % 3) * 50, 180, 44 };
            const bool picked = !t.label.empty();
            canvas.Group((u16)(150 + i));
            canvas.FillRoundRect(r, 10, picked ? UI::Rgb(0x2A, 0x40, 0x66, 0xF0) : T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 10, T::SurfaceEdge, 1);
            if (i == p.v.cursor)
            {
                canvas.Tag(643, 110);
                canvas.StrokeRoundRect(UI::Inset(r, -1), 11, T::SunGold, 2);
            }
            if (p.iconReady[i])
            {
                UI::Icons::Lock();
                if (const UI::PokeIcon *icon = UI::Icons::Find(p.icon[i]))
                    UI::DrawPokeIcon(canvas, *icon, r.x + 2, r.y + (r.h - UI::PokeIconH) / 2);
                UI::Icons::Unlock();
            }
            T::TextStyle name;
            name.color = p.shiny[i] ? T::SunGold : T::WindowText;
            T::DrawText(canvas, t.name, UI::Rect{ r.x + 44, r.y + 4, 96, 20 }, name);
            T::TextStyle small;
            small.size = T::TextSize::Small;
            small.color = UI::Rgb(0xB8, 0xC4, 0xD6);
            std::string line = t.level.empty() ? std::string() : UI::Tr("Lv. ") + t.level;
            if (p.gender[i] < 2) line += p.gender[i] == 0 ? "  \xE2\x99\x82" : "  \xE2\x99\x80";
            if (!t.hp.empty()) line += "   HP " + t.hp;
            T::DrawText(canvas, line, UI::Rect{ r.x + 44, r.y + 24, r.w - 50, 16 }, small);
            if (picked)
            {
                // The order it goes in ("First", "Second"...): a gold pill at the right.
                const s32 w = T::PromptWidth(T::Button::A, t.label) - 10;
                const UI::Rect pill = { r.Right() - 8 - w, r.y + 6, w, 16 };
                canvas.FillRoundRect(pill, 8, T::SunGold);
                T::TextStyle tag;
                tag.size = T::TextSize::Small;
                tag.color = UI::Rgb(0x1A, 0x14, 0x05);
                tag.align = UI::Align::Center;
                T::DrawText(canvas, t.label, UI::Rect{ pill.x, pill.y, pill.w, 16 }, tag);
            }
        }
        canvas.Group(0);
        // The count and Confirm, as on the game's bar.
        T::TextStyle count;
        count.color = T::WindowText;
        T::DrawText(canvas, p.v.picked, UI::Rect{ 16, 206, 60, 20 }, count);
        const UI::Rect ok = { 280, 204, 106, 26 };
        canvas.FillRoundRect(ok, 10, p.v.confirmReady ? T::SunGold : UI::Rgb(0x2A, 0x36, 0x4A, 0xF0));
        if (p.v.cursor == 6)
            canvas.StrokeRoundRect(UI::Inset(ok, -2), 12, T::WindowText, 2);
        T::TextStyle okText;
        okText.color = p.v.confirmReady ? UI::Rgb(0x1A, 0x14, 0x05) : UI::Rgb(0x7A, 0x88, 0x9C);
        okText.align = UI::Align::Center;
        T::DrawText(canvas, "Confirm", UI::Rect{ ok.x, ok.y + 3, ok.w, 20 }, okText);
        if (!p.v.menuMessage.empty())
        {
            // A tile's menu: its message, the held item, then Enter / Summary / Back.
            canvas.FillRect(Area, UI::Rgb(0x04, 0x0A, 0x16, 0x90));
            const std::vector<std::string> lines = T::WrapText(p.v.menuMessage, 196, T::TextSize::Body, 2);
            const s32 n = (s32)p.v.menu.size();
            const s32 h = 14 + (s32)lines.size() * 19 + (p.v.menuItem.empty() ? 0 : 20) + 6 + n * 28;
            const UI::Rect card = { 90, (240 - 30 - h) / 2 + 8, 220, h };
            T::DrawSurface(canvas, card, 12);
            s32 y = card.y + 8;
            T::TextStyle q;
            q.color = T::WindowText;
            q.align = UI::Align::Center;
            for (const std::string &line : lines) { T::DrawText(canvas, line, UI::Rect{ card.x + 8, y, card.w - 16, 20 }, q); y += 19; }
            if (!p.v.menuItem.empty())
            {
                T::TextStyle item;
                item.size = T::TextSize::Small;
                item.color = T::SunGold;
                item.align = UI::Align::Center;
                T::DrawText(canvas, "Holding " + p.v.menuItem, UI::Rect{ card.x + 8, y + 1, card.w - 16, 16 }, item);
                y += 20;
            }
            y += 6;
            for (s32 i = 0; i < n; i++)
            {
                const UI::Rect r = { card.x + 30, y + i * 28, card.w - 60, 24 };
                canvas.FillRoundRect(r, 9, T::SurfaceRaised);
                canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
                if (i == p.v.menuCursor)
                {
                    canvas.Tag(645, 110);
                    canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
                }
                T::TextStyle text;
                text.color = T::WindowText;
                text.align = UI::Align::Center;
                T::DrawText(canvas, p.v.menu[i], UI::Rect{ r.x + 4, r.y + 2, r.w - 8, 20 }, text);
            }
            return;
        }
        if (!p.ask1.empty())
        {
            DrawQuestion(canvas, p.ask1, p.ask2, p.choices, p.choice, 644);
            return;
        }
        s32 px = 70;
        px += T::DrawButtonPrompt(canvas, px, 206, T::Button::A, "Choose") + 6;
        T::DrawButtonPrompt(canvas, px, 206, T::Button::B, "Back");
    }

    static void DrawTeam(UI::Canvas &canvas, const TeamView &t)
    {
        canvas.FillRect(Area, UI::Rgb(0x0E, 0x1B, 0x2E));
        T::TextStyle brand;
        brand.color = T::WindowText;
        T::DrawText(canvas, s_facility, UI::Rect{ 16, 10, 200, 20 }, brand);
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, t.message.empty() ? std::string("Please select a Battle Team.") : t.message,
                    UI::Rect{ 16, 32, 368, 16 }, head);
        const UI::Rect card = { 70, 54, 260, 156 };
        canvas.FillRoundRect(card, 12, T::SurfaceRaised);
        canvas.StrokeRoundRect(card, 12, T::SunGold, 2);
        // The carousel: L / R (or left / right) turn to the next team.
        const float my = (float)(card.y + card.h / 2);
        const UI::Color arrow = UI::Rgb(0xA8, 0xB6, 0xCC);
        canvas.FillTriangle(48.f, my, 60.f, my - 9.f, 60.f, my + 9.f, arrow);
        canvas.FillTriangle(352.f, my, 340.f, my - 9.f, 340.f, my + 9.f, arrow);
        T::TextStyle title;
        title.color = T::WindowText;
        title.align = UI::Align::Center;
        T::DrawText(canvas, t.unset ? std::string("No team") : t.team, UI::Rect{ card.x + 10, card.y + 6, card.w - 20, 20 }, title);
        canvas.FillRect(UI::Rect{ card.x + 12, card.y + 30, card.w - 24, 1 }, T::SurfaceEdge);
        if (t.count == 0)
        {
            T::TextStyle empty;
            empty.size = T::TextSize::Small;
            empty.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            empty.align = UI::Align::Center;
            T::DrawText(canvas, t.unset ? "Register a team in the PC's Battle Box." : "This team is empty.",
                        UI::Rect{ card.x + 10, card.y + 80, card.w - 20, 16 }, empty);
        }
        for (int i = 0; i < t.count; i++)
        {
            const TeamMon &m = t.mons[i];
            const UI::Rect r = { card.x + 8 + (i % 2) * 124, card.y + 36 + (i / 2) * 39, 120, 36 };
            canvas.FillRoundRect(r, 8, UI::Rgb(0x24, 0x38, 0x58, 0xF0));
            if (m.iconReady)
            {
                UI::Icons::Lock();
                if (const UI::PokeIcon *icon = UI::Icons::Find(m.icon))
                    UI::DrawPokeIcon(canvas, *icon, r.x + 1, r.y + (r.h - UI::PokeIconH) / 2);
                UI::Icons::Unlock();
            }
            T::TextStyle name;
            name.size = T::TextSize::Small;
            name.color = m.shiny ? T::SunGold : T::WindowText;
            T::DrawText(canvas, m.name, UI::Rect{ r.x + 42, r.y + 3, r.w - 46, 16 }, name);
            T::TextStyle lv;
            lv.size = T::TextSize::Small;
            lv.color = UI::Rgb(0xB8, 0xC4, 0xD6);
            std::string line = m.level.empty() ? std::string() : UI::Tr("Lv. ") + m.level;
            if (m.gender < 2) line += m.gender == 0 ? "  \xE2\x99\x82" : "  \xE2\x99\x80";
            T::DrawText(canvas, line, UI::Rect{ r.x + 42, r.y + 18, r.w - 46, 16 }, lv);
        }
        if (!t.ask1.empty())
        {
            canvas.FillRect(Area, UI::Rgb(0x04, 0x0A, 0x16, 0x90));
            const s32 n = (s32)t.choices.size();
            const UI::Rect card = { 90, 70, 220, 54 + n * 28 };
            T::DrawSurface(canvas, card, 12);
            T::TextStyle q;
            q.color = T::WindowText;
            q.align = UI::Align::Center;
            T::DrawText(canvas, t.ask1, UI::Rect{ card.x + 8, card.y + 8, card.w - 16, 20 }, q);
            T::DrawText(canvas, t.ask2, UI::Rect{ card.x + 8, card.y + 26, card.w - 16, 20 }, q);
            for (s32 i = 0; i < n; i++)
            {
                const UI::Rect r = { card.x + 30, card.y + 50 + i * 28, card.w - 60, 24 };
                canvas.FillRoundRect(r, 9, T::SurfaceRaised);
                canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
                if (i == t.choice)
                {
                    canvas.Tag(642, 110);
                    canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
                }
                T::TextStyle text;
                text.color = T::WindowText;
                text.align = UI::Align::Center;
                T::DrawText(canvas, t.choices[i], UI::Rect{ r.x + 4, r.y + 2, r.w - 8, 20 }, text);
            }
        }
        if (!t.ask1.empty())
            return;                 // the question's own buttons answer it
        const s32 py = Area.Bottom() - 8 - T::PromptHeight;
        s32 px = 16;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::A, "Confirm") + 6;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::Y, "Switch") + 6;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::B, "Back") + 6;
    }

    static void DrawFormats(UI::Canvas &canvas, const RegulationView &v, const UI::Rect &area)
    {
        T::TextStyle head;
        head.size = T::TextSize::Small;
        head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, s_ranks ? "CHOOSE A RANK" : "CHOOSE A FORMAT", UI::Rect{ area.x + 4, area.y, area.w, 16 }, head);
        s32 y = area.y + 22;
        for (int i = 0; i < v.rows; i++)
        {
            const UI::Rect r = { area.x, y, area.w, 40 };
            canvas.Group((u16)(140 + i));
            canvas.FillRoundRect(r, 10, T::SurfaceRaised);
            canvas.StrokeRoundRect(r, 10, T::SurfaceEdge, 1);
            if (i == v.cursor)
            {
                canvas.Tag(640, 110);       // the gold frame glides to the next format
                canvas.StrokeRoundRect(UI::Inset(r, -1), 11, T::SunGold, 2);
            }
            T::TextStyle top;
            top.size = T::TextSize::Small;
            top.color = UI::Rgb(0xB8, 0xC4, 0xD6);
            T::DrawText(canvas, v.rowTop[i], UI::Rect{ r.x + 12, r.y + 4, r.w - 20, 16 }, top);
            T::TextStyle main;
            main.color = T::WindowText;
            T::DrawText(canvas, v.rowMain[i], UI::Rect{ r.x + 12, r.y + 18, r.w - 20, 20 }, main);
            y += 46;
        }
        canvas.Group(0);
    }

    static void DrawRules(UI::Canvas &canvas, const RegulationView &v, const UI::Rect &card)
    {
        canvas.FillRoundRect(card, 12, T::SurfaceRaised);
        canvas.StrokeRoundRect(card, 12, T::SurfaceEdge, 1);
        T::TextStyle kicker;
        kicker.size = T::TextSize::Small;
        kicker.color = T::SunGold;
        T::DrawText(canvas, v.type, UI::Rect{ card.x + 12, card.y + 8, card.w - 24, 16 }, kicker);
        T::TextStyle title;
        title.color = T::WindowText;
        T::DrawText(canvas, v.rule, UI::Rect{ card.x + 12, card.y + 22, card.w - 24, 20 }, title);
        canvas.FillRect(UI::Rect{ card.x + 12, card.y + 46, card.w - 24, 1 }, T::SurfaceEdge);
        s32 y = card.y + 52;
        for (int i = 0; i < 5; i++)
        {
            if (v.heads[i].empty()) continue;
            T::TextStyle label;
            label.size = T::TextSize::Small;
            label.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            std::string h = v.heads[i];
            if (!h.empty() && h.back() == ':') h.pop_back();
            T::DrawText(canvas, h, UI::Rect{ card.x + 12, y, 110, 16 }, label);
            T::TextStyle value;
            value.size = T::TextSize::Small;
            value.color = T::WindowText;
            value.align = UI::Align::Right;
            T::DrawText(canvas, v.contents[i], UI::Rect{ card.x + 110, y, card.w - 122, 16 }, value);
            y += 17;
        }
        if (!v.description.empty())
        {
            y += 4;
            canvas.FillRect(UI::Rect{ card.x + 12, y, card.w - 24, 1 }, T::SurfaceEdge);
            y += 6;
            T::TextStyle desc;
            desc.size = T::TextSize::Small;
            desc.color = UI::Rgb(0xD8, 0xE0, 0xEC);
            for (const std::string &line : T::WrapText(v.description, card.w - 24, T::TextSize::Small, 4))
            {
                T::DrawText(canvas, line, UI::Rect{ card.x + 12, y, card.w - 24, 16 }, desc);
                y += 15;
            }
        }
    }

    static void Draw(UI::Canvas &canvas, const TreeView &s)
    {
        canvas.FillRect(Area, UI::Rgb(0x0E, 0x1B, 0x2E));
        T::TextStyle brand;
        brand.color = T::WindowText;
        T::DrawText(canvas, s_facility, UI::Rect{ 16, 10, 200, 20 }, brand);
        DrawFormats(canvas, s.v, UI::Rect{ 14, 36, 164, 170 });
        DrawRules(canvas, s.v, UI::Rect{ 190, 36, 196, 192 });
        if (!s.choices.empty())
        {
            // The question: a small card over the rules, the rest dimmed.
            canvas.FillRect(Area, UI::Rgb(0x04, 0x0A, 0x16, 0x90));
            const s32 n = (s32)s.choices.size(), h = 14 + n * 28;
            const UI::Rect card = { 236, 228 - 30 - h, 150, h };
            T::DrawSurface(canvas, card, 12);
            for (s32 i = 0; i < n; i++)
            {
                const UI::Rect r = { card.x + 8, card.y + 7 + i * 28, card.w - 16, 24 };
                canvas.FillRoundRect(r, 9, T::SurfaceRaised);
                canvas.StrokeRoundRect(r, 9, T::SurfaceEdge, 1);
                if (i == s.choice)
                {
                    canvas.Tag(641, 110);
                    canvas.StrokeRoundRect(UI::Inset(r, -1), 10, T::SunGold, 2);
                }
                T::TextStyle text;
                text.color = T::WindowText;
                text.align = UI::Align::Center;
                T::DrawText(canvas, s.choices[i], UI::Rect{ r.x + 4, r.y + 2, r.w - 8, 20 }, text);
            }
        }
        const s32 py = Area.Bottom() - 8 - T::PromptHeight;
        s32 px = 16;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::A, "Choose") + 6;
        px += T::DrawButtonPrompt(canvas, px, py, T::Button::B, "Back") + 6;
    }

    bool BattleTreeOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive())
        {
            s_layer.Hide();
            return false;
        }
        if (!s_lock.TryLock())
        {
            if (!s_draw.on && !s_teamDraw.on && !s_pickDraw.on)
                s_layer.Hide();
            else
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                bool fresh = s_dirty;
                if (!s_layer.Matches(fb))
                {
                    s_layer.Setup(fb, Area, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_layer.Begin();
                    if (canvas.Recording())
                    {
                        if (s_pickDraw.on) DrawPick(canvas, s_pickDraw);
                        else if (s_teamDraw.on) DrawTeam(canvas, s_teamDraw);
                        else Draw(canvas, s_draw);
                    }
                }
                s_layer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        return false;
    }
}
