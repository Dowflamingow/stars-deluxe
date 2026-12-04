#pragma once

#include <string>

namespace CTRPluginFramework { class Screen; }

namespace OneScreen
{
    // Stars Deluxe: short notices ("Saving...", "Saved") as an HD glass pill at the top right
    // of the top screen while the host draws; the plugin framework's pixel OSD otherwise.
    // Any thread. A new notice replaces the one showing.
    enum class NoticeKind { Busy, Done, Problem };
    void ShowNotice(const std::string &text, NoticeKind kind = NoticeKind::Done, unsigned frames = 120);
    bool NoticeOnScreen(const CTRPluginFramework::Screen &screen);   // OSD callback
    // A notice is up (or about to be): the top right is taken (Rotom's badge waits).
    bool NoticeShowing(void);
}
