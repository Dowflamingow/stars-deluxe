#include "Screens/RidePager.hpp"
#include "UI/Record.hpp"
#include <cstdio>

#ifdef __3DS__
#include <CTRPluginFramework.hpp>
#include "Scene.hpp"
#endif

namespace OneScreen
{
    bool RidePagerValid(const RidePagerState &s)
    {
        if (!s.object || !s.count || s.count > RidePagerRows || s.cursor >= s.count
            || (s.current != 0xFF && s.current >= RidePagerRows))
            return false;
        unsigned seen = 0;
        for (unsigned r = 0; r < s.count; ++r)
        {
            if (s.ids[r] >= RidePagerRows || (seen & (1u << s.ids[r])))
                return false;
            seen |= 1u << s.ids[r];
        }
        return true;
    }

    const char *RidePagerName(unsigned id)
    {
        // No Ride Pager message-file/line mapping has been located yet.
        static const char *const names[] = { "Tauros Charge", "Stoutland Search", "Mudsdale Gallop",
            "Machamp Shove", "Lapras Paddle", "Sharpedo Jet", "Charizard Glide" };
        return id < RidePagerRows ? names[id] : "Unknown ride";
    }

    // The game's line under its list for the highlighted ride (English, read off the game's
    // screen 7 Dec). Lapras and Sharpedo's own lines only show on water: until they are read
    // there, the header just says RIDE for them.
    const char *RidePagerHint(unsigned id, bool available)
    {
        if (!available)
            return "You can't call this Pok\xC3\xA9mon here.";
        static const char *const hints[] = { "This Tauros's charge can break rocks.",
            "This Stoutland can search for buried items.", "This Mudsdale can run over rocky terrain.",
            "This Machamp can move heavy boulders.", "This Lapras allows you to fish on the water.",
            "This Sharpedo's tackle can break rocks.", "This Charizard flies you to other places." };
        return id < RidePagerRows ? hints[id] : nullptr;
    }

    const char *RidePagerRowButton(unsigned row)
    {
        static const char *const buttons[] = { "ride_pager.row_0", "ride_pager.row_1", "ride_pager.row_2",
            "ride_pager.row_3", "ride_pager.row_4", "ride_pager.row_5", "ride_pager.row_6" };
        return row < RidePagerRows ? buttons[row] : nullptr;
    }

#ifdef __3DS__
    RidePagerState ReadRidePager(u32 sceneManager, const std::string &scene)
    {
        using namespace CTRPluginFramework;
        RidePagerState s;
        if (scene != "FieldRo")
            return s;
        const auto read = [](u32 at) { u32 value = 0; Process::Read32(at, value); return value; };
        const auto readable = [](u32 at, u32 bytes) {
            return at && at <= ~0u - bytes && Process::CheckAddress(at, MEMPERM_READ)
                && Process::CheckAddress(at + bytes - 1, MEMPERM_READ);
        };
        const u32 manager = readable(sceneManager, 4) ? read(sceneManager) : 0;
        if (!readable(manager, 32))
            return s;
        for (u32 i = 0; i < 8; ++i)
        {
            const u32 object = read(manager + 4 * i);
            if (!readable(object, 0x18))
                continue;
            const u32 vt = read(object), module = CroModuleOf(vt);
            if (!module || vt != module + 0x18420 || CroModuleName(module) != "FieldMenu")
                continue;
            const u32 list = read(object + 0x14);
            if (!readable(list, 0x65) || read(list) != module + 0x1848C)
                continue;
            s.object = list;
            s.count = read(list + 0x54);
            s.cursor = read(list + 0x4C);
            Process::Read8(list + 0x0C, s.current);
            u8 dialog = 0;
            Process::Read8(list + 0x64, dialog);
            s.dialog = dialog != 0;
            for (unsigned r = 0; r < RidePagerRows; ++r)
                Process::Read8(list + 0x59 + r, s.ids[r]);
            return RidePagerValid(s) ? s : RidePagerState{};
        }
        return s;
    }
#endif

    void RidePagerScreen::Begin(std::vector<std::string> &)
    {
        ++m_begins;
        m_state = RidePagerState{};
        m_ready = m_busy = false;
        m_glitch = 0;
        m_usable = m_registered = m_stable = 0;
        m_candidate = ~0u;
        ++m_version;
    }

    void RidePagerScreen::SetState(const RidePagerState &s)
    {
        // What is listed, not where: at 60 fps the list's object was read at two addresses in
        // turn, and each switch reset the screen.
        bool structure = s.count != m_state.count || s.dialog != m_state.dialog;
        for (unsigned r = 0; r < RidePagerRows; ++r)
            structure = structure || s.ids[r] != m_state.ids[r];
        // While the game redraws its list after a cursor move, a few frames read as a different
        // or invalid list; resetting on them made the HD pager vanish for a second on every
        // move. A change has to last ~half a second before it counts (closing is caught by
        // SubScreens, which drops the screen once the list is gone).
        if ((structure || !RidePagerValid(s)) && !s.dialog && m_ready && ++m_glitch < 30)
            return;
        if (!structure && RidePagerValid(s))
            m_glitch = 0;
        if (structure || !RidePagerValid(s))
        {
            m_glitch = 0;
            if (m_ready) ++(structure ? m_structResets : m_invalidResets);
            m_ready = false;
            m_stable = m_usable = m_registered = 0;
            m_candidate = ~0u;
        }
        if (structure || s.cursor != m_state.cursor || s.current != m_state.current)
        {
            ++m_version;
            m_refusedRow = -1;
        }
        m_state = s;
    }

    const std::vector<SamplePoint> &RidePagerScreen::Samples() const
    {
        static const std::vector<SamplePoint> points = [] {
            std::vector<SamplePoint> p;
            for (int r = 0; r < RidePagerRows; ++r)
            {
                p.push_back({ 290, (s16)(30 * r + 15) });
                p.push_back({ 44, (s16)(30 * r + 15) });
            }
            // Then, per row, points along the ride's name: a usable ride's name is black, a
            // ride that can't be called here is grey (darkest pixel ~85 at x 110-240).
            for (int r = 0; r < RidePagerRows; ++r)
                for (int i = 0; i < RidePagerTextPoints; ++i)
                    p.push_back({ (s16)(112 + 6 * (i % 8)), (s16)(30 * r + 13 + 3 * (i / 8)) });
            return p;
        }();
        return points;
    }

    void RidePagerScreen::Sampled(const Sample *samples, std::vector<std::string> &log)
    {
        unsigned usable = 0, registered = 0;
        char dbg[128];
        std::snprintf(dbg, sizeof(dbg), "samples %u: %d,%d,%d / %d,%d,%d, state %d dialog %d count %u", ++m_samples,
                      samples[0].r, samples[0].g, samples[0].b, samples[1].r, samples[1].g, samples[1].b,
                      (int)RidePagerValid(m_state), (int)m_state.dialog, (unsigned)m_state.count);
        m_debug = dbg;
        std::snprintf(dbg, sizeof(dbg), " | begins %u struct %u invalid %u samples %u", m_begins, m_structResets,
                      m_invalidResets, m_sampleResets);
        m_debug += dbg;
        bool valid = RidePagerValid(m_state) && !m_state.dialog;
        for (unsigned r = 0; valid && r < m_state.count; ++r)
        {
            const Sample &s = samples[2 * r], &plus = samples[2 * r + 1];
            // Usable rows are white-blue; the selected one pulses toward cyan (seen 146-163,
            // 221-232, 218-231 on the Thor at 60 fps), so anything light counts. Unusable rows
            // are the grey below (green under 190), which this never takes.
            const bool bright = (s.r >= 185 && s.r <= 230 && s.g >= 235 && s.b >= 240)
                || (s.r >= 120 && s.g >= 205 && s.b >= 205);
            const bool grey = s.r >= 85 && s.r <= 130 && s.g >= 140 && s.g <= 190 && s.b >= 190 && s.b <= 235;
            const bool orange = plus.r >= 235 && plus.g >= 125 && plus.g <= 180 && plus.b <= 30;
            const bool empty = plus.r >= 190 && plus.r <= 230 && plus.g >= 190 && plus.g <= 230
                && plus.b >= 190 && plus.b <= 230;
            valid = (bright || grey) && (orange || empty);
            // Usable from the name's ink, not the button: a greyed row that is also selected
            // pulses into the "bright" range (123,216,216 read on the Thor), so it counted
            // as usable and A on it did nothing.
            int ink = 255;
            const Sample *text = samples + 2 * RidePagerRows + r * RidePagerTextPoints;
            for (int i = 0; i < RidePagerTextPoints; ++i)
            {
                const int l = (text[i].r + text[i].g + text[i].b) / 3;
                if (l < ink) ink = l;
            }
            if ((bright || grey) && ink < 50) usable |= 1u << r;
            if (orange) registered |= 1u << r;
        }
        if (!valid)
        {
            // A stale bottom-screen buffer at 60 fps reads as invalid on some frames: stay
            // ready through a few of those.
            // Once ready, the pager's own state (SetState) says when it closes: a colour read
            // mid-pulse is not a reason to drop it.
            if (m_ready || ++m_badSamples < 8)
                return;
            if (m_ready) ++m_sampleResets;
            m_ready = false;
            m_stable = 0;
            m_candidate = ~0u;
            return;
        }
        m_badSamples = 0;
        const unsigned candidate = usable | (registered << RidePagerRows);
        if (candidate != m_candidate)
        {
            // A new reading must hold before it counts; the pager stays up meanwhile (the
            // selected row's pulse changed the reading every few frames at 60 fps).
            m_candidate = candidate;
            m_stable = 0;
        }
        if (m_stable < 3) ++m_stable;
        if (m_stable == 3 && (!m_ready || usable != m_usable || registered != m_registered))
        {
            m_usable = usable;
            m_registered = registered;
            m_ready = true;
            ++m_version;
            log.push_back(Status());
        }
    }

    bool RidePagerScreen::Ready() const { return m_ready && RidePagerValid(m_state) && !m_state.dialog; }
    bool RidePagerScreen::Available(unsigned row) const { return Ready() && row < m_state.count && (m_usable & (1u << row)); }
    bool RidePagerScreen::Registered(unsigned row) const { return Ready() && row < m_state.count && (m_registered & (1u << row)); }
    u32 RidePagerScreen::CaptureKeys() const
    {
        return Ready() ? ScreenKey::DPad | ScreenKey::A | ScreenKey::B | (1u << 11) : 0; // Y also selects/dismounts
    }

    static const ActionDef &PagerTap(unsigned row)
    {
        static const std::vector<ActionDef> defs = [] {
            std::vector<ActionDef> out;
            for (unsigned r = 0; r <= RidePagerRows; ++r)
                out.push_back({ r == RidePagerRows ? "ride-pager-back" : RidePagerRowButton(r), "Ride Pager tap",
                    InScene(SceneField), { StepTap(r == RidePagerRows ? "ride_pager.back" : RidePagerRowButton(r)), StepWait(60) } });
            return out;
        }();
        return defs[row];
    }

    const ActionDef *RidePagerScreen::Key(u32 key, std::vector<std::string> &log)
    {
        if (!Ready() || m_busy) return nullptr;
        const ActionDef *def = nullptr;
        if (key == ScreenKey::B) def = &PagerTap(RidePagerRows);
        else if (key == ScreenKey::Up || key == ScreenKey::Down)
            def = &ScreenPressAction(key == ScreenKey::Up ? "ride-pager-up" : "ride-pager-down", SceneField, key, 24);
        else if (key == ScreenKey::A || key == (1u << 11))
        {
            if (!Available(m_state.cursor))
            {
                log.push_back("ride-pager: unavailable row, no input sent");
                // Say why, as the game does on its touch screen (that message was never seen).
                m_refusedRow = (int)m_state.cursor;
                ++m_version;
                return nullptr;
            }
            const ActionDef &tap = PagerTap(m_state.cursor);
            // Rows 1/2/4/5 are measured, not tap-verified. Keep the queue's
            // verification rule: the game's A selects its memory cursor.
            def = CheckAction(tap).empty() ? &tap : &ScreenPressAction("ride-pager-select", SceneField, ScreenKey::A, 60);
        }
        if (def) { m_busy = true; m_moving = key == ScreenKey::Up || key == ScreenKey::Down; ++m_version; }
        return def;
    }

    // A tap on a row (phones, Mac): on the highlighted one, as A; on another, the cursor walks
    // there with the game's own Up / Down (PendingKey, one press per settled reading) and then A.
    u32 RidePagerScreen::Tap(s32 x, s32 y, std::vector<std::string> &log)
    {
        if (!Ready() || m_busy) return 0;
        const UI::Rect a = Area();
        for (unsigned r = 0; r < m_state.count && r < RidePagerRows; ++r)
        {
            const UI::Rect row = { a.x + 6, a.y + 22 + (s32)(26 * r), a.w - 12, 26 };
            if (x < row.x || x >= row.Right() || y < row.y || y >= row.Bottom()) continue;
            log.push_back("ride-pager: tap on row " + std::to_string(r));
            if (r == m_state.cursor) { m_tapTarget = -1; return ScreenKey::A; }
            m_tapTarget = (int)r;
            return 0;
        }
        return 0;
    }

    u32 RidePagerScreen::PendingKey(void)
    {
        if (m_tapTarget < 0 || !Ready() || m_busy || m_stable < 3) return 0;
        if ((int)m_state.cursor < m_tapTarget) return ScreenKey::Down;
        if ((int)m_state.cursor > m_tapTarget) return ScreenKey::Up;
        m_tapTarget = -1;
        return ScreenKey::A;
    }

    void RidePagerScreen::ActionDone(std::vector<std::string> &)
    {
        // After a cursor move it stays ready (the next stable reading updates which rows are
        // usable): dropping m_ready hid the HD pager for about a second after every move.
        m_busy = false;
        if (!m_moving)
            m_ready = false;    // a ride or Back: the pager closes now (it lingered 5 s after a ride)
        m_moving = false;
        m_stable = 0;
        m_candidate = ~0u;
        ++m_version;
    }

    std::string RidePagerScreen::Status() const
    {
        return std::string("ride-pager: ") + (Ready() ? "ready" : "waiting") + ", row "
            + std::to_string(m_state.cursor) + ", current " + (m_state.current == 0xFF ? "on foot" : RidePagerName(m_state.current))
            + ", usable " + std::to_string(m_usable) + ", registered " + std::to_string(m_registered) + " | " + m_debug
            + [this] { char b[24]; std::snprintf(b, sizeof(b), " | list %08lX", (unsigned long)m_state.object); return std::string(b); }();
    }

    void RidePagerScreen::Draw(UI::Canvas &canvas) const
    {
        using namespace UI::Theme;
        const UI::Rect a = Area();
        const bool dock = a.w < 300;
        if (dock)
        {
            // Stars Deluxe: a dock on the right with compact rows; a ride that cannot be used
            // now is dimmed, the one being ridden says so, a registered one has a gold +.
            DrawSurface(canvas, a, 14);
            TextStyle head;
            head.size = TextSize::Small;
            head.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            // The highlighted ride's line from the game (no room under a full list), else RIDE.
            // The ride you're on, greyed (on water): the game says you can't get down here.
            const bool riddenHere = m_state.cursor < m_state.count && m_state.current == m_state.ids[m_state.cursor]
                && !Available(m_state.cursor);
            const char *hint = riddenHere ? "You can't get down from this Pok\xC3\xA9mon here."
                : m_state.cursor < m_state.count ? RidePagerHint(m_state.ids[m_state.cursor], Available(m_state.cursor)) : nullptr;
            const UI::Rect headBox = { a.x + 12, a.y + 4, a.w - 20, 16 };
            head.fit = hint && MeasureText(hint, head.size) > headBox.w;
            DrawText(canvas, hint ? hint : "RIDE", headBox, head);
            for (unsigned r = 0; r < m_state.count && r < RidePagerRows; ++r)
            {
                const UI::Rect row = { a.x + 6, a.y + 22 + (s32)(26 * r), a.w - 12, 24 };
                const bool available = Available(r);
                canvas.Group((u16)(80 + r));   // the rows come in one after another
                canvas.FillRoundRect(row, 10, available ? SurfaceRaised : UI::Rgb(0x1B, 0x2C, 0x47, 0x70));
                canvas.StrokeRoundRect(row, 10, SurfaceEdge, 1);
                if (r == m_state.cursor)
                {
                    DrawSelectionFrame(canvas, row, 10);
                    DrawSelectionCursor(canvas, row.x + 13, row.y + row.h / 2);
                }
                const bool current = m_state.current == m_state.ids[r];
                TextStyle label;
                label.size = TextSize::Small;
                label.color = available ? WindowText : UI::Rgb(0x6A, 0x78, 0x8C);
                DrawText(canvas, RidePagerName(m_state.ids[r]), UI::Rect{ row.x + 18, row.y + 4, row.w - 60, 16 }, label);
                TextStyle badge = label;
                badge.align = UI::Align::Right;
                if (current)
                {
                    badge.color = Lagoon;
                    DrawText(canvas, "Riding", UI::Rect{ row.Right() - 58, row.y + 4, 44, 16 }, badge);
                }
                else if (m_refusedRow == (int)r)
                {
                    // Refused here: said in the row (a line under the list ran into the button
                    // prompts with a full pager, seen on the Thor 28 Nov).
                    badge.color = SunGold;
                    DrawText(canvas, "Not here", UI::Rect{ row.Right() - 66, row.y + 4, 52, 16 }, badge);
                }
                if (Registered(r))
                {
                    badge.color = SunGold;
                    DrawText(canvas, "+", UI::Rect{ row.Right() - 14, row.y + 4, 10, 16 }, badge);
                }
            }
            canvas.Group(0);
            DrawScreenPrompts(canvas, a, { { Button::B, "Back" } },
                { { Button::A, m_busy ? "Wait" : m_state.current == m_state.ids[m_state.cursor] ? "Get down" : "Ride" } });
            return;
        }
        DrawWaterBackground(canvas, Area());
        for (unsigned r = 0; r < m_state.count && r < RidePagerRows; ++r)
        {
            const UI::Rect row = { 10, (s32)(3 + 30 * r), 380, 27 };
            const bool available = Available(r);
            canvas.Group((u16)(80 + r));   // the rows come in one after another
            DrawRowBackground(canvas, row, RowKind::Option);
            if (!available) canvas.FillRect(row, UI::Rgb(80, 100, 125, 180));
            if (r == m_state.cursor)
            {
                DrawSelectionFrame(canvas, row, std::min(RowRadius, row.h / 2));
                DrawSelectionCursor(canvas, 29, row.y + row.h / 2);
            }
            TextStyle label;
            label.color = available ? RowText(canvas) : (Modern(canvas) ? UI::Rgb(0x7A, 0x88, 0x9C) : UI::Rgb(65, 75, 90));
            DrawText(canvas, RidePagerName(m_state.ids[r]), { 34, row.y, 200, row.h }, label);
            TextStyle badge;
            badge.size = TextSize::Small;
            badge.align = UI::Align::Right;
            const bool current = m_state.current == m_state.ids[r];
            badge.color = label.color;
            std::string marks = current ? "Riding" : available ? "" : (m_refusedRow == (int)r ? "Can't call it here" : "Unavailable");
            DrawText(canvas, marks, { 226, row.y, 140, row.h }, badge);
            if (Registered(r))
            {
                badge.color = UI::Rgb(170, 70, 0);
                DrawText(canvas, "+", { 370, row.y, 18, row.h }, badge);
            }
        }
        canvas.Group(0);
        DrawScreenPrompts(canvas, Area(), { { Button::B, "Back" } },
            { { Button::A, m_busy ? "Please wait" : m_state.current == m_state.ids[m_state.cursor] ? "Get down" : "Ride" } });
    }

    UI::Rect RidePagerScreen::Area() const
    {
        return UI::Record::HostActive() ? UI::Rect{ 216, 4, 180, 232 } : UI::Rect{ 4, 0, 392, 240 };
    }
}
