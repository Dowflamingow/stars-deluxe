#pragma once

#include <string>

#include <CTRPluginFramework.hpp>

namespace OneScreen
{
    // Stars Deluxe: the Battle Tree's format select (scene RegulationSelect) in HD: the format
    // rows and the highlighted format's rules on one screen. The game keeps the input.
    // Also the team select (scene TeamSelect): the team in the middle of the game's carousel,
    // its six with icons, names and levels.
    void BattleTreeUpdate(const std::string &scene, u32 sceneManager);   // plugin thread
    bool BattleTreeOnScreen(const CTRPluginFramework::Screen &screen);   // OSD callback
    bool BattleTreeShown(void);
}
