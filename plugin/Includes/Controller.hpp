#pragma once

#include <string>
#include <vector>

#include <3ds/types.h>

// Gameplay controller for scripted play (the Mac playthrough harness, tools/ctl.py): compact game
// state in one line, the field's move models, and a walker that steers the player toward a
// point or along a path every frame inside the plugin (no command round trip per step). The
// walker stops itself on a battle, dialogue, a scene or zone change, arrival, or when stuck, and
// reports why. It only pushes the stick like a player would: no teleporting.
namespace OneScreen
{
    // Per frame, from the plugin's main loop. Lines for the log go into `log`.
    void ControllerFrame(u32 sceneManager, std::vector<std::string> &log);
    // "ctl ..." commands. False if `args` isn't one.
    bool ControllerCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log);
}
