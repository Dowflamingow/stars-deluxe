#include "Widescreen.hpp"
#include "UI/Record.hpp"
#include "Actions.hpp"

#include <CTRPluginFramework.hpp>
#include <initializer_list>

#include "ActionQueue.hpp"
#include "Battle.hpp"
#include "Box.hpp"
#include "Buttons.hpp"
#include "Cursor.hpp"
#include "Framebuffer.hpp"
#include "InputCapture.hpp"
#include "Scene.hpp"
#include "QuickSave.hpp"
#include "Screens/MoveLearn.hpp"
#include "Screens/Pelago.hpp"
#include "Screens/FestivalPlaza.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static_assert(ActionKeyB == (u32)Key::B, "action key B");
    constexpr bool WorldFlagsDisjoint(std::initializer_list<u32> flags)
    {
        u32 seen = 0;
        for (u32 flag : flags)
        {
            if (seen & flag) return false;
            seen |= flag;
        }
        return true;
    }

    static_assert(WorldFlagsDisjoint({
        WorldXMenu, WorldBattleCommand, WorldXMenuPage2, WorldBattleMoves,
        WorldBattleMega, WorldBattleZ, WorldBattleZList, WorldBattleZSlotMask,
        WorldTrainerBattle, WorldPartyList, WorldBoxIdle, WorldBoxModal,
        WorldBoxCarrying, WorldLearnAsk, WorldLearnList, WorldLearnConfirm,
        WorldSaveAsk, WorldSaveDone, WorldSaveIdle, WorldPelagoIsle,
        WorldPelagoAsk, WorldPelagoMessage, WorldPelagoClear, WorldFestivalActive,
        WorldFestivalHub, WorldFestivalQuit, WorldFestivalField, WorldRoyalBattle
    }), "World flags must not overlap");
    static_assert(ActionKeyX == (u32)Key::X, "action key X");

    // The X menu is an overlay inside FieldRo, so the scene doesn't show it;
    // these bottom-screen pixels do. Ultra Sun's background is yellow; Ultra
    // Moon's is light blue (animated, 137..161 / 219..252 / 244..255 measured).
    // The Save bar and its blue Y corner are the same in both. In the field
    // they are Rotom's red frame. Colours from screenshots of the X menu and
    // the field (analysis/private/shots/ui3-*).
    struct PixelProbe
    {
        u16 x, y;
        u8 r, g, b;
    };

    // The Save bar at the bottom right: its notebook icon, and the bar's blue above the word.
    // The word's own row is no good: "Guardar" (Spanish) reaches x 262 where "Save" leaves the
    // bar blue, so in Spanish the menu was never seen (tester, Windows, beta.7: the HD menu went
    // after a moment, the press retry closed the game's menu, the next X showed it in the corner).
    static const PixelProbe XMenuProbe[] =
    {
        { 300, 225, 229, 255, 246 },
        { 240, 213, 72, 204, 253 },
    };
    static const PixelProbe XMenuBackground[] =
    {
        { 10, 120, 249, 233, 134 },
        { 10, 120, 149, 236, 250 },
    };
    static const s32 ProbeTolerance = 40;

    // The page arrow: on page 1 it points right at the top right, on page 2
    // left at the top left (same blue; the other corner is the yellow
    // background). Colours from screenshots of both pages (p2-2 x1, x2).
    static const PixelProbe XMenuPage2Probe = { 16, 12, 119, 187, 255 };

    // The Party screen's plain list: the bottom bar's Y and X buttons (blue,
    // the white edge between them). A slot menu dims them, move mode and
    // messages cover them with a text box. Colours from screenshots of the
    // Party screen in each state (p2-3, docs/PARTY-UI.md).
    static const PixelProbe PartyListProbe[] =
    {
        { 120, 226, 90, 182, 255 },
        { 205, 226, 255, 255, 255 },
        { 310, 226, 90, 182, 255 },
    };

    static volatile bool s_xmenuSeen = false;   // written by the OSD callback
    static volatile BattlePower s_powerSeen = BattlePower::None;
    static volatile u32 s_powerFrame = 0;
    static volatile u8 s_zSlotsSeen = 0;
    static BattlePowerPixel s_powerPixels[16];
    static volatile bool s_partyListSeen = false;
    static volatile bool s_page2Seen = false;

    static ActionRunner s_runner;
    static ActionWorld s_world;
    static u32 s_frames = 0;
    static u32 s_startFrame = 0;
    static bool s_capturing = false;
    static u32 s_savedCapture = 0;              // capture request before the action

    static bool Near(u8 a, u8 b)
    {
        const s32 d = (s32)a - (s32)b;
        return d <= ProbeTolerance && d >= -ProbeTolerance;
    }

    static bool Matches(const FbLayout &fb, const PixelProbe &p)
    {
        u8 r, g, b;
        DecodePixel(fb.origin + (s32)p.x * fb.stepX + (s32)p.y * fb.stepY, fb.format, r, g, b);
        return Near(r, p.r) && Near(g, p.g) && Near(b, p.b);
    }

    // Independently sampled even with native screens disabled: action close
    // must use the same guards. Ask briefly holds through missing samples;
    // recognised changes invalidate it immediately.
    static Mutex s_pelagoLock;
    static u32 s_pelagoBottom = 0, s_pelagoTop = 0;
    static bool s_pelagoWatching = false;
    static PelagoBottomProbe s_pelagoBottomProbe;
    static u32 s_pelagoTopCandidate = 0, s_pelagoTopHits = 0;

    static void WatchPelago(u32 sceneManager, const std::string &scene)
    {
        const bool pelago = PelagoDetected(sceneManager, scene);
        s_pelagoLock.Lock();
        if (pelago != s_pelagoWatching)
        {
            s_pelagoWatching = pelago;
            s_pelagoBottom = s_pelagoTop = 0;
            s_pelagoBottomProbe = PelagoBottomProbe{};
            s_pelagoTopHits = 0;
        }
        s_pelagoLock.Unlock();
    }

    static void SamplePelago(const Screen &screen)
    {
        if (s_pelagoLock.TryLock()) return; // never block the drawing thread
        if (!s_pelagoWatching)
        {
            s_pelagoBottom = s_pelagoTop = 0;
            s_pelagoBottomProbe = PelagoBottomProbe{};
            s_pelagoTopHits = 0;
            s_pelagoLock.Unlock();
            return;
        }
        const FbLayout fb = GetLayout(screen);
        const auto &points = screen.IsTop ? PelagoMessagePoints() : PelagoSamplePoints();
        Sample samples[PelagoBottomSampleCount];
        // In widescreen the game's top-screen 2D is squeezed about x=200 (Widescreen.cpp), so
        // points measured at 5:3 move toward the centre. Without this the leave question was
        // never recognised at 16:9 and Poké Pelago could not be left.
        const float squeeze = screen.IsTop ? WidescreenSqueeze() : 1.0f;
        for (u32 i = 0; i < points.size(); ++i)
        {
            s32 x = points[i].x;
            if (squeeze > 1.0f)
                x = (s32)(200.0f + (x - 200) / squeeze + 0.5f);
            DecodePixel(fb.origin + x * fb.stepX + points[i].y * fb.stepY,
                        fb.format, samples[i].r, samples[i].g, samples[i].b);
        }
        if (screen.IsTop)
        {
            const u32 flags = PelagoMessage(samples) ? WorldPelagoMessage : 0;
            s_pelagoTopHits = flags == s_pelagoTopCandidate ? (s_pelagoTopHits < 3 ? s_pelagoTopHits + 1 : 3) : 1;
            s_pelagoTopCandidate = flags;
            s_pelagoTop = s_pelagoTopHits >= 3 ? flags : 0;
        }
        else
            s_pelagoBottom = s_pelagoBottomProbe.Update(PelagoBottomFlags(samples));
        s_pelagoLock.Unlock();
    }

    // Festival exit guards have an independent observer, also while the bar
    // is hidden during the action. Never infer exit from FieldRo alone.
    static Mutex s_festivalLock;
    static bool s_festivalWatching = false;
    static u32 s_festivalBottom = 0;
    static FestivalPlazaProbe s_festivalProbe;

    static bool WatchFestival(u32 sceneManager, const std::string &scene)
    {
        const bool active = FestivalPlazaDetected(sceneManager, scene);
        s_festivalLock.Lock();
        if (active != s_festivalWatching)
        {
            s_festivalWatching = active;
            s_festivalBottom = 0;
            s_festivalProbe = FestivalPlazaProbe{};
        }
        s_festivalLock.Unlock();
        return active;
    }
    static void SampleFestival(const Screen &screen)
    {
        if (screen.IsTop || s_festivalLock.TryLock()) return;
        if (s_festivalWatching)
        {
            const FbLayout fb = GetLayout(screen);
            const auto &points = FestivalPlazaSamplePoints();
            Sample samples[FestivalSampleCount];
            for (u32 i = 0; i < points.size(); ++i)
                DecodePixel(fb.origin + points[i].x*fb.stepX + points[i].y*fb.stepY,
                            fb.format,samples[i].r,samples[i].g,samples[i].b);
            s_festivalBottom = s_festivalProbe.Update(DecodeFestivalPlaza(samples));
        }
        s_festivalLock.Unlock();
    }

    // Pokémon Refresh's bean tray: four points of its strip between the beans must all show
    // its colours (measured: (161,209,50) at y 20, (189,250,53) at y 50); two frames in a row.
    static volatile bool s_refreshTray = false, s_refreshCase = false, s_refreshBack = false;
    static volatile bool s_refreshChange = false, s_refreshPicker = false;
    static u8 s_refreshSeen[2][3] = {};
    static volatile bool s_refreshWatching = false;
    static void SampleRefresh(const Screen &screen)
    {
        if (screen.IsTop || !s_refreshWatching)
            return;
        static int s_frames = 0;
        const FbLayout fb = GetLayout(screen);
        struct P { u32 x, y; u8 r, g, b; };
        const auto match = [&fb](const P *points, int n) {
            bool all = true;
            for (int i = 0; i < n && all; i++)
            {
                const P &p = points[i];
                u8 r = 0, g = 0, b = 0;
                DecodePixel(fb.origin + p.x * fb.stepX + p.y * fb.stepY, fb.format, r, g, b);
                const auto near = [](u8 a, u8 want) { return a + 24 >= want && a <= want + 24; };
                all = near(r, p.r) && near(g, p.g) && near(b, p.b);
            }
            return all;
        };
        static const P tray[] = { { 98, 20, 161, 209, 50 }, { 222, 20, 161, 209, 50 },
                                  { 264, 20, 161, 209, 50 }, { 98, 50, 189, 250, 53 } };
        // The icons hide after a few seconds; a tap then only brings them back.
        static const P beanCase[] = { { 18, 31, 255, 227, 199 }, { 31, 12, 255, 226, 184 } };
        static const P back[] = { { 22, 216, 139, 212, 255 }, { 6, 228, 97, 195, 255 } };
        static const P change[] = { { 298, 216, 142, 212, 255 }, { 314, 228, 101, 194, 255 } };
        // The "Select the Pokémon you'd like to care for!" picker: its pink status panel.
        // (Measured in the framebuffer itself: screenshots of it come out ~25 greener.)
        static const P picker[] = { { 20, 60, 239, 101, 156 }, { 300, 60, 239, 105, 148 } };
        s_frames = match(tray, 4) ? (s_frames < 2 ? s_frames + 1 : 2) : 0;
        s_refreshTray = s_frames >= 2;
        s_refreshCase = match(beanCase, 2);
        for (int i = 0; i < 2; i++)
            DecodePixel(fb.origin + picker[i].x * fb.stepX + picker[i].y * fb.stepY, fb.format,
                        s_refreshSeen[i][0], s_refreshSeen[i][1], s_refreshSeen[i][2]);
        s_refreshBack = match(back, 2);
        s_refreshChange = match(change, 2);
        s_refreshPicker = match(picker, 2);
    }

    bool RefreshBeanTrayOpen(void)
    {
        return s_refreshTray;
    }

    std::string RefreshDebug(void)
    {
        return Utils::Format("picker px %u,%u,%u / %u,%u,%u", s_refreshSeen[0][0], s_refreshSeen[0][1], s_refreshSeen[0][2],
                             s_refreshSeen[1][0], s_refreshSeen[1][1], s_refreshSeen[1][2]);
    }

    bool RefreshIconShown(int icon)
    {
        // With the tray open the case's ring is brighter (and the case always shows).
        return icon == 1 ? s_refreshBack : icon == 2 ? s_refreshChange : (s_refreshCase || s_refreshTray);
    }

    bool RefreshPickerUp(void)
    {
        return s_refreshPicker;
    }

    // --- Stars Deluxe: Ultra Warp Ride autopilot (test tool; "warp auto on|off|status") ---------
    // Each top-screen frame of the ride: bright spots in the upper part of the screen are grouped
    // on a 4 px grid and labelled by the colour of the glow around them (white = an Ultra Beast
    // hole, or green / red / yellow / blue). With a white one in view the stick steers toward it;
    // otherwise away from the nearest coloured hole. Solgaleo is found by its glow lower down.
    static volatile bool s_warpAuto = false, s_warpWatching = false;
    static volatile u32 s_warpFrames = 0, s_warpWhiteFrames = 0, s_warpSteers = 0;
    static volatile s32 s_warpLastX = -1, s_warpSolX = -1;
    static char s_warpLast[96] = {};
    // Frames in which a big (>= 20 cells) hole of each kind was in view: white, green, red,
    // yellow/orange, blue; and the largest seen. "warp auto log" counts without steering.
    static volatile u32 s_warpBig[6] = {}, s_warpBigMax[6] = {};
    static volatile bool s_warpSteer = true;

    static void SampleWarpRide(const Screen &screen)
    {
        if (!screen.IsTop || !s_warpWatching || !s_warpAuto)
            return;
        const FbLayout fb = GetLayout(screen);
        static const int Step = 4, Cols = TopWidth / Step, Rows = ScreenHeight / Step, Split = 30;   // y < 120: ahead
        static u8 cls[Rows][Cols];      // 0 dark, 1 bright, 2 green, 3 red, 4 yellow/orange, 5 blue
        int solN = 0, solX = 0;
        for (int r = 0; r < Rows; r++)
            for (int c = 0; c < Cols; c++)
            {
                u8 R = 0, G = 0, B = 0;
                DecodePixel(fb.origin + (c * Step) * fb.stepX + (r * Step) * fb.stepY, fb.format, R, G, B);
                const int mx = R > G ? (R > B ? R : B) : (G > B ? G : B), mn = R < G ? (R < B ? R : B) : (G < B ? G : B);
                u8 k = 0;
                if (mn > 205) k = 1;
                else if (mx > 110 && mx - mn > 60)
                {
                    if (G >= R && G >= B && G - (R > B ? R : B) > 40) k = 2;
                    else if (R >= G && R >= B && R > 160 && G < R - 70 && B < R - 40) k = 3;
                    else if (R > 170 && G > 140 && B < G - 60) k = 4;
                    else if (B >= R && B >= G && B - R > 70 && G > 90) k = 5;
                }
                cls[r][c] = k;
                if (k == 1 && r >= Split) { solN++; solX += c * Step; }
            }
        s_warpFrames = s_warpFrames + 1;
        const int sol = solN > 2 ? solX / solN : TopWidth / 2;
        s_warpSolX = sol;
        // Components of bright cells ahead.
        static u8 seen[Rows][Cols];
        for (int r = 0; r < Split; r++) for (int c = 0; c < Cols; c++) seen[r][c] = 0;
        int bestWhite = -1, bestWhiteN = 0, nearOther = -1, nearOtherN = 0;
        // Orange rings (energy): warm cells ahead, their centre of mass.
        int warmN = 0, warmX = 0;
        for (int r = 0; r < Split; r++)
            for (int c = 0; c < Cols; c++)
                if (cls[r][c] == 4) { warmN++; warmX += c * Step; }
        static int stack[Rows * Cols];
        bool seenKind[5] = {};
        for (int r = 0; r < Split; r++)
            for (int c = 0; c < Cols; c++)
            {
                if (seen[r][c] || cls[r][c] != 1) continue;
                int sp = 0, n = 0, sx = 0, r0 = r, r1 = r, c0 = c, c1 = c;
                stack[sp++] = r * Cols + c; seen[r][c] = 1;
                while (sp > 0)
                {
                    const int j = stack[--sp], jr = j / Cols, jc = j % Cols;
                    n++; sx += jc;
                    r0 = jr < r0 ? jr : r0; r1 = jr > r1 ? jr : r1; c0 = jc < c0 ? jc : c0; c1 = jc > c1 ? jc : c1;
                    const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                    for (const auto &d : nb)
                    {
                        const int nr = jr + d[0], nc = jc + d[1];
                        if (nr < 0 || nc < 0 || nr >= Split || nc >= Cols || seen[nr][nc] || cls[nr][nc] != 1) continue;
                        seen[nr][nc] = 1; stack[sp++] = nr * Cols + nc;
                    }
                }
                if (n < 2) continue;
                // The glow: cells within the box grown by its own size.
                const int gr = (r1 - r0) + 2, gc = (c1 - c0) + 2;
                int votes[6] = {}, ring = 0;
                for (int rr = r0 - gr; rr <= r1 + gr; rr++)
                    for (int cc = c0 - gc; cc <= c1 + gc; cc++)
                    {
                        if (rr < 0 || cc < 0 || rr >= Rows || cc >= Cols) continue;
                        if (rr >= r0 && rr <= r1 && cc >= c0 && cc <= c1) continue;
                        ring++;
                        votes[cls[rr][cc]]++;
                    }
                int best = 2;
                for (int k = 3; k <= 5; k++) if (votes[k] > votes[best]) best = k;
                // A white (Ultra Beast) hole: a big bright core with no coloured glow around it.
                const bool white = ring > 0 && votes[best] * 100 / ring < 8 && n >= 10;
                const int cx = (sx / n) * Step;
                if (n >= 20)
                {
                    const int k = white ? 0 : (best == 2 ? 1 : best == 3 ? 2 : best == 4 ? 3 : 4);
                    seenKind[k] = true;
                    if ((u32)n > s_warpBigMax[k]) s_warpBigMax[k] = n;
                }
                if (white && n > bestWhiteN) { bestWhite = cx; bestWhiteN = n; }
                if (!white && best != 4 && n > nearOtherN) { nearOther = cx; nearOtherN = n; }
            }
        for (int k = 0; k < 5; k++) if (seenKind[k]) s_warpBig[k] = s_warpBig[k] + 1;
        if (!s_warpSteer)
            return;
        s32 stick = 0;
        if (bestWhite >= 0)
        {
            s_warpWhiteFrames = s_warpWhiteFrames + 1;
            stick = (bestWhite - sol) * 4;
            snprintf(s_warpLast, sizeof(s_warpLast), "white at x %d (%d cells), Solgaleo %d", bestWhite, bestWhiteN, sol);
        }
        else if (nearOther >= 0 && nearOtherN >= 3 && nearOther > sol - 90 && nearOther < sol + 90)
            stick = nearOther >= sol ? -150 : 150;          // dodge a coloured hole
        else if (warmN >= 4)
            stick = (warmX / warmN - sol) * 3;               // fly through the orange rings
        stick = stick > 150 ? 150 : (stick < -150 ? -150 : stick);
        if (stick != 0)
        {
            ButtonsStick(stick, 0, 3);
            s_warpSteers = s_warpSteers + 1;
            s_warpLastX = stick;
        }
    }

    void WarpRideScene(bool inRide)
    {
        s_warpWatching = inRide;
    }

    std::string WarpAutoCommand(const std::string &arg)
    {
        if (arg == "on" || arg == "off" || arg == "log")
        {
            s_warpAuto = arg != "off";
            s_warpSteer = arg == "on";
            s_warpFrames = s_warpWhiteFrames = s_warpSteers = 0;
            for (int k = 0; k < 6; k++) s_warpBig[k] = s_warpBigMax[k] = 0;
        }
        return Utils::Format("warp: big holes (frames/max cells) white %lu/%lu green %lu/%lu red %lu/%lu yellow %lu/%lu blue %lu/%lu | ",
                             s_warpBig[0], s_warpBigMax[0], s_warpBig[1], s_warpBigMax[1], s_warpBig[2], s_warpBigMax[2],
                             s_warpBig[3], s_warpBigMax[3], s_warpBig[4], s_warpBigMax[4])
             + Utils::Format("auto %s%s, %s, frames %lu, white seen %lu, steers %lu, last stick %ld, Solgaleo x %ld | %s",
                             s_warpAuto ? "on" : "off", s_warpSteer ? "" : " (log only)", s_warpWatching ? "in the ride" : "not in the ride",
                             s_warpFrames, s_warpWhiteFrames, s_warpSteers, s_warpLastX, s_warpSolX, s_warpLast);
    }

    static bool ActionsOnScreen(const Screen &screen)
    {
        SampleRefresh(screen);
        SampleWarpRide(screen);
        SamplePelago(screen);
        SampleFestival(screen);
        if (screen.IsTop)
            return false;
        const FbLayout fb = GetLayout(screen);
        bool all = true;
        for (const PixelProbe &p : XMenuProbe)
            all = all && Matches(fb, p);
        bool background = false;
        for (const PixelProbe &p : XMenuBackground)
            background = background || Matches(fb, p);
        all = all && background;
        s_xmenuSeen = all;
        s_page2Seen = all && Matches(fb, XMenuPage2Probe);
        bool party = true;
        for (const PixelProbe &p : PartyListProbe)
            party = party && Matches(fb, p);
        s_partyListSeen = party;
        BattlePowerPixel pixels[16];
        for (unsigned i = 0; i < 16; ++i) {
            const auto &p = BattlePowerPoints[i / 8][i % 8];
            DecodePixel(fb.origin + p.x * fb.stepX + p.y * fb.stepY, fb.format,
                        pixels[i].r, pixels[i].g, pixels[i].b);
        }
        static BattlePower candidate = BattlePower::None;
        // The Z button's shine can take a few frames down to 2 of 8 points: a Z seen clearly
        // (6+) in the last 30 frames still counts, so the HD Z-Power chip does not flicker.
        static u32 zClear = 0;
        if (BattleZScore(pixels) >= 6) zClear = s_frames;
        BattlePowerPixel burst[12];
        for (unsigned i = 0; i < 12; ++i)
            DecodePixel(fb.origin + BattleBurstPoints[i].x * fb.stepX + BattleBurstPoints[i].y * fb.stepY, fb.format,
                        burst[i].r, burst[i].g, burst[i].b);
        BattlePower probed = ProbeBattlePower(pixels, candidate);
        if (probed == BattlePower::None && ProbeBattleBurst(burst))
            probed = BattlePower::Burst;
        const BattlePower power = probed == BattlePower::None && candidate == BattlePower::Z && s_frames - zClear < 30
                                  ? BattlePower::Z : probed;
        for (unsigned i = 0; i < 16; ++i) s_powerPixels[i] = pixels[i];
        static unsigned count = 0;
        count = power == candidate ? (count < 3 ? count + 1 : 3) : 1;
        candidate = power;
        s_powerSeen = count >= 3 ? power : BattlePower::None;
        BattlePowerPixel rows[12];
        for (unsigned i = 0; i < 12; ++i) {
            const auto &p = BattleZPoints[i / 3][i % 3];
            DecodePixel(fb.origin + p.x * fb.stepX + p.y * fb.stepY, fb.format,
                        rows[i].r, rows[i].g, rows[i].b);
        }
        s_zSlotsSeen = ProbeBattleZSlots(rows);
        s_powerFrame = s_frames;
        return false;
    }

    void StartActions(void)
    {
        UI::Record::Init();
        FestivalPlazaSamplePoints();
        OSD::Run(ActionsOnScreen);
    }

    // Scene names cost a walk over the CRO headers, so read them every few
    // frames (the probe is per frame).
    static void ReadWorld(u32 sceneManager, bool now)
    {
        if (now || QuickSaveRunning() || s_frames % 5 == 0)
        {
            s_world.scene = SceneModule(sceneManager);
            s_world.flags &= ~(WorldBattleCommand | WorldBattleMoves | WorldLearnAsk | WorldLearnList | WorldLearnConfirm
                               | WorldTrainerBattle | WorldRoyalBattle);
            const BattleState battle = s_world.scene == SceneBattle ? ReadBattle(sceneManager) : BattleState();
            const BattleMenu menu = battle.menu;
            if (!BattleCanRun(battle.kind)) s_world.flags |= WorldTrainerBattle;
            if (!BattleHasBag(battle.kind, battle.battleType)) s_world.flags |= WorldRoyalBattle;
            if (menu == BattleMenu::Command)
                s_world.flags |= WorldBattleCommand;
            if (menu == BattleMenu::Moves)
                s_world.flags |= WorldBattleMoves;
            if (s_world.scene == SceneBattle || s_world.scene == "WazaOshie")
                s_world.flags |= MoveLearnWorldFlags(sceneManager);
        }
        // Refresh, and its switch-Pokémon picker (a scene of its own).
        s_refreshWatching = s_world.scene == "Kawaigari" || s_world.scene == "ParurePokeList";
        if (!s_refreshWatching)
            s_refreshTray = s_refreshCase = s_refreshBack = s_refreshChange = s_refreshPicker = false;
        const bool festival = WatchFestival(sceneManager, s_world.scene);
        s_festivalLock.Lock();
        s_world.flags = (s_world.flags & ~WorldFestivalMask)
            | (festival ? WorldFestivalActive | s_festivalBottom : 0);
        s_festivalLock.Unlock();
        if (!festival && s_world.scene == SceneField && FieldState(sceneManager) == 0)
            s_world.flags |= WorldFestivalField;
        WatchPelago(sceneManager, s_world.scene);
        s_pelagoLock.Lock();
        s_world.flags = (s_world.flags & ~WorldPelagoMask) | (s_pelagoWatching ? s_pelagoBottom | s_pelagoTop : 0);
        s_pelagoLock.Unlock();
        s_world.flags = (s_world.flags & ~(WorldXMenu | WorldXMenuPage2 | WorldPartyList | WorldBattleMega | WorldBattleZ | WorldBattleZList | WorldBattleZSlotMask)) | ActionProbeFlags();
        const u32 save = WorldSaveAsk | WorldSaveDone | WorldSaveIdle;
        s_world.flags = (s_world.flags & ~save) | QuickSaveWorldFlags(sceneManager);
        const u32 box = WorldBoxIdle | WorldBoxModal | WorldBoxCarrying;
        s_world.flags = (s_world.flags & ~box) | (s_world.scene == SceneBox ? BoxWorldFlags(sceneManager) : 0);
    }

    std::string PowerProbeReport(void)   // test: what the Mega / Z button probe reads
    {
        std::string out = Utils::Format("powerprobe: seen %u, z score %u, frame age %lu |",
                                        (unsigned)s_powerSeen, BattleZScore(s_powerPixels), s_frames - s_powerFrame);
        for (unsigned i = 0; i < 16; ++i)
            out += Utils::Format(" %u,%u,%u", s_powerPixels[i].r, s_powerPixels[i].g, s_powerPixels[i].b);
        return out;
    }

    bool ActionPowerIsBurst(void)   // the Mega flag is Ultra Burst's button
    {
        return s_frames - s_powerFrame <= 2 && s_powerSeen == BattlePower::Burst;
    }

    u32 ActionProbeFlags(void)
    {
        const bool fresh = s_frames - s_powerFrame <= 2;
        const BattlePower power = fresh ? s_powerSeen : BattlePower::None;
        const u8 slots = fresh ? s_zSlotsSeen : 0;
        return (s_xmenuSeen ? WorldXMenu : 0) | (s_page2Seen ? WorldXMenuPage2 : 0)
               | (s_partyListSeen ? WorldPartyList : 0)
               | (power == BattlePower::Mega || power == BattlePower::Burst ? WorldBattleMega
                  : power == BattlePower::Z ? WorldBattleZ : 0)
               | (slots ? WorldBattleZList | ((u32)slots << 12) : 0);
    }

    static std::string DescribeWorld(const ActionWorld &world)
    {
        return Utils::Format("scene %s%s%s%s%s%s", world.scene.empty() ? "(none)" : world.scene.c_str(),
                             (world.flags & WorldXMenu) ? ", x menu" : "",
                             (world.flags & WorldXMenuPage2) ? " page 2" : "",
                             (world.flags & WorldBattleCommand) ? ", battle command" : "",
                             (world.flags & WorldBattleMoves) ? ", battle moves" : "",
                             (world.flags & WorldBoxIdle) ? ", box idle"
                             : (world.flags & WorldBoxModal) ? ", box modal"
                             : (world.flags & WorldBoxCarrying) ? ", box carrying" : "")
               + ((world.flags & WorldPartyList) ? ", party list" : "")
               + ((world.flags & WorldPelagoIsle) ? ", pelago isle" : (world.flags & WorldPelagoAsk) ? ", pelago ask"
                  : (world.flags & WorldPelagoClear) ? ", pelago dimmed goodbye" : "")
               + ((world.flags & WorldPelagoMessage) ? ", pelago top message" : "")
               + ((world.flags & WorldLearnAsk) ? ", learn ask" : (world.flags & WorldLearnList) ? ", learn list"
                  : (world.flags & WorldLearnConfirm) ? ", learn confirm" : "");
    }

    static void BeginCapture(void)
    {
        s_savedCapture = InputCaptureRequest();
        InputCaptureBegin(~0u, true, true);
        s_capturing = true;
    }

    static void EndCapture(void)
    {
        ButtonsActionSet(0);
        CursorActionTouch(false, 0, 0);
        const u32 saved = s_savedCapture;
        if (saved == 0)
            InputCaptureEnd();
        else
            InputCaptureBegin(saved, (saved & CaptureStickBits) != 0, (saved & CaptureTouchBit) != 0);
        s_capturing = false;
    }

    void ActionsUpdate(u32 sceneManager, std::vector<std::string> &log)
    {
        s_frames++;
        if (!s_runner.Running())
        {
            if (s_frames % 15 == 0)
            {
                const auto scene = SceneModule(sceneManager);
                WatchPelago(sceneManager, scene);
                WatchFestival(sceneManager, scene);
            }
            if (s_capturing)
                EndCapture();
            return;
        }

        const ActionWorld before = s_world;
        ReadWorld(sceneManager, false);
        if (s_world.scene != before.scene || s_world.flags != before.flags)
            log.push_back("action: sees " + DescribeWorld(s_world)
                          + Utils::Format(" (frame %lu)", s_frames - s_startFrame));
        const ActionOutput out = s_runner.Update(s_world, log);
        if (!s_runner.Running())
        {
            EndCapture();
            return;
        }
        ButtonsActionSet(out.keys);
        CursorActionTouch(out.touching, out.x, out.y);
    }

    bool ActionCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log)
    {
        if (args == "status")
        {
            ReadWorld(sceneManager, true);
            log.push_back(s_runner.Status() + "; sees " + DescribeWorld(s_world));
        }
        else if (args == "cancel")
        {
            s_runner.Cancel(log);
            if (s_capturing)
                EndCapture();
        }
        else if (args == "list")
        {
            std::string line = "action: list";
            for (const ActionDef &def : Actions())
                line += std::string(" | ") + def.name + ": " + def.summary;
            log.push_back(line);
        }
        else if (const ActionDef *def = FindAction(args))
            ActionStart(*def, sceneManager, log);
        else
            return false;
        return true;
    }

    bool ActionStart(const ActionDef &def, u32 sceneManager, std::vector<std::string> &log)
    {
        if (QuickSaveRunning() && &def != &QuickSaveAction())
        {
            log.push_back("action: refused: quick save is running");
            return false;
        }
        ReadWorld(sceneManager, true);
        const ActionDef &selected = std::string(def.name) == "close" && s_world.scene == PelagoScene
                                    ? PelagoLeaveAction(true) : def;
        if (!s_runner.Start(selected, s_world, log))
            return false;
        s_startFrame = s_frames;
        if (!s_capturing)
            BeginCapture();
        return true;
    }

    bool ActionSucceeded(void) { return s_runner.Succeeded(); }

    bool ActionRunning(void)
    {
        return s_runner.Running();
    }
}
