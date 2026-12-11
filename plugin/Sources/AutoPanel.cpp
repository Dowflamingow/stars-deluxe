#include "AutoPanel.hpp"

#include <CTRPluginFramework.hpp>

#include "FieldSettle.hpp"
#include "Panel.hpp"
#include "PanelWait.hpp"
#include "Scene.hpp"
#include "Settings.hpp"
#include "QuickSave.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // Scene IDs from SceneModule() (see docs/OFFSETS.md). The mode for each
    // scene comes from the [scenes] settings. SceneField and SceneBattle come
    // from ActionQueue.hpp (via QuickSave.hpp) and drive the X menu flag.
    static const char *SceneTitle = "TitleMenu";

    static bool s_enabled = false;      // Settings::autoPanel; set at boot
    static bool s_nativeBattle = false;
    static bool s_afterBattle = false;  // in the Pokédex straight after a battle (a catch)
    // In the Pokédex straight after an evolution (registering the new species): its
    // messages run along the bottom of the top screen, where a corner panel covered them.
    static bool s_afterEvolution = false;
    static bool s_kisekae = false;        // the clothing shop's HD screen is up (AutoPanelSetKisekae)
    static bool s_nativeScreen = false;   // an HD screen draws the scene (AutoPanelSetNativeScreen)
    static PanelWait s_wait;            // no panel flash between two screens
    static bool s_battleGamePage = false; // the native battle menu is on a game screen it has no page for
    static bool s_largePage = false;      // a page whose bottom screen is the content (the Pokedex habitat map)
    static bool s_override = false;
    static bool s_menuOpen = false;     // X menu, an overlay inside FieldRo
    static int s_fieldState = -1;       // last FieldState() that worked, -1 if none yet
    static FieldSettle s_settle;        // the field state must hold before it counts
    static int s_unread = 0;            // frames in a row the field state couldn't be read

    // It can't be read for a few frames while the field loads; past this,
    // assume it can't be read here and use keys.
    static const int FieldWaitFrames = 60;
    static std::string s_scene;
    static u32 s_prevHeld = 0;

    bool AutoPanelUpdate(const std::string &scene, u32 gameHeld, int fieldState)
    {
        if (QuickSaveRunning())
        {
            const bool changed = GetPanelMode() != PanelMode::Off;
            SetPanelMode(PanelMode::Off);
            return changed;
        }
        const u32 pressed = gameHeld & ~s_prevHeld;
        s_prevHeld = gameHeld;

        if (!scene.empty() && scene != s_scene)
        {
            // A catch goes Battle -> Pokédex (nickname question); so does a gift Pokémon, straight
            // from the field with the X menu shut (Type: Null, starters, eggs...): the HD nickname
            // question and keyboard take those too, instead of the bottom-screen panel (the HD
            // keyboard stands aside while the panel is up).
            s_afterBattle = scene == "Zukan" && (s_scene == SceneBattle || (s_scene == SceneField && !s_menuOpen));
            s_afterEvolution = scene == "Zukan" && s_scene == "Evolution";
            s_scene = scene;
            s_override = false;
            s_wait.Reset();
            if (scene == SceneTitle)
                s_menuOpen = false;
            if (scene == SceneField)
            {
                s_settle.Enter();
                // The panel of the screen just left (the Town Map's) must not stay up while the
                // field state settles: it showed over the field for half a second or more.
                if (s_enabled && ModeForScene(GetSettings(), scene, false) == SceneMode::Off)
                    SetPanelMode(PanelMode::Off);
            }
        }

        // The field state says whether the X menu is open. After entering the
        // field it must hold for FieldSettle::Frames first. While the field
        // loads it can't be read; once it has worked, wait up to
        // FieldWaitFrames for it. Otherwise fall back to keys: X opens and
        // closes the menu, B backs out of it, and closing it by touch isn't
        // seen. Selecting an entry switches scene and coming back returns to
        // the open menu, so the key-tracked flag survives other scenes.
        bool waiting = false;
        if (s_scene == SceneField)
        {
            if (fieldState >= 0)
            {
                s_unread = 0;
                waiting = s_settle.Read(fieldState);
                s_fieldState = fieldState;
                s_menuOpen = fieldState == FieldStateMenu;
            }
            else if (s_fieldState >= 0 && s_unread < FieldWaitFrames)
            {
                s_unread++;
                waiting = true;
            }
            else if (pressed & Key::X)
                s_menuOpen = !s_menuOpen;
            else if (pressed & Key::B)
                s_menuOpen = false;
        }

        if (!s_enabled || s_override || s_scene.empty() || waiting)
            return false;

        const PanelMode want = s_nativeBattle && (s_scene == SceneBattle || s_afterBattle)
                               ? (s_battleGamePage ? PanelMode::Panel : PanelMode::Off)
                               : s_afterEvolution || s_nativeScreen || s_kisekae ? PanelMode::Off
                               : s_largePage ? PanelMode::Full
                               : (PanelMode)ModeForScene(GetSettings(), s_scene, s_menuOpen);
        if (want == GetPanelMode())
        {
            s_wait.wanted = 0;
            return false;
        }
        if (want != PanelMode::Off && GetPanelMode() == PanelMode::Off && !s_wait.Show(!scene.empty(), s_largePage))
            return false;
        s_wait.wanted = 0;
        SetPanelMode(want);
        return true;
    }

    // In the Pokédex straight after a catch or a gift (its nickname question, registration).
    bool AutoPanelDexRegistration(void) { return s_afterBattle && s_scene == "Zukan"; }

    void AutoPanelManualOverride(void)
    {
        s_override = true;
    }

    void AutoPanelSetNativeBattle(bool on)
    {
        s_nativeBattle = on;
    }

    void AutoPanelSetBattleGamePage(bool on)
    {
        s_battleGamePage = on;
    }

    void AutoPanelSetLargePage(bool on)
    {
        s_largePage = on;
    }

    void AutoPanelSetKisekae(bool on)
    {
        s_kisekae = on;
    }

    void AutoPanelSetNativeScreen(bool on)
    {
        s_nativeScreen = on;
    }

    void AutoPanelSetEnabled(bool enabled)
    {
        s_enabled = enabled;
        s_override = false;
    }

    void AutoPanelScreenClosed(void)
    {
        s_override = false;
        s_wait.Closed();
    }

    bool AutoPanelEnabled(void)
    {
        return s_enabled;
    }

    std::string AutoPanelStatus(void)
    {
        const std::string source = s_fieldState >= 0 ? Utils::Format("field state %d", s_fieldState) : "keys";
        return Utils::Format("auto: %s, scene %s, x menu %s (%s)%s%s",
                             s_enabled ? "on" : "off", s_scene.empty() ? "(none)" : s_scene.c_str(),
                             s_menuOpen ? "open" : "closed", source.c_str(), s_override ? ", manual override" : "",
                             s_nativeBattle ? ", native battle" : "");
    }
}
