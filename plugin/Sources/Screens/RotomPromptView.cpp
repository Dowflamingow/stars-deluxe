#include "Screens/RotomPromptView.hpp"

#include <cstdio>
#include <algorithm>
#include <cstring>

#include "UI/GameAssets.hpp"
#include "UI/Icons.hpp"
#include "UI/Layout.hpp"
#include "UI/Text.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using UI::Rgb;

    int RotomEntryIndex(u32 table, u32 pointer)
    {
        if (pointer < table || (pointer - table) % RotomEntryBytes != 0)
            return -1;
        const u32 index = (pointer - table) / RotomEntryBytes;
        return index < RotomTableEntries ? (int)index : -1;
    }

    bool RotomEntryFromWords(const u16 words[8], RotomEntry &entry)
    {
        entry.question = words[0];
        entry.answer[0] = words[1];
        entry.answer[1] = words[2];
        entry.reply[0] = words[3];
        entry.reply[1] = words[4];
        return entry.question != RotomNoLine && entry.answer[0] != RotomNoLine && entry.answer[1] != RotomNoLine;
    }

    RotoLotoStep RotoLotoStepFrom(u32 state)
    {
        switch (state & 0xFF)
        {
        case 3: return RotoLotoStep::Intro;
        case 5: return RotoLotoStep::Spinning;
        case 6:
        case 7: return RotoLotoStep::Result;
        case 8: return RotoLotoStep::Fading;
        case 9: return RotoLotoStep::Power;
        default: return RotoLotoStep::None;
        }
    }

    // Tags (0x0010, word count, tag ID, arguments) that Rotom's lines use.
    static const u16 TagPlayerName = 0x0100;
    static const u16 TagRotomName = 0x0189;     // what Rotom calls the player
    static const u16 TagNextLine = 0xBE00;
    static const u16 TagNextPage = 0xBE01;

    std::string RotomLineText(const u16 *encrypted, u32 length, u32 line, const std::string &name)
    {
        // Same as the game's 0x4B877C (docs/RE2-text.md).
        std::vector<u16> plain(length);
        u16 key = (u16)(0x2983 * (line + 3));
        for (u32 i = 0; i < length; i++)
        {
            plain[i] = encrypted[i] ^ key;
            key = (u16)((key << 3) | (key >> 13));
        }

        std::string out;
        std::vector<u16> run;
        const auto flush = [&]() {
            if (run.empty())
                return;
            run.push_back(0);
            std::vector<char> utf8(run.size() * 3 + 1);
            Utf16ToUtf8(run.data(), (u32)run.size(), utf8.data(), (u32)utf8.size());
            out += utf8.data();
            run.clear();
        };
        for (u32 i = 0; i < length && plain[i] != 0;)
        {
            const u16 c = plain[i];
            if (c == 0x0010)
            {
                const u32 words = i + 1 < length ? plain[i + 1] : 0;
                const u16 id = i + 2 < length && words > 0 ? plain[i + 2] : 0;
                flush();
                if (id == TagPlayerName || id == TagRotomName)
                    out += name;
                else if (id == TagNextLine || id == TagNextPage)
                    out += '\n';
                i += 2 + words;
                continue;
            }
            switch (c)
            {
            case 0xE07F: run.push_back(' '); break;     // narrow space
            case 0xE08D: run.push_back(0x2026); break;  // …
            case 0xE08E: run.push_back(0x2642); break;  // ♂
            case 0xE08F: run.push_back(0x2640); break;  // ♀
            default: run.push_back(c); break;
            }
            i++;
        }
        flush();
        return out;
    }

    static UI::TextStyle BodyStyle(void)
    {
        UI::TextStyle style;
        return style;
    }

    // Width of text as the box draws it (UI::Theme's Body size: the game's
    // font at 1:1 once it is loaded, else the system font). Reads the font's
    // width table directly: this runs on the plugin thread, and the theme's
    // glyph cache belongs to the OSD callback.
    static int MeasureBody(const std::string &textIn)
    {
        const UI::GameAssets *assets = UI::GetGameAssets();
        const UI::GameFont *own = assets != nullptr ? UI::GameFontOverride() : nullptr;
        const UI::GameFont *font = own != nullptr ? own : assets != nullptr && assets->font.Ready() ? &assets->font : nullptr;
        if (font == nullptr)
            return UI::MeasureText(textIn, BodyStyle());
        std::string scratch;
        const std::string &text = UI::Tr(textIn, scratch);  // measured as it is drawn
        int w = 0;
        for (size_t i = 0; i < text.size();)
        {
            UI::s32 left = 0, glyphW = 0, advance = 0;
            font->Widths(font->IndexOf(UI::NextCodePoint(text.data(), text.size(), i)), left, glyphW, advance);
            w += advance;
        }
        return w;
    }

    std::vector<std::string> RotomWrap(const std::string &text, int width)
    {
        std::vector<std::string> lines;
        size_t start = 0;
        while (start <= text.size())
        {
            size_t end = text.find('\n', start);
            if (end == std::string::npos)
                end = text.size();
            std::string rest = text.substr(start, end - start);
            while (!rest.empty() && MeasureBody(rest) > width)
            {
                // The longest head that fits, cut at a space if there is one.
                size_t fit = 0, space = std::string::npos;
                for (size_t i = 1; i <= rest.size(); i++)
                {
                    if (i < rest.size() && (((u8)rest[i]) & 0xC0) == 0x80)
                        continue;
                    if (MeasureBody(rest.substr(0, i)) > width)
                        break;
                    fit = i;
                    if (i < rest.size() && rest[i] == ' ')
                        space = i;
                }
                if (fit == 0)
                    break;
                const size_t cut = space != std::string::npos ? space : fit;
                lines.push_back(rest.substr(0, cut));
                rest = rest.substr(cut < rest.size() && rest[cut] == ' ' ? cut + 1 : cut);
            }
            lines.push_back(rest);
            start = end + 1;
        }
        while (!lines.empty() && lines.back().empty())
            lines.pop_back();
        return lines;
    }

    static void Copy(char *dst, size_t size, const std::string &src)
    {
        std::snprintf(dst, size, "%s", src.c_str());
    }

    bool operator==(const RotomView &a, const RotomView &b)
    {
        if (a.mode != b.mode || a.cursor != b.cursor || a.busy != b.busy || a.lines != b.lines || a.loto != b.loto
            || a.small != b.small || std::strcmp(a.key, b.key) != 0)
            return false;
        for (int i = 0; i < RotomMaxLines; i++)
            if (std::strcmp(a.text[i], b.text[i]) != 0)
                return false;
        return std::strcmp(a.answer[0], b.answer[0]) == 0 && std::strcmp(a.answer[1], b.answer[1]) == 0;
    }

    // Inner width of the box's text.
    static const int Pad = 10;
    static const int TextW = RotomBoxW - 2 * Pad;
    static const int LabelH = 14;
    static const int LineH = 19;        // the game font's line
    static const int AnswerW = 260, AnswerH = 26, AnswerGap = 4;
    static const int HintH = 20;

    void RotomSetText(RotomView &view, const std::string &text)
    {
        const std::vector<std::string> lines = RotomWrap(text, TextW);
        view.lines = 0;
        std::memset(view.text, 0, sizeof(view.text));
        for (const std::string &l : lines)
        {
            if (view.lines == RotomMaxLines)
            {
                // Too long for the box: the last line ends in "...".
                std::string last = view.text[RotomMaxLines - 1];
                Copy(view.text[RotomMaxLines - 1], sizeof(view.text[0]),
                     UI::Ellipsize(last + " " + l + "...", TextW, BodyStyle()));
                break;
            }
            Copy(view.text[view.lines++], sizeof(view.text[0]), l);
        }
    }

    RotomKey RotomKeys(const RotomView &view, u32 pressed, u32 talkKey)
    {
        switch (view.mode)
        {
        case RotomMode::Choice:
            if (view.busy)
                return RotomKey::None;
            if (pressed & RotomKeyA)
                return RotomKey::Answer;
            if (pressed & (RotomKeyUp | RotomKeyLeft))
                return RotomKey::Up;
            if (pressed & (RotomKeyDown | RotomKeyRight))
                return RotomKey::Down;
            return RotomKey::None;
        case RotomMode::Loto:
            return !view.busy && view.loto != RotoLotoStep::Fading && (pressed & RotomKeyA) ? RotomKey::Next
                                                                                            : RotomKey::None;
        case RotomMode::Ready:
            return talkKey != 0 && (pressed & talkKey) == talkKey ? RotomKey::Talk : RotomKey::None;
        default:
            return RotomKey::None;
        }
    }

    static bool Inside(const UI::Rect &r, int x, int y)
    {
        return !r.Empty() && x >= r.x && x < r.Right() && y >= r.y && y < r.Bottom();
    }

    RotomKey RotomTap(const RotomView &view, int x, int y, int &answer)
    {
        answer = -1;
        switch (view.mode)
        {
        case RotomMode::Choice:
            if (view.busy)
                return RotomKey::None;
            for (int i = 0; i < 2; i++)
                if (view.answer[i][0] != 0 && Inside(RotomAnswerRect(view, i), x, y))
                {
                    answer = i;
                    return RotomKey::Answer;
                }
            return RotomKey::None;
        case RotomMode::Loto:
            return RotomKeys(view, RotomKeyA, 0) == RotomKey::Next && Inside(RotomArea(view), x, y) ? RotomKey::Next
                                                                                                  : RotomKey::None;
        default:
            return RotomKey::None;
        }
    }

    static std::string Joined(const RotomView &view)
    {
        std::string out;
        for (int i = 0; i < view.lines; i++)
            out += (i ? " / " : "") + std::string(view.text[i]);
        return out;
    }

    std::string DescribeRotomView(const RotomView &view)
    {
        switch (view.mode)
        {
        case RotomMode::None:
            return "none";
        case RotomMode::Ready:
            return std::string("ready (talk key ") + view.key + ")";
        case RotomMode::Choice:
            return "choice \"" + Joined(view) + "\" | 1 \"" + view.answer[0] + "\" | 2 \"" + view.answer[1]
                 + "\" | cursor " + std::to_string(view.cursor + 1) + (view.busy ? " (answering)" : "");
        case RotomMode::Reply:
            return "reply \"" + Joined(view) + "\"";
        case RotomMode::Loto:
        {
            static const char *const steps[] = { "none", "intro", "spinning", "result", "fading", "power" };
            return std::string("roto loto ") + steps[(int)view.loto] + " \"" + Joined(view) + "\"";
        }
        }
        return "?";
    }

    static bool s_compact = false;
    void RotomSetCompact(bool compact) { s_compact = compact; }

    // The compact layout (host drawing): the text box at the bottom, as the field dialogue's.
    static const int CompactBoxX = 40, CompactBoxW = 320, CompactLineH = 16, CompactAnswerW = 170;
    static UI::Rect CompactBox(const RotomView &view)
    {
        const int h = Pad + LabelH + view.lines * CompactLineH + (view.mode == RotomMode::Choice || view.mode == RotomMode::Loto ? 18 : 6);
        return UI::Rect{ CompactBoxX, UI::ScreenH - 6 - h, CompactBoxW, h };
    }
    static UI::Rect CompactAnswer(const RotomView &view, int i)
    {
        const UI::Rect box = CompactBox(view);
        const int top = box.y - 6 - 2 * AnswerH - AnswerGap;
        // 14 from the right: the panel around the answers reaches 6 past them and stays inside the
        // layer (it was cut at the right and the top, tester, Mac, alpha.8).
        // As wide as the longer answer needs ("We've got a ways to go" read "We've got a ways
        // t..."), at least CompactAnswerW, and no further left than the text box.
        int w = CompactAnswerW;
        for (int k = 0; k < 2; k++)
            w = std::max<int>(w, UI::Theme::MeasureText(view.answer[k], UI::Theme::TextSize::Body) + 2 * UI::Theme::RowTextInset + 4);
        w = std::min<int>(w, UI::ScreenW - 14 - (CompactBoxX + 6));
        return UI::Rect{ UI::ScreenW - 14 - w, top + i * (AnswerH + AnswerGap), w, AnswerH };
    }

    static int BoxHeight(const RotomView &view)
    {
        int h = Pad + LabelH + view.lines * LineH + 4;    // "Rotom" label, then the text
        if (view.mode == RotomMode::Choice)
            h += 2 * AnswerH + AnswerGap + 4;
        h += HintH + Pad - 4;
        return h > RotomBoxMaxH ? RotomBoxMaxH : h;
    }

    UI::Rect RotomArea(const RotomView &view)
    {
        if (view.mode == RotomMode::None)
            return UI::Rect{ 0, 0, 0, 0 };
        if (view.mode == RotomMode::Ready)
            return RotomBadge;
        if (s_compact)
        {
            // One layer around the box and (for a question) the answers above its right end.
            const UI::Rect box = CompactBox(view);
            if (view.mode != RotomMode::Choice)
                return box;
            const UI::Rect a0 = CompactAnswer(view, 0);
            return UI::Rect{ box.x, a0.y - 8, UI::ScreenW - 6 - box.x, box.Bottom() - (a0.y - 8) };
        }
        const int h = BoxHeight(view);
        return UI::Rect{ (UI::ScreenW - RotomBoxW) / 2, UI::ScreenH - 8 - h, RotomBoxW, h };
    }

    UI::Rect RotomTextBox(const RotomView &view)
    {
        if (view.mode == RotomMode::None || view.mode == RotomMode::Ready)
            return UI::Rect{ 0, 0, 0, 0 };
        if (s_compact)
            return CompactBox(view);
        return RotomArea(view);
    }

    UI::Rect RotomAnswerRect(const RotomView &view, int i)
    {
        if (s_compact)
            return CompactAnswer(view, i);
        // Right-aligned, as the game lines up its answers over Rotom's box.
        const UI::Rect area = RotomArea(view);
        const int top = area.y + Pad + LabelH + view.lines * LineH + 4;
        return UI::Rect{ area.Right() - Pad - AnswerW, top + i * (AnswerH + AnswerGap), AnswerW, AnswerH };
    }

    // Rotom's text box as the game draws it on the bottom screen (measured
    // on its chat): orange line, pale yellow fill getting lighter downwards,
    // dark grey text.
    static constexpr UI::Color BoxLine  = Rgb(0xFA, 0xB3, 0x00);
    static constexpr UI::Color BoxTop   = Rgb(0xFD, 0xE1, 0x66);
    static constexpr UI::Color BoxMid   = Rgb(0xFF, 0xFA, 0xA0);
    static constexpr UI::Color BoxFill  = Rgb(0xFF, 0xFF, 0xAA);
    static constexpr UI::Color BoxText  = Rgb(0x32, 0x32, 0x32);
    static constexpr UI::Color RotomRed = Rgb(0xDE, 0x3C, 0x34);

    static UI::Color Mix(UI::Color a, UI::Color b, int num, int den)
    {
        return Rgb((u8)(a.r + (b.r - a.r) * num / den), (u8)(a.g + (b.g - a.g) * num / den),
                   (u8)(a.b + (b.b - a.b) * num / den));
    }

    static UI::Color TextOn(const UI::Canvas &canvas) { return UI::Theme::Modern(canvas) ? UI::Theme::WindowText : BoxText; }

    static void DrawBox(UI::Canvas &canvas, const UI::Rect &r, int radius)
    {
        if (UI::Theme::Modern(canvas))
        {
            // Stars Deluxe: Rotom speaks from the same glass as dialogue, with a lagoon edge
            // so it reads as the Rotom Dex.
            canvas.Shadow(r, radius);
            canvas.FillRoundRect(r, radius, UI::Rgb(0x0E, 0x1B, 0x2E, 0xC8));
            canvas.StrokeRoundRect(r, radius, UI::Theme::Lagoon, 2);
            return;
        }
        canvas.FillRoundRect(r, radius, BoxLine);
        const UI::Rect inner = UI::Inset(r, 2);
        canvas.FillRoundRect(inner, radius - 2, BoxFill);
        // The game's box is a little deeper yellow along its top edge.
        const int fade = inner.h < 14 ? inner.h / 2 : 7;
        for (int dy = 0; dy < fade; dy++)
        {
            const UI::Color c = dy < 3 ? Mix(BoxTop, BoxMid, dy, 3) : Mix(BoxMid, BoxFill, dy - 3, fade - 3);
            const int in = dy < radius - 2 ? radius - 2 - dy : 0;
            canvas.FillRect(UI::Rect{ inner.x + in, inner.y + dy, inner.w - 2 * in, 1 }, c);
        }
    }

    static UI::Theme::TextStyle Style(UI::Theme::TextSize size, UI::Color color, UI::Align align = UI::Align::Left)
    {
        UI::Theme::TextStyle style;
        style.size = size;
        style.color = color;
        style.align = align;
        return style;
    }

    static void DrawBadge(UI::Canvas &canvas, const RotomView &view)
    {
        if (view.small)
        {
            // After its first few seconds the badge steps back to a small pill at the right end,
            // so it doesn't sit over the field for as long as Rotom has something to say.
            // The key is named: a bare arrow read as "walk up" (the circle pad) on a Mac keyboard.
            const UI::Rect pill{ RotomBadge.Right() - 124, RotomBadge.y + 2, 124, RotomBadge.h - 4 };
            DrawBox(canvas, pill, pill.h / 2);
            const UI::Rect in = UI::Inset(pill, 10, 0, 8, 0);
            UI::Theme::DrawText(canvas, "Rotom", UI::Rect{ in.x, in.y, in.w, in.h },
                                Style(UI::Theme::TextSize::Small, TextOn(canvas)));
            UI::Theme::DrawText(canvas, "D-pad", UI::Rect{ in.x, in.y, in.w - 16, in.h },
                                Style(UI::Theme::TextSize::Small, UI::Theme::Lagoon, UI::Align::Right));
            UI::DrawIcon(canvas, UI::Icon::ArrowUp, UI::Rect{ in.Right() - 14, in.y + 5, 12, 12 }, RotomRed);
            return;
        }
        DrawBox(canvas, RotomBadge, RotomBadge.h / 2);
        const UI::Rect inner = UI::Inset(RotomBadge, 12, 0, 10, 0);
        UI::Theme::DrawText(canvas, "Rotom wants to talk", UI::Rect{ inner.x, inner.y, inner.w, inner.h },
                            Style(UI::Theme::TextSize::Body, TextOn(canvas)));
        UI::Theme::DrawText(canvas, "D-pad", UI::Rect{ inner.x, inner.y, inner.w - 20, inner.h },
                            Style(UI::Theme::TextSize::Small, UI::Theme::Lagoon, UI::Align::Right));
        UI::DrawIcon(canvas, UI::Icon::ArrowUp, UI::Rect{ inner.Right() - 16, inner.y + 6, 14, 14 }, RotomRed);
        (void)view;
    }

    // The A prompt's label, or "" for none.
    static const char *Hint(const RotomView &view)
    {
        switch (view.mode)
        {
        case RotomMode::Choice:
            return "Answer";
        case RotomMode::Loto:
            switch (view.loto)
            {
            case RotoLotoStep::Spinning: return "Stop the reel";
            case RotoLotoStep::Fading:   return "";
            default:                     return "Next";
            }
        default:
            return "";
        }
    }

    void DrawRotomPrompt(UI::Canvas &canvas, const RotomView &view)
    {
        if (view.mode == RotomMode::None)
            return;
        if (view.mode == RotomMode::Ready)
        {
            DrawBadge(canvas, view);
            return;
        }
        if (s_compact)
        {
            // The text box at the bottom; the answers as a small glass column above its right
            // end, the chosen one gold (as the field's choice list).
            const UI::Rect box = CompactBox(view);
            DrawBox(canvas, box, 14);
            UI::Theme::DrawText(canvas, view.mode == RotomMode::Loto ? "ROTOM - ROTO LOTO" : "ROTOM",
                                UI::Rect{ box.x + Pad + 4, box.y + 6, 200, LabelH }, Style(UI::Theme::TextSize::Small, UI::Theme::Lagoon));
            int ty = box.y + 6 + LabelH;
            canvas.SetReveal(true);
            for (int i = 0; i < view.lines; i++, ty += CompactLineH)
                UI::Theme::DrawText(canvas, view.text[i], UI::Rect{ box.x + Pad + 4, ty, box.w - 2 * Pad - 8, CompactLineH },
                                    Style(UI::Theme::TextSize::Small, UI::Theme::WindowText));
            canvas.SetReveal(false);
            if (view.mode == RotomMode::Choice)
            {
                const UI::Rect a0 = CompactAnswer(view, 0), a1 = CompactAnswer(view, 1);
                const UI::Rect panel = { a0.x - 6, a0.y - 6, a0.w + 12, a1.Bottom() - a0.y + 12 };
                UI::Theme::DrawSurface(canvas, panel, 14);
                for (int i = 0; i < 2; i++)
                {
                    canvas.Group((u16)(80 + i));   // the answers come in one after another
                    UI::Theme::DrawRow(canvas, CompactAnswer(view, i), UI::Theme::RowKind::Option, view.answer[i], i == view.cursor);
                }
                canvas.Group(0);
            }
            const std::string hint = Hint(view);
            if (view.busy)
                UI::Theme::DrawText(canvas, view.mode == RotomMode::Choice ? "Answering..." : "...",
                                    UI::Rect{ box.x + Pad, box.Bottom() - 20, box.w - 2 * Pad - 4, 16 },
                                    Style(UI::Theme::TextSize::Small, UI::Theme::WindowText, UI::Align::Right));
            // The answers need no prompts (the gold row is the choice, as in the field's lists;
            // tester: "D-pad: choose" / "A Answer" read as clutter).
            else if (!hint.empty() && view.mode != RotomMode::Choice)
            {
                const int w = UI::Theme::PromptWidth(UI::Theme::Button::A, hint);
                const int px = box.Right() - Pad - 4 - w, py = box.Bottom() - 4 - UI::Theme::PromptHeight;
                UI::Theme::DrawButtonPrompt(canvas, px, py, UI::Theme::Button::A, hint);
                if (view.mode == RotomMode::Choice)
                    // How to move between the answers (keyboard players tried the arrow keys, which walk).
                    UI::Theme::DrawText(canvas, "D-pad: choose", UI::Rect{ box.x + Pad, py, px - box.x - Pad - 10, UI::Theme::PromptHeight },
                                        Style(UI::Theme::TextSize::Small, UI::Theme::Lagoon, UI::Align::Right));
            }
            return;
        }
        const UI::Rect area = RotomArea(view);
        DrawBox(canvas, area, RotomRadius);

        UI::Theme::DrawText(canvas, view.mode == RotomMode::Loto ? "ROTOM - ROTO LOTO" : "ROTOM",
                            UI::Rect{ area.x + Pad, area.y + Pad - 4, TextW, LabelH }, Style(UI::Theme::TextSize::Small, UI::Theme::Modern(canvas) ? UI::Theme::Lagoon : RotomRed));

        const UI::Theme::TextStyle body = Style(UI::Theme::TextSize::Body, TextOn(canvas));
        int y = area.y + Pad + LabelH;
        for (int i = 0; i < view.lines; i++, y += LineH)
            UI::Theme::DrawText(canvas, view.text[i], UI::Rect{ area.x + Pad, y, TextW, LineH }, body);

        if (view.mode == RotomMode::Choice)
            for (int i = 0; i < 2; i++)
                UI::Theme::DrawRow(canvas, RotomAnswerRect(view, i), UI::Theme::RowKind::Option, view.answer[i],
                                   i == view.cursor);

        const int hintY = area.Bottom() - Pad + 4 - HintH;
        const std::string hint = Hint(view);
        if (view.busy)
            UI::Theme::DrawText(canvas, view.mode == RotomMode::Choice ? "Answering..." : "...",
                                UI::Rect{ area.x + Pad, hintY, TextW, HintH }, Style(UI::Theme::TextSize::Small, TextOn(canvas), UI::Align::Right));
        else if (!hint.empty())
        {
            const int w = UI::Theme::PromptWidth(UI::Theme::Button::A, hint);
            UI::Theme::DrawButtonPrompt(canvas, area.Right() - Pad - w, hintY + (HintH - UI::Theme::PromptHeight) / 2,
                                        UI::Theme::Button::A, hint);
            if (view.mode == RotomMode::Choice)
                UI::Theme::DrawText(canvas, "D-pad: choose", UI::Rect{ area.x + Pad, hintY, area.w - 2 * Pad - w - 10, HintH },
                                    Style(UI::Theme::TextSize::Small, UI::Theme::Lagoon, UI::Align::Right));
        }
    }
}
