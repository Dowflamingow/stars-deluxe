#include "Screens/BattleVideo.hpp"
#include "UI/Record.hpp"

#include "UI/Layout.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    const char *VideoStateName(VideoState state)
    {
        switch (state)
        {
        case VideoState::Intro: return "intro";
        case VideoState::Empty: return "empty";
        case VideoState::Other: return "other";
        default:                return "unknown";
        }
    }

    // Bottom screen. Intro: the dark message box at the top (41,43,34 at
    // y 20) and the light button (215,255,255 at y 112, x 40 and 260; its
    // label is dark in the middle). Empty recorder: only the blue water
    // background, which is much bluer than red everywhere sampled.
    static const int BoxSamples = 2, ButtonSamples = 2;
    static const int WaterCols = 7, WaterRows = 9;

    const std::vector<SamplePoint> &VideoSamplePoints(void)
    {
        static std::vector<SamplePoint> points;
        if (points.empty())
        {
            points.push_back(SamplePoint{ 40, 20 });
            points.push_back(SamplePoint{ 280, 20 });
            points.push_back(SamplePoint{ 40, 112 });
            points.push_back(SamplePoint{ 260, 112 });
            for (int row = 0; row < WaterRows; row++)
                for (int col = 0; col < WaterCols; col++)
                    points.push_back(SamplePoint{ (s16)(40 + col * 40), (s16)(30 + row * 20) });
        }
        return points;
    }

    static bool IsButton(const Sample &s)
    {
        return s.r > 190 && s.g > 235 && s.b > 235;
    }

    static bool IsWater(const Sample &s)
    {
        // Measured on two empty recorders: b - r >= 107, r <= 112, b >= 158.
        return s.b > s.r + 70 && s.r < 150 && s.b > 130;
    }

    VideoState DecodeVideo(const Sample *samples)
    {
        if (IsDark(samples[0]) && IsDark(samples[1]) && IsButton(samples[2]) && IsButton(samples[3]))
            return VideoState::Intro;
        const Sample *water = samples + BoxSamples + ButtonSamples;
        for (int i = 0; i < WaterCols * WaterRows; i++)
            if (!IsWater(water[i]))
                return VideoState::Other;
        return VideoState::Empty;
    }

    // --- The screen ---

    u32 VideoScreen::CaptureKeys(void) const
    {
        // Anything not checked: the game's own keys.
        if (m_state == VideoState::Other)
            return 0;
        return ScreenKey::A | ScreenKey::DPad | ScreenKey::CPad | ScreenKey::L | ScreenKey::R | ScreenKey::Start;
    }

    void VideoScreen::Begin(std::vector<std::string> &log)
    {
        (void)log;
        m_state = m_candidate = VideoState::Unknown;
        m_infoTitle.clear();
        m_infoLines.clear();
        m_candidateCount = 0;
        m_opening = false;
    }

    void VideoScreen::Sampled(const Sample *samples, std::vector<std::string> &log)
    {
        const VideoState now = DecodeVideo(samples);
        if (now == m_candidate)
            m_candidateCount++;
        else
        {
            m_candidate = now;
            m_candidateCount = 1;
        }
        const u32 needed = now == VideoState::Other ? StableOther : StableSamples;
        if (m_candidateCount < needed || now == m_state)
            return;
        m_state = now;
        if (now == VideoState::Empty)
            log.push_back("video: recorder empty (no Battle Videos)");
        else if (now == VideoState::Other)
            log.push_back("video: recorder shows something not checked, keys left to the game");
        else
            log.push_back("video: intro (Open the Vs. Recorder)");
    }

    static const ActionDef &OpenAction(void)
    {
        // The game's cursor is on its only button; A opens the recorder,
        // which takes about a second to fade in.
        static const ActionDef def = { "video-open", "BattleVideoPlayer: A (Open the Vs. Recorder)",
                                       InScene("BattleVideoPlayer"), { StepPress(ScreenKey::A), StepWait(40) } };
        return def;
    }

    const ActionDef *VideoScreen::Key(u32 key, std::vector<std::string> &log)
    {
        if (key != ScreenKey::A || m_state != VideoState::Intro || m_opening)
            return nullptr;
        m_opening = true;
        log.push_back("video: open the Vs. Recorder");
        return &OpenAction();
    }

    void VideoScreen::ActionDone(std::vector<std::string> &log)
    {
        (void)log;
        m_opening = false;
    }

    u32 VideoScreen::DrawKey(void) const
    {
        u32 key = (u32)m_state * 2 + (m_opening ? 1u : 0u);
        for (const std::string &l : m_infoLines)
            for (char c : l)
                key = key * 31 + (u8)c;
        return key;
    }

    static constexpr UI::Rect VideoInfoArea = { 2, 4, 396, 232 };   // over the game's whole page

    static constexpr UI::Rect VideoCard = { 50, 204, 300, 32 };   // one row under the game's own explanation

    UI::Rect VideoScreen::Area(void) const
    {
        if (!UI::Record::HostActive())
            return VideoArea;
        if ((m_state == VideoState::Intro || m_state == VideoState::Empty) && !m_infoLines.empty())
            return VideoInfoArea;
        // Only B Back is left when the recorder is empty: a small pill at the left.
        return m_state == VideoState::Empty ? UI::Rect{ VideoCard.x, VideoCard.y, 96, VideoCard.h } : VideoCard;
    }

    void VideoScreen::Draw(UI::Canvas &canvas) const
    {
        using namespace UI::Theme;
        const UI::Rect area = Area();
        if (area.w == VideoInfoArea.w && area.h == VideoInfoArea.h && UI::Record::HostActive())
        {
            // The recorder's intro as one HD card: the game's title and explanation, then B Back
            // and the action as a gold pill.
            DrawSurface(canvas, area, 14);
            canvas.FillRoundRect(area, 14, UI::Rgb(0x0E, 0x1B, 0x2E, 0xFF));
            canvas.StrokeRoundRect(area, 14, SurfaceEdge, 1);
            TextStyle title;
            title.color = SunGold;
            title.align = UI::Align::Center;
            DrawText(canvas, m_infoTitle.empty() ? std::string("Vs. Recorder") : m_infoTitle,
                     UI::Rect{ area.x + 10, area.y + 8, area.w - 20, LineHeight(TextSize::Body) }, title);
            canvas.HLine(area.x + 16, area.y + 12 + LineHeight(TextSize::Body), area.w - 32, SurfaceEdge);
            TextStyle body;
            body.size = TextSize::Small;
            body.color = UI::Rgb(0xDC, 0xE4, 0xF0);
            body.fit = true;
            const s32 lh = LineHeight(TextSize::Small) + 2;
            s32 y = area.y + 20 + LineHeight(TextSize::Body);
            for (const std::string &l : m_infoLines)
            {
                DrawText(canvas, l, UI::Rect{ area.x + 16, y, area.w - 32, lh }, body);
                y += lh;
            }
            const UI::Rect row = { area.x + 10, area.Bottom() - 34, area.w - 20, 30 };
            const s32 backW = PromptWidth(Button::B, "Back");
            DrawButtonPrompt(canvas, row.x, row.y + (row.h - PromptHeight) / 2, Button::B, "Back");
            if (m_state == VideoState::Intro)
            {
                const UI::Rect pill = { row.x + backW + 10, row.y, row.Right() - (row.x + backW + 10), row.h };
                canvas.Group(80);
                DrawRow(canvas, pill, RowKind::Option, m_opening ? "Opening..." : "A  Open the Vs. Recorder", !m_opening);
                canvas.Group(0);
            }
            return;
        }
        if (area.w < VideoArea.w)
        {
            // Stars Deluxe: the message as a title, the one action as a gold pill, the prompts
            // under it, all on a small glass card.
            // The game's own top screen explains the recorder; this card sits under it.
            DrawSurface(canvas, area, 14);
            const bool intro = m_state == VideoState::Intro;
            // One row: B Back at the left, then the action (A) as a gold pill, or a note.
            const s32 backW = PromptWidth(Button::B, "Back");
            DrawButtonPrompt(canvas, area.x + 6, area.y + (area.h - PromptHeight) / 2, Button::B, "Back");
            const UI::Rect rest = { area.x + 12 + backW, area.y + 3, area.Right() - 6 - (area.x + 12 + backW), area.h - 6 };
            if (intro)
            {
                canvas.Group(80);
                DrawRow(canvas, rest, RowKind::Option, m_opening ? "Opening..." : "A  Open the Vs. Recorder", !m_opening);
                canvas.Group(0);
            }
            else
            {
                TextStyle note;
                note.size = TextSize::Small;
                note.color = WindowText;
                note.align = UI::Align::Center;
                // (The game's own screen above already says when the recorder is empty.)
                if (m_state != VideoState::Empty)
                    DrawText(canvas, "Use the window (L+R) for this page.", UI::Rect{ rest.x, rest.y + 4, rest.w, 16 }, note);
            }
            return;
        }
        DrawWaterBackground(canvas, area);
        const UI::Rect inner = UI::Inset(area, 4, 4, 4, 0);

        if (m_state == VideoState::Intro)
        {
            // As the game: its message at the top, one big option with the
            // cursor across the middle of the screen.
            DrawMessageWindow(canvas, inner, "Open the Vs. Recorder!");
            const UI::Rect button = { area.x + 24, area.y + 92, area.w - 48, 32 };
            DrawRow(canvas, button, RowKind::Option, m_opening ? "Opening..." : "Open the Vs. Recorder", !m_opening);
            std::vector<ScreenPrompt> right;
            if (!m_opening)
                right.push_back(ScreenPrompt{ Button::A, "Open" });
            DrawScreenPrompts(canvas, area, { { Button::B, "Back" } }, right);
        }
        else if (m_state == VideoState::Empty)
        {
            // The game says this on its top screen, over the empty recorder.
            DrawMessageWindow(canvas, inner, "There is no Battle Video.");
            DrawScreenPrompts(canvas, area, { { Button::B, "Back" } }, {});
        }
        else
            DrawMessageWindow(canvas, inner, UI::Theme::FormatPromptText("The Vs. Recorder shows something this\n"
                                             "screen doesn't know yet (a list of videos?).\n"
                                             "L+R shows the bottom screen on top.\n"
                                             "Keys go to the game here."));
    }

    std::string VideoScreen::Status(void) const
    {
        return std::string("video: ") + VideoStateName(m_state) + (m_opening ? ", opening" : "");
    }

    bool VideoScreen::TakesTaps(void) const
    {
        return m_state == VideoState::Intro && !m_opening;
    }

    u32 VideoScreen::Tap(s32 x, s32 y, std::vector<std::string> &log)
    {
        const UI::Rect area = Area();
        const s32 backRight = area.x + 12 + UI::Theme::PromptWidth(UI::Theme::Button::B, "Back");
        // The gold "Open the Vs. Recorder" bar: right of Back, on the bottom row (or the small card).
        const bool row = area.w < VideoArea.w ? (y >= area.y && y < area.Bottom()) : y >= area.Bottom() - 40;
        if (!row || x < backRight || x >= area.Right())
            return 0;
        log.push_back("video: tap on Open the Vs. Recorder");
        return ScreenKey::A;
    }

}
