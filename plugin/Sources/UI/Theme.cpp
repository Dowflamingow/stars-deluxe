#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "UI/Icons.hpp"

#include <algorithm>
#include <cmath>

#include "UI/GameAssets.hpp"
#include "UI/Layout.hpp"

namespace OneScreen
{
namespace UI
{
namespace Theme
{
    // --- Colour helpers ---

    static Color Lerp(Color a, Color b, float t)
    {
        t = std::min(1.f, std::max(0.f, t));
        return Rgb((u8)std::lround(a.r + (b.r - a.r) * t), (u8)std::lround(a.g + (b.g - a.g) * t),
                   (u8)std::lround(a.b + (b.b - a.b) * t), (u8)std::lround(a.a + (b.a - a.a) * t));
    }

    // Horizontal inset of a rounded rect's edge on row `dy` (0 = top row).
    static s32 CornerInset(const Rect &r, s32 radius, s32 dy)
    {
        radius = std::min(radius, std::min(r.w, r.h) / 2);
        const s32 fromEdge = std::min(dy, r.h - 1 - dy);
        if (radius <= 0 || fromEdge >= radius)
            return 0;
        const float d = radius - fromEdge - 0.5f;
        return (s32)std::lround(radius - std::sqrt(std::max(0.f, (float)radius * radius - d * d)));
    }

    // A rounded rect filled top to bottom: top -> mid over the first half,
    // mid -> bottom over the second. Edges are not antialiased: draw it
    // inside an antialiased outline.
    static void FillGradient(Canvas &canvas, const Rect &r, s32 radius, Color top, Color mid, Color bottom)
    {
        if (canvas.Gradient(r, radius, top, mid, bottom))
            return;     // the host draws it smooth, with round ends
        for (s32 dy = 0; dy < r.h; dy++)
        {
            const float t = r.h > 1 ? (float)dy / (r.h - 1) : 0.f;
            const Color c = t < 0.5f ? Lerp(top, mid, t * 2) : Lerp(mid, bottom, t * 2 - 1);
            const s32 in = CornerInset(r, radius, dy);
            canvas.HLine(r.x + in, r.y + dy, r.w - 2 * in, c);
        }
    }

    // One row of a rounded rect (for lines inside it).
    static void RowLine(Canvas &canvas, const Rect &r, s32 radius, s32 dy, Color c)
    {
        if (dy < 0 || dy >= r.h)
            return;
        const s32 in = CornerInset(r, radius, dy);
        canvas.HLine(r.x + in, r.y + dy, r.w - 2 * in, c);
    }

    // Draws an image tinted (multiplied) by `tint`; `rotate` turns it a
    // quarter left (the game's cursor texture points down).
    static void DrawTinted(Canvas &canvas, const Image &image, s32 x, s32 y, const Rect &src, Color tint, bool rotate)
    {
        const s32 w = rotate ? src.h : src.w, h = rotate ? src.w : src.h;
        const ImageView view{ image.rgba.data(), image.w, image.h, image.w * 4 };
        canvas.DrawImage(view, src, Rect{ x, y, w, h }, ImageFilter::Bilinear, tint, rotate);
    }

    static const Image *GameIconImage(GameIcon icon)
    {
        const GameAssets *assets = GetGameAssets();
        return assets != nullptr ? assets->Icon(icon) : nullptr;
    }

    // --- Text ---

    static GameTextCache s_body(1.0f);
    static GameTextCache s_small(0.8f);

    static GameTextCache *CacheFor(TextSize size)
    {
        const GameAssets *assets = GetGameAssets();
        const GameFont *own = assets != nullptr ? GameFontOverride() : nullptr;
        const GameFont *font = own != nullptr ? own : assets != nullptr && assets->font.Ready() ? &assets->font : nullptr;
        GameTextCache &cache = size == TextSize::Small ? s_small : s_body;
        cache.SetFont(font);
        return font != nullptr ? &cache : nullptr;
    }

    // The system-font style used when the game font isn't loaded.
    static UI::TextStyle Fallback(const TextStyle &style)
    {
        UI::TextStyle s;
        s.font = style.size == TextSize::Small ? Font::Small : Font::System;
        s.scale = style.size == TextSize::Small ? 2 : 1;
        s.color = style.color;
        s.align = style.align;
        return s;
    }

    bool UsingGameFont(void)
    {
        return CacheFor(TextSize::Body) != nullptr;
    }

    s32 LineHeight(TextSize size)
    {
        GameTextCache *cache = CacheFor(size);
        if (cache != nullptr)
            return cache->LineHeight();
        return UI::LineHeight(Fallback(TextStyle{ size }));
    }

    static s32 Measure(GameTextCache &cache, const std::string &text)
    {
        s32 w = 0;
        for (size_t i = 0; i < text.size();)
            w += cache.Advance(NextCodePoint(text.data(), text.size(), i));
        return w;
    }

    s32 MeasureText(const std::string &textIn, TextSize size)
    {
        std::string scratch;
        const std::string &text = UI::Tr(textIn, scratch);  // the game-font path skips UI::MeasureText
        GameTextCache *cache = CacheFor(size);
        if (cache != nullptr)
            return Measure(*cache, text);
        return UI::MeasureText(text, Fallback(TextStyle{ size }));
    }

    std::vector<std::string> WrapText(const std::string &textIn, s32 width, TextSize size, int maxLines)
    {
        std::string scratch;
        const std::string &text = UI::Tr(textIn, scratch);  // before it is cut into words
        std::vector<std::string> lines;
        std::string line, word;
        for (size_t i = 0; i <= text.size() && (int)lines.size() < maxLines; i++)
        {
            if (i == text.size() || text[i] == ' ')
            {
                if (word.empty())
                    continue;
                const std::string tryLine = line.empty() ? word : line + " " + word;
                if (!line.empty() && MeasureText(tryLine, size) > width)
                {
                    lines.push_back(line);
                    line = word;
                }
                else
                    line = tryLine;
                word.clear();
            }
            else
                word += text[i];
        }
        if (!line.empty() && (int)lines.size() < maxLines)
            lines.push_back(line);
        return lines;
    }

    static std::string Cut(GameTextCache &cache, const std::string &text, s32 maxWidth)
    {
        if (Measure(cache, text) <= maxWidth)
            return text;
        const std::string dots = "...";
        const s32 room = maxWidth - Measure(cache, dots);
        s32 w = 0;
        size_t end = 0;
        for (size_t i = 0; i < text.size();)
        {
            const size_t start = i;
            const s32 a = cache.Advance(NextCodePoint(text.data(), text.size(), i));
            if (w + a > room)
                break;
            w += a;
            end = i;
            (void)start;
        }
        return text.substr(0, end) + dots;
    }

    static void DrawRun(Canvas &canvas, GameTextCache &cache, const std::string &text, s32 x, s32 y, Color color)
    {
        for (size_t i = 0; i < text.size();)
        {
            const u32 cp = NextCodePoint(text.data(), text.size(), i);
            const Glyph *g = cache.Get(cp);
            if (g == nullptr)
                break;
            if (g->w > 0)
            {
                if (canvas.Scale() == 1.f)
                    canvas.DrawMask(x + g->left, y, g->mask, g->w, g->h, g->w, 1, color);
                else cache.Draw(canvas, cp, x, y, color);
            }
            x += g->advance;
        }
    }

    s32 DrawText(Canvas &canvas, const std::string &textIn, const Rect &box, const TextStyle &style)
    {
        std::string scratch;
        const std::string &text = UI::Tr(textIn, scratch);  // the game-font path skips UI::DrawText
        const bool outlined = style.outline.a > 0;
        GameTextCache *cache = CacheFor(style.size);
        if (cache == nullptr)
        {
            // Before the game font loads (the title menu): the host's font decides the width
            // here too, so a text that must fit is handed over whole rather than cut short.
            if (style.fit && canvas.Recording())
            {
                Record::Text(canvas.RecordSlot(), text, box.x, box.y, box.w, box.h, style.color,
                             outlined ? style.outline : Rgb(0, 0, 0, 0),
                             (Record::Font)(Record::FontSystem | Record::FontFit
                                            | (style.align == Align::Left ? Record::FontLeft
                                               : style.align == Align::Right ? Record::FontRight : 0)));
                return box.w;
            }
            UI::TextStyle s = Fallback(style);
            if (outlined && !canvas.Recording())
            {
                UI::TextStyle o = s;
                o.color = style.outline;
                static const s32 offsets[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
                for (const auto &d : offsets)
                    UI::DrawText(canvas, text, Rect{ box.x + d[0], box.y + d[1], box.w, box.h }, o);
            }
            return UI::DrawText(canvas, text, box, s);
        }
        // The host's HD font is wider than this measure says: it decides (it gets the box).
        const bool squeeze = style.fit && canvas.Recording();
        const std::string shown = squeeze ? text : Cut(*cache, text, box.w);
        const s32 w = squeeze ? box.w : Measure(*cache, shown);
        s32 x = box.x;
        if (style.align == Align::Center)
            x += (box.w - w) / 2;
        else if (style.align == Align::Right)
            x += box.w - w;
        const s32 lineH = squeeze && style.maxHeight > 0 ? std::min(cache->LineHeight(), style.maxHeight) : cache->LineHeight();
        const s32 y = box.y + (box.h - lineH) / 2;
        if (canvas.Recording())
        {
            Record::Text(canvas.RecordSlot(), shown, x, y, w, lineH, style.color,
                         outlined ? style.outline : Rgb(0, 0, 0, 0),
                         (Record::Font)(Record::FontGame | (canvas.Reveal() ? Record::FontReveal : 0)
                                        | (squeeze ? Record::FontFit : 0)
                                        | (style.align == Align::Left ? Record::FontLeft
                                           : style.align == Align::Right ? Record::FontRight : 0)));
            return w;
        }
        if (outlined)
        {
            static const s32 offsets[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
            for (const auto &d : offsets)
                DrawRun(canvas, *cache, shown, x + d[0], y + d[1], style.outline);
        }
        DrawRun(canvas, *cache, shown, x, y, style.color);
        return w;
    }

    // --- Shapes ---

    bool Modern(const Canvas &canvas)
    {
        return canvas.Recording();
    }

    // Stars Deluxe, modern Alola (docs/design/alola-palette.md): a whole menu's panel (Party, Bag,
    // the PC, shops...) is a lagoon that deepens to the sea, brighter than the plain navy the owner
    // found dull; white text holds >= 6:1 at every stop. Cards and pop-ups stay navy glass, so they
    // read as raised over it.
    // --- Alola motifs (smooth vector shapes, drawn by the host at display resolution) ---
    // Each is one filled outline (Record::Path), so it stays clean at any size. Panels clip
    // them to their rounded edge (the owner's rule: nothing spills out of anything).
    void FillCircle(Canvas &canvas, float cx, float cy, float r, Color c)
    {
        const int n = r < 6 ? 20 : r < 20 ? 32 : 56;
        float xy[2 * 56];
        for (int i = 0; i < n; i++)
        {
            const float a = 6.2831853f * i / n;
            xy[2 * i] = cx + std::cos(a) * r;
            xy[2 * i + 1] = cy + std::sin(a) * r;
        }
        canvas.FillPath(xy, n, c);
    }

    // A rounded rect as one smooth outline (float corners).
    void FillRoundPath(Canvas &canvas, float x, float y, float w, float h, float rad, Color c)
    {
        rad = std::min(rad, std::min(w, h) / 2);
        float xy[2 * 40];
        int n = 0;
        const int steps = rad < 3 ? 2 : rad < 9 ? 5 : 9;
        const float cx[4] = { x + w - rad, x + rad, x + rad, x + w - rad }, cy[4] = { y + rad, y + rad, y + h - rad, y + h - rad };
        for (int k = 0; k < 4; k++)
            for (int i = 0; i <= steps; i++)
            {
                const float a = -1.5707963f * (k + (float)i / steps);
                xy[2 * n] = cx[k] + std::cos(a) * rad;
                xy[2 * n + 1] = cy[k] + std::sin(a) * rad;
                n++;
            }
        canvas.FillPath(xy, n, c);
    }

    static Color MixTo(Color a, Color b, int t)
    {
        return Rgb((u8)(a.r + (b.r - a.r) * t / 255), (u8)(a.g + (b.g - a.g) * t / 255), (u8)(a.b + (b.b - a.b) * t / 255), a.a);
    }

    // The Alola button (the X menu's, and the battle's choices): the colour as a glossy raised
    // pill with a darker lip, monstera leaves at its left end, a shine and a white rim; selected,
    // a sun-gold ring that glides between buttons (tag `ringTag`).
    void DrawAlolaPill(Canvas &canvas, const Rect &r, Color base, bool selected, bool enabled, u16 ringTag)
    {
        if (!enabled)
            base = MixTo(base, Rgb(0x6E, 0x7A, 0x8C), 210);
        const float rad = r.h / 2.0f;
        const Color top = MixTo(base, Rgb(255, 255, 255), selected ? 110 : 80), bottom = MixTo(base, Rgb(0, 0, 0), 70);
        FillRoundPath(canvas, (float)r.x, r.y + 2.0f, (float)r.w, (float)r.h, rad, MixTo(base, Rgb(0, 0, 0), 140));
        if (!canvas.Gradient(r, r.h / 2, top, base, bottom))
            FillRoundPath(canvas, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, base);
        const Rect saved = canvas.GetClip();
        canvas.SetRoundClip(r, r.h / 2);
        DrawMonstera(canvas, r.x - r.h * 0.05f, r.Bottom() + r.h * 0.12f, r.h * 0.95f, -0.75f, Rgb(255, 255, 255, enabled ? 0x50 : 0x24), Rgb(0, 0, 0, 0));
        DrawMonstera(canvas, r.x - r.h * 0.2f, r.y + r.h * 0.2f, r.h * 0.8f, 0.25f, Rgb(255, 255, 255, enabled ? 0x34 : 0x18), Rgb(0, 0, 0, 0));
        FillRoundPath(canvas, r.x + 3.0f, r.y + 1.5f, r.w - 6.0f, r.h * 0.42f, r.h * 0.21f, Rgb(255, 255, 255, 0x2C));
        canvas.SetClip(saved);
        canvas.StrokeRoundRect(r, r.h / 2, Rgb(255, 255, 255, selected ? 0xF0 : 0xB0), 1);
        if (selected)
        {
            canvas.Tag(ringTag, 110);
            canvas.StrokeRoundRect(Inset(r, -2), r.h / 2 + 2, SunGold, 2);
        }
    }

    // A diamond (a square on its point), half-diagonal d, corners rounded by `round`.
    void FillDiamond(Canvas &canvas, float cx, float cy, float d, float round, Color c)
    {
        float xy[2 * 4 * 6];
        int n = 0;
        round = std::max(0.0f, std::min(round, d * 0.5f));
        for (int k = 0; k < 4; k++)
        {
            // Corner k at angle k*90 deg (right, down, left, up); the arc spans +-45 deg.
            const float a = 1.5707963f * k;
            const float px = cx + std::cos(a) * (d - round * 1.41421f), py = cy + std::sin(a) * (d - round * 1.41421f);
            for (int i = 0; i <= 5; i++)
            {
                const float b = a - 0.7853982f + 1.5707963f * i / 5;
                xy[2 * n] = px + std::cos(b) * round;
                xy[2 * n + 1] = py + std::sin(b) * round;
                n++;
            }
        }
        canvas.FillPath(xy, n, c);
    }

    // The move category as a glyph of radius u: physical a burst, special rings, status a
    // ring with a bar. `cut` is the colour under it.
    void DrawCategoryGlyph(Canvas &canvas, float cx, float cy, float u, u8 category, Color ink, Color cut)
    {
        if (category == 1)
        {
            float xy[2 * 16];
            for (int k = 0; k < 16; k++)
            {
                const float a = k * 0.3926991f - 1.5707963f, r = (k & 1) ? u * 0.48f : u * 1.08f;
                xy[2 * k] = cx + std::cos(a) * r;
                xy[2 * k + 1] = cy + std::sin(a) * r;
            }
            canvas.FillPath(xy, 16, ink);
        }
        else if (category == 2)
        {
            FillCircle(canvas, cx, cy, u, ink);
            FillCircle(canvas, cx, cy, u * 0.68f, cut);
            FillCircle(canvas, cx, cy, u * 0.38f, ink);
        }
        else
        {
            FillCircle(canvas, cx, cy, u, ink);
            FillCircle(canvas, cx, cy, u * 0.74f, cut);
            const float h = std::max(1.0f, u * 0.2f);
            float xy[8] = { cx - u * 0.6f, cy - h, cx + u * 0.6f, cy - h, cx + u * 0.6f, cy + h, cx - u * 0.6f, cy + h };
            canvas.FillPath(xy, 4, ink);
        }
    }

    // A type's symbol (0 Normal ... 17 Fairy) as one or a few smooth shapes, centred at (cx, cy),
    // about 2s across, for a tone-on-tone motif (owner, 4 Dec: the type symbol as a motif behind
    // the colour). Shapes don't overlap, so a translucent colour stays even.
    void DrawTypeGlyph(Canvas &canvas, u8 type, float cx, float cy, float s, Color c)
    {
        float xy[2 * 120];
        int n = 0;
        const auto P = [&](float x, float y) { if (n < 120) { xy[2 * n] = cx + x * s; xy[2 * n + 1] = cy + y * s; n++; } };
        const auto flush = [&]() { if (n >= 3) canvas.FillPath(xy, n, c); n = 0; };
        const auto arc = [&](float ox, float oy, float r, float a0, float a1, int steps) {
            for (int i = 0; i <= steps; i++) { const float a = a0 + (a1 - a0) * i / steps; P(ox + std::cos(a) * r, oy + std::sin(a) * r); }
        };
        const float PI = 3.1415926f;
        switch (type)
        {
        case 0:   // Normal: a ring
            arc(0, 0, 1.0f, 0, 2 * PI, 36); arc(0, 0, 0.55f, 2 * PI, 0, 28); flush(); break;
        case 1:   // Fighting: a fist, the knuckles' row over the hand
            for (int k = 0; k < 4; k++) { arc(-0.66f + k * 0.44f, -0.42f, 0.24f, 0, 2 * PI, 14); flush(); }
            P(-0.9f, -0.12f); P(0.9f, -0.12f); P(0.85f, 0.55f); P(0.45f, 0.95f); P(-0.5f, 0.95f); P(-0.9f, 0.5f); flush(); break;
        case 2:   // Flying: a wing, three feathers
            arc(-0.2f, 0.25f, 1.0f, -PI * 0.95f, -PI * 0.15f, 16);
            P(0.55f, 0.05f); P(0.3f, 0.2f); P(0.42f, 0.42f); P(0.1f, 0.48f); P(0.12f, 0.75f); P(-0.25f, 0.68f); P(-0.6f, 0.8f); P(-1.05f, 0.35f); flush(); break;
        case 3:   // Poison: a drop and two bubbles
            P(0.0f, -1.0f); arc(0.0f, 0.15f, 0.6f, -PI * 0.2f, PI * 1.2f, 18); flush();
            arc(0.72f, -0.45f, 0.22f, 0, 2 * PI, 12); flush(); arc(-0.72f, -0.1f, 0.16f, 0, 2 * PI, 10); flush(); break;
        case 4:   // Ground: a hill over two layers of earth
            P(-1.0f, 0.05f); P(-0.35f, -0.85f); P(0.1f, -0.3f); P(0.4f, -0.6f); P(1.0f, 0.05f); flush();
            P(-1.0f, 0.22f); P(1.0f, 0.22f); P(0.85f, 0.5f); P(-0.85f, 0.5f); flush();
            P(-0.75f, 0.66f); P(0.75f, 0.66f); P(0.6f, 0.92f); P(-0.6f, 0.92f); flush(); break;
        case 5:   // Rock: a faceted stone
            P(-0.35f, -0.95f); P(0.45f, -0.85f); P(0.95f, -0.15f); P(0.75f, 0.7f); P(-0.1f, 0.95f); P(-0.85f, 0.55f); P(-0.95f, -0.25f); flush(); break;
        case 6:   // Bug: a beetle, its head apart from its shell
            arc(0, 0.25f, 0.72f, 0, 2 * PI, 24); flush(); arc(0, -0.72f, 0.3f, 0, 2 * PI, 14); flush(); break;
        case 7:   // Ghost: a dome with a wavy hem
            arc(0, -0.2f, 0.75f, PI, 2 * PI, 18);
            P(0.75f, 0.85f); P(0.5f, 0.6f); P(0.25f, 0.9f); P(0.0f, 0.62f); P(-0.25f, 0.9f); P(-0.5f, 0.6f); P(-0.75f, 0.85f); flush(); break;
        case 8:   // Steel: a hex nut
            for (int k = 0; k <= 6; k++) { const float a = PI / 6 + k * PI / 3; P(std::cos(a), std::sin(a)); }
            arc(0, 0, 0.45f, 2 * PI, 0, 24); flush(); break;
        case 9:   // Fire: a flame with a flick
            P(0.05f, -1.0f); P(0.35f, -0.55f); P(0.6f, -0.65f); arc(0.0f, 0.3f, 0.68f, -PI * 0.2f, PI * 1.15f, 20); P(-0.45f, -0.35f); P(-0.2f, -0.3f); flush(); break;
        case 10:  // Water: a drop
            P(0.0f, -1.0f); arc(0.0f, 0.3f, 0.66f, -PI * 0.15f, PI * 1.15f, 22); flush(); break;
        case 11:  // Grass: a leaf
            for (int i = 0; i <= 14; i++) { const float t = (float)i / 14; P(-0.85f + 1.7f * t, 0.75f - 1.5f * t + std::sin(PI * t) * -0.45f); }
            for (int i = 13; i >= 1; i--) { const float t = (float)i / 14; P(-0.85f + 1.7f * t, 0.75f - 1.5f * t + std::sin(PI * t) * 0.45f); }
            flush(); break;
        case 12:  // Electric: a bolt
            P(0.2f, -1.0f); P(-0.62f, 0.12f); P(-0.06f, 0.12f); P(-0.26f, 1.0f); P(0.62f, -0.18f); P(0.06f, -0.18f); P(0.3f, -1.0f); flush(); break;
        case 13:  // Psychic: an eye, its pupil open
            for (int i = 0; i <= 16; i++) { const float t = (float)i / 16; P(-1.0f + 2.0f * t, -std::sin(PI * t) * 0.62f); }
            for (int i = 15; i >= 1; i--) { const float t = (float)i / 16; P(-1.0f + 2.0f * t, std::sin(PI * t) * 0.62f); }
            P(-1.0f, 0.0f); arc(0, 0, 0.3f, PI, -PI, 18); flush(); break;
        case 14:  // Ice: a six-armed snowflake star
            for (int k = 0; k < 12; k++) { const float a = -PI / 2 + k * PI / 6, r = (k & 1) ? 0.28f : 1.0f; P(std::cos(a) * r, std::sin(a) * r); }
            flush(); break;
        case 15:  // Dragon: a curved horn
            arc(0.25f, 0.35f, 0.75f, PI * 0.95f, PI * 1.9f, 14); P(0.6f, -0.9f); arc(0.3f, 0.3f, 0.42f, PI * 1.8f, PI * 0.9f, 12); flush(); break;
        case 16:  // Dark: a crescent moon
            arc(0, 0, 0.95f, PI * 0.3f, PI * 1.7f, 26); arc(0.42f, 0, 0.72f, PI * 1.62f, PI * 0.38f, 22); flush(); break;
        default:  // Fairy: a four-point sparkle
            for (int k = 0; k < 8; k++) { const float a = -PI / 2 + k * PI / 4, r = (k & 1) ? 0.3f : 1.0f; P(std::cos(a) * r, std::sin(a) * r); }
            flush(); break;
        }
    }

    // A hibiscus: five broad, slightly ruffled petals in one outline, then the throat.
    void DrawHibiscus(Canvas &canvas, float cx, float cy, float r, float rot, Color petal, Color throat)
    {
        static const int N = 200;
        float xy[2 * N];
        for (int i = 0; i < N; i++)
        {
            const float t = 6.2831853f * i / N;
            const float lobe = 0.5f + 0.5f * std::cos(5.0f * t);            // 1 at a petal's middle
            const float k = 0.50f + 0.50f * std::pow(lobe, 0.35f)           // broad, round petals
                            + 0.018f * std::sin(35.0f * t) * lobe;          // a soft ruffle at the rim
            xy[2 * i] = cx + std::cos(t + rot) * r * k;
            xy[2 * i + 1] = cy + std::sin(t + rot) * r * k;
        }
        canvas.FillPath(xy, N, petal);
        if (throat.a == 0)
            return;
        static const int M = 80;
        for (int i = 0; i < M; i++)
        {
            const float t = 6.2831853f * i / M;
            const float k = 0.20f + 0.14f * std::pow(0.5f + 0.5f * std::cos(5.0f * t), 2.0f);
            xy[2 * i] = cx + std::cos(t + rot) * r * k;
            xy[2 * i + 1] = cy + std::sin(t + rot) * r * k;
        }
        canvas.FillPath(xy, M, throat);
        // The stamen, reaching out between two petals, with its tip.
        const float a = rot + 0.6283185f, sx = cx + std::cos(a) * r * 0.78f, sy = cy + std::sin(a) * r * 0.78f;
        canvas.Line(cx, cy, sx, sy, std::max(1.2f, r * 0.035f), throat);
        FillCircle(canvas, sx, sy, std::max(1.5f, r * 0.06f), throat);
    }

    // A monstera leaf, pointing along `rot`: a broad heart-shaped blade with the deep splits
    // from its edge, as one outline, and its midrib cut through in `rib` (alpha 0: none).
    void DrawMonstera(Canvas &canvas, float cx, float cy, float r, float rot, Color leaf, Color rib)
    {
        float xy[2 * 200];
        int n = 0;
        const float cr = std::cos(rot), sr = std::sin(rot);
        const auto put = [&](float u, float side, float scale) {
            // The blade: wide by the stem lobes, narrowing to the tip.
            const float half = 0.62f * std::sin(3.1415926f * std::pow(std::max(0.0f, std::min(u, 1.0f)), 0.8f)) * (1.0f - 0.25f * u);
            const float lx = (-0.15f + 1.15f * u) * r, ly = side * half * scale * r;
            xy[2 * n] = cx + lx * cr - ly * sr;
            xy[2 * n + 1] = cy + lx * sr + ly * cr;
            n++;
        };
        // Four splits a side, along the veins: from the edge most of the way in, the inner
        // end nearer the stem. The left side's are offset, as on a real leaf.
        static const float CutsR[4] = { 0.24f, 0.40f, 0.56f, 0.72f }, CutsL[4] = { 0.31f, 0.47f, 0.63f, 0.79f };
        const int Steps = std::max(12, std::min(70, (int)(r * 0.9f)));   // fewer points on small leaves
        for (int pass = 0; pass < 2; pass++)
        {
            const float side = pass == 0 ? 1.0f : -1.0f;
            const float *cuts = pass == 0 ? CutsR : CutsL;
            for (int j = 0; j <= Steps; j++)
            {
                const float u = pass == 0 ? (float)j / Steps : 1.0f - (float)j / Steps;
                const float prev = pass == 0 ? (float)(j - 1) / Steps : 1.0f - (float)(j - 1) / Steps;
                if (j > 0)
                    for (int k = 0; k < 4; k++)
                    {
                        const float c = cuts[pass == 0 ? k : 3 - k];
                        if ((pass == 0 && c > prev && c <= u) || (pass == 1 && c < prev && c >= u))
                        {
                            const float d = pass == 0 ? 0.014f : -0.014f;
                            put(c - d, side, 1.0f);
                            put(c - 0.07f, side, 0.24f);
                            put(c + d, side, 1.0f);
                        }
                    }
                put(u, side, 1.0f);
            }
        }
        canvas.FillPath(xy, n, leaf);
        if (rib.a != 0)
            canvas.Line(cx - 0.1f * r * cr, cy - 0.1f * r * sr, cx + 0.95f * r * cr, cy + 0.95f * r * sr,
                        std::max(1.0f, r * 0.03f), rib);
    }

    // A plumeria: five pinwheel petals, each a smooth teardrop, around a warm heart.
    void DrawPlumeria(Canvas &canvas, float cx, float cy, float r, float rot, Color petal, Color heart)
    {
        static const int N = 40;
        float xy[2 * N];
        for (int k = 0; k < 5; k++)
        {
            const float a = rot + k * 1.2566371f;
            const float ca = std::cos(a), sa = std::sin(a);
            for (int i = 0; i < N; i++)
            {
                const float t = 6.2831853f * i / N;
                // A teardrop from the centre outwards, its wide end leaning sideways (the pinwheel).
                const float px = (0.5f - 0.5f * std::cos(t)) * r;
                const float py = std::sin(t) * r * 0.34f * (0.35f + 0.65f * (0.5f - 0.5f * std::cos(t))) + px * 0.18f;
                xy[2 * i] = cx + px * ca - py * sa;
                xy[2 * i + 1] = cy + px * sa + py * ca;
            }
            canvas.FillPath(xy, N, petal);
        }
        if (heart.a != 0)
            FillCircle(canvas, cx, cy, r * 0.2f, heart);
    }

    // The menu backdrop: a bright Alola lagoon under a warm sky haze, and a few big motifs
    // (owner, 4 Dec: "one big flower ... or 2 or 3 big flowers ... one really strong one for each
    // section"; no small line art). They bleed off the panel's edges, tone-on-tone, and sit in
    // its corners so the middle, where the text is, stays clear.
    static bool MenuBackdrop(Canvas &canvas, const Rect &r, s32 radius, u8 alpha)
    {
        if (r.h < 150 || r.w < 120)   // whole menus and the X menu's dock (all sizes); cards and pop-ups stay navy
            return false;
        if (!canvas.Gradient(r, radius, Rgb(0x2A, 0xB3, 0xC9, alpha), Rgb(0x16, 0x84, 0xBC, alpha), Rgb(0x15, 0x4F, 0x99, alpha)))
            return false;
        const Rect saved = canvas.GetClip();
        canvas.SetRoundClip(r, radius);
        // A soft sunlit band near the top.
        canvas.Gradient(Rect{ r.x, r.y, r.w, r.h / 3 }, 0, Rgb(0xFF, 0xE9, 0xB0, 0x22),
                        Rgb(0xFF, 0xE9, 0xB0, 0x0A), Rgb(0xFF, 0xE9, 0xB0, 0x00));
        const float m = (float)std::min(r.w, r.h);
        const float L = (float)r.x, T = (float)r.y, R = (float)r.Right(), B = (float)r.Bottom();
        (void)T;
        // Pale lagoon-green monstera leaves rising from the lower left corner, one behind the other.
        DrawMonstera(canvas, L - m * 0.08f, B + m * 0.10f, m * 0.70f, -1.0f, Rgb(0xA6, 0xF4, 0xEA, 0x30), Rgb(0, 0, 0, 0));
        DrawMonstera(canvas, L - m * 0.12f, B - m * 0.12f, m * 0.52f, -0.30f, Rgb(0xA6, 0xF4, 0xEA, 0x22), Rgb(0, 0, 0, 0));
        // The big hibiscus, its heart past the lower right corner: the panel's one strong motif.
        DrawHibiscus(canvas, R + m * 0.02f, B + m * 0.04f, m * 0.62f, 0.35f, Rgb(0xFF, 0xFF, 0xFF, 0x4C),
                     Rgb(0xFF, 0xFF, 0xFF, 0x40));
        // A plumeria beside it, smaller, to balance it.
        DrawPlumeria(canvas, R - m * 0.50f, B - m * 0.08f, m * 0.20f, 0.4f, Rgb(0xFF, 0xFF, 0xFF, 0x48),
                     Rgb(0xFF, 0xD8, 0x6A, 0x70));
        canvas.SetClip(saved);
        return true;
    }

    void DrawSurface(Canvas &canvas, const Rect &r, s32 radius)
    {
        canvas.Shadow(r, radius);
        if (!MenuBackdrop(canvas, r, radius, 0xEC))
            canvas.FillRoundRect(r, radius, SurfaceFill);
        if (radius > 0)
            canvas.StrokeRoundRect(r, radius, SurfaceEdge, 1);
    }

    void DrawSolidSurface(Canvas &canvas, const Rect &r, s32 radius)
    {
        canvas.Shadow(r, radius);
        if (!MenuBackdrop(canvas, r, radius, 0xFF))
            canvas.FillRoundRect(r, radius, Rgb(SurfaceFill.r, SurfaceFill.g, SurfaceFill.b, 0xFF));
        if (radius > 0)
            canvas.StrokeRoundRect(r, radius, SurfaceEdge, 1);
    }

    void DrawWindow(Canvas &canvas, const Rect &r)
    {
        if (Modern(canvas))
        {
            canvas.FillRoundRect(r, WindowRadius + 2, SurfaceRaised);
            canvas.StrokeRoundRect(r, WindowRadius + 2, SurfaceEdge, 1);
            return;
        }
        // Measured on the summary's detail window: 2 px black, 1 px tan, a
        // 3 px bevel fading into the fill.
        canvas.FillRoundRect(r, WindowRadius, WindowLine);
        canvas.FillRoundRect(Inset(r, 2), WindowRadius - 1, WindowRim);
        canvas.FillRoundRect(Inset(r, 3), WindowRadius - 2, WindowBevel);
        canvas.FillRoundRect(Inset(r, 4), WindowRadius - 2, Lerp(WindowBevel, WindowFill, 0.5f));
        canvas.FillRoundRect(Inset(r, 5), WindowRadius - 3, WindowFill);
    }

    void DrawHighlightFrame(Canvas &canvas, const Rect &r, s32 radius)
    {
        if (Modern(canvas))
        {
            canvas.StrokeRoundRect(r, radius, SunGold, 3);
            return;
        }
        canvas.StrokeRoundRect(r, radius, Highlight, 2);
    }

    // Selection tags, one each per list: 590 frame, 591 choice fill, 592 Shop row, 593-594
    // the pointer's two triangles, 595 Bag pop-out choice, 597 Pokedex frame. An id used
    // twice in one list gets one target for both, and the other element vanishes in motion.
    static constexpr u16 SelectionTag = 590, ChoiceTag = 591, PointerTag = 593;
    static bool s_tagPointer = false;

    void DrawSelectionCursor(Canvas &canvas, s32 tipX, s32 centerY)
    {
        s_tagPointer = true;
        DrawCursor(canvas, tipX, centerY);
        s_tagPointer = false;
    }

    void DrawSelectionFrame(Canvas &canvas, const Rect &row, s32 radius)
    {
        if (!Modern(canvas))
            return;
        canvas.Tag(SelectionTag, 110);
        canvas.StrokeRoundRect(Inset(row, -2), radius + 2, SunGold, 3);
    }

    void DrawRowBackground(Canvas &canvas, const Rect &r, RowKind kind)
    {
        const s32 radius = std::min(RowRadius, r.h / 2);
        if (Modern(canvas))
        {
            // Stars Deluxe: a navy row with a light rim, white text on it (RowText), as in
            // the Party, summary and Bag; nothing competes with the gold selection frame.
            canvas.FillRoundRect(r, radius, Rgb(0x34, 0x4A, 0x6C));
            canvas.FillRoundRect(Inset(r, 1), radius - 1, kind == RowKind::List ? Rgb(0x1B, 0x2C, 0x47) : Rgb(0x22, 0x36, 0x55));
            return;
        }
        if (kind == RowKind::List)
        {
            // Bag row, top to bottom: 2 px white rim, 2 px lime, white to
            // mint fill, 2 px dark green, 2 px light green.
            canvas.FillRoundRect(r, radius, Rgb(0xF2, 0xFF, 0xFF));
            canvas.FillRoundRect(Inset(r, 2), radius - 2, ListOutline);
            const Rect fill = Inset(r, 4, 4, 4, 2);
            FillGradient(canvas, fill, radius - 4, ListTop, ListMid, ListBottom);
            RowLine(canvas, fill, radius - 4, fill.h - 4, ListShadow);
            RowLine(canvas, fill, radius - 4, fill.h - 3, ListShadow);
            RowLine(canvas, fill, radius - 4, fill.h - 2, Rgb(0xAA, 0xEE, 0xAA));
            RowLine(canvas, fill, radius - 4, fill.h - 1, Rgb(0xAA, 0xEE, 0xAA));
        }
        else
        {
            // Menu option: 2 px black, white rim,
            // white to sky fill with a yellow glint on top, dark blue base.
            canvas.FillRoundRect(r, radius, OptionLine);
            canvas.FillRoundRect(Inset(r, 2), radius - 2, OptionTop);
            const Rect fill = Inset(r, 3, 3, 3, 3);
            FillGradient(canvas, fill, radius - 3, OptionTop, OptionMid, OptionBottom);
            const Color glint = Rgb(OptionGlint.r, OptionGlint.g, OptionGlint.b, 0xA0);
            for (s32 i = 1; i < 3; i++)
            {
                const s32 in = CornerInset(fill, radius - 3, i);
                canvas.FillRect(Rect{ fill.x + in + fill.w / 3, fill.y + i, fill.w - 2 * in - fill.w / 3, 1 }, glint);
            }
            RowLine(canvas, fill, radius - 3, fill.h - 4, OptionBase);
            RowLine(canvas, fill, radius - 3, fill.h - 3, OptionBase);
        }
    }

    Color Accent(const Canvas &canvas)
    {
        return Modern(canvas) ? Rgb(0x8C, 0xD2, 0xFF) : AccentText;
    }

    Color RowText(const Canvas &canvas)
    {
        return Modern(canvas) ? WindowText : ListText;
    }

    void DrawRow(Canvas &canvas, const Rect &r, RowKind kind, const std::string &label, bool selected)
    {
        if (Modern(canvas) && kind == RowKind::Option)
        {
            // Stars Deluxe: a choice is a raised navy row; the chosen one is filled gold with
            // navy text (the one accent marks the selection, no pointer needed).
            const Rect body = { r.x, r.y, r.w, r.h - 2 };
            const s32 radius = std::min(RowRadius, body.h / 2);
            canvas.FillRoundRect(body, radius, SurfaceRaised);
            canvas.StrokeRoundRect(body, radius, SurfaceEdge, 1);
            if (selected)
            {
                // The gold fill glides to the new choice.
                canvas.Tag(ChoiceTag, 110);
                canvas.FillRoundRect(body, radius, SunGold);
            }
            TextStyle style;
            style.color = selected ? Rgb(0x0E, 0x1B, 0x2E) : WindowText;
            style.align = Align::Center;
            DrawText(canvas, label, Inset(body, RowTextInset, 2, RowTextInset, 2), style);
            return;
        }
        DrawRowBackground(canvas, r, kind);
        TextStyle style;
        style.color = Modern(canvas) ? WindowText : kind == RowKind::List ? ListText : OptionText;
        style.align = kind == RowKind::List ? Align::Left : Align::Center;
        const Rect text = kind == RowKind::List ? Inset(r, RowTextInset, 2, 10, 4) : Inset(r, RowTextInset, 2, RowTextInset, 4);
        DrawText(canvas, label, text, style);
        if (selected)
        {
            DrawSelectionFrame(canvas, r, std::min(RowRadius, r.h / 2));
            DrawSelectionCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
        }
    }

    void DrawCursor(Canvas &canvas, s32 tipX, s32 centerY)
    {
        if (Modern(canvas))
        {
            // Stars Deluxe: a gold pointer with a navy edge, in place of the game's red arrow.
            const float x0 = (float)tipX - 9, x1 = (float)tipX + 1, y = (float)centerY + 0.5f;
            if (s_tagPointer) canvas.Tag(PointerTag, 110);
            canvas.FillTriangle(x0 - 1.5f, y - 7.5f, x1 + 2, y, x0 - 1.5f, y + 7.5f, Rgb(0x0E, 0x1B, 0x2E));
            if (s_tagPointer) canvas.Tag((u16)(PointerTag + 1), 110);
            canvas.FillTriangle(x0, y - 5.5f, x1, y, x0, y + 5.5f, SunGold);
            return;
        }
        const Image *icon = GameIconImage(GameIcon::Cursor);
        if (icon != nullptr)
        {
            // Common_Cursor_02 points down; the game turns it to point right.
            DrawTinted(canvas, *icon, tipX - icon->h + 1, centerY - icon->w / 2, Rect{ 0, 0, icon->w, icon->h },
                       Rgb(255, 255, 255), true);
            return;
        }
        const float x0 = (float)tipX - CursorW + 2, x1 = (float)tipX + 1, y = (float)centerY + 0.5f;
        canvas.FillTriangle(x0 - 1, y - 7.5f, x1 + 1, y, x0 - 1, y + 7.5f, CursorEdge);
        canvas.FillTriangle(x0, y - 6, x1 - 1, y, x0, y + 6, CursorRed);
    }

    static const char *ButtonLetter(Button b)
    {
        static const char *letters[] = { "A", "B", "X", "Y", "L", "R", "START", "SELECT", "ZL", "ZR" };
        return letters[(int)b];
    }

    static const Image *ButtonIcon(Button b)
    {
        switch (b)
        {
        case Button::A: return GameIconImage(GameIcon::ButtonA);
        case Button::B: return GameIconImage(GameIcon::ButtonB);
        case Button::X: return GameIconImage(GameIcon::ButtonX);
        case Button::Y: return GameIconImage(GameIcon::ButtonY);
        default:        return nullptr;
        }
    }

    // Width of the button's own badge (16 px circle for A/B/X/Y, a pill
    // with the name for the others).
    static s32 BadgeWidth(Button b)
    {
        if ((int)b <= (int)Button::Y)
            return 16;
        return UI::MeasureText(ButtonLetter(b), UI::TextStyle{ Font::Small, 1 }) + 8;
    }

    s32 PromptWidth(Button button, const std::string &label)
    {
        return 4 + BadgeWidth(button) + (label.empty() ? 0 : 4 + MeasureText(label, TextSize::Body)) + 6;
    }

    static std::vector<PromptHit> *s_promptSink = nullptr;
    void CapturePrompts(std::vector<PromptHit> *sink) { s_promptSink = sink; }
    bool HitPrompt(const std::vector<PromptHit> &hits, s32 x, s32 y, Button &out)
    {
        // Inside a prompt first (they sit 2 px apart: the slack let a tap on B pick Y), then the
        // nearest one within a few pixels.
        for (const PromptHit &h : hits)
            if (x >= h.r.x && x < h.r.Right() && y >= h.r.y - 5 && y < h.r.Bottom() + 5)
            {
                out = h.button;
                return true;
            }
        for (const PromptHit &h : hits)
            if (x >= h.r.x - 4 && x < h.r.Right() + 4 && y >= h.r.y - 5 && y < h.r.Bottom() + 5)
            {
                out = h.button;
                return true;
            }
        return false;
    }

    s32 DrawButtonPrompt(Canvas &canvas, s32 x, s32 y, Button button, const std::string &label)
    {
        const s32 w = PromptWidth(button, label);
        if (s_promptSink != nullptr && s_promptSink->size() < 16)
            s_promptSink->push_back(PromptHit{ Rect{ x, y, w, PromptHeight }, button });
        canvas.FillRoundRect(Rect{ x, y, w, PromptHeight }, PromptHeight / 2, PromptFill);
        const s32 bx = x + 4, by = y + (PromptHeight - 16) / 2;
        const Image *icon = ButtonIcon(button);
        if (GetSettings().glyphs != GlyphFamily::ThreeDS)
            DrawControllerBadge(canvas, Rect{ bx, by, BadgeWidth(button), 16 }, button, GetSettings().glyphs, ButtonName(button, GetSettings().glyphs));
        else if (icon != nullptr)
            DrawImage(canvas, *icon, bx, by);
        else
        {
            const Rect badge{ bx, by, BadgeWidth(button), 16 };
            canvas.FillRoundRect(badge, 8, Rgb(0xFF, 0xFF, 0xFF));
            canvas.FillRoundRect(Inset(badge, 1), 7, Rgb(0x10, 0x10, 0x10));
            UI::TextStyle s;
            s.font = Font::Small;
            s.color = Rgb(0xFF, 0xFF, 0xFF);
            s.align = Align::Center;
            UI::DrawText(canvas, ButtonLetter(button), badge, s);
        }
        if (!label.empty())
        {
            TextStyle s;
            s.color = PromptText;
            DrawText(canvas, FormatPromptText(label), Rect{ bx + BadgeWidth(button) + 4, y, w - BadgeWidth(button) - 8, PromptHeight }, s);
        }
        return w;
    }

    // --- Gauges ---

    GaugeLevel HpLevel(u32 value, u32 max)
    {
        if (value == 0 || max == 0)
            return GaugeLevel::Empty;
        if (value * 2 > max)
            return GaugeLevel::High;
        if (value * 5 > max)
            return GaugeLevel::Half;
        return GaugeLevel::Low;
    }

    GaugeLevel PpLevel(u32 value, u32 max)
    {
        if (value == 0 || max == 0)
            return GaugeLevel::Empty;
        if (value * 2 > max)
            return GaugeLevel::High;
        if (value * 4 > max)
            return GaugeLevel::Half;
        return GaugeLevel::Low;
    }

    s32 GaugeFill(u32 value, u32 max, s32 width)
    {
        if (max == 0 || value == 0 || width <= 0)
            return 0;
        if (value >= max)
            return width;
        const s32 fill = (s32)((uint64_t)value * width / max);
        return std::min(width - 1, std::max<s32>(1, fill));
    }

    static void DrawGauge(Canvas &canvas, const Rect &r, u32 value, u32 max, Color left, Color right,
                          u16 tag = 0, u16 ms = 0)
    {
        if (Modern(canvas))
        {
            // A rounded track with a solid fill: no black frame.
            const s32 radius = r.h / 2;
            canvas.FillRoundRect(r, radius, Rgb(0x05, 0x0C, 0x18, 0xD0));
            const s32 fill = GaugeFill(value, max, r.w);
            if (tag != 0)
            {
                // Tagged: always drawn (a sliver at zero), so the host can drain it to empty,
                // turning yellow and red as it passes those levels.
                canvas.TagHpFill(tag, ms, r.w, HpGreenR, HpYellowR, HpRedR);
                canvas.FillRoundRect(Rect{ r.x, r.y, fill > 0 ? std::max<s32>(fill, r.h) : 1, r.h },
                                     fill > 0 ? radius : 0, right);
            }
            else if (fill > 0)
                canvas.FillRoundRect(Rect{ r.x, r.y, std::max<s32>(fill, r.h), r.h }, radius, right);
            return;
        }
        canvas.FillRect(r, GaugeFrame);
        const Rect inner = Inset(r, 1);
        canvas.FillRect(inner, GaugeEmpty);
        const s32 fill = GaugeFill(value, max, inner.w);
        for (s32 i = 0; i < fill; i++)
            canvas.VLine(inner.x + i, inner.y, inner.h, Lerp(left, right, inner.w > 1 ? (float)i / (inner.w - 1) : 0.f));
    }

    void DrawHpBar(Canvas &canvas, const Rect &r, u32 hp, u32 maxHp, u16 tag, u16 ms)
    {
        switch (HpLevel(hp, maxHp))
        {
        case GaugeLevel::High:  DrawGauge(canvas, r, hp, maxHp, HpGreenL, HpGreenR, tag, ms); break;
        case GaugeLevel::Half:  DrawGauge(canvas, r, hp, maxHp, HpYellowL, HpYellowR, tag, ms); break;
        default:                DrawGauge(canvas, r, hp, maxHp, HpRedL, HpRedR, tag, ms); break;
        }
    }

    void DrawPpBar(Canvas &canvas, const Rect &r, u32 pp, u32 maxPp)
    {
        switch (PpLevel(pp, maxPp))
        {
        case GaugeLevel::High:  DrawGauge(canvas, r, pp, maxPp, HpGreenL, HpGreenR); break;
        case GaugeLevel::Half:  DrawGauge(canvas, r, pp, maxPp, HpYellowR, HpYellowL); break;
        default:                DrawGauge(canvas, r, pp, maxPp, HpRedL, HpRedR); break;
        }
    }

    Color PpTextColor(u32 pp, u32 maxPp)
    {
        switch (PpLevel(pp, maxPp))
        {
        case GaugeLevel::High:  return Rgb(0xFF, 0xFF, 0xFF);
        case GaugeLevel::Half:  return Rgb(0xFF, 0xFF, 0x1F);
        case GaugeLevel::Low:   return Rgb(0xFF, 0x9E, 0x37);
        default:                return Rgb(0xFF, 0x40, 0x40);
        }
    }

    // --- Types and moves ---

    // Battle_PLT_LOW_002_color_00..17 (a/0/6/7 entry 8): Window_main and
    // Window_line material colours (black, white), by type ID.
    static const TypeColors s_types[TypeCount] = {
        { Rgb(0x38, 0x34, 0x32), Rgb(0x9B, 0x9B, 0x82), Rgb(0x2B, 0x1B, 0x00), Rgb(0xCA, 0xC8, 0xBA) },  // Normal
        { Rgb(0x5B, 0x24, 0x1D), Rgb(0xA8, 0x80, 0x53), Rgb(0x2B, 0x00, 0x00), Rgb(0xD2, 0xB9, 0xA8) },  // Fighting
        { Rgb(0x19, 0x10, 0x78), Rgb(0x75, 0xBE, 0xFA), Rgb(0x06, 0x00, 0x2B), Rgb(0x8F, 0xB6, 0xF6) },  // Flying
        { Rgb(0x31, 0x19, 0x66), Rgb(0xCC, 0x57, 0xF4), Rgb(0x27, 0x00, 0x2B), Rgb(0xC3, 0x9E, 0xDD) },  // Poison
        { Rgb(0x5E, 0x51, 0x03), Rgb(0xE3, 0xCE, 0x31), Rgb(0x2B, 0x25, 0x00), Rgb(0xC8, 0xBF, 0x85) },  // Ground
        { Rgb(0x45, 0x28, 0x04), Rgb(0xA1, 0x91, 0x41), Rgb(0x2B, 0x17, 0x00), Rgb(0xC3, 0xC2, 0xA5) },  // Rock
        { Rgb(0x33, 0x3E, 0x01), Rgb(0xC4, 0xDA, 0x00), Rgb(0x1E, 0x25, 0x00), Rgb(0xC5, 0xD1, 0x8C) },  // Bug
        { Rgb(0x3F, 0x1E, 0x77), Rgb(0xA3, 0xA9, 0xC0), Rgb(0x16, 0x00, 0x31), Rgb(0x8D, 0x6D, 0xD8) },  // Ghost
        { Rgb(0x06, 0x1D, 0x31), Rgb(0x86, 0xA4, 0xB9), Rgb(0x00, 0x0D, 0x31), Rgb(0x9C, 0xAE, 0xBB) },  // Steel
        { Rgb(0x41, 0x0B, 0x00), Rgb(0xE4, 0x70, 0x32), Rgb(0x31, 0x00, 0x00), Rgb(0xD5, 0x94, 0x7E) },  // Fire
        { Rgb(0x00, 0x44, 0x5F), Rgb(0x17, 0xD1, 0xF2), Rgb(0x00, 0x2B, 0x31), Rgb(0x95, 0xF4, 0xFF) },  // Water
        { Rgb(0x0F, 0x4E, 0x00), Rgb(0xB8, 0xE4, 0x0A), Rgb(0x00, 0x25, 0x03), Rgb(0xB7, 0xF1, 0x9C) },  // Grass
        { Rgb(0x55, 0x58, 0x00), Rgb(0xDA, 0xDA, 0x00), Rgb(0x23, 0x25, 0x00), Rgb(0xF1, 0xF1, 0x53) },  // Electric
        { Rgb(0x5F, 0x07, 0x30), Rgb(0xEB, 0x4D, 0x77), Rgb(0x31, 0x00, 0x17), Rgb(0xFD, 0x47, 0x6E) },  // Psychic
        { Rgb(0x18, 0x2D, 0x37), Rgb(0x63, 0xEA, 0xD1), Rgb(0x00, 0x24, 0x1F), Rgb(0xBD, 0xF0, 0xFB) },  // Ice
        { Rgb(0x27, 0x00, 0x6D), Rgb(0x6D, 0x79, 0xE5), Rgb(0x19, 0x00, 0x32), Rgb(0xA7, 0x98, 0xFF) },  // Dragon
        { Rgb(0x47, 0x1B, 0x07), Rgb(0x93, 0x7E, 0x70), Rgb(0x1A, 0x0C, 0x13), Rgb(0xBF, 0x8D, 0x7C) },  // Dark
        { Rgb(0x6C, 0x02, 0x53), Rgb(0xFA, 0x85, 0xC5), Rgb(0x28, 0x00, 0x24), Rgb(0xF5, 0x89, 0xF7) },  // Fairy
    };

    TypeColors TypeColor(u8 type)
    {
        return s_types[type < TypeCount ? type : 0];
    }

    std::string Upper(const std::string &text)
    {
        std::string scratch;
        std::string out = UI::Tr(text, scratch);  // the table holds the mixed-case wording
        for (size_t i = 0; i < out.size(); i++)
        {
            const u8 c = (u8)out[i];
            if (c >= 'a' && c <= 'z')
                out[i] = (char)(c - 32);
            // UTF-8 Latin-1 lower case (C3 A0-BE, not C3 B7 "÷"): 0x20 down.
            else if (c == 0xC3 && i + 1 < out.size())
            {
                const u8 d = (u8)out[i + 1];
                if (d >= 0xA0 && d <= 0xBE && d != 0xB7)
                    out[i + 1] = (char)(d - 0x20);
                i++;
            }
        }
        return out;
    }

    void DrawCategoryPill(Canvas &canvas, const Rect &r, u8 category)
    {
        static const Color fills[3] = { Rgb(0x8C, 0x96, 0xA6), Rgb(0xF2, 0x6A, 0x2A), Rgb(0x3A, 0x78, 0xE0) };
        const Color fill = fills[category < 3 ? category : 0];
        const s32 rad = r.h / 2;
        canvas.FillRoundRect(r, rad, fill);
        // A soft light top half and a thin rim: the glossy look of the type plates.
        canvas.FillRoundRect(Rect{ r.x + 2, r.y + 1, r.w - 4, r.h / 2 - 1 }, rad - 2, Rgb(0xFF, 0xFF, 0xFF, 0x30));
        canvas.StrokeRoundRect(r, rad, Rgb(0x00, 0x00, 0x00, 0x40), 1);
        const float cx = r.x + r.w / 2.0f, cy = r.y + r.h / 2.0f, u = (r.h - 4) / 2.0f;
        const Color ink = Rgb(0xFF, 0xFF, 0xFF);
        if (category == 1)
        {
            // Physical: an eight-point burst.
            for (int k = 0; k < 8; k++)
            {
                const float a = k * 0.785398f, b = a + 0.392699f, c2 = a - 0.392699f;
                canvas.FillTriangle(cx + std::cos(a) * u * 1.15f, cy + std::sin(a) * u * 1.15f,
                                    cx + std::cos(b) * u * 0.45f, cy + std::sin(b) * u * 0.45f,
                                    cx + std::cos(c2) * u * 0.45f, cy + std::sin(c2) * u * 0.45f, ink);
            }
            canvas.FillRoundRect(Rect{ (s32)(cx - u * 0.5f), (s32)(cy - u * 0.5f), (s32)(u + 0.5f), (s32)(u + 0.5f) },
                                 (s32)(u * 0.5f), ink);
        }
        else if (category == 2)
        {
            // Special: rings.
            const s32 d1 = (s32)(u * 2.2f), d2 = (s32)(u * 1.5f), d3 = (s32)(u * 0.8f);
            canvas.FillRoundRect(Rect{ (s32)(cx - d1 / 2.0f), (s32)(cy - d1 / 2.0f), d1, d1 }, d1 / 2, ink);
            canvas.FillRoundRect(Rect{ (s32)(cx - d2 / 2.0f), (s32)(cy - d2 / 2.0f), d2, d2 }, d2 / 2, fill);
            canvas.FillRoundRect(Rect{ (s32)(cx - d3 / 2.0f), (s32)(cy - d3 / 2.0f), d3, d3 }, d3 / 2, ink);
        }
        else
        {
            // Status: a ring with a bar through it (nothing square poking out of the circle).
            const s32 d = (s32)(u * 2.1f);
            const Rect c{ (s32)(cx - d / 2.0f), (s32)(cy - d / 2.0f), d, d };
            canvas.FillRoundRect(c, d / 2, ink);
            canvas.FillRoundRect(Rect{ c.x + 2, c.y + 2, d - 4, d - 4 }, (d - 4) / 2, fill);
            canvas.FillRoundRect(Rect{ c.x + 3, (s32)cy - 1, d - 6, 2 }, 1, ink);
        }
    }

    s32 StatusPillWidth(const std::string &label)
    {
        return label.empty() ? 0 : std::max<s32>(28, MeasureText(label, TextSize::Small) + 12);
    }

    s32 DrawStatusPill(Canvas &canvas, const std::string &label, s32 x, s32 y, s32 h)
    {
        if (label.empty())
            return 0;
        h = std::max<s32>(h, 13);
        // The game's colours; dark letters on the light ones (PAR, FRZ).
        Color bg = Rgb(0x8A, 0x97, 0xA8), fg = WindowText;
        if (label == "PAR")      { bg = Rgb(0xE8, 0xBE, 0x1C); fg = Rgb(0x2A, 0x22, 0x08); }
        else if (label == "FRZ") { bg = Rgb(0x6C, 0xD4, 0xF0); fg = Rgb(0x0B, 0x2A, 0x3A); }
        else if (label == "BRN") bg = Rgb(0xE8, 0x5A, 0x48);
        else if (label == "PSN") bg = Rgb(0x9B, 0x52, 0xD0);
        else if (label == "FNT") bg = Rgb(0xC0, 0x3A, 0x3A);
        const Rect pill = { x, y, StatusPillWidth(label), h };
        canvas.FillRoundRect(pill, h / 2, bg);
        TextStyle st;
        st.size = TextSize::Small;
        st.color = fg;
        DrawPillText(canvas, label, pill, st);
        return pill.w;
    }

    s32 PokerusMarkWidth(u8 pokerus, s32 h)
    {
        h = std::max<s32>(h, 13);
        if ((pokerus & 0x0F) != 0) return std::max<s32>(34, MeasureText("PKRS", TextSize::Small) + 12);
        if ((pokerus & 0xF0) != 0) return h - 3;
        return 0;
    }

    s32 DrawPokerusMark(Canvas &canvas, u8 pokerus, s32 x, s32 y, s32 h)
    {
        h = std::max<s32>(h, 13);
        const s32 w = PokerusMarkWidth(pokerus, h);
        if (w == 0)
            return 0;
        const Color pink = Rgb(0xE0, 0x5A, 0xB0);
        if ((pokerus & 0x0F) != 0)
        {
            const Rect pill = { x, y, w, h };
            canvas.FillRoundRect(pill, h / 2, pink);
            TextStyle st;
            st.size = TextSize::Small;
            st.color = WindowText;
            DrawPillText(canvas, "PKRS", pill, st);
        }
        else
        {
            const s32 d = h - 3;
            canvas.FillRoundRect(Rect{ x, y + 1, d, d }, d / 2, pink);
            canvas.FillRoundRect(Rect{ x + d / 2 - 2, y + 1 + d / 2 - 2, 4, 4 }, 2, WindowText);
        }
        return w;
    }

    s32 DrawPillText(Canvas &canvas, const std::string &text, const Rect &pill, TextStyle style)
    {
        style.align = Align::Center;
        style.fit = true;
        style.maxHeight = pill.h - 3;
        const s32 side = std::min<s32>(4, pill.h / 3);
        return DrawText(canvas, text, Inset(pill, side, 0, side, 0), style);
    }

    void DrawTypePlate(Canvas &canvas, const Rect &r, u8 type, const std::string &name)
    {
        const TypeColors c = TypeColor(type);
        const s32 radius = r.h / 2;
        canvas.FillRoundRect(r, radius, c.lineDark);
        canvas.FillRoundRect(Inset(r, 1), radius - 1, Rgb(0xFF, 0xFF, 0xFF));
        const Rect fill = Inset(r, 2);
        FillGradient(canvas, fill, radius - 2, Lerp(c.light, Rgb(0xFF, 0xFF, 0xFF), 0.25f), c.light, Lerp(c.light, c.dark, 0.3f));
        TextStyle s;
        s.size = TextSize::Small;
        s.color = Rgb(0xFF, 0xFF, 0xFF);
        s.outline = c.lineDark;
        s.align = Align::Center;
        // Long names (PSYCHIC, ELECTRIC, FIGHTING) are shrunk to stay inside the plate (they
        // spilled out of it in the Bag's TM rows).
        s.fit = true;
        // ...and short enough to stay inside its oval: letters as tall as a line ran over the
        // white rim, top and bottom.
        s.maxHeight = r.h - 3;
        const std::string text = Upper(name);
        DrawText(canvas, text, Inset(r, 5, 0, 5, 0), s);   // clear of the plate's rim
    }

    void DrawMoveButton(Canvas &canvas, const Rect &r, u8 type, bool selected)
    {
        // The battle move buttons: dark outline, a light line on top, a
        // lighter upper half and a darker lower half.
        const TypeColors c = TypeColor(type);
        const s32 radius = 6;
        canvas.FillRoundRect(r, radius, c.lineDark);
        const Rect inner = Inset(r, 1);
        canvas.FillRoundRect(inner, radius - 1, c.lineLight);
        const Rect fill = Inset(inner, 0, 1, 0, 0);
        const s32 split = fill.h * 11 / 20;
        for (s32 dy = 0; dy < fill.h; dy++)
        {
            const float lift = selected ? 0.08f : 0.f;
            const float t = lift + (dy < split ? 0.8f - 0.1f * dy / std::max<s32>(1, split - 1)
                                               : 0.15f + 0.15f * (dy - split) / std::max<s32>(1, fill.h - split - 1));
            const s32 in = CornerInset(fill, radius - 1, dy);
            canvas.HLine(fill.x + in, fill.y + dy, fill.w - 2 * in, Lerp(c.dark, c.light, t));
        }
    }

    void DrawCategoryIcon(Canvas &canvas, s32 x, s32 y, u8 category)
    {
        const Image *icon = GameIconImage(GameIcon::Categories);
        const Rect src = CategoryIconRect(category);
        if (icon != nullptr)
        {
            DrawImage(canvas, *icon, x, y, &src);
            return;
        }
        static const Color colors[3] = { Rgb(0x9A, 0x9A, 0x9A), Rgb(0xFF, 0x5A, 0x00), Rgb(0x2A, 0x6A, 0xD8) };
        const Rect plate{ x + 1, y + 1, src.w - 2, src.h - 2 };
        canvas.FillRoundRect(plate, 3, Rgb(0x20, 0x20, 0x20));
        canvas.FillRoundRect(Inset(plate, 1), 2, colors[category < 3 ? category : 0]);
    }

    void DrawGender(Canvas &canvas, s32 x, s32 y, bool female)
    {
        // The icons are white; the game tints them (male blue sampled from
        // the Party screen).
        const Color tint = female ? Rgb(0xFF, 0x40, 0x60) : Rgb(0x00, 0x9A, 0xFB);
        const Image *icon = GameIconImage(female ? GameIcon::Female : GameIcon::Male);
        if (icon != nullptr)
        {
            DrawTinted(canvas, *icon, x, y, Rect{ 0, 0, icon->w, icon->h }, tint, false);
            return;
        }
        canvas.StrokeRoundRect(Rect{ x + 1, y + 1, 8, 8 }, 4, tint, 2);
        if (female)
            canvas.FillRect(Rect{ x + 4, y + 9, 2, 3 }, tint);
        else
            canvas.Line(x + 7.5f, y + 3.5f, x + 11.f, y + 0.5f, 2.f, tint);
    }

    void DrawShiny(Canvas &canvas, s32 x, s32 y)
    {
        // Five tips joined through an inset pentagon, within 10x10.
        static const float px[10] = { 5, 6.2f, 9.8f, 7, 8, 5, 2, 3, 0.2f, 3.8f };
        static const float py[10] = { 0, 3.4f, 3.4f, 5.6f, 9.5f, 7.2f, 9.5f, 5.6f, 3.4f, 3.4f };
        for (int i = 0; i < 10; i++)
        {
            const int next = (i + 1) % 10;
            canvas.FillTriangle(x + 5.f, y + 5.f, x + px[i], y + py[i], x + px[next], y + py[next], CursorRed);
        }
    }

    bool DrawBall(Canvas &canvas, s32 x, s32 y, u16 ballItem)
    {
        const GameAssets *assets = GetGameAssets();
        const Image *ball = assets != nullptr ? assets->Ball(ballItem) : nullptr;
        if (ball == nullptr)
            return false;
        DrawImage(canvas, *ball, x, y);
        return true;
    }
}
}
}
