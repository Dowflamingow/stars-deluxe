#pragma once
#include <string>

namespace OneScreen
{
    // Stars Deluxe, experimental: 60 frames per second while free-roaming in the overworld
    // ([display] fps60 = field). The engine's own 60 mode only shortens the frame; this
    // also halves the model animation step and the player's movement speed so the game
    // keeps its normal pace. Research and limits: docs/research/60fps-notes.md.
    // Call every plugin frame; returns a log line when the state changes ("" otherwise).
    std::string Fps60Update(bool enabled, const std::string &scene, int fieldState);
    std::string Fps60Status(void);
    // Test overrides while 60 is on: animation step scale (<0 auto) and frame mode (0 = 60, 1 = 30, <0 auto).
    std::string Fps60Test(float scale, int mode);
    // fps60mode half|alternate|fix on|fix off (and the state, with any other word).
    std::string Fps60StepMode(const std::string &mode);
    // fps60_player = steady: whole animation steps for everyone, the player included.
    void Fps60SetPlayerSteady(bool steady);
    bool Fps60Active(void);   // the field runs at 60 now
}
