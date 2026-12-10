// Drawing of the native battle menu (Screens/BattleMenu.hpp) in the game's
// look (UI/Theme.hpp, docs/VISUAL-STYLE.md): the command bar as option
// pills, the move list as the game's type-coloured move buttons with type
// plates and PP, the Pokémon list as the native Party screen's
// (Screens/PartyMenu.hpp DrawParty), the Bag as Bag-style rows with tabs,
// and the battle's question as a window with two options. Selection is the
// game's red cursor only.

#include "UI/Record.hpp"
#include "Screens/BattleMenu.hpp"
#include "UI/IconService.hpp"
#include "UI/GameAssets.hpp"

#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "Screens/PartyMenu.hpp"
#include "Screens/XMenuGrid.hpp"
#include "UI/Layout.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
namespace Screens
{
    using namespace UI;

    // Where each page sits on the top screen (400x240). The game draws the
    // opponent's HP box across the top right (y < 34), the player's across
    // the bottom left (x < 132, y > 192) and battle messages along the bottom
    // only while no menu is up (the menu is hidden then), so the command bar
    // and the move list stay right of x 166 and below y 36. The Pokémon list
    // and the Bag cover the scene, as the game's own do on the bottom screen.
    // Doubles, the second Pokemon: the game has a back arrow where Run is (B goes back too).
    static std::string CommandShown(const BattleSnapshot &snap, BattleCommand command)
    {
        return command == BattleCommand::Run && snap.choosing == 1 ? "Back" : CommandLabel(command);
    }

    static constexpr Rect CommandArea  = { 222, 48, 174, 188 };
    static constexpr Rect MovesArea    = { 186, 36, 210, 202 };
    static constexpr Rect BarCommandArea = { 170, 166, 226, 70 };
    // Host drawing: a 2 x 2 block at the bottom right, clear of the player's plate (to x 212).
    static constexpr Rect ModernCommandArea = { 214, 128, 184, 110 };
    // Host drawing: the target choice as a 2 x 2 block (foes above, your side below).
    static constexpr Rect ModernTargetArea = { 216, 112, 180, 124 };
    static constexpr Rect BarMovesArea   = { 170, 74, 226, 164 };
    // The move diamond (host HD only); its top 20 px hold the Z-Move name over the Z-Power chip.
    static constexpr Rect ModernMovesArea = { 214, 108, 184, 130 };
    static constexpr Rect RailCommandArea = { 202, 52, 194, 186 };
    static constexpr Rect RailMovesArea  = { 170, 38, 226, 200 };
    static constexpr Rect QuestionArea = { 186, 60, 210, 118 };
    static constexpr Rect GameArea     = { 166, 158, 230, 78 };
    // With the HD host the game's own screen sits in the corner window (bottom right, from
    // y ~117): the hint is one line between the foe plates and that window, clear of both and
    // of the player's plates (the full card covered the window and the player's plate).
    static constexpr Rect GameStripArea = { 196, 99, 200, 17 };
    // After a catch the Pokédex scene asks its question along the bottom,
    // and so do the battle's other questions: their helper goes at the top.
    static constexpr Rect CatchArea    = { 166, 8, 230, 78 };
    static constexpr Rect BagArea      = { 12, 8, 376, 224 };
    // Host drawing: the battle Bag as a dock on the right; the battlefield stays in view.
    static constexpr Rect BagDock      = { 216, 4, 180, 232 };

    Rect BattleDescriptionArea(BattleLayout layout)
    {
        const Rect area = layout == BattleLayout::Bar ? BarMovesArea
                          : layout == BattleLayout::Rail ? RailMovesArea : MovesArea;
        return Inset(area, 8, 25, 8, 25);
    }

    static std::string Format(const char *fmt, unsigned a, unsigned b = 0)
    {
        char buf[48];
        std::snprintf(buf, sizeof(buf), fmt, a, b);
        return buf;
    }

    static Theme::TextStyle White(Theme::TextSize size = Theme::TextSize::Body, Align align = Align::Left)
    {
        Theme::TextStyle style;
        style.size = size;
        style.color = Theme::WindowText;
        style.align = align;
        return style;
    }

    // A row of button prompts from the left at (x, y); returns the x after.
    static s32 Prompts(Canvas &canvas, s32 x, s32 y, std::initializer_list<std::pair<Theme::Button, const char *>> list)
    {
        for (const auto &p : list)
            x += Theme::DrawButtonPrompt(canvas, x, y, p.first, p.second) + 4;
        return x;
    }

    static void CompactText(Canvas &canvas, const std::string &text, const Rect &box,
                            Color color, Align align = Align::Left);

    // A one-line footer: the note (or what is being done) in a window, else
    // nothing.
    static bool Notice(Canvas &canvas, const Rect &r, const std::string &text)
    {
        if (text.empty())
            return false;
        Theme::DrawWindow(canvas, r);
        const Rect body = Inset(r, Theme::WindowPad, 0, Theme::WindowPad, 0);
        if (Theme::MeasureText(text, Theme::TextSize::Small) > body.w)
            CompactText(canvas, text, body, Theme::WindowText);
        else
            Theme::DrawText(canvas, text, body, White(Theme::TextSize::Small));
        return true;
    }

    static std::string Footer(const BattleMenu &menu)
    {
        return menu.Busy() ? menu.BusyText() : menu.Note();
    }

    // --- Command bar ---

    static void DrawCommand(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = CommandArea;
        Theme::DrawWindow(canvas, area);
        const Rect head = { area.x, area.y + 2, area.w, 28 };
        const std::string who = snap.activeName.empty() ? std::string("you") : snap.activeName;
        Theme::DrawText(canvas, "What will " + who + " do?", Inset(head, Theme::WindowPad, 2, Theme::WindowPad, 2), White());

        for (u8 i = 0; i < (u8)BattleCommand::Count; i++)
        {
            const Rect pill = { area.x + 8, head.Bottom() + 6 + i * 32, area.w - 16, Theme::OptionHeight + 2 };
            std::string label = i == (u8)BattleCommand::Bag && !BattleHasBag(snap.kind, snap.battleType)
                                ? "" : CommandShown(snap, (BattleCommand)i);
            if (i == menu.Cursor() && menu.Pending())
                label += "...";
            Theme::DrawRow(canvas, pill, Theme::RowKind::Option, label, i == menu.Cursor());
        }
        const Rect foot = { area.x + 4, area.Bottom() - Theme::PromptHeight - 6, area.w - 8, Theme::PromptHeight + 2 };
        if (!Notice(canvas, foot, menu.Note()))
        {
            if (snap.activeShiny || snap.activeHiddenAbility || snap.foeShiny || snap.foeHiddenAbility)
            {
                UI::TextStyle hint;
                hint.font = Font::Small;
                hint.color = Theme::WindowText;
                UI::DrawText(canvas, "A Choose", Rect{ foot.x + 4, foot.y + 1, area.w - 106, foot.h }, hint);
            }
            else
                Prompts(canvas, area.x + 8, foot.y + 1, { { Theme::Button::A, "Choose" } });
        }
    }

    // --- Move list ---

    static void DrawMoveDetails(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap, const Rect &area);

    static std::string PowerHint(const BattleMenu &menu, const BattleSnapshot &snap)
    {
        if (menu.ZMode()) return "Z-Power: gold rows only";
        const BattlePower power = menu.PowerSelected() != BattlePower::None ? menu.PowerSelected() : snap.power;
        if (power == BattlePower::None) return "";
        return Theme::FormatPromptText(std::string("R ") + (power == BattlePower::Mega ? "Mega Evolve" : power == BattlePower::Burst ? "Ultra Burst" : "Z-Power")
            + (menu.PowerSent() ? " sent" : menu.PowerSelected() != BattlePower::None ? " ON" : " OFF"));
    }

    static void DrawMoves(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = MovesArea;
        Theme::DrawWindow(canvas, area);
        const s32 top = area.y + 4;
        for (u8 i = 0; i < snap.moveCount && i < 4; i++)
        {
            const MoveRow &row = snap.moves[i];
            const u8 type = row.type < Theme::TypeCount ? row.type : 0;
            const Rect b = { area.x + 6, top + i * 36, area.w - 12, 34 };
            const bool on = i == menu.Cursor();
            Theme::DrawMoveButton(canvas, b, type, on);

            // The effectiveness at the right of the name line (the game puts
            // it under the PP; there is no room for both here).
            const char *effect = EffectLabel(row.effect);
            s32 effectW = 0;
            if (effect[0] != '\0')
            {
                effectW = Theme::MeasureText(effect, Theme::TextSize::Small) + 4;
                if (effectW > b.w / 2)
                    effectW = b.w / 2;
                CompactText(canvas, effect, Rect{ b.Right() - effectW - 6, b.y + 1, effectW, 15 },
                            row.effect == 2 ? Theme::OptionGlint : Theme::WindowText, Align::Right);
            }
            std::string label = row.name.empty() ? Format("Move %u", row.move) : row.name;
            if (menu.ZMode()) label = (snap.zSlots & (1u << i)) ? "Z: " + label : "Unavailable";
            if (on && menu.Pending())
                label += "...";
            CompactText(canvas, label, Rect{ b.x + 22, b.y + 1, b.w - 32 - effectW, 15 }, Theme::WindowText);

            const std::string typeName = Theme::Upper(row.typeName.empty() ? TypeName(type) : row.typeName);
            const Rect plate = { b.x + 14, b.y + 17, Theme::TypePlateW + 6, Theme::TypePlateH + 2 };
            Theme::DrawTypePlate(canvas, plate, type, "");
            CompactText(canvas, typeName, Inset(plate, 3, 0, 3, 0), Theme::WindowText, Align::Center);
            CompactText(canvas, Format("PP %u / %u", row.pp, row.maxPp),
                        Rect{ b.x + 78, b.y + 17, b.w - 84, 16 }, Theme::PpTextColor(row.pp, row.maxPp));
            if (on)
                Theme::DrawCursor(canvas, b.x + 12, b.y + 26);
            if (menu.ZMode() && !(snap.zSlots & (1u << i)))
                canvas.FillRoundRect(b, 5, Rgb(50,50,50,155));
        }
        DrawMoveDetails(canvas, menu, snap, area);
        const Rect foot = { area.x + 4, area.Bottom() - 24, area.w - 8, Theme::PromptHeight + 2 };
        if (!Notice(canvas, foot, menu.Note()))
        {
            // A third chip doesn't fit Classic's 210 px: L Info goes as text in what is left.
            const s32 x = Prompts(canvas, foot.x, foot.y + 1, { { Theme::Button::A, "Use" }, { Theme::Button::B, "Back" } });
            if (x < foot.Right())
                CompactText(canvas, Theme::FormatPromptText("L Info"), Rect{ x, foot.y + 3, foot.Right() - x, 14 },
                            Theme::WindowText);
        }
    }

    // --- Pokémon list ---

    // Compact regions keep every label readable even without the game font.
    // Prefer the game's small text; the 5x7 fallback is for narrow/short boxes.
    static void CompactText(Canvas &canvas, const std::string &text, const Rect &box,
                            Color color, Align align)
    {
        std::string shown = text;
        if (!Theme::UsingGameFont())
        {
            // The bitmap fallback is ASCII; keep Pokemon readable there.
            size_t dash;
            while ((dash = shown.find("\xE2\x80\x94")) != std::string::npos)
                shown.replace(dash, 3, "-");
            size_t accent;
            while ((accent = shown.find("\xC3\xA9")) != std::string::npos)
                shown.replace(accent, 2, "e");
        }
        if (Theme::MeasureText(shown, Theme::TextSize::Small) <= box.w
            && Theme::LineHeight(Theme::TextSize::Small) <= box.h)
        {
            Theme::TextStyle style = White(Theme::TextSize::Small, align);
            style.color = color;
            if (color.r || color.g || color.b)
                style.outline = Theme::WindowLine;
            Theme::DrawText(canvas, shown, box, style);
        }
        else
        {
            // The measured game text may also need the ASCII fallback.
            size_t dash;
            while ((dash = shown.find("\xE2\x80\x94")) != std::string::npos)
                shown.replace(dash, 3, "-");
            UI::TextStyle style;
            style.font = Font::Small;
            style.color = color;
            style.align = align;
            UI::DrawText(canvas, shown, box, style);
        }
    }

    // Reserve 30 px above the existing prompts. Both text lines use the
    // measured game Small font when it fits, otherwise CompactText's 5x7.
    static void DrawMoveDetails(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap, const Rect &area)
    {
        const MoveRow empty;
        const MoveRow &row = menu.Cursor() < snap.moveCount && menu.Cursor() < 4 ? snap.moves[menu.Cursor()] : empty;
        const Rect strip = { area.x + 6, area.Bottom() - 54, area.w - 12, 30 };
        const std::string power = PowerHint(menu, snap);
        if (!power.empty()) {
            CompactText(canvas, power, Rect{strip.x, strip.y, strip.w, 15}, Theme::WindowText);
            CompactText(canvas, menu.ZMode() ? "B Normal moves; base names" :
                        std::string(BattleCategoryName(row.category)) + "  " + MoveDetailsText(row),
                        Rect{strip.x, strip.y + 15, strip.w, 15}, Theme::WindowText);
            return;
        }
        if (row.category < 3)
            Theme::DrawCategoryIcon(canvas, strip.x, strip.y + 5, row.category);
        const Rect text = { strip.x + 46, strip.y, strip.w - 46, 15 };
        CompactText(canvas, MoveDetailsText(row), text, Theme::WindowText);
        CompactText(canvas, BattleCategoryName(row.category), Rect{ text.x, text.y + 15, text.w, 15 }, Theme::WindowText);
    }

    // Slants lean right at the top, with both tips inside r. These are
    // opaque shapes on the window: a Layer presents its entire rectangle.
    static void Slant(Canvas &canvas, const Rect &r, Color color)
    {
        const s32 skew = 8;
        canvas.FillRect(Rect{ r.x + skew, r.y, r.w - 2 * skew, r.h }, color);
        const float x = (float)r.x, y = (float)r.y, right = (float)r.Right(), bottom = (float)r.Bottom();
        canvas.FillTriangle(x, bottom, x + skew, y, x + skew, bottom, color);
        canvas.FillTriangle(right - skew, y, right, y, right - skew, bottom, color);
    }

    static Color CommandColor(u8 index)
    {
        static constexpr Color colors[] = { Theme::BattleFight, Theme::BattleBag,
                                            Theme::BattlePokemon, Theme::BattleRun };
        return colors[index];
    }

    // --- Stars Deluxe battle HUD (drawn by the host in HD; docs/ROADMAP.md) ---
    // No window behind the choices: the fight stays visible. Commands are four chips on
    // glass; moves sit on a diamond that mirrors the d-pad, so a direction picks a move and
    // A confirms it.


    // The selection as one element that glides between chips (the host animates tagged
    // elements): a gold rim and the selected fill, both tagged.
    static constexpr u16 GlideMs = 110;
    static void Highlight(Canvas &canvas, const Rect &r, s32 radius, Color onFill, u16 tag)
    {
        canvas.Tag(tag, GlideMs);
        canvas.FillRoundRect(r, radius, Theme::SunGold);
        canvas.Tag((u16)(tag + 1), GlideMs);
        canvas.FillRoundRect(Inset(r, 2), radius - 2, onFill);
    }

    // Stars Deluxe HUD, after the Legends: Z-A references: the choices sit around a small
    // d-pad diamond at the bottom right, as labels over the battlefield (no panels), so the
    // fight stays in view. The d-pad goes straight to the choice drawn in that direction.
    // HubY 184: the bottom move's PP line ended at y 239 and the HD font's taller glyphs were cut
    // at the screen edge (190 before).
    static constexpr s32 HubX = 310, HubY = 184, NodeOff = 12;   // 310: the left label fits "Hydro Cannon"
    // Stars Deluxe (4 Dec, owner: Alola-ify the battle UI): each node is a glossy Alola diamond
    // in its own colour with a white glyph, like the X menu's buttons; NodeD is its half-diagonal
    // (3.5 px between neighbours), NodeReach how far it reaches from its centre to a label.
    static constexpr float NodeD = 9.5f;
    static constexpr s32 NodeReach = 10;

    // Label with a dark outline, readable over any scene.
    static void HudText(Canvas &canvas, const std::string &text, const Rect &box, Color color, Align align,
                        Theme::TextSize size = Theme::TextSize::Small)
    {
        Theme::TextStyle style;
        style.size = size;
        style.color = color;
        style.align = align;
        style.outline = Rgb(0x05, 0x0C, 0x18, 0xE0);
        // Too long for its side of the diamond ("Disarming Voice" left of it): shrink, don't cut.
        style.fit = Theme::MeasureText(text, size) > box.w;
        Theme::DrawText(canvas, text, box, style);
    }

    // Where text of width `w` sits in `box` with `align`.
    static s32 AlignedX(const Rect &box, s32 w, Align align)
    {
        return align == Align::Left ? box.x : align == Align::Right ? box.Right() - w : box.x + (box.w - w) / 2;
    }

    // A soft dark halo behind a label (host shadow, no panel edge), so it reads over bright
    // grass and sky without covering the fight.
    [[maybe_unused]] static void LabelHalo(Canvas &canvas, const Rect &box, s32 textW, s32 h, Align align)
    {
        const s32 w = std::min<s32>(textW, 180);
        canvas.Shadow(Rect{ AlignedX(box, w, align) - 2, box.y + 2, w + 4, h - 2 }, 8);
    }

    // The four diamond nodes (up, right, down, left): glossy diamonds in `fills`, each with its
    // glyph (0 Fight, 1 Bag, 2 Pokemon, 3 Run, 10 + a move category, 255 none). The selected one
    // gets a sun-gold halo that glides between nodes.
    static Color Shade(Color c, int toBlack)
    {
        return Rgb((u8)(c.r * (255 - toBlack) / 255), (u8)(c.g * (255 - toBlack) / 255), (u8)(c.b * (255 - toBlack) / 255), c.a);
    }
    static Color Tint(Color c, int toWhite)
    {
        return Rgb((u8)(c.r + (255 - c.r) * toWhite / 255), (u8)(c.g + (255 - c.g) * toWhite / 255), (u8)(c.b + (255 - c.b) * toWhite / 255), c.a);
    }
    [[maybe_unused]] static void DrawHub(Canvas &canvas, int on, const bool present[4], const Color fills[4], const u8 glyphs[4])
    {
        static const char *const Icons[4] = { "fight", "bag", "pokemon", "run" };
        const float nx[4] = { (float)HubX, (float)(HubX + NodeOff), (float)HubX, (float)(HubX - NodeOff) };
        const float ny[4] = { (float)(HubY - NodeOff), (float)HubY, (float)(HubY + NodeOff), (float)HubY };
        // The halo first, under the nodes: two triangles that each glide by their left corner.
        if (on >= 0 && on < 4 && present[on])
        {
            const float x = nx[on], y = ny[on], h = NodeD + 3.0f;
            canvas.Tag(240, 90);
            canvas.FillTriangle(x - h, y, x, y - h, x + h, y, Theme::SunGold);
            canvas.Tag(241, 90);
            canvas.FillTriangle(x - h, y, x + h, y, x, y + h, Theme::SunGold);
        }
        for (int i = 0; i < 4; i++)
        {
            if (!present[i]) continue;
            const float x = nx[i], y = ny[i], d = NodeD;
            const Color base = fills[i];
            // A dark lip under it, the white rim, the colour, light on its upper half.
            Theme::FillDiamond(canvas, x, y + 1.5f, d, 2.5f, Rgb(0x05, 0x0C, 0x18, 0xA0));
            Theme::FillDiamond(canvas, x, y, d, 2.5f, Rgb(255, 255, 255, i == on ? 0xFF : 0xD8));
            Theme::FillDiamond(canvas, x, y, d - 1.4f, 2.0f, Shade(base, 40));
            const float g = d - 2.6f;
            const float up[6] = { x - g * 0.94f, y - 0.4f, x, y - g, x + g * 0.94f, y - 0.4f };
            canvas.FillPath(up, 3, Rgb(Tint(base, 70).r, Tint(base, 70).g, Tint(base, 70).b, 0xC0));
            const u8 glyph = glyphs[i];
            const Color ink = Rgb(255, 255, 255), cut = Shade(base, 20);
            if (glyph < 4)
                XMenuDrawIcon(canvas, Icons[glyph], x, y, d * 0.44f, ink, cut);
            else if (glyph >= 10 && glyph < 13)
                Theme::DrawCategoryGlyph(canvas, x, y, d * 0.45f, (u8)(glyph - 10), ink, cut);
        }
    }

    // Where a direction's label goes: above, right of, below, left of its node.
    [[maybe_unused]] static Rect LabelBox(int i, s32 lines)
    {
        const s32 h = 14 + (lines > 1 ? 12 : 0);
        switch (i)
        {
        case 0:  return Rect{ HubX - 70, HubY - NodeOff - NodeReach - 2 - h, 140, h };
        case 1:  return Rect{ HubX + NodeOff + NodeReach + 3, HubY - h / 2, 396 - (HubX + NodeOff + NodeReach + 3), h };
        case 2:  return Rect{ HubX - 70, HubY + NodeOff + NodeReach, 140, h };
        default: return Rect{ 216, HubY - h / 2, HubX - NodeOff - NodeReach - 3 - 216, h };
        }
    }
    [[maybe_unused]] static Align LabelAlign(int i) { return i == 1 ? Align::Left : i == 3 ? Align::Right : Align::Center; }

    // Stars Deluxe battle v2 (owner, 4 Dec: "like the menu does"; labels belong to the buttons,
    // not loose text over them): each choice is an Alola pill, the X menu's button, in a d-pad
    // cross around (PillHubX, PillHubY), its name inside. The d-pad goes to the pill in that
    // direction; taps pick by direction from the same centre (BattleScreen.cpp).
    // Owner, 4 Dec: small and condensed, toward the corner ("this is a big screen").
    // Per page and size: the commands sit lower and further right than the moves, so Fight
    // stays clear of the foe; Minimal (Battle Size) is icon-only commands and one-line moves.
    // Small and Extra Small scale the whole layer toward the corner (BattleScreen.cpp).
    struct PillGeo { s32 hubX, hubY, h, w; };
    static bool MinimalChoices(void) { return GetSettings().battleSize == BattleSize::Minimal; }
    static PillGeo CmdGeo(void) { return MinimalChoices() ? PillGeo{ 370, 207, 19, 22 } : PillGeo{ 326, 207, 19, 66 }; }
    static PillGeo MoveGeo(void) { return MinimalChoices() ? PillGeo{ 328, 211, 16, 64 } : PillGeo{ 320, 198, 24, 72 }; }
    static Rect PillRect(int d, const PillGeo &g)
    {
        const s32 mid = g.hubY - g.h / 2;
        switch (d)
        {
        case 0:  return Rect{ g.hubX - g.w / 2, mid - 2 - g.h, g.w, g.h };
        case 1:  return Rect{ g.hubX + 2, mid, g.w, g.h };
        case 2:  return Rect{ g.hubX - g.w / 2, mid + g.h + 2, g.w, g.h };
        default: return Rect{ g.hubX - 2 - g.w, mid, g.w, g.h };
        }
    }
    void BattleChoiceHub(bool moves, s32 &x, s32 &y)
    {
        const PillGeo g = moves ? MoveGeo() : CmdGeo();
        x = g.hubX;
        y = g.hubY;
    }

    // White text with an outline in the pill's dark tone, shrunk (never cut) to fit.
    static void PillText(Canvas &canvas, const std::string &text, const Rect &box, Color base, Color color, Theme::TextSize size)
    {
        Theme::TextStyle t;
        t.size = size;
        t.color = color;
        t.outline = Shade(base, 150);
        t.align = Align::Left;
        t.fit = true;
        t.maxHeight = box.h;
        Theme::DrawText(canvas, text, box, t);
    }

    // How well the move works, on a darker disc at the pill's left end, in hex's symbols (after
    // Legends: Z-A, 4 Dec): a ring effective, a ring with a dot super effective, a triangle not
    // very effective, a cross no effect; nothing for a status move or before it's known.
    static void EffectBadge(Canvas &canvas, float cx, float cy, float r, u8 effect, Color base, u8 category)
    {
        Theme::FillCircle(canvas, cx, cy, r, Rgb(Shade(base, 110).r, Shade(base, 110).g, Shade(base, 110).b, 0xB0));
        if (category == 0 || effect > 3)
            return;
        const Color ink = Rgb(255, 255, 255);
        const float u = r * 0.62f, w = std::max(1.2f, r * 0.22f);
        float xy[2 * 64];
        int n = 0;
        if (effect == 1 || effect == 2)
        {
            for (int i = 0; i <= 24; i++, n++) { const float a = 6.2831853f * i / 24; xy[2 * n] = cx + std::cos(a) * u; xy[2 * n + 1] = cy + std::sin(a) * u; }
            for (int i = 24; i >= 0; i--, n++) { const float a = 6.2831853f * i / 24; xy[2 * n] = cx + std::cos(a) * (u - w); xy[2 * n + 1] = cy + std::sin(a) * (u - w); }
            canvas.FillPath(xy, n, ink);
            if (effect == 2)
                Theme::FillCircle(canvas, cx, cy, (u - w) * 0.55f, ink);
        }
        else if (effect == 3)
        {
            const float t[3][2] = { { 0.0f, -1.0f }, { 0.92f, 0.62f }, { -0.92f, 0.62f } };
            for (int k = 0; k <= 3; k++, n++) { xy[2 * n] = cx + t[k % 3][0] * u; xy[2 * n + 1] = cy + t[k % 3][1] * u; }
            const float in = 1.0f - 2.0f * w / u;
            for (int k = 3; k >= 0; k--, n++) { xy[2 * n] = cx + t[k % 3][0] * u * in; xy[2 * n + 1] = cy + (t[k % 3][1] * in + 0.04f) * u; }
            canvas.FillPath(xy, n, ink);
        }
        else
        {
            canvas.Line(cx - u * 0.7f, cy - u * 0.7f, cx + u * 0.7f, cy + u * 0.7f, w, ink);
            canvas.Line(cx + u * 0.7f, cy - u * 0.7f, cx - u * 0.7f, cy + u * 0.7f, w, ink);
        }
    }


    static void DrawModernCommand(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        // Fight up, Bag right, Run down, Pokemon left (BattleMenu.cpp maps the d-pad the same).
        static const u8 dirOf[4] = { 0, 1, 3, 2 };   // command -> direction
        // A Battle Royal has no Bag: its direction is left out (it read "N/A").
        const bool bag = BattleHasBag(snap.kind, snap.battleType);
        // Alola colours, as on the game's own command buttons: Fight coral red, Bag sun yellow,
        // Pokemon green, Run ocean blue (by direction: up, right, down, left).
        static const Color dirFill[4] = { Rgb(0xF0, 0x3E, 0x5C), Rgb(0xF2, 0xA0, 0x18), Rgb(0x2A, 0x86, 0xE6), Rgb(0x22, 0xB0, 0x5C) };
        static const char *const dirIcon[4] = { "fight", "bag", "run", "pokemon" };
        const PillGeo g = CmdGeo();
        const s32 H = g.h;
        const bool iconOnly = MinimalChoices();
        for (u8 i = 0; i < 4; i++)
        {
            if (i == (u8)BattleCommand::Bag && !bag)
                continue;
            const int d = dirOf[i];
            const bool on = i == menu.Cursor();
            const bool sent = on && menu.Pending();
            // No running from a trainer or a Battle Royal: Run is greyed (still selectable, a
            // note says why).
            const bool dim = i == (u8)BattleCommand::Run && !BattleCanRun(snap.kind) && snap.choosing != 1;
            const Rect r = PillRect(d, g);
            canvas.Group((u16)(30 + d));
            Theme::DrawAlolaPill(canvas, r, dirFill[d], on, !dim, 240);
            const float ix = iconOnly ? r.x + r.w / 2.0f : r.x + H / 2.0f + 1.5f, iy = r.y + H / 2.0f, is = H * 0.28f;
            XMenuDrawIcon(canvas, dirIcon[d], ix, iy, is, Rgb(255, 255, 255), Shade(dirFill[d], 20));
            if (iconOnly)
            {
                canvas.Group(0);
                continue;
            }
            // Sent to the game: the name turns lagoon (a colour reads better than "...").
            const s32 tx = (s32)(ix + is + 4);
            PillText(canvas, CommandShown(snap, (BattleCommand)i), Rect{ tx, r.y + 3, r.Right() - 7 - tx, H - 6 },
                     dirFill[d], sent ? Rgb(0xB8, 0xF6, 0xF0) : Rgb(255, 255, 255), Theme::TextSize::Small);
            canvas.Group(0);
        }
        if (!menu.Note().empty())
            HudText(canvas, menu.Note(), Rect{ 216, PillRect(0, CmdGeo()).y - 15, 180, 14 }, Theme::WindowText, Align::Right);
    }

    static void DrawModernMoves(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        bool present[4] = {};
        (void)present;
        for (u8 i = 0; i < snap.moveCount && i < 4; i++)
        {
            const MoveRow &row = snap.moves[i];
            const u8 type = row.type < Theme::TypeCount ? row.type : 0;
            const Theme::TypeColors colors = Theme::TypeColor(type);
            const bool on = i == menu.Cursor();
            // Z-Power switched on (R) before the game's Z list is up: the held Z-Crystal says
            // which moves will become Z-Moves; the others dim.
            const u16 crystal = snap.choosing < snap.partyCount ? snap.party[snap.choosing].itemId : 0;
            const bool zArmed = !menu.ZMode() && menu.PowerSelected() == BattlePower::Z && IsZCrystal(crystal);
            const bool zMatch = zArmed && ZCrystalMatches(crystal, row.move, row.type);
            // On the game's Z list: its lit rows (zSlots), or, until those are read (they come
            // ~1.5 s after the page opens; every row read "-" meanwhile), the crystal's matches.
            const bool zKnown = snap.zSlots != 0;
            const bool zLit = zKnown ? (snap.zSlots & (1u << i)) != 0
                                     : IsZCrystal(crystal) && ZCrystalMatches(crystal, row.move, row.type);
            const bool usable = menu.ZMode() ? zLit : !zArmed || zMatch;
            std::string label = row.name.empty() ? Format("Move %u", row.move) : row.name;
            if (menu.ZMode())
            {
                // The Z-Move's own name ("Sinister Arrow Raid"; a status move: "Z-Growl"),
                // as the chip above showed it, not "Z: Spirit Shackle" cut short.
                std::string zName;
                if (usable)
                {
                    if (const u16 z = ZMoveFor(crystal, row.move, row.type, row.category))
                    {
                        const UI::GameAssets *assets = UI::GetGameAssets();
                        zName = assets != nullptr ? assets->MoveName(z) : std::string();
                    }
                    else if (row.category == 0 && !row.name.empty())
                        zName = "Z-" + row.name;
                }
                label = !usable ? "-" : !zName.empty() ? zName : "Z: " + label;
            }

            const bool sent = on && menu.Pending();   // sent: lagoon instead of "..."
            const PillGeo g = MoveGeo();
            const s32 H = g.h;
            const bool oneLine = MinimalChoices();
            const Rect r = PillRect(i, g);
            const Color base = colors.light;
            canvas.Group((u16)(40 + i));
            Theme::DrawAlolaPill(canvas, r, base, on, usable, 240);
            // The type's symbol as a large tone-on-tone motif at the right end, cropped by the
            // pill (owner, 4 Dec), under the name.
            {
                const Rect saved = canvas.GetClip();
                canvas.SetRoundClip(r, r.h / 2);
                {
                    const Color tone = Shade(base, 75);
                    Theme::DrawTypeGlyph(canvas, type, r.Right() - H * 0.74f, r.y + H * 0.5f, H * 0.62f, Rgb(tone.r, tone.g, tone.b, usable ? 0xB0 : 0x50));
                }
                canvas.SetClip(saved);
            }
            // Left end: how well it works.
            const float br = H / 2.0f - (oneLine ? 2.5f : 3.5f), bx = r.x + H / 2.0f + 0.5f, by = r.y + H / 2.0f;
            EffectBadge(canvas, bx, by, br, row.effect, base, row.category);
            const s32 tx = (s32)(bx + br + 4), tw = r.Right() - 8 - tx;
            if (oneLine)
            {
                PillText(canvas, label, Rect{ tx, r.y + 3, tw, r.h - 6 }, base,
                         !usable ? Rgb(0xD8, 0xDE, 0xE8) : sent ? Rgb(0xB8, 0xF6, 0xF0) : Rgb(255, 255, 255), Theme::TextSize::Small);
                canvas.Group(0);
                continue;
            }
            PillText(canvas, label, Rect{ tx, r.y + 2, tw, 11 }, base,
                     !usable ? Rgb(0xD8, 0xDE, 0xE8) : sent ? Rgb(0xB8, 0xF6, 0xF0) : Rgb(255, 255, 255), Theme::TextSize::Small);
            // Second line: PP (low gold, none coral), then the category glyph or, for a move the
            // held Z-Crystal powers up, a gold Z.
            const Color ppColor = row.pp == 0 ? Rgb(0xFF, 0xB0, 0xB0) : row.maxPp > 0 && row.pp * 4 <= row.maxPp ? Rgb(0xFF, 0xE0, 0x7A) : Rgb(0xF2, 0xF6, 0xFF);
            PillText(canvas, Format("PP %u/%u", row.pp, row.maxPp), Rect{ tx, r.y + 13, tw - 9, 9 }, base, ppColor, Theme::TextSize::Small);
            const float gx = r.Right() - 10.0f, gy = r.y + 17.5f;
            if (zMatch)
            {
                Theme::FillCircle(canvas, gx, gy, 4.0f, Theme::SunGold);
                Theme::TextStyle z;
                z.size = Theme::TextSize::Small;
                z.color = Rgb(0x0E, 0x1B, 0x2E);
                z.align = Align::Center;
                z.fit = true;
                z.maxHeight = 7;
                Theme::DrawText(canvas, "Z", Rect{ (s32)gx - 4, (s32)gy - 3, 8, 7 }, z);
            }
            else if (row.category < 3)
                Theme::DrawCategoryGlyph(canvas, gx, gy, 3.0f, row.category, Rgb(255, 255, 255), Shade(base, 20));
            canvas.Group(0);
        }
        // Back, in the free corner left of the bottom pill: there was no way to click or tap back
        // out of the moves (testers, 5 Dec); the game's B does the same.
        {
            const PillGeo g = MoveGeo();
            const Rect down = PillRect(2, g), left = PillRect(3, g);
            const s32 bw = Theme::PromptWidth(Theme::Button::B, "Back");
            const s32 bx = std::max<s32>(218, std::min(left.x, down.x - bw - 4));
            Theme::DrawButtonPrompt(canvas, bx, down.y + (down.h - Theme::PromptHeight) / 2, Theme::Button::B, "Back");
        }
        // Mega / Z, Info: one small line above the diamond's top label.
        const Rect top = PillRect(0, MoveGeo());
        const BattlePower power = menu.PowerSelected() != BattlePower::None ? menu.PowerSelected() : snap.power;
        if (!menu.Note().empty() || menu.ZMode())
        {
            const std::string hint = !menu.Note().empty() ? menu.Note() : std::string("Z-Power: choose a lit move");
            HudText(canvas, hint, Rect{ 216, top.y - 14, 180, 12 }, Theme::SunGold, Align::Right);
        }
        else if (power != BattlePower::None)
        {
            // Stars Deluxe: the power as a toggle chip at the right: the R button, then a pill
            // that fills gold when it is on ("Z-Power" / "Mega Evolve"), with L Info before it.
            const bool on = menu.PowerSelected() != BattlePower::None;
            const std::string name = std::string(power == BattlePower::Mega ? "Mega Evolve" : power == BattlePower::Burst ? "Ultra Burst" : "Z-Power") + (menu.PowerSent() ? " sent" : "");
            const s32 textW = Theme::MeasureText(name, Theme::TextSize::Small);
            const s32 pillW = textW + 12, h = 14, y = top.y - 16;
            const s32 rW = Theme::PromptWidth(Theme::Button::R, "");
            const Rect pill = { 396 - pillW, y, pillW, h };
            canvas.Shadow(pill, 7);
            canvas.Tag(250, 140);    // the fill changes colour smoothly between off and on
            canvas.FillRoundRect(pill, 7, on ? Theme::SunGold : Rgb(0x0E, 0x1B, 0x2E, 0xC8));
            canvas.StrokeRoundRect(pill, 7, on ? Theme::SunGold : Theme::SurfaceEdge, 1);
            Theme::TextStyle t;
            t.size = Theme::TextSize::Small;
            t.color = on ? Rgb(0x0E, 0x1B, 0x2E) : Theme::WindowText;
            t.align = Align::Center;
            t.fit = true;
            t.maxHeight = 12;
            Theme::DrawText(canvas, name, Rect{ pill.x, pill.y + 1, pill.w, 12 }, t);
            Theme::DrawButtonPrompt(canvas, pill.x - rW - 3, y + (h - Theme::PromptHeight) / 2, Theme::Button::R, "");
            // With Z-Power on: the Z-Move the highlighted move becomes, in gold above the chip
            // ("Sinister Arrow Raid"); a status move becomes its own Z- version.
            if (on && power == BattlePower::Z && menu.Cursor() < snap.moveCount && snap.partyCount > 0)
            {
                const MoveRow &cur = snap.moves[menu.Cursor()];
                const u16 crystal = snap.choosing < snap.partyCount ? snap.party[snap.choosing].itemId : 0;
                std::string zName;
                if (const u16 z = ZMoveFor(crystal, cur.move, cur.type, cur.category))
                {
                    const UI::GameAssets *assets = UI::GetGameAssets();
                    zName = assets != nullptr ? assets->MoveName(z) : std::string();
                }
                else if (cur.category == 0 && ZCrystalMatches(crystal, cur.move, cur.type) && !cur.name.empty())
                    zName = "Z-" + cur.name;
                if (!zName.empty())
                {
                    canvas.Group(45);
                    HudText(canvas, zName, Rect{ 216, y - 15, 180, 14 }, Theme::SunGold, Align::Right);
                    canvas.Group(0);
                }
            }
            HudText(canvas, Theme::FormatPromptText("L Info"), Rect{ 216, y + 2, pill.x - rW - 8 - 216, 12 },
                    Rgb(0xB8, 0xC4, 0xD6), Align::Right);
        }
        else
            HudText(canvas, Theme::FormatPromptText("L Info"), Rect{ 216, top.y - 14, 180, 12 }, Rgb(0xB8, 0xC4, 0xD6), Align::Right);
    }

    static void DrawNewCommand(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = menu.Area();
        const bool bar = menu.Layout() == BattleLayout::Bar;
        if (bar && Theme::Modern(canvas))
        {
            DrawModernCommand(canvas, menu, snap);
            return;
        }
        Theme::DrawWindow(canvas, area);
        const std::string who = snap.activeName.empty() ? "you" : snap.activeName;
        const std::string caption = menu.Note().empty() ? "What will " + who + " do?" : menu.Note();
        CompactText(canvas, caption, Rect{ area.x + 6, area.y + 3, area.w - 12, 17 }, Theme::WindowText);
        const s32 widths[] = { 48, 40, 80, 44 };
        s32 x = area.x + 3;
        for (u8 i = 0; i < 4; i++)
        {
            const bool on = i == menu.Cursor();
            Rect pill = bar ? Rect{ x, 204, widths[i], 29 }
                            : Rect{ area.x + 20 - 5 * i, area.y + 28 + 33 * i, area.w - 24, 30 };
            if (bar)
            {
                canvas.FillRoundRect(pill, 12, Theme::OptionLine);
                canvas.FillRoundRect(Inset(pill, 2), 10, CommandColor(i));
                if (on)
                    Theme::DrawHighlightFrame(canvas, pill, 12);
            }
            else
            {
                Slant(canvas, pill, on ? Theme::Highlight : Theme::OptionLine);
                Slant(canvas, Inset(pill, 2), Theme::OptionTop);
                Slant(canvas, Rect{ pill.x + 3, pill.y + 3, 26, pill.h - 6 }, CommandColor(i));
                if (on)
                    Theme::DrawCursor(canvas, pill.x + 18, pill.y + pill.h / 2);
            }
            std::string label = i == (u8)BattleCommand::Bag && !BattleHasBag(snap.kind, snap.battleType)
                                ? "" : CommandShown(snap, (BattleCommand)i);
            if (on && menu.Pending())
                label += "...";
            CompactText(canvas, label, Rect{ pill.x + (bar ? 3 : 31), pill.y + (bar ? 7 : 4),
                        pill.w - (bar ? 6 : 43), bar ? 15 : pill.h - 8 }, Theme::OptionText, Align::Center);
            x += widths[i] + 3;
        }
        if (!bar)
        {
            const bool markers = snap.activeShiny || snap.activeHiddenAbility || snap.foeShiny || snap.foeHiddenAbility;
            CompactText(canvas, Theme::FormatPromptText("A Choose"), Rect{ area.x + 12, area.Bottom() - 20,
                        markers ? area.w - 110 : area.w - 24, 16 }, Theme::WindowText);
        }
    }

    static void EffectMarker(Canvas &canvas, const Rect &r, u8 effect)
    {
        const float x = (float)r.x, y = (float)r.y, right = (float)r.Right(), bottom = (float)r.Bottom();
        if (effect == 2)
            canvas.FillTriangle(x, bottom, (x + right) / 2, y, right, bottom, Theme::OptionGlint);
        else if (effect == 3)
            canvas.FillTriangle(x, y, right, y, (x + right) / 2, bottom, Theme::WindowText);
        else if (effect == 0)
        {
            canvas.Line(x + 1, y + 1, right - 1, bottom - 1, 2, Theme::WindowText);
            canvas.Line(right - 1, y + 1, x + 1, bottom - 1, 2, Theme::WindowText);
        }
    }

    static void DrawNewMoves(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = menu.Area();
        const bool bar = menu.Layout() == BattleLayout::Bar;
        if (bar && Theme::Modern(canvas))
        {
            DrawModernMoves(canvas, menu, snap);
            return;
        }
        Theme::DrawWindow(canvas, area);
        for (u8 i = 0; i < snap.moveCount && i < 4; i++)
        {
            const MoveRow &row = snap.moves[i];
            const u8 type = row.type < Theme::TypeCount ? row.type : 0;
            const Theme::TypeColors colors = Theme::TypeColor(type);
            const bool on = i == menu.Cursor();
            const Rect b = bar ? Rect{ area.x + 4 + (i % 2) * 110, area.y + 4 + (i / 2) * 54, 108, 52 }
                               : Rect{ area.x + 14 - i * 3, area.y + 4 + i * 35, area.w - 18, 35 };
            if (bar)
            {
                Theme::DrawMoveButton(canvas, b, type, false);
                if (on)
                    Theme::DrawHighlightFrame(canvas, b, 6);
            }
            else
            {
                Slant(canvas, b, on ? Theme::Highlight : colors.lineDark);
                Slant(canvas, Inset(b, 2), colors.dark);
                Slant(canvas, Rect{ b.x + 3, b.y + 2, b.w - 6, 19 }, colors.light);
                if (on)
                    Theme::DrawCursor(canvas, b.x + 12, b.y + 12);
            }
            const s32 inset = bar ? 5 : 24;
            std::string label = row.name.empty() ? Format("Move %u", row.move) : row.name;
            if (menu.ZMode()) label = (snap.zSlots & (1u << i)) ? "Z: " + label : "Unavailable";
            if (on && menu.Pending())
                label += "...";
            CompactText(canvas, label, Rect{ b.x + inset, b.y + 1, b.w - inset - 6, 15 }, Theme::WindowText);
            const std::string typeName = Theme::Upper(row.typeName.empty() ? TypeName(type) : row.typeName);
            const Rect plate = { b.x + inset, b.y + (bar ? 19 : 16), 58, bar ? 14 : 11 };
            Theme::DrawTypePlate(canvas, plate, type, "");
            CompactText(canvas, typeName, Inset(plate, 3, 0, 3, 0), Theme::WindowText, Align::Center);
            const Rect pp = bar ? Rect{ b.x + 5, b.y + 35, b.w - 24, 13 }
                                : Rect{ b.x + 88, b.y + 16, b.w - 100, 11 };
            CompactText(canvas, Format("PP %u/%u", row.pp, row.maxPp), pp, Theme::PpTextColor(row.pp, row.maxPp));
            if (bar)
                EffectMarker(canvas, Rect{ b.Right() - 16, b.y + 36, 10, 10 }, row.effect);
            else
                CompactText(canvas, EffectLabel(row.effect), Rect{ b.x + inset, b.y + 27, b.w - inset - 12, 8 },
                            row.effect == 2 ? Theme::OptionGlint : Theme::WindowText);
            if (menu.ZMode() && !(snap.zSlots & (1u << i)))
                canvas.FillRoundRect(b, 5, Rgb(50,50,50,155));
        }
        DrawMoveDetails(canvas, menu, snap, area);
        const Rect foot = { area.x + 5, area.Bottom() - 19, area.w - 10, 13 };
        if (menu.Note().empty())
            CompactText(canvas, Theme::FormatPromptText("A Use  B Back  L Info"), foot, Theme::WindowText);
        else
            CompactText(canvas, menu.Note(), foot, Theme::WindowText);
    }

    // --- Pok?mon list ---

    static void DrawPartyPage(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        PartyView view;
        for (u8 i = 0; i < snap.partyCount && i < 6; i++)
        {
            const BattlePartyMon &m = snap.party[i];
            PartyMonView mon;
            mon.icon = m.icon;
            mon.iconReady = m.iconReady;
            mon.valid = true;
            mon.egg = m.egg;
            mon.shiny = m.shiny;
            mon.hiddenAbility = m.hiddenAbility;
            mon.name = m.name;
            mon.species = m.species;
            mon.level = m.level;
            mon.hp = m.hp;
            mon.maxHp = m.maxHp;
            mon.status = m.status;
            mon.item = m.item;
            view.mons.push_back(mon);
        }
        view.page = PartyPage::List;
        view.cursor = menu.Cursor();
        view.busy = menu.BusyText();
        // In battle always (the note, when there is one, takes the footer anyway): with a note
        // ("X is already in battle!") this stayed 0 and the field Party's backdrop and an empty
        // focus card showed behind the list (tester, phone, alpha.8).
        if (Theme::Modern(canvas))
            view.battlePrompts = menu.Forced() ? 2 : 1;     // button chips, as on every screen
        if (!menu.Note().empty())
            view.note = menu.Note();
        else if (Theme::Modern(canvas))
            ;
        else if (menu.Forced())
            view.note = Theme::FormatPromptText("Choose a Pok\xC3\xA9mon to send out   A Choose");
        else
            view.note = Theme::FormatPromptText("A Switch   B Back");
        PartySetDock(Theme::Modern(canvas) && menu.Layout() == BattleLayout::Bar);
        DrawParty(canvas, view);

        if (menu.PopupOpen() && menu.Cursor() < snap.partyCount)
        {
            Rect win = { PartyArea.Right() - 182, PartyArea.y + 52, 170, 104 };
            if (PartyDocked() && Theme::Modern(canvas))
            {
                const Rect row = PartyCardRect(menu.Cursor());
                win = Rect{ PartyDock.x - 4 - 116, std::max<s32>(PartyDockLayer.y, std::min<s32>(row.y - 30, PartyDockLayer.Bottom() - 104)), 116, 104 };
            }
            Theme::DrawWindow(canvas, win);
            Theme::DrawText(canvas, snap.party[menu.Cursor()].name,
                            Rect{ win.x + Theme::WindowPad, win.y + 4, win.w - 2 * Theme::WindowPad, 19 }, White());
            static const char *const entries[] = { "Switch", "Cancel" };
            for (u8 i = 0; i < 2; i++)
                Theme::DrawRow(canvas, Rect{ win.x + 8, win.y + 30 + i * 34, win.w - 16, Theme::OptionHeight + 2 },
                               Theme::RowKind::Option, entries[i], i == menu.PopupCursor());
        }
    }

    u32 BattleMenu::TapParty(s32 x, s32 y, const BattleSnapshot &snap)
    {
        if (m_page != BattlePage::Party || !PartyDocked())
            return 0;
        auto in = [&](const Rect &r) { return x >= r.x && x < r.Right() && y >= r.y && y < r.Bottom(); };
        if (m_popup && m_cursor < snap.partyCount)
        {
            const Rect row = PartyCardRect(m_cursor);
            const Rect win = { PartyDock.x - 4 - 116, std::max<s32>(PartyDockLayer.y, std::min<s32>(row.y - 30, PartyDockLayer.Bottom() - 104)), 116, 104 };
            for (u8 i = 0; i < 2; i++)
                if (in(Rect{ win.x + 8, win.y + 30 + i * 34, win.w - 16, 34 }))
                {
                    m_popupCursor = i;
                    return BattleKeys::A;
                }
            return 0;
        }
        for (u8 i = 0; i < snap.partyCount && i < 6; i++)
            if (in(PartyCardRect(i)))
            {
                m_cursor = i;
                m_note.clear();
                return BattleKeys::A;
            }
        return 0;
    }

    u32 BattleMenu::TapTarget(s32 x, s32 y, const BattleSnapshot &snap)
    {
        if (m_page != BattlePage::Target)
            return 0;
        const Rect area = ModernTargetArea;
        const s32 cellW = (area.w - 20) / 2, cellH = 30;
        for (u8 i = 0; i < TargetCount; i++)
        {
            const Rect c = { area.x + 8 + (i % 2) * (cellW + 4), area.y + 26 + (i / 2) * (cellH + 4), cellW, cellH };
            if (x >= c.x && x < c.Right() && y >= c.y && y < c.Bottom())
            {
                if (!TargetSelectable(snap.targets[i], m_moveTarget))
                    return 0;
                m_cursor = i;
                return BattleKeys::A;
            }
        }
        return 0;
    }

    u32 BattleMenu::TapBag(s32 x, s32 y, const BattleSnapshot &snap)
    {
        if (m_page != BattlePage::Bag)
            return 0;
        const Rect area = BagDock;
        const s32 listY = area.y + 42, rowW = area.w - 12, rowX = area.x + 6;
        if (x < area.x || x >= area.Right() || y < area.y || y >= area.Bottom())
            return 0;
        if (snap.bagPick)
        {
            const s32 i = y >= listY ? (y - listY) / 26 : -1;
            if (i >= 0 && i < snap.partyCount && i < 6 && x >= rowX && x < rowX + rowW)
            {
                m_pickCursor = (u8)i;
                return BattleKeys::A;
            }
            return 0;
        }
        if (y < listY)
        {
            if (x < area.x + area.w / 3) return BattleKeys::Left;
            if (x >= area.Right() - area.w / 3) return BattleKeys::Right;
            return 0;
        }
        const s32 row = (y - listY) / 30;
        if (row < 0 || row >= BagRows || x < rowX || x >= rowX + rowW)
            return 0;
        const s32 i = m_bagTop + row;
        if (i >= snap.bagItemCount)
            return 0;
        if (i == m_bagCursor)
            return BattleKeys::A;
        m_bagCursor = (u8)i;
        m_note.clear();
        return 0;
    }

    // --- Bag ---

    // The highlighted item's description, wrapped into `box` (small text); the last line that
    // fits ends with "..." if it runs longer.
    static void DrawBagDescription(Canvas &canvas, const Rect &box, const std::string &description, Color color)
    {
        if (description.empty() || box.h < 14)
            return;
        std::string text = description;
        for (char &c : text) if (c == '\n' || c == '\r') c = ' ';
        const s32 pitch = 14;
        const s32 room = std::max<s32>(1, box.h / pitch);
        std::vector<std::string> lines = Theme::WrapText(text, box.w, Theme::TextSize::Small, 16);
        if ((s32)lines.size() > room)
        {
            lines.resize(room);
            std::string &last = lines.back();
            while (!last.empty() && Theme::MeasureText(last + "...", Theme::TextSize::Small) > box.w)
                last.pop_back();
            last += "...";
        }
        Theme::TextStyle body;
        body.size = Theme::TextSize::Small;
        body.color = color;
        for (size_t i = 0; i < lines.size(); i++)
            Theme::DrawText(canvas, lines[i], Rect{ box.x, box.y + (s32)i * pitch, box.w, 16 }, body);
    }

    static void DrawModernBagDock(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = BagDock;
        Theme::DrawSolidSurface(canvas, area, 14);
        // Pocket: "L  name  R" on top, five small pills under it (the open one gold).
        static const char *const shortNames[] = { "Rotom", "HP/PP", "Status", "Balls", "Battle" };
        const u8 open = snap.bagPocket < BattlePocketCount ? snap.bagPocket : 0;
        Theme::DrawButtonPrompt(canvas, area.x + 6, area.y + 6, Theme::Button::L, "");
        Theme::DrawButtonPrompt(canvas, area.Right() - 6 - Theme::PromptWidth(Theme::Button::R, ""), area.y + 6, Theme::Button::R, "");
        Theme::TextStyle head;
        head.align = Align::Center;
        head.color = Theme::WindowText;
        Theme::DrawText(canvas, snap.bagPick ? std::string("Use on which?") : std::string(BattlePocketName(open)),
                        Rect{ area.x + 30, area.y + 6, area.w - 60, 20 }, head);
        const s32 pillW = 22, gap = 6, pillsX = area.x + (area.w - (BattlePocketCount * pillW + (BattlePocketCount - 1) * gap)) / 2;
        for (u8 p = 0; p < BattlePocketCount; p++)
        {
            const Rect pill = { pillsX + p * (pillW + gap), area.y + 30, pillW, 5 };
            canvas.FillRoundRect(pill, 2, p == open ? Theme::SunGold : Rgb(0xFF, 0xFF, 0xFF, 0x40));
            if ((s32)p == menu.WantPocket() && p != open)
                canvas.FillRoundRect(pill, 2, Rgb(0xFF, 0xC9, 0x3C, 0x90));
        }
        (void)shortNames;
        const s32 listY = area.y + 42, rowW = area.w - 12, rowX = area.x + 6;
        if (snap.bagPick)
        {
            for (u8 i = 0; i < snap.partyCount && i < 6; i++)
            {
                const BattlePartyMon &m = snap.party[i];
                const Rect r = { rowX, listY + i * 26, rowW, 24 };
                canvas.FillRoundRect(r, 9, Theme::SurfaceRaised);
                if (m.iconReady)
                {
                    UI::Icons::Lock();
                    if (const UI::PokeIcon *icon = UI::Icons::Find(m.icon))
                        UI::DrawPokeIconIn(canvas, *icon, Rect{ r.x + 2, r.y, 32, 24 });
                    UI::Icons::Unlock();
                }
                Theme::TextStyle nm;
                nm.size = Theme::TextSize::Small;
                nm.color = Theme::WindowText;
                Theme::DrawText(canvas, m.name, Rect{ r.x + 36, r.y, r.w - 42, 16 }, nm);
                Theme::DrawHpBar(canvas, Rect{ r.x + 36, r.y + 17, r.w - 100, 4 }, m.hp, m.maxHp);
                nm.align = Align::Right;
                nm.color = Rgb(0xB8, 0xC4, 0xD6);
                Theme::DrawText(canvas, Format("%u/%u", m.hp, m.maxHp), Rect{ r.Right() - 62, r.y + 9, 56, 15 }, nm);
            }
            if (menu.PickCursor() < snap.partyCount)
            {
                canvas.Tag(231, 90);
                Theme::DrawHighlightFrame(canvas, Inset(Rect{ rowX, listY + menu.PickCursor() * 26, rowW, 24 }, -2), 11);
            }
        }
        else
        {
            for (u8 row = 0; row < BattleMenu::BagRows; row++)
            {
                const u8 i = (u8)(menu.BagTop() + row);
                if (i >= snap.bagItemCount)
                    break;
                const BattleBagItem &item = snap.bagItems[i];
                const Rect r = { rowX, listY + row * 30, rowW, 28 };
                canvas.Group((u16)(20 + row));
                const u16 rowTag = (u16)(1600 + (i % 64) * 3);
                canvas.Tag(rowTag, 90);
                canvas.FillRoundRect(r, 10, Theme::SurfaceRaised);
                s32 textX = r.x + 10;
                // The ball sprite at the same left edge as other items' icons (at +16 it ran into the name).
                if (IsBallItem(item.id) && Theme::DrawBall(canvas, r.x + 6, r.y - 1, item.id))
                    textX += 26;
                else if (item.icon != nullptr && !item.icon->Empty())
                {
                    // The item's own icon: its 24 x 24 middle at full size (crisp pixels).
                    const UI::ImageView px{ item.icon->rgba.data(), item.icon->w, item.icon->h, item.icon->w * 4 };
                    const s32 cut = (item.icon->w - 24) / 2;
                    canvas.DrawImage(px, Rect{ cut, cut, 24, 24 }, Rect{ r.x + 6, r.y + 2, 24, 24 }, UI::ImageFilter::Nearest);
                    textX += 24;
                }
                canvas.Tag((u16)(rowTag + 1), 90);
                CompactText(canvas, item.name.empty() ? Format("Item %u", item.id) : item.name,
                            Rect{ textX, r.y + 6, r.Right() - 48 - textX, 15 }, Theme::WindowText);
                canvas.Tag((u16)(rowTag + 2), 90);
                CompactText(canvas, Format("\xC3\x97%u", item.count), Rect{ r.Right() - 48, r.y + 6, 42, 15 },
                            Rgb(0xB8, 0xC4, 0xD6), Align::Right);
                canvas.Group(0);
            }
            const u8 at = (u8)(menu.BagCursor() - menu.BagTop());
            if (menu.BagCursor() < snap.bagItemCount && at < BattleMenu::BagRows)
            {
                canvas.Tag(230, 90);
                Theme::DrawHighlightFrame(canvas, Inset(Rect{ rowX, listY + at * 30, rowW, 28 }, -2), 12);
            }
            if (snap.bagItemCount == 0)
                CompactText(canvas, "No items here", Rect{ area.x + 8, listY + 6, area.w - 16, 15 }, Theme::WindowText, Align::Center);
        }
        const Rect foot = { area.x + 6, area.Bottom() - Theme::PromptHeight - 5, area.w - 12, Theme::PromptHeight + 2 };
        // Under the rows: the highlighted item's description, down to the prompts' line unless
        // a note is up (A / B are the usual; the description is what's new here).
        const bool note = !Footer(menu).empty();
        const bool describe = !snap.bagPick && !snap.bagDescription.empty();
        if (describe)
        {
            const s32 top = listY + BattleMenu::BagRows * 30 + 2;
            canvas.FillRect(Rect{ area.x + 10, top - 1, area.w - 20, 1 }, Rgb(0xFF, 0xFF, 0xFF, 0x30));
            DrawBagDescription(canvas, Rect{ area.x + 10, top + 3, area.w - 20, (note ? foot.y : area.Bottom() - 4) - top - 3 },
                               snap.bagDescription, Rgb(0xD6, 0xDF, 0xEC));
        }
        if (!Notice(canvas, foot, Footer(menu)) && !describe)
            Prompts(canvas, foot.x, foot.y + 1, { { Theme::Button::A, snap.bagPick ? "Use on it" : "Use" }, { Theme::Button::B, "Back" } });
    }

    static void DrawBagPage(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        if (Theme::Modern(canvas) && menu.Layout() == BattleLayout::Bar)
        {
            DrawModernBagDock(canvas, menu, snap);
            return;
        }
        const Rect area = BagArea;
        const bool modern = Theme::Modern(canvas);
        if (modern)
            Theme::DrawSolidSurface(canvas, area, 12);
        else
        {
            canvas.FillRoundRect(area, 12, Rgb(0xFA, 0xB8, 0x13));
            canvas.StrokeRoundRect(area, 12, Theme::WindowLine, 2);
        }

        // Pocket tabs along the top; the open one is a window, the others
        // light pills.
        static const char *const shortNames[] = { "Rotom", "HP/PP", "Status", "Balls", "Battle" };
        const s32 tabW = (area.w - 16) / BattlePocketCount;
        const s32 want = menu.WantPocket();
        for (u8 p = 0; p < BattlePocketCount; p++)
        {
            const Rect tab = { area.x + 8 + p * tabW, area.y + 6, tabW - 4, 24 };
            const bool open = p == snap.bagPocket;
            if (modern)
            {
                // The open pocket is the gold tab; the others are glass.
                Theme::TextStyle label;
                label.size = Theme::TextSize::Small;
                label.align = Align::Center;
                label.color = open ? Theme::ListText : Theme::WindowText;
                if (open)
                    canvas.FillRoundRect(tab, 10, Theme::SunGold);
                else
                {
                    canvas.FillRoundRect(tab, 10, Theme::SurfaceRaised);
                    canvas.StrokeRoundRect(tab, 10, Theme::SurfaceEdge, 1);
                }
                Theme::DrawText(canvas, shortNames[p], Inset(tab, 2, 0, 2, 0), label);
            }
            else if (open)
            {
                Theme::DrawWindow(canvas, tab);
                Theme::DrawText(canvas, shortNames[p], Inset(tab, 2, 0, 2, 0), White(Theme::TextSize::Small, Align::Center));
            }
            else
            {
                Theme::DrawRowBackground(canvas, tab, Theme::RowKind::Option);
                Theme::TextStyle dark;
                dark.size = Theme::TextSize::Small;
                dark.align = Align::Center;
                dark.color = Theme::RowText(canvas);
                Theme::DrawText(canvas, shortNames[p], Inset(tab, 2, 0, 2, 2), dark);
            }
            if ((s32)p == want && !(modern && open))
                Theme::DrawHighlightFrame(canvas, tab, modern ? 10 : 6);
        }

        // The game's question while it asks for a Pokémon, else the pocket's
        // name.
        const Rect title = { area.x + 8, area.y + 34, area.w - 16, 20 };
        Theme::DrawWindow(canvas, title);
        Theme::DrawText(canvas, snap.bagPick ? std::string("Which Pok\xC3\xA9mon do you want to use this item on?")
                                             : std::string(BattlePocketName(snap.bagPocket)),
                        Inset(title, Theme::WindowPad, 0, Theme::WindowPad, 0), White(Theme::TextSize::Small));

        const s32 listY = title.Bottom() + 4;
        if (snap.bagPick)
        {
            // The party column, battle order (as the game's).
            for (u8 i = 0; i < snap.partyCount && i < 6; i++)
            {
                const BattlePartyMon &m = snap.party[i];
                const Rect r = { area.x + 8, listY + i * 24, area.w - 16, 22 };
                Theme::DrawRowBackground(canvas, r, Theme::RowKind::List);
                Theme::TextStyle text;
                text.color = Theme::RowText(canvas);
                Theme::DrawText(canvas, m.name, Rect{ r.x + Theme::RowTextInset, r.y + 1, 140, 19 }, text);
                text.size = Theme::TextSize::Small;
                Theme::DrawText(canvas, Format("Lv. %u", m.level), Rect{ r.x + 170, r.y + 2, 50, 17 }, text);
                Theme::DrawHpBar(canvas, Rect{ r.x + 222, r.y + 7, 70, 8 }, m.hp, m.maxHp);
                text.align = Align::Right;
                Theme::DrawText(canvas, Format("%u/%u", m.hp, m.maxHp), Rect{ r.x + 290, r.y + 2, r.w - 296, 17 }, text);
                if (i == menu.PickCursor())
                    Theme::DrawCursor(canvas, r.x + 14, r.y + 10);
            }
        }
        else
        {
            for (u8 row = 0; row < BattleMenu::BagRows; row++)
            {
                const u8 i = (u8)(menu.BagTop() + row);
                if (i >= snap.bagItemCount)
                    break;
                const BattleBagItem &item = snap.bagItems[i];
                const Rect r = { area.x + 8, listY + row * Theme::RowPitch, area.w - 16, Theme::RowHeight };
                Theme::DrawRowBackground(canvas, r, Theme::RowKind::List);
                s32 textX = r.x + Theme::RowTextInset;
                if (IsBallItem(item.id) && Theme::DrawBall(canvas, r.x + 22, r.y - 3, item.id))
                    textX += 34;
                Theme::TextStyle text;
                text.color = Theme::RowText(canvas);
                Theme::DrawText(canvas, item.name.empty() ? Format("Item %u", item.id) : item.name,
                                Rect{ textX, r.y + 2, r.Right() - 70 - textX, 19 }, text);
                text.align = Align::Right;
                Theme::DrawText(canvas, Format("\xC3\x97 %u", item.count), Rect{ r.Right() - 70, r.y + 2, 60, 19 }, text);
                if (i == menu.BagCursor())
                {
                    if (Theme::Modern(canvas))
                    {
                        canvas.Tag(230, 90);     // glides to the next row
                        Theme::DrawHighlightFrame(canvas, Inset(r, -2, -2, -2, 0), Theme::RowRadius + 2);
                    }
                    Theme::DrawCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
                }
            }
            if (snap.bagItemCount == 0)
                Theme::DrawText(canvas, "No items in this pocket", Rect{ area.x + 8, listY + 4, area.w - 16, 19 },
                                White(Theme::TextSize::Body, Align::Center));
            else if (!snap.bagDescription.empty())
            {
                const s32 top = listY + BattleMenu::BagRows * Theme::RowPitch + 2;
                // Down to the bottom edge: the prompts give way to it unless a note is up.
                const s32 bottom = Footer(menu).empty() ? area.Bottom() - 6 : area.Bottom() - Theme::PromptHeight - 8;
                const Rect box = { area.x + 8, top, area.w - 16, bottom - top };
                if (modern)
                    canvas.FillRoundRect(box, 8, Theme::SurfaceRaised);
                else
                    Theme::DrawWindow(canvas, box);
                DrawBagDescription(canvas, Inset(box, 8, 2, 8, 0), snap.bagDescription, Theme::WindowText);
            }
        }

        const Rect foot = { area.x + 8, area.Bottom() - Theme::PromptHeight - 6, area.w - 16, Theme::PromptHeight + 2 };
        const bool described = !snap.bagPick && snap.bagItemCount > 0 && !snap.bagDescription.empty();
        if (!Notice(canvas, foot, Footer(menu)) && !described)
        {
            if (snap.bagPick)
                Prompts(canvas, foot.x, foot.y + 1, { { Theme::Button::A, "Use on it" }, { Theme::Button::B, "Back" } });
            else
                Prompts(canvas, foot.x, foot.y + 1, { { Theme::Button::A, "Use" }, { Theme::Button::B, "Back" },
                                                      { Theme::Button::L, "" }, { Theme::Button::R, "Pocket" } });
        }
    }

    // --- The battle's question ---

    static void DrawQuestion(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &)
    {
        const Rect area = QuestionArea;
        Theme::DrawWindow(canvas, area);
        const Rect head = { area.x, area.y + 2, area.w, 26 };
        Theme::DrawText(canvas, "Use next Pok\xC3\xA9mon?", Inset(head, Theme::WindowPad, 2, Theme::WindowPad, 2), White());
        static const char *const entries[] = { "Use Next Pok\xC3\xA9mon", "Run" };
        for (u8 i = 0; i < 2; i++)
            Theme::DrawRow(canvas, Rect{ area.x + 8, head.Bottom() + 4 + i * 32, area.w - 16, Theme::OptionHeight + 2 },
                           Theme::RowKind::Option, entries[i], i == menu.Cursor());
        const Rect foot = { area.x + 4, area.Bottom() - Theme::PromptHeight - 6, area.w - 8, Theme::PromptHeight + 2 };
        if (!Notice(canvas, foot, Footer(menu)))
            Prompts(canvas, area.x + 8, foot.y + 1, { { Theme::Button::A, "Choose" } });
    }

    // --- The target choice ---

    static const char *TargetTitle(const BattleMenu &menu, const BattleSnapshot &snap)
    {
        if (SelfOnlyTarget(menu.MoveTarget()))
            return "Confirm move";
        return menu.Spread() || snap.spread ? "Confirm spread move" : "Choose a target";
    }

    static void DrawModernTarget(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = ModernTargetArea;
        Theme::DrawSolidSurface(canvas, area, 14);
        CompactText(canvas, TargetTitle(menu, snap),
                    Rect{ area.x + 12, area.y + 6, area.w - 24, 16 }, Theme::WindowText);
        const s32 cellW = (area.w - 20) / 2, cellH = 30;
        Rect cells[TargetCount];
        for (u8 i = 0; i < TargetCount; i++)
            cells[i] = Rect{ area.x + 8 + (i % 2) * (cellW + 4), area.y + 26 + (i / 2) * (cellH + 4), cellW, cellH };
        // A spread move (Razor Leaf, Earthquake) hits every Pokemon it can target: all of them
        // light up, as on the game's own buttons, not only the one under the cursor (deptthepro,
        // Windows beta.15: one foe gold, the other only outlined).
        const bool spread = menu.Spread() || snap.spread;
        const auto lit = [&](u8 i) {
            return TargetSelectable(snap.targets[i], menu.MoveTarget()) && (spread || i == menu.Cursor());
        };
        for (u8 i = 0; i < TargetCount; i++)
        {
            const TargetSlot &slot = snap.targets[i];
            const bool selectable = TargetSelectable(slot, menu.MoveTarget());
            if (!lit(i))
            {
                canvas.FillRoundRect(cells[i], 10, selectable ? Theme::SurfaceRaised : Rgb(0x1B, 0x2C, 0x47, 0x70));
                canvas.StrokeRoundRect(cells[i], 10, slot.foe ? Rgb(0xFF, 0x5A, 0x5F, 0x90) : Theme::SurfaceEdge, 1);
            }
        }
        for (u8 i = 0; i < TargetCount; i++)
            if (lit(i))
                Highlight(canvas, cells[i], 10, Theme::SunGold, 220);
        for (u8 i = 0; i < TargetCount; i++)
        {
            const TargetSlot &slot = snap.targets[i];
            const bool selectable = TargetSelectable(slot, menu.MoveTarget());
            const bool on = lit(i);
            const std::string label = slot.name.empty() ? (slot.live ? TargetLabel(i) : "Empty") : slot.name;
            const bool showLevel = selectable && slot.level > 0;
            CompactText(canvas, label, Rect{ cells[i].x + 4, cells[i].y + (showLevel ? 2 : selectable ? 7 : 3), cells[i].w - 8, 15 },
                        on ? Theme::OptionText : selectable ? Theme::WindowText : Rgb(0x7A, 0x88, 0x9C), Align::Center);
            if (showLevel)
            {
                // As the game's own target buttons: how well the chosen move hits this one
                // (by the type chart), after the level.
                const u8 m = menu.LastMove();
                const bool damaging = m < snap.moveCount && snap.moves[m].category != 0 && snap.moves[m].type < 18;
                // Allies too: the game rates a move on its partner ("Not very effective").
                const u8 effect = damaging ? TypeEffect(snap.moves[m].type, slot.types) : 1;
                // In place of the level, as the game's own buttons (which show no level).
                if (effect == 1)
                    CompactText(canvas, Format("Lv.%u", (unsigned)slot.level), Rect{ cells[i].x + 4, cells[i].y + 16, cells[i].w - 8, 12 },
                                on ? Rgb(0x0E, 0x1B, 0x2E) : Rgb(0xB8, 0xC4, 0xD6), Align::Center);
                else
                {
                    Theme::TextStyle e = White(Theme::TextSize::Small, Align::Center);
                    e.color = on ? Rgb(0x0E, 0x1B, 0x2E) : effect == 2 ? Rgb(0x9C, 0xE0, 0x7A) : Rgb(0xFF, 0x9A, 0x8A);
                    e.outline = on ? Rgb(0, 0, 0, 0) : Theme::WindowLine;
                    e.fit = true;      // shrunk by the host to the card ("Not very effective")
                    Theme::DrawText(canvas, effect == 2 ? "Super effective" : effect == 3 ? "Not very effective" : "No effect",
                                    Rect{ cells[i].x + 4, cells[i].y + 15, cells[i].w - 8, 13 }, e);
                }
            }
            if (!selectable)
                CompactText(canvas, slot.self ? "You" : "-", Rect{ cells[i].x + 4, cells[i].y + 16, cells[i].w - 8, 12 },
                            Rgb(0x7A, 0x88, 0x9C), Align::Center);
        }
        const Rect foot = { area.x + 8, area.Bottom() - Theme::PromptHeight - 4, area.w - 16, Theme::PromptHeight };
        if (!Notice(canvas, foot, Footer(menu)))
            Prompts(canvas, foot.x, foot.y, { { Theme::Button::A, "Choose" }, { Theme::Button::B, "Back" } });
    }

    static void DrawTarget(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        if (Theme::Modern(canvas) && menu.Layout() == BattleLayout::Bar)
        {
            DrawModernTarget(canvas, menu, snap);
            return;
        }
        const Rect area = MovesArea;
        Theme::DrawWindow(canvas, area);
        const Rect head = { area.x, area.y + 2, area.w, 26 };
        Theme::DrawText(canvas, TargetTitle(menu, snap), Inset(head, Theme::WindowPad, 2, Theme::WindowPad, 2), White());
        Theme::DrawText(canvas, "As on the bottom screen (" + Theme::FormatPromptText(snap.panelKey) + ")",
                        Rect{ area.x + Theme::WindowPad, head.Bottom(), area.w - 2 * Theme::WindowPad, 16 },
                        White(Theme::TextSize::Small));
        const s32 cellW = (area.w - 24) / 2;
        for (u8 i = 0; i < TargetCount; i++)
        {
            const Rect cell = { area.x + 8 + (i % 2) * (cellW + 8), head.Bottom() + 22 + (i / 2) * 56, cellW, 48 };
            const TargetSlot &slot = snap.targets[i];
            const bool selectable = TargetSelectable(slot, menu.MoveTarget());
            const std::string label = slot.name.empty() ? (slot.live ? TargetLabel(i) : "Empty") : slot.name;
            if (selectable)
                Theme::DrawRowBackground(canvas, cell, Theme::RowKind::Option);
            else {
                canvas.FillRoundRect(cell, Theme::RowRadius, Rgb(48, 48, 48));
                canvas.FillRoundRect(Inset(cell, 2), Theme::RowRadius - 2, Rgb(112, 112, 112));
            }
            // Row's standard 28px text insets reserve a cursor in every plate.
            // Here the cursor sits above the name, leaving the real width usable.
            CompactText(canvas, label, Rect{cell.x + 4, cell.y + 12, cell.w - 8, Theme::UsingGameFont() ? 16 : 12},
                        selectable ? Theme::RowText(canvas) : Rgb(192, 192, 192), Align::Center);
            if (selectable && i == menu.Cursor())
                Theme::DrawCursor(canvas, cell.x + 14, cell.y + 8);
            if (!selectable)
                CompactText(canvas, slot.self ? "Self" : "Unavailable",
                            Rect{cell.x + 4, cell.y + 30, cell.w - 8, 8}, Rgb(192, 192, 192), Align::Center);
        }
        const Rect foot = { area.x + 4, area.Bottom() - Theme::PromptHeight - 6, area.w - 8, Theme::PromptHeight + 2 };
        if (!Notice(canvas, foot, Footer(menu)))
            Prompts(canvas, foot.x, foot.y + 1, { { Theme::Button::A, "Choose" }, { Theme::Button::B, "Back" } });
    }

    Rect BattleInfoArea(BattleLayout layout)
    {
        (void)layout;
        return Rect{8, 40, 154, 112};
    }
    std::string BattleInfoKey(const BattleSnapshot &snap)
    {
        return snap.foeInfo.name + "|" + BattlerTypesText(snap.foeInfo.types) + "|"
            + StatStagesText(snap.foeInfo.stages) + "|" + StatStagesText(snap.playerInfo.stages)
            + (snap.foeInfo.caught ? "|caught" : "");
    }
    void DrawBattleInfo(Canvas &canvas, const BattleSnapshot &snap, BattleLayout layout)
    {
        const Rect area = BattleInfoArea(layout);
        UI::TextStyle style;
        style.font = Font::Small;
        style.color = Theme::WindowText;
        const std::string lines[] = {
            BattlerTypesText(snap.foeInfo.types) + (snap.foeInfo.caught && !Theme::Modern(canvas) ? " [Caught]" : ""),
            StatStagesText(snap.foeInfo.stages),
            StatStagesText(snap.playerInfo.stages).empty() ? "" : "You: " + StatStagesText(snap.playerInfo.stages)
        };
        // Stars Deluxe: the window is only as tall as what it says, so an
        // ordinary foe (name and types) leaves the battle scene visible.
        std::vector<std::vector<std::string>> wrapped;
        s32 height = 18;
        for (const std::string &text : lines) {
            if (text.empty()) continue;
            wrapped.push_back(WrapText(text, area.w - 12, style));
            height += (s32)wrapped.back().size() * 10 + 3;
        }
        height += 3;
        if (height > area.h) height = area.h;
        const Rect window = { area.x, area.y, area.w, height };
        Theme::DrawWindow(canvas, window);
        if (Theme::Modern(canvas))
        {
            // Name in gold as the heading; a caught mark as a small ball-coloured dot.
            CompactText(canvas, snap.foeInfo.name, Rect{window.x + 8, window.y + 3, window.w - 28, 14}, Theme::SunGold);
            if (snap.foeInfo.caught)
            {
                canvas.FillRoundRect(Rect{ window.Right() - 16, window.y + 6, 8, 8 }, 4, Theme::Coral);
                canvas.FillRect(Rect{ window.Right() - 16, window.y + 9, 8, 2 }, Theme::WindowText);
            }
        }
        else
        CompactText(canvas, "Foe: " + snap.foeInfo.name, Rect{window.x + 6, window.y + 4, window.w - 12, 12}, Theme::WindowText);
        s32 y = window.y + 18;
        for (const std::vector<std::string> &block : wrapped) {
            for (const std::string &line : block) {
                if (y + 10 > window.Bottom() - 4) return;
                UI::DrawText(canvas, line, Rect{window.x + 6, y, window.w - 12, 10}, style);
                y += 10;
            }
            y += 3;
        }
    }

    // --- Helpers for the game's own screens ---

    static void DrawGame(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        const Rect area = menu.Area();
        if (area.y == GameStripArea.y && area.h == GameStripArea.h)
        {
            Theme::DrawWindow(canvas, area);
            CompactText(canvas, Theme::FormatPromptText("Choose below: D-pad, A, B"),
                        Inset(area, 6, 3, 6, 3), Theme::WindowText, Align::Center);
            return;
        }
        Theme::DrawWindow(canvas, area);
        Stack body(Inset(area, Theme::WindowPad, 4, Theme::WindowPad, 4), Stack::Column, 0);
        const Rect title = body.Next(19);
        const Rect line = body.Next(19);
        const Rect hint1 = body.Next(15);
        const Rect hint2 = body.Next(15);
        Theme::TextStyle accent = White();
        accent.color = Theme::Accent(canvas);
        const Theme::TextStyle small = White(Theme::TextSize::Small);
        if (snap.afterCatch)
        {
            Theme::DrawText(canvas, "Caught!", title, White());
            // A new species gets its Pokédex page first; then the nickname
            // question, where A opens a keyboard on the bottom screen.
            Theme::DrawText(canvas, Theme::FormatPromptText("B: next, no nickname"), line, accent);
            Theme::DrawText(canvas, Theme::FormatPromptText("Nickname? A: yes (keyboard below)"), hint1, small);
            Theme::DrawText(canvas, Theme::FormatPromptText(snap.panelKey) + ": show the bottom screen", hint2, small);
        }
        else if (menu.Prompt() && Theme::Modern(canvas) && !snap.promptText.empty())
        {
            // The game's own question, in its words; its answers are in the list below.
            Theme::TextStyle q = White();
            q.fit = true;
            const std::vector<std::string> rows = Theme::WrapText(snap.promptText, area.w - 2 * Theme::WindowPad, Theme::TextSize::Body, 3);
            Theme::DrawText(canvas, rows.size() > 0 ? rows[0] : "", title, q);
            if (rows.size() > 1) Theme::DrawText(canvas, rows[1] + (rows.size() > 2 ? " " + rows[2] : ""), line, q);
            Theme::DrawText(canvas, Theme::FormatPromptText("Up/Down + A: choose"), hint2, small);
        }
        else if (menu.Prompt())
        {
            Theme::DrawText(canvas, "The game asks", title, White());
            Theme::DrawText(canvas, "The choices are below", line, accent);
            Theme::DrawText(canvas, Theme::FormatPromptText("Up/Down + A: choose   B: back"), hint1, small);
            Theme::DrawText(canvas, Theme::FormatPromptText(snap.panelKey) + ": show the bottom screen", hint2, small);
        }
        else
        {
            Theme::DrawText(canvas, "Game screen", title, White());
            Theme::DrawText(canvas, "Buttons go to the game", line, accent);
            Theme::DrawText(canvas, Theme::FormatPromptText("D-pad: move   A: choose   B: back"), hint1, small);
            Theme::DrawText(canvas, Theme::FormatPromptText(snap.panelKey) + ": show the bottom screen", hint2, small);
        }
    }

    Rect BattleMenu::Area(void) const
    {
        switch (ViewPage())
        {
        case BattlePage::Command:  return m_layout == BattleLayout::Bar && UI::Record::HostActive() ? ModernCommandArea
                                        : m_layout == BattleLayout::Bar ? BarCommandArea
                                        : m_layout == BattleLayout::Rail ? RailCommandArea : CommandArea;
        // The move info card (L) is taller, growing upward, so a move's whole description fits.
        case BattlePage::Moves:    return m_layout == BattleLayout::Bar && UI::Record::HostActive()
                                        ? (m_description ? Rect{ ModernMovesArea.x, ModernMovesArea.Bottom() - 172, ModernMovesArea.w, 172 }
                                                         : ModernMovesArea)
                                        : m_layout == BattleLayout::Bar ? BarMovesArea
                                        : m_layout == BattleLayout::Rail ? RailMovesArea : MovesArea;
        // Docked in battle: the dock and the switch pop-out only, so the host doesn't dim the
        // battlefield as it does behind full-screen menus.
        case BattlePage::Party:    return UI::Record::HostActive() && m_layout == BattleLayout::Bar
                                        ? Rect{ PartyDock.x - 124, PartyDock.y, PartyDock.Right() - (PartyDock.x - 124), PartyDock.h }
                                        : PartyArea;
        case BattlePage::Bag:      return UI::Record::HostActive() && m_layout == BattleLayout::Bar ? BagDock : BagArea;
        case BattlePage::Question: return QuestionArea;
        case BattlePage::Target:   return m_layout == BattleLayout::Bar && UI::Record::HostActive() ? ModernTargetArea : MovesArea;
        case BattlePage::Game:     return m_afterCatch || Prompt() ? CatchArea
                                        : UI::Record::HostActive() ? GameStripArea : GameArea;
        default:                   return Rect{ 0, 0, 0, 0 };
        }
    }

    s32 BattleMenu::Radius(void) const
    {
        return ViewPage() == BattlePage::Party ? PartyRadius : ViewPage() == BattlePage::Bag ? 12 : Theme::WindowRadius;
    }

    static void DrawBattlerMarkers(Canvas &canvas, const BattleMenu &menu, const BattleSnapshot &snap)
    {
        if (!menu.Note().empty()) return; // never draw over a refusal/status note
        const Rect area = menu.Area();
        const s32 y = menu.Layout() == BattleLayout::Bar ? 187 : area.Bottom() - 17;
        s32 x = area.Right() - 94;
        for (u8 side = 0; side < 2; side++, x += 44)
        {
            const bool shiny = side == 0 ? snap.activeShiny : snap.foeShiny;
            const bool ha = side == 0 ? snap.activeHiddenAbility : snap.foeHiddenAbility;
            if (!shiny && !ha) continue;
            CompactText(canvas, side == 0 ? "P" : "F", Rect{ x, y, 8, 10 }, Theme::WindowText);
            if (shiny) Theme::DrawShiny(canvas, x + 9, y);
            if (ha)
            {
                const Rect pill = { x + 22, y, 20, 10 };
                canvas.FillRoundRect(pill, 3, Theme::AccentText);
                CompactText(canvas, "HA", pill, Theme::WindowLine, Align::Center);
            }
        }
    }

    void BattleMenu::Draw(Canvas &canvas, const BattleSnapshot &snap) const
    {
        if (m_page == BattlePage::Moves && m_description && Theme::Modern(canvas))
        {
            // Stars Deluxe: the move's card, right of the player's plate, in the theme font;
            // the game's line breaks are dropped and the text rewrapped to the card.
            const MoveRow empty;
            const MoveRow &row = m_cursor < snap.moveCount && m_cursor < 4 ? snap.moves[m_cursor] : empty;
            const Rect a = Area();
            const Rect card = { std::max<s32>(a.x, 216), a.y, a.Right() - std::max<s32>(a.x, 216), a.h };
            Theme::DrawSolidSurface(canvas, card, 14);
            const s32 x = card.x + 12, w = card.w - 24;
            const u8 type = row.type < Theme::TypeCount ? row.type : 0;
            Theme::TextStyle title;
            title.color = Theme::WindowText;
            Theme::DrawText(canvas, row.name, Rect{ x, card.y + 6, w - 64, 20 }, title);
            Theme::DrawTypePlate(canvas, Rect{ card.Right() - 70, card.y + 8, 58, 16 }, type,
                                 Theme::Upper(row.typeName.empty() ? TypeName(type) : row.typeName));
            Theme::TextStyle info;
            info.size = Theme::TextSize::Small;
            info.color = Theme::SunGold;
            Theme::DrawText(canvas, std::string(BattleCategoryName(row.category)) + "  " + MoveDetailsText(row),
                            Rect{ x, card.y + 28, w, 16 }, info);
            std::string text = row.description.empty() ? std::string("Description unavailable") : row.description;
            for (char &c : text) if (c == '\n' || c == '\r') c = ' ';
            Theme::TextStyle body;
            body.size = Theme::TextSize::Small;
            body.color = Theme::WindowText;
            const s32 top = card.y + 50, bottom = card.Bottom() - 28;
            const s32 room = std::max<s32>(1, (bottom - top) / 15);
            std::vector<std::string> lines = Theme::WrapText(text, w, Theme::TextSize::Small, 16);
            if ((s32)lines.size() > room)
            {
                // Still longer than the card: end the last line that fits with an ellipsis.
                lines.resize(room);
                std::string &last = lines.back();
                while (!last.empty() && Theme::MeasureText(last + "...", Theme::TextSize::Small) > w)
                    last.pop_back();
                last += "...";
            }
            for (size_t i = 0; i < lines.size(); i++)
                Theme::DrawText(canvas, lines[i], Rect{ x, top + (s32)i * 15, w, 16 }, body);
            s32 px = x;
            const s32 py = card.Bottom() - 24;
            px += Theme::DrawButtonPrompt(canvas, px, py, Theme::Button::L, "Close") + 4;
            Theme::TextStyle hint;
            hint.size = Theme::TextSize::Small;
            hint.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            Theme::DrawText(canvas, "\xE2\x86\x91\xE2\x86\x93 Next move", Rect{ px + 4, py + 2, 120, 16 }, hint);
            return;
        }
        if (m_page == BattlePage::Moves && m_description)
        {
            Theme::DrawWindow(canvas, Area());
            const MoveRow empty;
            const MoveRow &row = m_cursor < snap.moveCount && m_cursor < 4 ? snap.moves[m_cursor] : empty;
            const Rect body = BattleDescriptionArea(m_layout);
            CompactText(canvas, row.name, Rect{ body.x, Area().y + 5, body.w, 16 }, Theme::WindowText);
            UI::TextStyle text;
            text.font = Font::Small;
            text.color = Theme::WindowText;
            const auto lines = WrapText(row.description.empty() ? "Description unavailable" : row.description, body.w, text);
            const s32 pitch = LineHeight(text) + 2;
            for (size_t i = 0; i < lines.size() && (s32)(i + 1) * pitch <= body.h; i++)
                UI::DrawText(canvas, lines[i], Rect{ body.x, body.y + (s32)i * pitch, body.w, pitch }, text);
            CompactText(canvas, Theme::FormatPromptText("L/B Close  Up/Down Move"), Rect{ body.x, Area().Bottom() - 20, body.w, 14 }, Theme::WindowText);
            return;
        }
        switch (ViewPage())
        {
        case BattlePage::Command:
            if (m_layout == BattleLayout::Classic) DrawCommand(canvas, *this, snap);
            else DrawNewCommand(canvas, *this, snap);
            // With the host drawing, shiny and Hidden Ability are on the battlers' plates
            // (the markers here sat beside "Bag" and read as part of it).
            if (!(UI::Record::HostActive() && m_layout == BattleLayout::Bar))
                DrawBattlerMarkers(canvas, *this, snap);
            break;
        case BattlePage::Moves:
            if (m_layout == BattleLayout::Classic) DrawMoves(canvas, *this, snap);
            else DrawNewMoves(canvas, *this, snap);
            break;
        case BattlePage::Party:    DrawPartyPage(canvas, *this, snap); break;
        case BattlePage::Bag:
            if (Peeking())
            {
                // Drawn before the game's Bag is open: as it was last time.
                static BattleSnapshot cached;
                cached = snap;
                cached.bagPocket = m_bagCachePocket;
                cached.bagItemCount = m_bagCacheCount;
                cached.bagItemPage = false;
                cached.bagPick = false;
                for (u8 i = 0; i < m_bagCacheCount && i < 64; i++)
                    cached.bagItems[i] = m_bagCacheItems[i];
                DrawBagPage(canvas, *this, cached);
            }
            else
                DrawBagPage(canvas, *this, snap);
            break;
        case BattlePage::Question: DrawQuestion(canvas, *this, snap); break;
        case BattlePage::Target:   DrawTarget(canvas, *this, snap); break;
        case BattlePage::Game:     DrawGame(canvas, *this, snap); break;
        default: break;
        }
    }

    std::string BattleMenu::DrawKey(const BattleSnapshot &snap) const
    {
        std::string key = Format("%u %u", (unsigned)ViewPage(), Cursor()) + (Pending() ? "p" : "") + "|" + m_note + "|"
                          + m_busyText;
        key += Format("|layout %u", (unsigned)m_layout) + (m_description ? "|description" : "");
        key += Format("|markers %u %u", snap.activeShiny, snap.activeHiddenAbility)
               + Format(" %u %u", snap.foeShiny, snap.foeHiddenAbility);
        switch (ViewPage())
        {
        case BattlePage::Command:
            key += "|" + snap.activeName + BattleInfoKey(snap) + Format("|kind %u", (unsigned)snap.kind);
            break;
        case BattlePage::Moves:
            key += Format("|power %u %u", (unsigned)snap.power, (unsigned)m_power)
                   + Format(" %u %u", m_powerSent, snap.zSlots) + Format(" %u", m_zMode);
            for (u8 i = 0; i < snap.moveCount; i++)
            {
                const MoveRow &row = snap.moves[i];
                key += "|" + row.name + row.typeName + row.description + Format(" %u %u", row.move, row.type)
                       + Format(" %u %u", row.effect, row.pp) + Format(" %u", row.maxPp)
                       + Format(" %u %u", row.power, row.accuracy) + Format(" %u", row.category);
            }
            break;
        case BattlePage::Party:
        case BattlePage::Bag:
            key += Format("|%u %u", m_popup ? 1u + m_popupCursor : 0u, m_forced ? 1u : 0u)
                   + Format(" %u %u", m_bagCursor, m_bagTop) + Format(" %u %u", (unsigned)(m_wantPocket + 1), m_pickCursor)
                   + Format(" %u %u", snap.bagPocket, snap.bagPick ? 1u : 0u);
            for (u8 i = 0; i < snap.partyCount; i++)
            {
                const BattlePartyMon &m = snap.party[i];
                key += "|" + m.name + m.item + Format(" %u %u", m.level, m.hp) + Format(" %u %u", m.maxHp, m.status)
                       + Format(" %u %u", m.shiny, m.hiddenAbility);
            }
            if (m_page == BattlePage::Bag)
                for (u8 i = 0; i < snap.bagItemCount; i++)
                    key += "|" + snap.bagItems[i].name + Format(" %u %u", snap.bagItems[i].id, snap.bagItems[i].count)
                           + (snap.bagItems[i].icon != nullptr ? " i" : "");
            if (m_page == BattlePage::Bag)
                key += "|d" + snap.bagDescription;
            break;
        case BattlePage::Target:
            key += m_spread || snap.spread ? "|spread" : "|single";
            for (const TargetSlot &slot : snap.targets)
                key += "|" + slot.name + Format(" %u %u", slot.live, TargetSelectable(slot, m_moveTarget)) + Format(" %u", slot.self);
            break;
        case BattlePage::Game:
            key += (m_afterCatch ? "c" : "") + Format("|%u %u", (unsigned)snap.menu, Prompt() ? 1u : 0u) + snap.panelKey;
            break;
        default:
            break;
        }
        return key;
    }
}
}
