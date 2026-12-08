#pragma once

#include "Screens/NativeScreen.hpp"

namespace OneScreen
{
    constexpr int RidePagerRows = 7;
    constexpr int RidePagerTextPoints = 16;     // samples along each row's name (2 lines of 8)

    struct RidePagerState
    {
        u32 object = 0;
        u32 count = 0, cursor = 0;
        u8 current = 0xFF;
        u8 ids[RidePagerRows] = {};
        bool dialog = false;
    };

    bool RidePagerValid(const RidePagerState &state);
    const char *RidePagerName(unsigned id);
    const char *RidePagerHint(unsigned id, bool available);
    const char *RidePagerRowButton(unsigned row);
#ifdef __3DS__
    // Scans the scene stack; never recognises the Pager from field state alone.
    RidePagerState ReadRidePager(u32 sceneManager, const std::string &scene);
#endif

    class RidePagerScreen : public NativeScreen
    {
    public:
        const char *Name() const override { return "ride-pager"; }
        const char *Scene() const override { return "FieldRo"; }
        // HD: a dock on the right (the X menu's frame), so the field stays in view.
        UI::Rect Area() const override;
        u32 CaptureKeys() const override;
        const std::vector<SamplePoint> &Samples() const override;
        void Begin(std::vector<std::string> &log) override;
        void SetState(const RidePagerState &state);
        void Sampled(const Sample *samples, std::vector<std::string> &log) override;
        bool Ready() const override;
        const ActionDef *Key(u32 key, std::vector<std::string> &log) override;
        bool TakesTaps(void) const override { return Ready(); }
        u32 Tap(s32 x, s32 y, std::vector<std::string> &log) override;
        u32 PendingKey(void) override;
        void ActionDone(std::vector<std::string> &log) override;
        u32 DrawKey() const override { return m_version; }
        void Draw(UI::Canvas &canvas) const override;
        std::string Status() const override;
        bool Available(unsigned row) const;
        bool Registered(unsigned row) const;
    private:
        RidePagerState m_state;
        unsigned m_usable = 0, m_registered = 0;
        unsigned m_candidate = ~0u, m_stable = 0, m_badSamples = 0;
        unsigned m_glitch = 0;
        bool m_moving = false;      // the running action is a cursor move      // frames a changed/invalid list has been read while ready
        std::string m_debug;
        unsigned m_samples = 0, m_begins = 0, m_structResets = 0, m_invalidResets = 0, m_sampleResets = 0;
        bool m_ready = false, m_busy = false;
        int m_tapTarget = -1;       // a tapped row the cursor walks to, then A
        int m_refusedRow = -1;              // A was pressed on this greyed row: say why
        u32 m_version = 0;
    };
}
