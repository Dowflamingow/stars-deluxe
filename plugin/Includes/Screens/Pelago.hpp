#pragma once
#include "Screens/NativeScreen.hpp"

namespace OneScreen
{
    constexpr const char *PelagoScene = "main:0064787C";
    constexpr UI::Rect PelagoArea = { 4, 216, 392, 24 };
    // The B Back / B No hint in Mohn's menus: above his nameplate, clear of the game's message
    // box (a two-line message, e.g. on a Pokemon's page, reaches down to the bar's row).
    constexpr UI::Rect PelagoHintArea = { 36, 128, 120, 24 };
    const u32 WorldPelagoIsle = 1u << 22;
    const u32 WorldPelagoAsk = 1u << 23;
    const u32 WorldPelagoMessage = 1u << 24;
    const u32 WorldPelagoClear = 1u << 25; // stable dimmed-isle goodbye, neither bright arrows nor pills
    const u32 WorldPelagoMask = WorldPelagoIsle | WorldPelagoAsk | WorldPelagoMessage | WorldPelagoClear;

    // Menu: one of Mohn's menus with the game's back arrow (bottom-left), not the isle. Only the
    // screen decides it (DecodePelago never returns it).
    enum class PelagoView : u8 { Other, Isle, Ask, Menu };
    constexpr u32 PelagoBottomSampleCount = 12;
    // The screen's samples: the 12 above, then three on Mohn's back arrow.
    constexpr u32 PelagoScreenSampleCount = PelagoBottomSampleCount + 3;
    const std::vector<SamplePoint> &PelagoScreenPoints();
    bool PelagoBackArrow(const Sample *arrow); // the three arrow samples, bright (no modal dimmer)
    PelagoView DecodePelagoScreen(const Sample *samples); // PelagoScreenPoints() order
    const std::vector<SamplePoint> &PelagoSamplePoints();
    PelagoView DecodePelago(const Sample *samples);
    bool PelagoClear(const Sample *samples);
    u32 PelagoBottomFlags(const Sample *samples);
    // Ask can flicker between matching and unknown. Require three matches,
    // hold for six missing observations, cancel on another recognised view.
    class PelagoBottomProbe
    {
    public:
        static constexpr u32 AskHoldSamples = 6;
        u32 Update(u32 flags);
    private:
        u32 m_candidate = 0, m_hits = 0, m_askHits = 0, m_askAge = 0;
    };
    bool PelagoMessage(const Sample *samples); // Mohn's blue nameplate + cyan message edges
    const std::vector<SamplePoint> &PelagoMessagePoints();
    bool IsPelago(const std::string &scene, bool resortLoaded);
#ifdef __3DS__
    bool PelagoDetected(u32 sceneManager, const std::string &scene);
#endif
    const ActionDef &PelagoLeaveAction(bool close = false);

    class PelagoScreen : public NativeScreen
    {
    public:
        const char *Name() const override { return "pelago"; }
        const char *Scene() const override { return PelagoScene; }
        UI::Rect Area() const override { return m_view == PelagoView::Menu || m_view == PelagoView::Ask ? PelagoHintArea : PelagoArea; }
        u32 CaptureKeys() const override;
        const std::vector<SamplePoint> &Samples() const override { return PelagoScreenPoints(); }
        void Begin(std::vector<std::string> &log) override;
        void Sampled(const Sample *samples, std::vector<std::string> &log) override;
        // Isle: L/R/Start/B bar. Menu (Mohn's menus): B taps the game's back arrow. Ask (a Yes/No
        // the player reached): B taps No. Without these B did nothing in Mohn's menu, and in beta.9
        // the arrow was hidden too, so the menu could not be left (Tinin, Windows, 8 Dec).
        bool Ready() const override { return m_view != PelagoView::Other && m_hits >= 3 && !m_busy; }
        const ActionDef *Key(u32 key, std::vector<std::string> &log) override;
        void ActionDone(std::vector<std::string> &log) override;
        u32 DrawKey() const override { return (u32)m_view; }
        void Draw(UI::Canvas &canvas) const override;
        std::string Status() const override;
    private:
        PelagoView m_view = PelagoView::Other;
        u32 m_hits = 0;
        bool m_busy = false;
    };
}
