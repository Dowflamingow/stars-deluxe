#pragma once

#include <string>

#include <3ds/types.h>

namespace OneScreen
{
    // Picks the panel mode from the current scene, using the [scenes]
    // settings (ModeForScene). Defaults:
    //   TitleMenu: off. FieldRo: off, or panel while the X menu is open.
    //   Party, Box, TownMap, Config, Kawaigari: full view. Others: panel.
    //   Transitions ("" scene): unchanged.
    // A manual change (panel_key, L+R) overrides this until the scene changes.

    // Call every frame. `scene` is the latest SceneModule() result,
    // `gameHeld` the keys the game last read and `fieldState` FieldState()
    // (-1 if unknown; the X menu is then tracked from X/B presses). Returns
    // true if it changed the panel mode.
    bool AutoPanelUpdate(const std::string &scene, u32 gameHeld, int fieldState);

    // The player picked a mode by hand; keep it until the next scene change.
    void AutoPanelManualOverride(void);
    bool AutoPanelDexRegistration(void);   // Pokédex straight after a catch or a gift

    // While the native battle menu (Screens/BattleScreen.hpp) is on, Battle,
    // and the Pokédex scene a catch goes to (nickname question), get no
    // panel whatever [scenes] says.
    void AutoPanelSetNativeBattle(bool on);
    // The native battle menu is showing a game screen it has no page for (Stars Deluxe:
    // the host shows the bottom screen in HD meanwhile, so the panel is wanted, not held off).
    void AutoPanelSetBattleGamePage(bool on);
    // A page whose bottom screen is what it shows (the Pokedex habitat map): shown large.
    void AutoPanelSetLargePage(bool on);
    // An HD screen draws this scene in full (Battle Tree format select): no window.
    void AutoPanelSetNativeScreen(bool on);
    // The clothing shop drawn in HD (KisekaeScreen): the panel stays off so the try-on model shows.
    void AutoPanelSetKisekae(bool on);

    // An HD screen closed before its scene ended: ends the manual override, and the panel stays
    // off until the scene changes (3 s at most, PanelWait.hpp).
    void AutoPanelScreenClosed(void);

    void AutoPanelSetEnabled(bool enabled);
    bool AutoPanelEnabled(void);

    std::string AutoPanelStatus(void);
}
