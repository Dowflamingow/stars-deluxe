#include "Screens/BoxesGrid.hpp"
#include <algorithm>
#include "UI/Record.hpp"

#include <cstdio>
#include <vector>

#include "UI/GameAssets.hpp"
#include "UI/Layout.hpp"
#include "UI/PokeIcons.hpp"
#include "UI/Text.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using UI::Rgb;

    const char *BoxesSlotButton(u32 cursor)
    {
        static const std::vector<std::string> names = []
        {
            std::vector<std::string> list;
            char buf[32];
            for (u32 i = 0; i < BoxSlots + BoxPartySlots; i++)
            {
                if (i < BoxSlots)
                    std::snprintf(buf, sizeof(buf), "box.slot_%u", (unsigned)i);
                else
                    std::snprintf(buf, sizeof(buf), "box.party_%u", (unsigned)(i - BoxSlots));
                list.push_back(buf);
            }
            return list;
        }();
        return cursor < names.size() ? names[cursor].c_str() : nullptr;
    }

    // Action names and summaries must outlive the definitions, so all are
    // made once.
    struct BoxesActions
    {
        std::vector<std::string> names, summaries;
        std::vector<ActionDef> pick, drop, turn, menu, fastTurn;

        BoxesActions(void)
        {
            const u32 count = BoxSlots + BoxPartySlots;
            names.reserve(3 * count + 4);   // actions keep c_str() pointers: never reallocate
            summaries.reserve(3 * count + 4);
            const ActionCond idle = InScene(SceneBox).With(WorldBoxIdle);
            const ActionCond modal = InScene(SceneBox).With(WorldBoxModal);
            const ActionCond carrying = InScene(SceneBox).With(WorldBoxCarrying);
            char buf[64];

            for (u32 i = 0; i < count; i++)
            {
                const char *slot = BoxesSlotButton(i);
                std::snprintf(buf, sizeof(buf), "box-pick-%u", (unsigned)i);
                names.push_back(buf);
                summaries.push_back(std::string("Box: tap ") + slot + ", tap box_menu.move");
                // The slot menu slides in (~10 frames) before Move takes a tap.
                pick.push_back({ names.back().c_str(), summaries.back().c_str(), idle, {
                    StepTap(slot),
                    StepWaitFor(modal, 45).Retry(0, 1),
                    StepWait(10),
                    StepTap("box_menu.move"),
                    StepWaitFor(carrying, 60).Retry(3, 1),
                } });
            }
            for (u32 i = 0; i < count; i++)
            {
                const char *slot = BoxesSlotButton(i);
                std::snprintf(buf, sizeof(buf), "box-menu-%u", (unsigned)i);
                names.push_back(buf);
                summaries.push_back(std::string("Box: tap ") + slot + ", leave its menu up");
                menu.push_back({ names.back().c_str(), summaries.back().c_str(), idle, {
                    StepTap(slot),
                    StepWaitFor(modal, 45).Retry(0, 1),
                } });
            }
            for (u32 i = 0; i < count; i++)
            {
                const char *slot = BoxesSlotButton(i);
                std::snprintf(buf, sizeof(buf), "box-drop-%u", (unsigned)i);
                names.push_back(buf);
                summaries.push_back(std::string("Box: holding a Pokémon, tap ") + slot);
                // No re-tap: if the game refuses the drop it shows a message,
                // and a second tap would land on that. Done once nothing is carried: put down
                // (idle), or refused with a message up (modal; "You need to keep a healthy
                // Pokemon!"), which is the player's to read and close.
                drop.push_back({ names.back().c_str(), summaries.back().c_str(), carrying, {
                    StepTap(slot),
                    StepWaitFor(InScene(SceneBox).Without(WorldBoxCarrying), 90),
                } });
            }
            for (int next = 0; next < 2; next++)
            {
                names.push_back(next ? "box-next" : "box-prev");
                summaries.push_back(next ? "Box: tap box.next_box" : "Box: tap box.prev_box");
                turn.push_back({ names.back().c_str(), summaries.back().c_str(), InScene(SceneBox), {
                    StepTap(next ? "box.next_box" : "box.prev_box"),
                    StepWait(20),
                } });
            }
            // The box picker's jumps: the same tap without the long wait (the picker checks the
            // tray itself after each one).
            for (int next = 0; next < 2; next++)
            {
                names.push_back(next ? "box-next-fast" : "box-prev-fast");
                summaries.push_back(next ? "Box: tap box.next_box (jump)" : "Box: tap box.prev_box (jump)");
                fastTurn.push_back({ names.back().c_str(), summaries.back().c_str(), InScene(SceneBox), {
                    StepTap(next ? "box.next_box" : "box.prev_box"),
                    StepWait(4),
                } });
            }
        }
    };

    static const BoxesActions &TheActions(void)
    {
        static const BoxesActions actions;
        return actions;
    }

    const ActionDef &BoxesPickAction(u32 cursor)
    {
        const std::vector<ActionDef> &list = TheActions().pick;
        return list[cursor < list.size() ? cursor : 0];
    }

    const ActionDef &BoxesDropAction(u32 cursor)
    {
        const std::vector<ActionDef> &list = TheActions().drop;
        return list[cursor < list.size() ? cursor : 0];
    }

    const ActionDef &BoxesMenuAction(u32 cursor)
    {
        const std::vector<ActionDef> &list = TheActions().menu;
        return list[cursor < list.size() ? cursor : 0];
    }

    const ActionDef &BoxesTurnAction(bool next)
    {
        return TheActions().turn[next ? 1 : 0];
    }

    const ActionDef &BoxesJumpAction(bool next)
    {
        return TheActions().fastTurn[next ? 1 : 0];
    }

    BoxesCommand BoxesCommandFor(u32 key, BoxMode mode, u32 cursor, bool occupied)
    {
        if (mode != BoxMode::Idle && mode != BoxMode::Carrying)
            return BoxesCommand::None;
        const bool slot = BoxesSlotButton(cursor) != nullptr;
        if (key == BoxesKeyY)
            return BoxesCommand::Details;
        if (key == BoxesKeyX && slot && occupied && mode == BoxMode::Idle)
            return BoxesCommand::Menu;
        if (key == BoxesKeyL)
            return BoxesCommand::PrevBox;
        if (key == BoxesKeyR)
            return BoxesCommand::NextBox;
        if (key == BoxesKeyA && slot)
        {
            if (mode == BoxMode::Carrying)
                return BoxesCommand::Drop;
            if (occupied)
                return BoxesCommand::Pick;
        }
        return BoxesCommand::None;
    }

    // --- Drawing ---

    namespace Theme = UI::Theme;

    // Measured on the game's Box screen (bottom screen, docs/BOXES.md).
    static constexpr UI::Color FrameLine  = Rgb(0x10, 0x22, 0x0E);   // dark line around the wallpaper
    static constexpr UI::Color GrassTop   = Rgb(0x52, 0xAD, 0x4A);   // grass wallpaper, top to bottom
    static constexpr UI::Color GrassBot   = Rgb(0x37, 0x8A, 0x2F);
    static constexpr UI::Color GrassTuft  = Rgb(0x61, 0xB8, 0x58);
    static constexpr UI::Color TabRim     = Rgb(0xCC, 0xDD, 0xFF);   // box name tab: pale rim, slate line,
    static constexpr UI::Color TabLine    = Rgb(0x33, 0x55, 0x77);   // the wallpaper's picture inside
    static constexpr UI::Color TabTop     = Rgb(0x77, 0xBB, 0x99);
    static constexpr UI::Color TabBot     = Rgb(0x4E, 0x82, 0x60);
    static constexpr UI::Color ArrowBlue  = Rgb(0x11, 0x99, 0xFF);
    static constexpr UI::Color ArrowDark  = Rgb(0x00, 0x66, 0xCC);
    static constexpr UI::Color PartyPanel = Rgb(0x20, 0x83, 0x18);   // the party's dark green panel
    // Ours (the game shows Pokémon icons on the bare wallpaper).
    static constexpr UI::Color MonPlate   = Rgb(0x10, 0x40, 0x10, 0x8C);
    static constexpr UI::Color EmptyLine  = Rgb(0xFF, 0xFF, 0xFF, 0x46);
    static constexpr UI::Color DimText    = Rgb(0xB0, 0xC8, 0xAC);
    static constexpr UI::Color White      = Rgb(0xFF, 0xFF, 0xFF);

    // Inside BoxesArea: header (< box name >, the cursor's Pokémon), 5 rows
    // of 6 slots, the party as one row of 6 list rows (the game's cursor
    // order: 30, 31, ... 35), the button prompts.
    static const int CellW = 60, CellH = 25, Gap = 2;
    static const int GridX = BoxesArea.x + 6;
    static const int GridW = (int)BoxColumns * (CellW + Gap) - Gap;
    static const int HeaderY = BoxesArea.y + 5, HeaderH = 24;
    static const int GridY = HeaderY + HeaderH + 5;
    static const int PartyGap = 8, PartyH = Theme::RowHeight;
    static const int ArrowW = 16;
    static const int TabW = 170;
    // Where a box icon sits in its cell: its left edge (the pictures have
    // about 9 clear columns on the left), how far its bottom reaches below
    // the cell (their feet are on row 28 of 30), the name line above it.
    static const int IconX = -6, IconDrop = 2, NameH = 13;

    UI::Rect BoxesCellRect(u32 index)
    {
        if (index < BoxSlots)
            return UI::Rect{ GridX + (int)(index % BoxColumns) * (CellW + Gap),
                             GridY + (int)(index / BoxColumns) * (CellH + Gap), CellW, CellH };
        if (index < BoxSlots + BoxPartySlots)
            return UI::Rect{ GridX + (int)(index - BoxSlots) * (CellW + Gap),
                             GridY + (int)BoxRows * (CellH + Gap) - Gap + PartyGap, CellW, PartyH };
        // The box name tab, between the arrows.
        return UI::Rect{ GridX + ArrowW + 4, HeaderY, TabW, HeaderH };
    }

    static UI::Rect FooterRect(void)
    {
        const UI::Rect party = BoxesCellRect(BoxSlots);
        return UI::Rect{ GridX, party.Bottom() + 3, GridW, Theme::PromptHeight };
    }

    // Right of the tab's right arrow: the Pokémon at the cursor (or held).
    static UI::Rect InfoRect(void)
    {
        const UI::Rect name = BoxesCellRect(BoxCursorName);
        const int x = name.Right() + 4 + ArrowW + 6;
        return UI::Rect{ x, HeaderY, GridX + GridW - x, HeaderH };
    }

    std::string BoxesFooter(const BoxesView &view)
    {
        if (!view.busy.empty())
            return view.busy;
        switch (view.mode)
        {
        case BoxMode::Carrying:
            return "Moving " + (view.held.empty() ? std::string("a Pokémon") : view.held)
                   + Theme::FormatPromptText(":  A Drop   B Cancel   L/R Box");
        case BoxMode::Modal:
            // With the host drawing, the game's menu and message are shown over the boxes.
            return UI::Record::HostActive() ? Theme::FormatPromptText("A Choose   B Back")
                                            : Theme::FormatPromptText("The game is asking on the bottom screen (L+R shows it)");
        case BoxMode::Unknown:
            return Theme::FormatPromptText("Bottom screen busy (L+R shows it)");
        default:
            break;
        }
        if (view.cursor == BoxCursorBoxList)
            return Theme::FormatPromptText("A Box List   L/R Box   B Exit");
        return Theme::FormatPromptText("A Move   Y Details   L/R Box   B Exit");
    }

    static UI::Color Mix(UI::Color a, UI::Color b, int num, int den)
    {
        return Rgb((u8)(a.r + (b.r - a.r) * num / den), (u8)(a.g + (b.g - a.g) * num / den),
                   (u8)(a.b + (b.b - a.b) * num / den), (u8)(a.a + (b.a - a.a) * num / den));
    }

    // A vertical gradient in a rounded rect: the rounded ends solid, the
    // straight middle line by line.
    static void FillGradient(UI::Canvas &canvas, const UI::Rect &r, int radius, UI::Color top, UI::Color bottom)
    {
        canvas.FillRoundRect(UI::Rect{ r.x, r.y, r.w, 2 * radius }, radius, top);
        canvas.FillRoundRect(UI::Rect{ r.x, r.Bottom() - 2 * radius, r.w, 2 * radius }, radius, bottom);
        for (int y = r.y + radius; y < r.Bottom() - radius; y++)
            canvas.HLine(r.x, y, r.w, Mix(top, bottom, y - r.y, r.h - 1));
    }

    // Stars Deluxe look (owner, 6 Dec: the boxes as part of the battle UI / X menu / Bag set):
    // the Bag's two-tone navy rows for the slots and pills, the battle plates' lagoon glass for
    // the Pokemon at the cursor, the battle card's gold level pill for the box count.
    static constexpr UI::Color RowEdge = Rgb(0x34, 0x4A, 0x6C), RowFill = Rgb(0x1B, 0x2C, 0x47);
    static constexpr UI::Color Ink = Rgb(0x0E, 0x1B, 0x2E);

    static void DrawNavyRow(UI::Canvas &canvas, const UI::Rect &r, int radius, bool dim)
    {
        const u8 a = dim ? 0x78 : 0xFF;
        canvas.FillRoundRect(r, radius, Rgb(RowEdge.r, RowEdge.g, RowEdge.b, a));
        canvas.FillRoundRect(UI::Inset(r, 1), std::max(radius - 1, 0), Rgb(RowFill.r, RowFill.g, RowFill.b, a));
    }

    // The battle plates' glass: lagoon to deep blue, a monstera leaf and a hibiscus bleeding in
    // at the ends, a shine along the top, a white rim.
    static void DrawLagoonGlass(UI::Canvas &canvas, const UI::Rect &r, int radius)
    {
        if (!canvas.Gradient(r, radius, Rgb(0x2A, 0xB3, 0xC9, 0xF4), Rgb(0x16, 0x84, 0xBC, 0xF6), Rgb(0x15, 0x4F, 0x99, 0xF8)))
        {
            canvas.FillRoundRect(r, radius, Theme::SurfaceRaised);
            return;
        }
        const UI::Rect saved = canvas.GetClip();
        canvas.SetRoundClip(r, radius);
        const float h = (float)r.h;
        Theme::DrawHibiscus(canvas, r.Right() - h * 0.2f, r.y + h * 0.8f, h * 1.1f, 0.35f, Rgb(0xFF, 0xFF, 0xFF, 0x40),
                            Rgb(0xFF, 0xFF, 0xFF, 0x34));
        Theme::DrawMonstera(canvas, r.x - h * 0.1f, r.Bottom() + h * 0.1f, h * 1.0f, -0.85f, Rgb(0xA6, 0xF4, 0xEA, 0x40),
                            Rgb(0, 0, 0, 0));
        canvas.FillRoundRect(UI::Rect{ r.x + radius / 2, r.y + 1, r.w - radius, std::max<int>(3, r.h * 2 / 5) }, radius / 2,
                             Rgb(0xFF, 0xFF, 0xFF, 0x1C));
        canvas.SetClip(saved);
        canvas.StrokeRoundRect(r, radius, Rgb(0xFF, 0xFF, 0xFF, 0xD8), 1);
    }

    // The game's blue arrow beside the box name, pointing left or right.
    static void DrawArrow(UI::Canvas &canvas, int x, int cy, bool right)
    {
        const float tip = right ? x + ArrowW : x, back = right ? x : x + ArrowW;
        const float in = right ? -1.0f : 1.0f;     // from the tip towards the back
        canvas.FillTriangle(tip, cy, back, cy - 10, back, cy + 10, White);
        canvas.FillTriangle(tip + 3 * in, cy, back - in, cy - 7, back - in, cy + 7, ArrowDark);
        canvas.FillTriangle(tip + 4 * in, cy - 1, back - in, cy - 6, back - in, cy, ArrowBlue);
    }

    // The 24x24 middle of the game's ball icon (the ball fills it; the rest
    // of the 32x32 icon is clear). Nothing while the icons aren't loaded.
    static void DrawBallIcon(UI::Canvas &canvas, int x, int y, u8 ball)
    {
        const UI::GameAssets *assets = UI::GetGameAssets();
        const UI::Image *icon = assets != nullptr && ball >= 1 && ball <= 16 ? assets->Ball(ball) : nullptr;
        if (icon == nullptr)
            return;
        const UI::Rect src{ 4, 4, 24, 24 };
        UI::DrawImage(canvas, *icon, x, y, &src);
    }

    // The icon on the cell's left, 1:1 as the game shows it, its feet on
    // the plate's bottom edge; it may reach into the gaps above and below
    // (2 px), never into a neighbour.
    // Stars Deluxe: the tag of the icon about to be drawn (one per box slot and box, so a new
    // box's icons fade in on the host when L / R turns the box), 0 for none.
    static u16 s_iconTag = 0;

    static void DrawCellIcon(UI::Canvas &canvas, const UI::Rect &r, const UI::PokeIcon *icon, bool dim)
    {
        if (icon == nullptr)
            return;
        const UI::Rect clip = UI::Intersect(canvas.GetClip(), UI::Rect{ r.x, r.y - Gap, r.w, r.h + 2 * Gap });
        const UI::Rect saved = canvas.GetClip();
        canvas.SetClip(clip);
        if (s_iconTag != 0)
            canvas.Tag(s_iconTag, 140);
        UI::DrawPokeIcon(canvas, *icon, r.x + IconX, r.Bottom() + IconDrop - UI::PokeIconH, dim ? 110 : 255);
        canvas.SetClip(saved);
    }

    static void DrawCell(UI::Canvas &canvas, const UI::Rect &r, const std::string &label, bool party,
                         bool cursor, bool holding, bool dim, const std::string &held,
                         const UI::PokeIcon *icon, const UI::PokeIcon *heldIcon)
    {
        Theme::TextStyle style;
        style.size = Theme::TextSize::Small;
        style.align = UI::Align::Center;
        if (label.empty() && Theme::Modern(canvas))
        {
            // An empty slot: a sunken well in the lagoon, so the grid stays readable.
            canvas.FillRoundRect(r, 7, Rgb(0x0A, 0x24, 0x4A, 0x58));
            canvas.StrokeRoundRect(r, 7, Rgb(0xFF, 0xFF, 0xFF, 0x30), 1);
        }
        else if (label.empty())
            canvas.StrokeRoundRect(r, 6, EmptyLine, 1);
        else if (Theme::Modern(canvas))
        {
            // Stars Deluxe: box and party slots are the Bag's navy rows.
            DrawNavyRow(canvas, r, 7, dim);
            style.color = dim ? DimText : White;
        }
        else if (party)
        {
            Theme::DrawRowBackground(canvas, r, Theme::RowKind::List);
            if (dim)
                canvas.FillRoundRect(r, Theme::RowRadius, Rgb(0x20, 0x40, 0x20, 0x80));
            style.color = Theme::RowText(canvas);
        }
        else
        {
            canvas.FillRoundRect(r, 6, dim ? Rgb(MonPlate.r, MonPlate.g, MonPlate.b, MonPlate.a / 2) : MonPlate);
            style.color = dim ? DimText : White;
            style.outline = dim ? Rgb(0, 0, 0, 0) : FrameLine;
        }

        // Without an icon the name is centred in the cell. With one, the
        // icon stands on the left and the name runs along the top right:
        // the icons' pictures sit low (feet on the bottom row), so a long
        // name covers at most the top of the picture. Outlined in the box,
        // so it reads over the picture.
        const UI::Rect centred = UI::Inset(r, 2, 0, 2, party ? 2 : 0);
        const UI::Rect top{ r.x + 2, r.y + (party ? 1 : 0), r.w - 4 - (party ? 4 : 0), NameH };
        if (!label.empty())
        {
            DrawCellIcon(canvas, r, icon, dim);
            if (icon != nullptr)
            {
                style.align = UI::Align::Right;
                // On the party's light rows: a light rim keeps the dark
                // letters apart from the picture.
                if (party && !dim)
                    style.outline = Theme::ListTop;
            }
            // Stars Deluxe: at display resolution the icon is clear on its own and a name
            // over it only hides it; the header names the Pokémon under the cursor.
            if (icon == nullptr || !canvas.Recording())
                Theme::DrawText(canvas, label, icon != nullptr ? top : centred, style);
        }
        else if (cursor && holding && !held.empty())
        {
            // Where the held Pokémon would go.
            DrawCellIcon(canvas, r, heldIcon, false);
            if (heldIcon != nullptr)
                style.align = UI::Align::Right;
            style.color = White;
            style.outline = Theme::CursorRed;
            if (heldIcon == nullptr || !canvas.Recording())
                Theme::DrawText(canvas, held, heldIcon != nullptr ? top : centred, style);
        }

        if (cursor)
        {
            // The orange frame of the game's selected plate; red while
            // holding. Last, so an icon reaching into the gap stays under it.
            const UI::Rect ring = UI::Inset(r, -2);
            canvas.Tag(550, 90);     // glides to the next slot (host drawing)
            if (holding)
                canvas.StrokeRoundRect(ring, 8, Theme::Modern(canvas) ? Theme::Coral : Theme::CursorRed, Theme::Modern(canvas) ? 3 : 2);
            else
                Theme::DrawHighlightFrame(canvas, ring, 8);
        }
    }

    static void DrawPrompts(UI::Canvas &canvas, const UI::Rect &r,
                            const std::vector<std::pair<Theme::Button, std::string>> &prompts)
    {
        int x = r.x;
        for (const auto &p : prompts)
            x += Theme::DrawButtonPrompt(canvas, x, r.y, p.first, p.second) + (p.second.empty() ? 2 : 6);
    }

    using Prompts = std::vector<std::pair<Theme::Button, std::string>>;

    static UI::Rect ListButtonRect(void)
    {
        const UI::Rect footer = FooterRect();
        return UI::Rect{ footer.Right() - 76, footer.y, 76, footer.h };
    }

    // The screen waits on the player (the prompts show, taps act).
    static bool Waiting(const BoxesView &view, bool pill, bool pickerToo = false)
    {
        return view.busy.empty() && (pickerToo || !view.picker) && (view.mode == BoxMode::Idle || view.mode == BoxMode::Carrying)
               && (pill || view.cursor != BoxCursorBoxList);
    }

    // The footer's prompts while waiting (drawn, and hit by taps).
    static Prompts FooterPrompts(const BoxesView &view)
    {
        const bool carrying = view.mode == BoxMode::Carrying;
        const bool onList = view.cursor == BoxCursorBoxList;
        const bool onMon = view.cursor < BoxSlots ? !view.slots[view.cursor].empty()
                           : view.cursor < BoxSlots + BoxPartySlots ? !view.party[view.cursor - BoxSlots].empty() : false;
        if (carrying)
            return { { Theme::Button::A, onList ? "Box List" : "Drop" }, { Theme::Button::B, "Cancel" },
                     { Theme::Button::L, "" }, { Theme::Button::R, "Box" } };
        if (onList)
            return { { Theme::Button::A, "Box List" }, { Theme::Button::L, "" },
                     { Theme::Button::R, "Box" }, { Theme::Button::B, "Exit" } };
        if (view.cursor == BoxCursorName)
            // A on the box name opens the game's box menu (Switch Box, Wallpaper, Name).
            return { { Theme::Button::A, "Box options" }, { Theme::Button::L, "" },
                     { Theme::Button::R, "Box" }, { Theme::Button::B, "Exit" } };
        if (!onMon)
            // An empty slot: A, X and Y do nothing there, so only turning and leaving.
            return { { Theme::Button::L, "" }, { Theme::Button::R, "Box" }, { Theme::Button::B, "Exit" } };
        return { { Theme::Button::A, "Move" }, { Theme::Button::X, "Options" }, { Theme::Button::Y, "Details" },
                 { Theme::Button::L, "" }, { Theme::Button::R, "Box" }, { Theme::Button::B, "Exit" } };
    }

    static u32 KeyOf(Theme::Button b)
    {
        switch (b)
        {
        case Theme::Button::A: return BoxesKeyA;
        case Theme::Button::B: return BoxesKeyB;
        case Theme::Button::X: return BoxesKeyX;
        case Theme::Button::Y: return BoxesKeyY;
        case Theme::Button::L: return BoxesKeyL;
        case Theme::Button::R: return BoxesKeyR;
        default: return 0;
        }
    }

    // The picker's panel and tiles (DrawPicker draws them from here too).
    struct PickerLayout
    {
        UI::Rect panel, foot;
        int cols = 8, n = 0, gap = 4, tileW = 0, tileH = 0, top = 0;
        UI::Rect Tile(int i) const
        {
            return UI::Rect{ panel.x + 10 + (i % cols) * (tileW + gap), top + (i / cols) * (tileH + gap), tileW, tileH };
        }
    };

    static PickerLayout PickerLayoutFor(const BoxesView &view)
    {
        PickerLayout l;
        // As tall as its rows (a save with 8 boxes left most of a full-height panel empty), centred.
        const UI::Rect most = UI::Inset(BoxesArea, 6, 6, 6, 6);
        l.n = (int)std::min<u32>(view.unlocked, 32);
        const int rows = std::max((l.n + l.cols - 1) / l.cols, 1);
        const int tileH = std::min<int>(40, (most.h - 28 - 26 - l.gap * (rows - 1)) / rows);
        const int ph = std::min<int>(most.h, 28 + rows * tileH + l.gap * (rows - 1) + 8 + 26);
        l.panel = { most.x, most.y + (most.h - ph) / 2, most.w, ph };
        l.tileW = (l.panel.w - 20 - l.gap * (l.cols - 1)) / l.cols;
        l.top = l.panel.y + 28;
        l.tileH = std::min<int>(40, (l.panel.h - 28 - 26 - l.gap * (rows - 1)) / rows);
        l.foot = { l.panel.x + 10, l.panel.Bottom() - 24, l.panel.w - 20, 20 };
        return l;
    }

    static bool Inside(const UI::Rect &r, int x, int y)
    {
        return x >= r.x && x < r.Right() && y >= r.y && y < r.Bottom();
    }

    // A prompt row's buttons, as DrawPrompts lays them out.
    static int PromptAt(const Prompts &prompts, const UI::Rect &row, int x, int y)
    {
        if (y < row.y - 3 || y >= row.y + Theme::PromptHeight + 3)
            return -1;
        int px = row.x;
        for (size_t i = 0; i < prompts.size(); i++)
        {
            const int w = Theme::PromptWidth(prompts[i].first, prompts[i].second);
            if (x >= px - 3 && x < px + w + 3)
                return (int)i;
            px += w + (prompts[i].second.empty() ? 2 : 6);
        }
        return -1;
    }

    BoxesHit BoxesHitTest(const BoxesView &view, int x, int y)
    {
        BoxesHit hit;
        if (view.picker)
        {
            const PickerLayout l = PickerLayoutFor(view);
            for (int i = 0; i < l.n; i++)
                if (Inside(UI::Inset(l.Tile(i), -2), x, y))
                    return { BoxesHit::PickTile, i };
            const Prompts prompts = { { Theme::Button::A, "Go to box" }, { Theme::Button::B, "Back" } };
            const int p = PromptAt(prompts, l.foot, x, y);
            if (p >= 0)
                return { BoxesHit::Key, (int)KeyOf(prompts[p].first) };
            if (!Inside(l.panel, x, y))
                return { BoxesHit::Key, (int)BoxesKeyB };
            return hit;
        }
        if (!Waiting(view, true))
            return hit;
        for (u32 i = 0; i < BoxSlots + BoxPartySlots; i++)
            if (Inside(UI::Inset(BoxesCellRect(i), -1), x, y))
                return { BoxesHit::Cell, (int)i };
        const UI::Rect name = BoxesCellRect(BoxCursorName);
        if (Inside(name, x, y))
            return { BoxesHit::Name, 0 };
        const int my = name.y + name.h / 2;
        if (y >= my - 14 && y < my + 14)
        {
            if (x >= name.x - 4 - ArrowW - 6 && x < name.x)
                return { BoxesHit::PrevBox, 0 };
            if (x >= name.Right() && x < name.Right() + 4 + ArrowW + 6)
                return { BoxesHit::NextBox, 0 };
        }
        const bool pillShown = view.cursor == BoxCursorBoxList || view.mode == BoxMode::Carrying;
        if (pillShown && Inside(ListButtonRect(), x, y))
            return { BoxesHit::BoxList, 0 };
        const Prompts prompts = FooterPrompts(view);
        const int p = PromptAt(prompts, FooterRect(), x, y);
        if (p >= 0)
            return { BoxesHit::Key, (int)KeyOf(prompts[p].first) };
        return hit;
    }

    static void DrawPicker(UI::Canvas &canvas, const BoxesView &view);

    void DrawBoxes(UI::Canvas &canvas, const BoxesView &view, const UI::PokeIconCache *icons)
    {
        const bool carrying = view.mode == BoxMode::Carrying;
        // A page per box: turning to the next box (L / R) cross-fades the old one out.
        canvas.Page((u16)(400 + view.tray % 64));

        // Wallpaper: dark frame, grass gradient, a few lighter tufts.
        if (Theme::Modern(canvas))
        {
            // The menus' lagoon with its Alola flowers, as the Bag and the X menu. Solid: the
            // game's own box screen showed through the empty slots as faint names.
            Theme::DrawSolidSurface(canvas, BoxesArea, BoxesRadius);
        }
        else
        {
            canvas.FillRoundRect(BoxesArea, BoxesRadius, FrameLine);
            FillGradient(canvas, UI::Inset(BoxesArea, 2), BoxesRadius - 2, GrassTop, GrassBot);
        }
        for (int y = GridY + 10, row = 0; !Theme::Modern(canvas) && y < BoxesArea.Bottom() - 8; y += 18, row++)
            for (int x = GridX + 4 + (row % 2) * 31; x < GridX + GridW - 4; x += 62)
            {
                canvas.FillTriangle(x, y + 4, x + 2, y, x + 3, y + 4, GrassTuft);
                canvas.FillTriangle(x + 3, y + 4, x + 5, y - 1, x + 6, y + 4, GrassTuft);
            }

        // Header: < Box name > with which box of how many; the Pokémon at
        // the cursor in a window beside it, with its ball.
        const UI::Rect name = BoxesCellRect(BoxCursorName);
        const int radius = name.h / 2;
        const bool modern = Theme::Modern(canvas);
        if (modern)
        {
            DrawNavyRow(canvas, name, radius, false);
            canvas.StrokeRoundRect(name, radius, Rgb(0xFF, 0xFF, 0xFF, 0x50), 1);
        }
        else
        {
            canvas.FillRoundRect(name, radius, TabRim);
            canvas.FillRoundRect(UI::Inset(name, 1), radius - 1, TabLine);
            FillGradient(canvas, UI::Inset(name, 3), radius - 3, TabTop, TabBot);
        }
        if (view.cursor == BoxCursorName)
            Theme::DrawHighlightFrame(canvas, UI::Inset(name, -2), radius + 2);
        char count[24];
        std::snprintf(count, sizeof(count), "%u/%u", (unsigned)(view.tray + 1), (unsigned)view.unlocked);
        Theme::TextStyle title;
        title.color = White;
        title.align = UI::Align::Center;
        Theme::TextStyle small;
        small.size = Theme::TextSize::Small;
        small.align = UI::Align::Right;
        if (modern)
        {
            // L and R turn the box (the Bag's pockets): their glyphs where the game's arrows were
            // (still the arrows' tap areas). The count in the battle card's gold level pill.
            const int gw = Theme::PromptWidth(Theme::Button::L, "");
            const int gy = name.y + (name.h - Theme::PromptHeight) / 2;
            Theme::DrawButtonPrompt(canvas, name.x - 4 - ArrowW / 2 - gw / 2, gy, Theme::Button::L, "");
            Theme::DrawButtonPrompt(canvas, name.Right() + 4 + ArrowW / 2 - gw / 2, gy, Theme::Button::R, "");
            const int cw = Theme::MeasureText(count, Theme::TextSize::Small) + 12;
            const UI::Rect pill = { name.Right() - 4 - cw, name.y + 4, cw, name.h - 8 };
            canvas.FillRoundRect(pill, pill.h / 2, Theme::SunGold);
            small.color = Ink;
            small.align = UI::Align::Center;
            Theme::DrawText(canvas, count, pill, small);
            Theme::DrawText(canvas, view.boxName, UI::Rect{ name.x + 10, name.y, pill.x - 4 - name.x - 10, name.h }, title);
        }
        else
        {
            DrawArrow(canvas, name.x - 4 - ArrowW, name.y + name.h / 2, false);
            DrawArrow(canvas, name.Right() + 4, name.y + name.h / 2, true);
            title.outline = TabLine;
            Theme::DrawText(canvas, view.boxName, UI::Inset(name, 34, 0, 34, 0), title);
            small.color = White;
            small.outline = TabLine;
            Theme::DrawText(canvas, count, UI::Inset(name, 0, 0, 10, 0), small);
        }

        const UI::Rect info = InfoRect();
        if (modern)
            DrawLagoonGlass(canvas, info, info.h / 2);
        else
            Theme::DrawWindow(canvas, info);
        std::string what;
        u8 ball = 0;
        if (carrying)
        {
            what = view.held.empty() ? std::string("Moving") : view.held;
            ball = view.heldBall;
        }
        else if (view.cursor < BoxSlots)
        {
            what = view.slots[view.cursor];
            ball = view.slotBalls[view.cursor];
        }
        else if (view.cursor < BoxSlots + BoxPartySlots)
        {
            what = view.party[view.cursor - BoxSlots];
            ball = view.partyBalls[view.cursor - BoxSlots];
        }
        else if (view.cursor == BoxCursorName)
            what = view.boxName;
        else if (view.cursor == BoxCursorBoxList)
            what = "Box List";
        // An empty slot: say so (dimmed) rather than leave a blank window.
        const bool emptySlot = what.empty() && view.cursor < BoxSlots + BoxPartySlots;
        if (emptySlot)
            what = "Empty";
        DrawBallIcon(canvas, info.x + 3, info.y, ball);
        Theme::TextStyle infoText;
        infoText.color = carrying ? (modern ? Theme::SunGold : Theme::Highlight)
                         : emptySlot ? (modern ? Rgb(0xC8, 0xE4, 0xF0) : Rgb(0x8A, 0x9B, 0xB4)) : Theme::WindowText;
        if (modern)
            infoText.outline = Rgb(0x0B, 0x3A, 0x66, 0xC0);
        Theme::DrawText(canvas, what, UI::Inset(info, 29, 0, Theme::WindowPad, 0), infoText);

        // The box, then the party on its dark green panel.
        const UI::Rect first = BoxesCellRect(BoxSlots);
        if (Theme::Modern(canvas))
        {
            // The party row "with you" on a deeper glass strip under the box, a white rim.
            const UI::Rect strip = { GridX - 3, first.y - 3, GridW + 6, first.h + 6 };
            canvas.FillRoundRect(strip, 11, Rgb(0x08, 0x1A, 0x38, 0xB0));
            canvas.StrokeRoundRect(strip, 11, Rgb(0xFF, 0xFF, 0xFF, 0x70), 1);
        }
        else
        canvas.FillRoundRect(UI::Rect{ GridX - 3, first.y - 3, GridW + 6, first.h + 6 }, Theme::RowRadius + 3,
                             PartyPanel);
        for (u32 i = 0; i < BoxSlots + BoxPartySlots; i++)
        {
            const bool party = i >= BoxSlots;
            const std::string &label = party ? view.party[i - BoxSlots] : view.slots[i];
            // The held Pokémon's own slot: the game shows it empty until the
            // drop; dim it here.
            const bool source = carrying && view.heldIndex == (int)i
                                && (party || view.heldTray == (int)view.tray);
            const u16 iconIndex = party ? view.partyIcons[i - BoxSlots] : view.slotIcons[i];
            const UI::PokeIcon *icon = icons != nullptr && iconIndex != 0 ? icons->Find(iconIndex) : nullptr;
            const UI::PokeIcon *heldIcon = icons != nullptr && view.heldIcon != 0 ? icons->Find(view.heldIcon) : nullptr;
            s_iconTag = (u16)(party ? 6000 + (i - BoxSlots) : 2000 + (view.tray % 40) * 32 + i);
            DrawCell(canvas, BoxesCellRect(i), label, party, i == view.cursor, carrying,
                     source || !view.busy.empty(), view.held, icon, heldIcon);
            s_iconTag = 0;
            const bool shiny = party ? view.partyShiny[i - BoxSlots] : view.slotShiny[i];
            if (shiny && !label.empty())
            {
                const UI::Rect cell = BoxesCellRect(i);
                Theme::DrawShiny(canvas, cell.Right() - 11, cell.y + 1);
            }
        }

        // Footer: the button prompts while the screen takes keys, else what
        // is happening in a window.
        const UI::Rect footer = FooterRect();
        // The game's Box List button sits below the party: down from the last row takes the
        // cursor there (38). At display resolution it is a pill at the footer's right, with the
        // cursor ring when selected (it vanished there before: 26 Nov).
        const bool onList = view.cursor == BoxCursorBoxList;
        const bool pill = Theme::Modern(canvas);
        const UI::Rect listButton = ListButtonRect();
        const bool waiting = Waiting(view, pill, true);   // the picker draws over it
        if (waiting)
            DrawPrompts(canvas, footer, FooterPrompts(view));
        else if (view.busy.empty() && view.mode == BoxMode::Modal && UI::Record::HostActive())
            ;   // the game's menu and its question are up over the boxes: the question's box is
                // the prompt (a footer showed through under it)
        else
        {
            Theme::DrawWindow(canvas, footer);
            Theme::TextStyle text;
            text.size = Theme::TextSize::Small;
            text.color = Theme::WindowText;
            Theme::DrawText(canvas, BoxesFooter(view), UI::Inset(footer, Theme::WindowPad, 0, Theme::WindowPad, 0),
                            text);
        }
        // Only when its prompts are short (on it, or carrying): the full browse prompts fill the row.
        if (pill && waiting && (onList || carrying))
        {
            const int r = listButton.h / 2;
            DrawNavyRow(canvas, listButton, r, false);
            canvas.StrokeRoundRect(listButton, r, Rgb(0xFF, 0xFF, 0xFF, 0x50), 1);
            Theme::TextStyle label;
            label.size = Theme::TextSize::Small;
            label.color = White;
            label.align = UI::Align::Center;
            label.fit = true;
            Theme::DrawText(canvas, "Box List", UI::Inset(listButton, 8, 0, 8, 0), label);
            if (onList)
            {
                canvas.Tag(550, 90);     // the same ring as the cells: it glides down to here
                if (carrying)
                    canvas.StrokeRoundRect(UI::Inset(listButton, -2), r + 2, Theme::Coral, 3);
                else
                    Theme::DrawHighlightFrame(canvas, UI::Inset(listButton, -2), r + 2);
            }
        }
        if (view.picker)
            DrawPicker(canvas, view);
    }

    // The HD box picker: every unlocked box as a tile (name, how full), 8 to a row.
    static void DrawPicker(UI::Canvas &canvas, const BoxesView &view)
    {
        canvas.Group(600);
        canvas.FillRect(BoxesArea, UI::Rgb(0x06, 0x0E, 0x1C, 0xC0));
        const PickerLayout l = PickerLayoutFor(view);
        const UI::Rect panel = l.panel;
        Theme::DrawSolidSurface(canvas, panel, 12);   // solid: the boxes behind showed through
        Theme::TextStyle title;
        title.color = Theme::WindowText;
        title.align = UI::Align::Center;
        Theme::DrawText(canvas, "Boxes", UI::Rect{ panel.x + 12, panel.y + 4, panel.w - 24, 20 }, title);
        const int n = l.n;
        for (int i = 0; i < n; i++)
        {
            const UI::Rect t = l.Tile(i);
            const bool here = (u32)i == view.tray;
            canvas.Group((u16)(610 + i));
            DrawNavyRow(canvas, t, 7, false);
            if (here)   // the box you are in: a white rim (gold is the cursor's)
                canvas.StrokeRoundRect(t, 7, UI::Rgb(0xFF, 0xFF, 0xFF, 0xC0), 2);
            Theme::TextStyle name;
            name.size = Theme::TextSize::Small;
            name.color = Theme::WindowText;
            name.align = UI::Align::Center;
            name.fit = true;
            Theme::DrawText(canvas, view.boxNames[i], UI::Rect{ t.x + 3, t.y + 2, t.w - 6, 15 }, name);
            const int c = view.counts[i];
            const UI::Rect bar = { t.x + 6, t.Bottom() - 9, t.w - 12, 4 };
            canvas.FillRoundRect(bar, 2, Ink);
            if (c > 0)
                canvas.FillRoundRect(UI::Rect{ bar.x, bar.y, std::max<int>(4, bar.w * c / 30), bar.h }, 2,
                                     c >= 30 ? Theme::Coral : Theme::Lagoon);
            Theme::TextStyle num = name;
            num.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            Theme::DrawText(canvas, c < 0 ? std::string("...") : std::to_string(c) + "/30",
                            UI::Rect{ t.x + 3, t.y + 15, t.w - 6, 13 }, num);
            if (i == view.pickCursor)
            {
                canvas.Tag(620, 90);
                Theme::DrawHighlightFrame(canvas, UI::Inset(t, -2), 9);
            }
        }
        canvas.Group(0);
        DrawPrompts(canvas, l.foot, { { Theme::Button::A, "Go to box" }, { Theme::Button::B, "Back" } });
    }

    void DrawBoxesBadge(UI::Canvas &canvas)
    {
        // A prompt chip on the layer's black (it is copied whole, rounded).
        const int w = Theme::PromptWidth(Theme::Button::Y, "Boxes");
        Theme::DrawButtonPrompt(canvas, BoxesBadgeArea.x + (BoxesBadgeArea.w - w) / 2,
                                BoxesBadgeArea.y + (BoxesBadgeArea.h - Theme::PromptHeight) / 2, Theme::Button::Y, "Boxes");
    }
}
