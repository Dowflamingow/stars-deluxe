#pragma once

#include <string>
#include <vector>

#include <3ds/types.h>

#include "ActionQueue.hpp"

namespace OneScreen
{
    // The action layer in the plugin: runs ActionQueue.hpp's actions against
    // the game. While one runs, the player's keys, circle pad and touch are
    // captured (InputCaptureBegin) and the action's own presses and taps go
    // in after capture; the earlier capture request is restored when it ends.

    // Registers the OSD callback that samples the bottom screen (X menu probe).
    void StartActions(void);

    // Once per frame, from the plugin thread. Log lines are appended to `log`.
    void ActionsUpdate(u32 sceneManager, std::vector<std::string> &log);

    // "action NAME" | "action status" | "action cancel" | "action list" (the
    // part after "action "). False if it isn't one of those.
    bool ActionCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log);

    bool ActionRunning(void);
    bool ActionSucceeded(void);

    // Starts an action that isn't one of the built-in ones (a plugin screen's
    // own, e.g. Screens/XMenu.cpp). `def` must outlive the run. Same checks
    // and capture as `action NAME`; false (reason logged) if refused.
    bool ActionStart(const ActionDef &def, u32 sceneManager, std::vector<std::string> &log);

    // The bottom-screen probes' latest result (WorldXMenu, WorldXMenuPage2, WorldPartyList),
    // sampled every frame whether or not an action runs.
    u32 ActionProbeFlags(void);
    bool ActionPowerIsBurst(void);   // the Mega button seen is Necrozma's Ultra Burst
    std::string PowerProbeReport(void);   // test: the battle power button probe

    // Stars Deluxe: Pokémon Refresh's Poké Bean tray is open (its yellow-green strip along the
    // top of the bottom screen, sampled every frame while the scene is Kawaigari).
    bool RefreshBeanTrayOpen(void);
    // Its icon is showing: 0 the bean case (top left), 1 back (bottom left), 2 the switch-
    // Pokémon button (bottom right).
    bool RefreshIconShown(int icon);
    // Its "Select the Pokémon you'd like to care for!" picker is up.
    bool RefreshPickerUp(void);
    std::string RefreshDebug(void);
    // Ultra Warp Ride autopilot (test tool): "on", "off", or "" for its status line.
    std::string WarpAutoCommand(const std::string &arg);
    void WarpRideScene(bool inRide);
}
