#pragma once

#include <CTRPluginFramework.hpp>
#include <string>

namespace OneScreen
{
    // Headless screenshots for testing. Creating /usum-shot.req on the SD card
    // asks for one; the plugin then writes /usum-shot-top.ppm and
    // /usum-shot-bottom.ppm and removes the request file.

    // Called from the OSD callback with each screen, after the plugin has drawn
    // on it, so a top-screen shot shows exactly what the player sees.
    // True when a capture read the framebuffer (retain CTRPF flush reporting).
    bool ShotOnScreen(const CTRPluginFramework::Screen &screen);

    // Called every frame from the plugin thread: picks up requests and writes
    // finished captures to the SD card.
    void ShotPoll(void);

    // Test: N (<= 16) consecutive top-screen frames, a W x H crop at X,Y of each, written to
    // /usum-burst-K.ppm and then /usum-burst.done.
    std::string ShotBurst(u32 x, u32 y, u32 w, u32 h, u32 n, u32 every = 1, u32 stride = 1);   // stride: every Nth pixel   // every: one frame in EVERY
}
