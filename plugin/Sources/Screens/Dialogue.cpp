#include "Screens/Dialogue.hpp"
#include "Cursor.hpp"
#include "Buttons.hpp"

#include <array>

#include "ActionQueue.hpp"
#include "UI/Device.hpp"
#include "UI/Layer.hpp"
#include "UI/Record.hpp"
#include "UI/Theme.hpp"
#include "UI/SpeakerColors.hpp"
#include "Settings.hpp"
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "UI/IconService.hpp"
#include "UI/GameAssets.hpp"
#include <cstring>
#include "Widescreen.hpp"
#include "Screens/BattleScreen.hpp"
#include "Screens/Pelago.hpp"
#include "Screens/Boxes.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;
    namespace T = UI::Theme;

    // The speaker's tag colours (UI/SpeakerColors.hpp, from the modern Alola palette): by name, as
    // the game writes it, also with a title in front ("Professor Kukui", "Captain Ilima").
    static void SpeakerTag(const std::string &who, UI::Color &fill, UI::Color &text)
    {
        auto lower = [](std::string t) { for (char &c : t) c = (char)std::tolower((unsigned char)c); return t; };
        std::string name = lower(who);
        static const char *const titles[] = { "professor ", "prof. ", "captain ", "kahuna ", "aether president ", "dr. " };
        for (const char *t : titles)
            if (name.compare(0, std::strlen(t), t) == 0)
                name = name.substr(std::strlen(t));
        for (const UI::Theme::SpeakerColor &c : UI::Theme::SpeakerColors)
            if (lower(c.name) == name)
            {
                fill = c.fill;
                text = c.text;
                return;
            }
        fill = UI::Theme::SpeakerDefaultFill;
        text = UI::Theme::SpeakerDefaultText;
    }

    static std::string s_speakerTest;   // DialogueSpeakerTest
    void DialogueSpeakerTest(const std::string &name) { s_speakerTest = name == "off" ? std::string() : name; }
    static std::string s_lineTest;
    void DialogueLineTest(const std::string &text) { s_lineTest = text == "off" ? std::string() : text; }

    struct Lines { std::string line1, line2, name; bool choosing = false; };
    static Lines s_lines, s_draw;       // plugin thread; under s_lock
    // The field's story captions ("Three months later...", "The next day..."), in the HD font.
    struct Caption { std::string line1, line2; int alpha = 0; };
    static Caption s_cap, s_drawCap;
    static bool s_capDirty = false;
    static UI::Layer s_capLayer;
    static constexpr UI::Rect CapArea = { 40, 92, 320, 56 };
    static Mutex s_lock;
    static bool s_dirty = false;
    static int s_hideMode = 0;          // 0 none, 1 the field's talk window, 2 the evolution scene's
    static UI::Layer s_layer;
    // A wide strip above the bottom edge, with room above it for the speaker tag.
    static constexpr UI::Rect Area = { 40, 172, 320, 62 };
    // While Rotom talks: the same box, the layer reaching left and up for Rotom beside it.
    static constexpr UI::Rect RotomArea = { 0, 128, 360, 106 };
    static bool IsRotom(const std::string &name)
    {
        std::string n;
        for (char c : name) n += (char)std::tolower((unsigned char)c);
        return n == "rotom" || n.find("rotom") == 0;
    }

    // Stars Deluxe (hex's idea, owner, 4 Dec): Rotom beside the box when Rotom talks, so its
    // lines don't come out of nowhere. The game's own pixel icon for Rotom (read from the player's
    // game, a/0/6/2, like the Party's icons), crisp, in a round Alola medallion like the battle
    // portraits; it floats up and down (the host glides it between the two heights).
    static volatile u16 s_rotomIcon = 0;    // icon index once loaded (plugin thread)

    // Owner, 4 Dec: a hand-made pixel Rotom Dex, much smaller (v3). 18 x 16 pixels: the coral
    // body in three shades with its fin, the white screen face with blue eyes, the little arms;
    // a dark outline. Put in the middle of a 40 x 30 icon so it draws like the game's icons
    // (crisp, whole pixels). `rotomtest 1|2|icon` picks the size (test only).
    // -1: from the settings (Options > Rotom: vector 5 or pixel 6); `rotomtest N` forces one (test only).
    static volatile int s_rotomStyle = -1;
#include "UI/RotomArt.inc"

    // v7 (owner, 5 Dec: rebuilt so every part sits where it does on the real Rotom Dex, after 20
    // construction references; still our own drawing): a tall centred fin, near-flat shoulder
    // points, the body a rounded block with the screen centred low on it, paddles on zig-zags at
    // its sides and feet at its corners. Shapes from UI/RotomArt.inc (a 100 x 100 design box);
    // (x, y) its top left, s its scale. Mirrors .local/rotom/v7.py.
    static void DrawRotomDexV5(UI::Canvas &canvas, float x, float y, float s, bool blink = false)
    {
        namespace T = UI::Theme;
        const auto X = [&](float u) { return x + u * s; };
        const auto Y = [&](float v) { return y + v * s; };
        const UI::Color K = UI::Rgb(0x2E, 0x10, 0x16), R = UI::Rgb(0xE8, 0x3C, 0x3A), L = UI::Rgb(0xFF, 0x7E, 0x70),
                        D = UI::Rgb(0xB8, 0x26, 0x2C), E = UI::Rgb(0x84, 0x18, 0x22), Wt = UI::Rgb(0xFF, 0xFF, 0xFF),
                        G = UI::Rgb(0xC4, 0xCE, 0xDA);
        const float ow = std::max(0.8f, 1.5f * s);
        // A shape from the table, mirrored (100 - u) and/or scaled about (ax, ay).
        const auto shape = [&](const float *pts, int n, bool mirror, float k, float ax, float ay, UI::Color c) {
            float xy[2 * 60];
            for (int i = 0; i < n && i < 60; i++)
            {
                float u = pts[2 * i], v = pts[2 * i + 1];
                if (mirror) u = 100.0f - u;
                u = ax + (u - ax) * k; v = ay + (v - ay) * k;
                xy[2 * i] = X(u); xy[2 * i + 1] = Y(v);
            }
            canvas.FillPath(xy, n < 60 ? n : 60, c);
        };
        const auto outline = [&](const float *pts, int n, bool mirror) {
            for (int i = 0; i < n; i++)
            {
                const int j = (i + 1) % n;
                float u0 = pts[2 * i], u1 = pts[2 * j];
                if (mirror) { u0 = 100.0f - u0; u1 = 100.0f - u1; }
                canvas.Line(X(u0), Y(pts[2 * i + 1]), X(u1), Y(pts[2 * j + 1]), ow, K);
            }
        };
        const auto ell = [&](float cx, float cy, float rx, float ry, UI::Color c) {
            float xy[2 * 28];
            for (int i = 0; i < 28; i++) { const float t = 6.2831853f * i / 28; xy[2 * i] = X(cx + std::cos(t) * rx); xy[2 * i + 1] = Y(cy + std::sin(t) * ry); }
            canvas.FillPath(xy, 28, c);
        };
        const int nb = (int)(sizeof(RotomBody) / sizeof(float) / 2), np = (int)(sizeof(RotomPaddle) / sizeof(float) / 2);
        // Paddle hands on their zig-zags, behind the body.
        for (int side = 0; side < 2; side++)
        {
            const bool m = side == 1;
            const auto mx = [&](float u) { return m ? 100.0f - u : u; };
            const float zx[] = { 20, 64, 17, 66.5f, 19.5f, 69, 16.5f, 71.5f };
            for (int pass = 0; pass < 2; pass++)
                for (int i = 0; i < 3; i++)
                    canvas.Line(X(mx(zx[2 * i])), Y(zx[2 * i + 1]), X(mx(zx[2 * i + 2])), Y(zx[2 * i + 3]),
                                (pass ? 1.6f : 3.2f) * s, pass ? D : K);
            const float cxp = m ? 91.0f : 9.0f;
            shape(RotomPaddle, np, m, 1.0f, 0, 0, D);
            shape(RotomPaddle, np, m, 0.82f, cxp, 68.0f, R);
            outline(RotomPaddle, np, m);
            ell(cxp, 68.5f, 4.6f, 3.6f, K);
            ell(cxp, 68.5f, 3.6f, 2.6f, E);
            ell(cxp + (m ? 0.8f : -0.8f), 67.8f, 1.5f, 0.9f, L);
        }
        // Feet at the body's bottom corners.
        for (float fx : { 35.0f, 65.0f })
        {
            ell(fx, 96.0f, 7.0f, 4.2f, K);
            ell(fx, 95.8f, 5.8f, 3.1f, E);
            ell(fx - 1.5f, 95.0f, 2.4f, 1.0f, D);
        }
        // The body: shade, a lit inner shape, the colour, the outline; shoulder rivets.
        shape(RotomBody, nb, false, 1.0f, 0, 0, D);
        shape(RotomBody, nb, false, 0.95f, 44.0f, 26.0f, L);
        shape(RotomBody, nb, false, 0.91f, 52.0f, 44.0f, R);
        outline(RotomBody, nb, false);
        for (float rx : { 13.0f, 18.0f, 82.0f, 87.0f })
            ell(rx, (rx == 13.0f || rx == 87.0f) ? 47.5f : 49.5f, 1.4f, 1.4f, E);
        // The screen, centred on the lower body (27..73 x 57..90): an even dark frame and grey bezel
        // all round (owner: its border must be whole); the face is clipped to the glass.
        T::FillRoundPath(canvas, X(27.0f), Y(57.0f), 46 * s, 33 * s, 2.5f * s, K);
        T::FillRoundPath(canvas, X(28.4f), Y(58.4f), 43.2f * s, 30.2f * s, 1.8f * s, G);
        T::FillRoundPath(canvas, X(29.8f), Y(59.8f), 40.4f * s, 27.4f * s, 1.0f * s, Wt);
        const UI::Rect saved = canvas.GetClip();
        canvas.SetRoundClip(UI::Rect{ (s32)std::ceil(X(29.8f)), (s32)std::ceil(Y(59.8f)), (s32)std::floor(40.4f * s), (s32)std::floor(27.4f * s) }, 1);
        ell(50.0f, 76.5f, 16.5f, 10.5f, UI::Rgb(0x9C, 0xDC, 0xF8));
        ell(50.0f, 84.5f, 13.0f, 3.6f, UI::Rgb(0x58, 0xB4, 0xEC));
        // Friendly eyes (soft blue rim, blue iris, glints) and a small smile.
        for (int e = 0; e < 2 && blink; e++)
        {
            // Shut: a soft lash curve where the eye was.
            const float cx = e ? 58.0f : 42.0f;
            const float lc[] = { cx - 5, 68.0f, cx - 2.5f, 70.2f, cx + 2.5f, 70.2f, cx + 5, 68.0f };
            for (int i = 0; i < 3; i++)
                canvas.Line(X(lc[2 * i]), Y(lc[2 * i + 1]), X(lc[2 * i + 2]), Y(lc[2 * i + 3]), std::max(0.8f, 1.4f * s), UI::Rgb(0x1E, 0x4F, 0xA8));
        }
        for (int e = 0; e < 2 && !blink; e++)
        {
            const float cx = e ? 58.0f : 42.0f, ix = cx + (e ? -0.6f : 0.6f);
            ell(cx, 68.5f, 6.2f, 7.0f, UI::Rgb(0x6A, 0xA8, 0xE8));
            ell(cx, 68.5f, 5.3f, 6.1f, Wt);
            ell(ix, 69.3f, 3.8f, 4.5f, UI::Rgb(0x3A, 0x8E, 0xE8));
            ell(ix, 69.6f, 2.3f, 2.9f, UI::Rgb(0x1E, 0x4F, 0xA8));
            ell(cx - 0.9f, 67.0f, 1.6f, 1.6f, Wt);
            ell(cx + 1.6f, 71.6f, 0.7f, 0.7f, Wt);
        }
        {
            const float sm[] = { 45, 79, 47, 81, 50, 81.8f, 53, 81, 55, 79 };
            for (int i = 0; i < 4; i++)
                canvas.Line(X(sm[2 * i]), Y(sm[2 * i + 1]), X(sm[2 * i + 2]), Y(sm[2 * i + 3]), std::max(0.7f, 1.2f * s), UI::Rgb(0x1E, 0x4F, 0xA8));
        }
        canvas.SetClip(saved);
    }

    // The pixel version (Black / White style, 52 x 52 pixels from the v7 design): each row's runs
    // of one colour as one rect, at k layer units a pixel.
    static void DrawRotomPixelArt(UI::Canvas &canvas, s32 x, s32 y, s32 k, bool blink = false)
    {
        const auto colour = [](char c) -> UI::Color {
            switch (c)
            {
            case 'K': return UI::Rgb(0x2E, 0x10, 0x16); case 'R': return UI::Rgb(0xE8, 0x3C, 0x3A);
            case 'L': return UI::Rgb(0xFF, 0x7E, 0x70); case 'D': return UI::Rgb(0xB8, 0x26, 0x2C);
            case 'E': return UI::Rgb(0x84, 0x18, 0x22); case 'W': return UI::Rgb(0xFF, 0xFF, 0xFF);
            case 'S': return UI::Rgb(0x9C, 0xDC, 0xF8); case 's': return UI::Rgb(0x58, 0xB4, 0xEC);
            case 'N': return UI::Rgb(0x14, 0x2E, 0x86); case 'n': return UI::Rgb(0x3A, 0x74, 0xD8);
            case 'k': return UI::Rgb(0x12, 0x14, 0x1A); case 'G': return UI::Rgb(0xC4, 0xCE, 0xDA); case 'b': return UI::Rgb(0x6A, 0xA8, 0xE8); case 'i': return UI::Rgb(0x3A, 0x8E, 0xE8); case 'p': return UI::Rgb(0x1E, 0x4F, 0xA8);
            default: return UI::Rgb(0, 0, 0, 0);
            }
        };
        for (int r = 0; r < RotomPixelH; r++)
        {
            const char *row = (blink ? RotomPixelBlinkRows : RotomPixelRows)[r];
            for (int c = 0; c < RotomPixelW;)
            {
                const char ch = row[c];
                int e = c + 1;
                while (e < RotomPixelW && row[e] == ch) e++;
                if (ch != '.')
                    canvas.FillRect(UI::Rect{ x + c * k, y + r * k, (e - c) * k, k }, colour(ch));
                c = e;
            }
        }
    }

    // v4 (owner, 5 Dec: "game-level"): a cel-shaded Rotom Dex in the official art's style, redrawn
    // from scratch after studying its artwork (no official image used): the star-shaped coral
    // plate with its fin and pointed shoulders, the white screen with Rotom's black hood, big
    // navy-ringed eyes and a toothy grin, flat paddle hands with buttons on electric zig-zags,
    // little feet; dark outlines, light from the top left. Drawn smooth by the host. (x, y) is
    // the top left of its 66 x 58 design box, s its scale.
    static void DrawRotomDexArt(UI::Canvas &canvas, float x, float y, float s)
    {
        namespace T = UI::Theme;
        const auto X = [&](float u) { return x + u * s; };
        const auto Y = [&](float v) { return y + v * s; };
        const UI::Color K = UI::Rgb(0x34, 0x14, 0x1A), R = UI::Rgb(0xEE, 0x55, 0x4B), D = UI::Rgb(0xC2, 0x3D, 0x38),
                        E = UI::Rgb(0x96, 0x29, 0x2A), L = UI::Rgb(0xFF, 0x8E, 0x80), N = UI::Rgb(0x1E, 0x36, 0x88),
                        Wt = UI::Rgb(0xFF, 0xFF, 0xFF);
        const float ow = std::max(0.8f, 1.35f * s);
        const auto poly = [&](std::initializer_list<float> pts, UI::Color c) {
            float xy[40]; int n = 0;
            for (auto it = pts.begin(); it != pts.end() && n < 20; it += 2, n++) { xy[2 * n] = X(*it); xy[2 * n + 1] = Y(*(it + 1)); }
            canvas.FillPath(xy, n, c);
        };
        const auto stroke = [&](std::initializer_list<float> pts, float w) {
            const float *a = pts.begin(); const int n = (int)pts.size() / 2;
            for (int i = 0; i < n; i++)
            {
                const int j = (i + 1) % n;
                canvas.Line(X(a[2 * i]), Y(a[2 * i + 1]), X(a[2 * j]), Y(a[2 * j + 1]), w, K);
                T::FillCircle(canvas, X(a[2 * i]), Y(a[2 * i + 1]), w / 2, K);
            }
        };
        const auto ell = [&](float cx, float cy, float rx, float ry, UI::Color c) {
            float xy[2 * 28];
            for (int i = 0; i < 28; i++) { const float t = 6.2831853f * i / 28; xy[2 * i] = X(cx + std::cos(t) * rx); xy[2 * i + 1] = Y(cy + std::sin(t) * ry); }
            canvas.FillPath(xy, 28, c);
        };
        // Paddle hands and their zig-zags, behind the body.
        for (int side = 0; side < 2; side++)
        {
            const auto m = [&](float u) { return side ? 66.0f - u : u; };
            poly({ m(1), 30, m(12), 26, m(14), 41.5f, m(3), 45.5f }, R);
            poly({ m(1.8f), 30.6f, m(11.6f), 27, m(12.2f), 30, m(2.4f), 33.5f }, L);
            poly({ m(3), 45.5f, m(14), 41.5f, m(13.6f), 38.5f, m(3.2f), 42.5f }, D);
            stroke({ m(1), 30, m(12), 26, m(14), 41.5f, m(3), 45.5f }, ow);
            ell(m(7.5f), 36, 3.4f, 2.6f, K);
            ell(m(7.5f), 36, 2.6f, 1.8f, D);
            ell(m(7.1f), 35.5f, 1.2f, 0.7f, L);
            canvas.Line(X(m(15)), Y(31), X(m(12.5f)), Y(33), 1.6f * s, E);
            canvas.Line(X(m(12.5f)), Y(33), X(m(14.5f)), Y(35), 1.6f * s, E);
            canvas.Line(X(m(14.5f)), Y(35), X(m(12)), Y(37), 1.6f * s, E);
        }
        // Feet.
        for (float fx : { 28.0f, 38.0f })
        {
            ell(fx, 52.5f, 4.1f, 3.3f, K);
            ell(fx, 52.5f, 3.4f, 2.6f, E);
        }
        // The plate: fill, the shaded right side, the lit left edge, the outline.
        poly({ 33, 1, 38.5f, 17, 58, 10.5f, 50.5f, 29, 47.5f, 47, 33, 53, 18.5f, 47, 15.5f, 29, 8, 10.5f, 27.5f, 17 }, R);
        poly({ 39.5f, 17.5f, 58, 11, 50.5f, 29, 47.5f, 47, 34, 53, 34, 50, 46, 45, 48.5f, 29.5f, 54, 14.5f, 39.8f, 19.5f }, D);
        poly({ 33, 1, 27.5f, 17, 8, 10.5f, 10.5f, 11.5f, 28.5f, 19, 33, 6 }, L);
        stroke({ 33, 1, 38.5f, 17, 58, 10.5f, 50.5f, 29, 47.5f, 47, 33, 53, 18.5f, 47, 15.5f, 29, 8, 10.5f, 27.5f, 17 }, ow);
        ell(46, 18.5f, 1.0f, 1.0f, E);
        ell(49.5f, 16.5f, 1.0f, 1.0f, E);
        // The screen: a white panel, Rotom's light-blue face, its black hood behind the eyes.
        T::FillRoundPath(canvas, X(22.4f), Y(24.4f), 22.2f * s, 22.2f * s, 2.4f * s, K);
        T::FillRoundPath(canvas, X(23.4f), Y(25.4f), 20.2f * s, 20.2f * s, 1.8f * s, UI::Rgb(0xFA, 0xFC, 0xFF));
        T::FillRoundPath(canvas, X(24.4f), Y(32), 18.2f * s, 12.6f * s, 1.5f * s, UI::Rgb(0xA6, 0xDA, 0xF6));
        T::FillRoundPath(canvas, X(24.4f), Y(40.5f), 18.2f * s, 4.1f * s, 1.5f * s, UI::Rgb(0x6C, 0xB8, 0xEC));
        ell(34, 26.5f, 8.7f, 5.0f, UI::Rgb(0x16, 0x18, 0x1E));
        for (int e = 0; e < 2; e++)
        {
            const float cx = e ? 39.3f : 28.7f, px = e ? 38.4f : 29.6f;
            ell(cx, 27, 5.4f, 6.0f, N);
            ell(cx, 27, 4.0f, 4.6f, Wt);
            ell(px, 28.2f, 2.4f, 3.0f, UI::Rgb(0x24, 0x3E, 0x96));
            ell(px - 0.9f, 27, 0.95f, 0.95f, Wt);
        }
        // The grin: a navy smile with a row of teeth.
        poly({ 28.5f, 35, 39.5f, 35, 38.6f, 37.6f, 36.6f, 39.4f, 34, 40, 31.4f, 39.4f, 29.4f, 37.6f }, N);
        T::FillRoundPath(canvas, X(29.8f), Y(35.5f), 8.4f * s, 1.9f * s, 0.5f * s, Wt);
        for (float tx : { 31.9f, 34.0f, 36.1f })
            canvas.Line(X(tx), Y(35.5f), X(tx), Y(37.4f), std::max(0.5f, 0.45f * s), UI::Rgb(0xB8, 0xC8, 0xDA));
    }
    void DialogueRotomTest(int style) { s_rotomStyle = style > 7 ? -1 : style; }

    bool RotomMotion::Step(bool typed, bool freshLine)
    {
        t++;
        if (typed)
            typedAt = t;
        if (freshLine && t - lastHop > 150)
            hopAt = lastHop = t;
        // Float: 0..2 px on a slow sine (2.4 s); hop: up to 3 px more over 16 frames.
        static const s8 hop[] = { 1, 2, 3, 3, 3, 2, 1, 1 };
        s32 l = (s32)std::lround(1.0f + std::sin(6.2831853f * (float)(t % 144) / 144.0f));
        if (hopAt != 0 && t - hopAt < 16)
            l += hop[(t - hopAt) / 2];
        // A blink (6 frames) every ~2.5 s while the text prints, and once just after.
        if (t - typedAt < 40 && t - blinkAt > 150)
            blinkAt = t;
        const bool b = blinkAt != 0 && t - blinkAt < 6;
        const bool changed = l != lift || b != blink;
        lift = l;
        blink = b;
        return changed;
    }

    // The setting's style as a drawing style: 7 the game's art (5 if it didn't load), 5 vector, 6 pixel.
    static int RotomDrawStyle(void)
    {
        if (s_rotomStyle >= 0)
            return s_rotomStyle;
        const u8 style = GetSettings().rotomStyle;
        if (style == 2)
            return 6;
        if (style == 1)
            return 5;
        const UI::GameAssets *assets = UI::GetGameAssets();
        return assets != nullptr && assets->rotomArt.w > 0 ? 7 : 5;
    }

    void DrawRotomBeside(UI::Canvas &canvas, s32 boxX, s32 boxY, s32 lift, bool blink)
    {
        const int style = RotomDrawStyle() == 7 || RotomDrawStyle() == 6 ? RotomDrawStyle() : 5;
        if (style == 7)
        {
            // The game's own Rotom Dex art (the Pokedex title's, 128 px), 58 layer units (116 px on
            // screen: owner's pick, 5 Dec) by the box's corner, a soft shadow on the box's edge. It
            // floats and hops like the drawn ones; a still picture can't blink.
            const UI::GameAssets *assets = UI::GetGameAssets();
            if (assets != nullptr && assets->rotomArt.w > 0)
            {
                // Upright (turned at load): wider than tall, sized by height and centred on the
                // box's corner, the Pokedex at his feet just inside the box's edge.
                const UI::Image &art = assets->rotomArt;
                const s32 h = 54, w = art.h > 0 ? h * art.w / art.h : h;
                const s32 bx = std::max<s32>(0, boxX + 6 - w / 2), by = boxY + 9 - h - lift;
                UI::Theme::FillCircle(canvas, bx + w / 2.0f, (float)boxY + 8, h * (0.22f - 0.01f * lift),
                                      UI::Rgb(0x05, 0x0C, 0x18, 0x50));
                const UI::ImageView view{ art.rgba.data(), art.w, art.h, art.w * 4 };
                canvas.DrawImage(view, UI::Rect{ 0, 0, art.w, art.h }, UI::Rect{ bx, by, w, h },
                                 UI::ImageFilter::Bilinear, UI::Rgb(255, 255, 255));
                return;
            }
        }
        if (style == 6)
        {
            // v7 pixel, one layer unit a pixel (52 x 52), by the box's corner; its right edge
            // just short of a name tag at boxX + 14 (owner: it overlapped it).
            DrawRotomPixelArt(canvas, boxX + 12 - RotomPixelW, boxY + 7 - RotomPixelH - lift, 1, blink);
            return;
        }
        // v7 vector, the pixel one's size, with a soft shadow on the box's edge.
        const float sc = 0.52f, w = 100 * sc, h = 100 * sc;
        const float bx = boxX + 12 - w, by = boxY + 7 - h - (float)lift;
        UI::Theme::FillCircle(canvas, bx + w / 2, (float)boxY + 7, w * (0.30f - 0.015f * lift), UI::Rgb(0x05, 0x0C, 0x18, 0x50));
        DrawRotomDexV5(canvas, bx, by, sc, blink);
    }
    static const UI::PokeIcon &RotomPixel(void)
    {
        static UI::PokeIcon icon;
        static bool built = false;
        if (!built)
        {
            static const char *const rows[16] = {
                "........KK........", ".......KRRK.......", "......KRHRRK......", ".....KRRRRRRK.....",
                "...KKRHRRRRRRKK...", "...KRWWWWWWWWRK...", "...KRWbbWWbbWRK...", "KK.KRWBBWWBBWRK.KK",
                "KRKKRWBbWWBbWRKKRK", ".KRKRWWWwwWWWRKRK.", "..KKRwWWWWWWwRKK..", "...KRRRRRRRRRRK...",
                "...KRrRRRRRRrRK...", "...KRRYRRRRRRRK...", "....KrrrrrrrrK....", ".....KKKKKKKK....." };
            const auto c = [](u8 r, u8 g, u8 b) { return (u16)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1); };
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 18; x++)
                {
                    u16 v = 0;
                    switch (rows[y][x])
                    {
                    case 'K': v = c(0x3A, 0x1C, 0x24); break;   // outline
                    case 'R': v = c(0xEC, 0x4B, 0x3F); break;   // body
                    case 'H': v = c(0xFF, 0x96, 0x80); break;   // light
                    case 'r': v = c(0xB0, 0x2E, 0x2C); break;   // shade
                    case 'W': v = c(0xF6, 0xFA, 0xFF); break;   // screen
                    case 'w': v = c(0xC6, 0xD6, 0xE6); break;   // screen shade
                    case 'b': v = c(0x1B, 0x2A, 0x5C); break;   // eye edge, pupil
                    case 'B': v = c(0x3D, 0xA5, 0xF2); break;   // eye
                    case 'Y': v = c(0xFF, 0xD3, 0x4A); break;   // dot
                    default: break;
                    }
                    icon.px[(7 + y) * UI::PokeIconW + 11 + x] = v;
                }
            icon.index = 0xFFFFFFFE;
            built = true;
        }
        return icon;
    }
    static volatile bool s_rotomUp = false;
    // Owner, 5 Dec: "a gentle float and a hop or a blink or two while talking. dont do crazy
    // animations". The float is a slow 0..2 px sine (2.4 s); a 3 px hop when a new line starts;
    // a blink (eyes shut 6 frames) every ~2.5 s while the text prints. Logic thread sets these.
    static volatile s32 s_rotomLift = 0;
    static volatile bool s_rotomBlink = false;
    static void DrawRotomBadge(UI::Canvas &canvas, float cx, float cy)
    {
        namespace T = UI::Theme;
        const float r = 25.0f;
        T::FillCircle(canvas, cx, cy + 1.5f, r + 0.5f, UI::Rgb(0x05, 0x0C, 0x18, 0x70));
        T::FillCircle(canvas, cx, cy, r, UI::Rgb(0xFF, 0xFF, 0xFF, 0xF2));
        if (!canvas.Gradient(UI::Rect{ (s32)(cx - r + 2), (s32)(cy - r + 2), (s32)(2 * r - 4), (s32)(2 * r - 4) }, (s32)(r - 2),
                             UI::Rgb(0x2A, 0xB3, 0xC9), UI::Rgb(0x16, 0x84, 0xBC), UI::Rgb(0x15, 0x4F, 0x99)))
            T::FillCircle(canvas, cx, cy, r - 2, UI::Rgb(0x16, 0x84, 0xBC));
        T::FillCircle(canvas, cx - r * 0.25f, cy - r * 0.35f, r * 0.45f, UI::Rgb(0xFF, 0xFF, 0xFF, 0x18));
        UI::Icons::Lock();
        if (const UI::PokeIcon *icon = s_rotomIcon ? UI::Icons::Find(s_rotomIcon) : nullptr)
        {
            // At 2x (whole pixels, crisp), kept inside the medallion.
            const UI::Rect saved = canvas.GetClip();
            const UI::Rect inner = { (s32)(cx - r + 2), (s32)(cy - r + 2), (s32)(2 * r - 4), (s32)(2 * r - 4) };
            canvas.SetRoundClip(inner, inner.w / 2);
            canvas.Tag(71, 600);   // floats: glides between its two heights
            UI::DrawPokeIconIn(canvas, *icon, UI::Rect{ (s32)cx - UI::PokeIconW, (s32)cy - UI::PokeIconH - (s_rotomUp ? 4 : 0) + 2,
                                                        2 * UI::PokeIconW, 2 * UI::PokeIconH });
            canvas.SetClip(saved);
        }
        UI::Icons::Unlock();
    }

    // A tap on the field's HD message box (phones, Mac; host flag 8) is A, as the button: the
    // game's touch screen spans the picture there, so the touch is hidden from the game and the
    // host's tap block is lifted while the box waits (no choice list up).
    static bool s_takesTaps = false;
    bool DialogueTakesTaps(void) { return s_takesTaps; }
    static void DialogueTaps(bool boxUp)
    {
        static bool s_was = false;
        static u32 s_after = 0;
        const bool take = boxUp && UI::Record::HostTapsOnPicture();
        if (take) s_after = 12;
        else if (s_after > 0) s_after--;
        s_takesTaps = take;
        CursorHideTouch(4, take || s_after > 0);
        u32 tx = 0, ty = 0;
        const bool touching = CaptureRealTouch(tx, ty);
        const bool began = touching && !s_was;
        s_was = touching;
        if (!take || !began)
            return;
        float x, y;
        TouchToLayer(tx, ty, x, y);
        if (x >= Area.x && x < Area.Right() && y >= Area.y && y < Area.Bottom())
            ButtonsPress(Key::A, 3);
    }

    void DialogueUpdate(u32 sceneManager, const std::string &scene)
    {
        {
            Caption cap;
            // The story captions ("Three months later..." at the end of the intro's opening movie,
            // scene main:0064787C; "The next day..." in the field).
            const bool field = UI::Record::HostActive() && (scene == SceneField || scene == "main:0064787C");
            SetStoryCaptionHidden(field);
            if (field && StoryCaption(cap.line1, cap.line2, cap.alpha))
                cap.alpha = cap.alpha / 16 * 16 + (cap.alpha >= 248 ? 15 : 0);   // redraw in 16 steps of the fade
            else
                cap = Caption();
            if (cap.line1 != s_cap.line1 || cap.line2 != s_cap.line2 || cap.alpha != s_cap.alpha)
            {
                s_lock.Lock();
                s_drawCap = s_cap = cap;
                s_capDirty = true;
                s_lock.Unlock();
            }
        }
        Lines now;
        const bool boxMenu = scene == SceneBox && BoxesMenuUp();
        // The look picker and the name entry use the field's talk window (Pos_TalkWindow).
        const bool place = scene == SceneField || scene == "HeroSelect" || scene == "StrInput" || BattleScreenCatchQuestion();
        // The evolution scene's messages ("What? Weedle is evolving!", "Congratulations! ..."):
        // the same two-line layout as the Options description (Null_Text1 < Null_Text).
        const bool evolution = scene == "Evolution";
        // The intro (a new game: Kukui's video call, the look picker, the name entry) has its own
        // message box, which showed in the game's look (owner's playtest, 28 Nov).
        // The same scene also shows the game's explanation pictures with the field's talk window
        // (Kukui's Z-Power lesson after the first trial: TextMsg_00 / _01 < Pos_Text < Pos): its
        // text was hidden with the intro box's and never drawn (hex's report, beta.7).
        // Poké Pelago runs in the same scene (its Resort module loaded): not the intro. Its
        // panes share the intro box's names (BG_00, Cur_00...), and hiding them, with the taps
        // held back, left Mohn's hut menu taking no input at all (Tiñin, beta.9, 8 Dec).
        const bool intro = scene == "main:0064787C" && !PelagoDetected(sceneManager, scene);
        const bool on = UI::Record::HostActive()
                        && (intro ? IntroMessageLines(now.line1, now.line2)
                                        || FieldDialogueLines(now.line1, now.line2, now.name)
                            : boxMenu ? BoxMessageLines(now.line1, now.line2)
                            : evolution ? OptionsDescription(now.line1, now.line2)
                                        : place && FieldDialogueLines(now.line1, now.line2, now.name));
        if (!on)
            now = Lines();
        // Test only (`speakertest NAME`, `speakertest off`): the tag shows NAME on any message, so
        // each speaker's colour can be checked by eye.
        if (!now.line1.empty() && !s_speakerTest.empty())
            now.name = s_speakerTest;
        // Test only (`linetest TEXT`): a message in the field with the test speaker (previews).
        if (now.line1.empty() && !s_lineTest.empty() && scene == SceneField && UI::Record::HostActive())
        {
            now.line1 = s_lineTest;
            now.name = s_speakerTest.empty() ? std::string("Rotom") : s_speakerTest;
        }
        // A choice list is waiting (Buy / Sell, Yes / No): no "press A" arrow then.
        if (!now.line1.empty())
        {
            std::vector<std::string> labels;
            int cursor = -1;
            now.choosing = (FieldChoices(labels, cursor) && !labels.empty()) || ShopCounterUp();
        }
        // Also after a catch (the Pokedex's "Please select a Pokemon to swap from your party."),
        // in an evolution and in the intro: the same HD box, where a tap did nothing and a
        // touch-only player was stuck (Thor, 7 Dec).
        DialogueTaps((scene == SceneField || BattleScreenCatchQuestion() || evolution || intro)
                     && !now.line1.empty() && !now.choosing);
        // The PC's question under its slot menu drops out for a few frames while the menu's
        // cursor moves: hold it (it faded out and back in on every move).
        static u32 s_frame = 0, s_seenAt = 0;
        s_frame++;
        if (!now.line1.empty())
            s_seenAt = s_frame;
        else if (scene == SceneBox && !s_lines.line1.empty() && (s_frame - s_seenAt <= 30 || boxMenu))
            now = s_lines;
        // Rotom talking: its icon loaded (once), and the float's beat (every 0.6 s).
        if (!now.line1.empty() && IsRotom(now.name))
        {
            if (s_rotomIcon == 0 || UI::Icons::Find(s_rotomIcon) == nullptr)
            {
                std::vector<std::string> iconLog;
                const u16 idx = UI::Icons::Index(479, 0, 0, false);
                if (idx != 0 && UI::Icons::Load(&idx, 1, iconLog))
                    s_dirty = true;
                s_rotomIcon = idx;
            }
            static RotomMotion s_motion;
            static std::string s_prev1;
            // A new line, not the same one typing on: neither is the start of the other.
            const size_t n = std::min(s_prev1.size(), now.line1.size());
            const bool fresh = !now.line1.empty() && (n == 0 || now.line1.compare(0, n, s_prev1, 0, n) != 0);
            const bool typed = now.line1 != s_prev1 || now.line2 != s_lines.line2;
            s_prev1 = now.line1;
            if (s_motion.Step(typed, fresh))
            {
                s_rotomLift = s_motion.lift;
                s_rotomBlink = s_motion.blink;
                s_lock.Lock();
                s_dirty = true;
                s_lock.Unlock();
            }
        }
        if (now.line1 != s_lines.line1 || now.line2 != s_lines.line2 || now.name != s_lines.name
            || now.choosing != s_lines.choosing)
        {
            s_lock.Lock();
            s_draw = s_lines = now;
            s_dirty = true;
            s_lock.Unlock();
        }
        // The window is hidden for as long as the host draws in the field, not only while
        // text is up: its frame fades in a few frames before the text is there.
        // In the evolution scene: its window (Window_00 / _01), text and arrow (prefix match).
        const int hide = !UI::Record::HostActive() ? 0 : place ? 1 : evolution ? 2 : intro ? 3 : 0;
        if (hide != s_hideMode)
        {
            static const char *const field[] = { "Pos_TalkWindow" };
            static const char *const evo[] = { "Window_0", "Null_Text", "Cursor_0" };
            static const char *const introBox[] = { "TextMsg_0", "BG_00", "Cur_00", "Pos_TalkWindow" };
            if (hide == 2)
                SetHiddenPanes(evo, 3, 1);
            else if (hide == 3)
                SetHiddenPanes(introBox, 4, 1);
            else
                SetHiddenPanes(field, hide ? 1 : 0, 1);
            s_hideMode = hide;
        }
    }

    bool DialogueOnScreen(const Screen &screen)
    {
        if (!screen.IsTop)
            return false;
        if (!UI::Record::HostActive())
        {
            s_layer.Hide();
            s_capLayer.Hide();
            return false;
        }
        if (!s_lock.TryLock())
        {
            if (s_drawCap.line1.empty() && s_drawCap.line2.empty())
                s_capLayer.Hide();
            else
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                bool fresh = s_capDirty;
                if (!s_capLayer.Matches(fb))
                {
                    s_capLayer.Setup(fb, CapArea, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_capLayer.Begin();
                    if (canvas.Recording())
                    {
                        const u8 a = (u8)(s_drawCap.alpha > 255 ? 255 : s_drawCap.alpha);
                        T::TextStyle text;
                        text.size = T::TextSize::Body;
                        text.color = UI::Rgb(0xF2, 0xF4, 0xF8, a);
                        text.align = UI::Align::Center;
                        const bool two = !s_drawCap.line2.empty();
                        T::DrawText(canvas, s_drawCap.line1, UI::Rect{ CapArea.x, CapArea.y + (two ? 6 : 16), CapArea.w, 22 }, text);
                        if (two)
                            T::DrawText(canvas, s_drawCap.line2, UI::Rect{ CapArea.x, CapArea.y + 28, CapArea.w, 22 }, text);
                        // A short gold rule under it, the Stars Deluxe accent.
                        const s32 rw = 48;
                        canvas.FillRoundRect(UI::Rect{ CapArea.x + (CapArea.w - rw) / 2, CapArea.Bottom() - 4, rw, 2 }, 1,
                                             UI::Rgb(0xFF, 0xC9, 0x3C, (u8)(a * 3 / 4)));
                    }
                }
                s_capLayer.Present(fb);
            }
            s_capDirty = false;
            const bool show = !s_draw.line1.empty() || !s_draw.line2.empty();
            if (!show)
                s_layer.Hide();
            else
            {
                const UI::Surface fb = SurfaceFromScreen(screen);
                bool fresh = s_dirty;
                const bool rotom = IsRotom(s_draw.name);
                const UI::Rect area = rotom ? RotomArea : Area;
                if (!s_layer.Matches(fb) || s_layer.Area().x != area.x || s_layer.Area().y != area.y)
                {
                    s_layer.Setup(fb, area, 0, nullptr, 0);
                    fresh = true;
                }
                if (fresh)
                {
                    UI::Canvas canvas = s_layer.Begin();
                    if (canvas.Recording())
                    {
                        const UI::Rect box = { Area.x, Area.y + 14, Area.w, Area.h - 14 };
                        canvas.Shadow(box, 14);
                        canvas.FillRoundRect(box, 14, UI::Rgb(0x0E, 0x1B, 0x2E, 0xC0));
                        canvas.StrokeRoundRect(box, 14, T::SurfaceEdge, 1);
                        T::TextStyle text;
                        text.size = T::TextSize::Small;
                        text.color = T::WindowText;
                        const bool two = !s_draw.line2.empty();
                        canvas.SetReveal(true);
                        T::DrawText(canvas, s_draw.line1, UI::Rect{ box.x + 16, box.y + (two ? 7 : 15), box.w - 44, 16 }, text);
                        if (two)
                            T::DrawText(canvas, s_draw.line2, UI::Rect{ box.x + 16, box.y + 25, box.w - 44, 16 }, text);
                        canvas.SetReveal(false);
                        // "Press A": a small gold arrow at the lower right.
                        const float ax = (float)box.Right() - 22, ay = (float)box.Bottom() - 16;
                        if (!s_draw.choosing)
                            canvas.FillTriangle(ax, ay, ax + 10, ay, ax + 5, ay + 7, T::SunGold);
                        if (!s_draw.name.empty())
                        {
                            // The speaker's own colour (owner, 4 Dec: hex's idea, done so it reads
                            // well): a light pill with dark text in the same hue, a soft shadow and
                            // a thin light rim so it sits on the glass.
                            UI::Color fill, ink;
                            SpeakerTag(s_draw.name, fill, ink);
                            T::TextStyle tag = text;
                            tag.color = ink;
                            tag.align = UI::Align::Center;
                            const s32 w = T::MeasureText(s_draw.name, T::TextSize::Small) + 26;
                            const UI::Rect plate = { box.x + 14, Area.y, w, 22 };
                            canvas.Shadow(plate, 11);
                            canvas.FillRoundRect(plate, 11, fill);
                            canvas.StrokeRoundRect(plate, 11, UI::Rgb(0xFF, 0xFF, 0xFF, 0x55), 1);
                            T::DrawText(canvas, s_draw.name, UI::Rect{ plate.x + 4, plate.y + 3, plate.w - 8, 16 }, tag);
                        }
                        // Rotom talking: Rotom itself, beside the box's left end, overlapping its corner.
                        if (rotom)
                        {
                            canvas.Group(70);   // slides in with the box
                            const int style = RotomDrawStyle();
                            if (style == 0)
                                DrawRotomBadge(canvas, 27.0f, (float)box.y + 2.0f);   // v2: the game's icon
                            else if (style == 5 || style == 6 || style == 7)
                                DrawRotomBeside(canvas, box.x, box.y, s_rotomLift, s_rotomBlink);
                            else if (style == 3)
                            {
                                // v4: about the size of the name tag and a half, by the box's corner;
                                // it floats (the host can't glide paths, so it steps 1 px).
                                const float sc = 0.52f, w = 66 * sc, h = 58 * sc;
                                const float bx = box.x - w / 2 + 3, by = box.y + 6 - h - (s_rotomUp ? 1.0f : 0.0f);
                                UI::Theme::FillCircle(canvas, bx + w / 2, (float)box.y + 7, w * 0.3f, UI::Rgb(0x05, 0x0C, 0x18, 0x50));
                                DrawRotomDexArt(canvas, bx, by, sc);
                            }
                            else
                            {
                                // v3: the pixel Rotom Dex by the box's top-left corner, its feet just
                                // inside the box's edge, a soft shadow under it; it floats.
                                const s32 k = style == 1 ? 1 : 2;
                                const s32 w = 18 * k, h = 16 * k, x = box.x - w / 2 + 2, bottom = box.y + 6;
                                UI::Theme::FillCircle(canvas, x + w / 2.0f, bottom + 1.0f, w * 0.32f, UI::Rgb(0x05, 0x0C, 0x18, 0x60));
                                canvas.Tag(71, 600);
                                UI::DrawPokeIconIn(canvas, RotomPixel(), UI::Rect{ x - 11 * k, bottom - h - 7 * k - (s_rotomUp ? k : 0),
                                                                                   UI::PokeIconW * k, UI::PokeIconH * k });
                            }
                            canvas.Group(0);
                        }
                    }
                }
                s_layer.SetLevel(1);
                s_layer.Present(fb);
            }
            s_dirty = false;
            s_lock.Unlock();
        }
        return false;
    }
}
