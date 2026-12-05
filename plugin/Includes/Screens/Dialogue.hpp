#pragma once
#include <CTRPluginFramework.hpp>
#include <string>

namespace OneScreen
{
    // Stars Deluxe: the field's dialogue box, redrawn by the host in HD. The game's own
    // window keeps running (timing, A to continue, choices) and is only hidden; its text is
    // read each frame (Widescreen.cpp, FieldDialogueLines).
    void DialogueUpdate(const std::string &scene);                    // plugin thread
    bool DialogueOnScreen(const CTRPluginFramework::Screen &screen);  // OSD callback

    // The place-name banner shown on entering an area, as a small HD tag at the top left.
    void PlaceBannerUpdate(const std::string &scene);                    // plugin thread
    bool PlaceBannerOnScreen(const CTRPluginFramework::Screen &screen);  // OSD callback
    void DexSearchUpdate(const std::string &scene);                      // plugin thread
    bool DexSearchShown(void);                                           // the HD search form is up
    std::string DexSearchDebug(void);
    bool DexSearchOnScreen(const CTRPluginFramework::Screen &screen);    // OSD callback
    // The PC's Marking window, as an HD card over the boxes.
    void PcMarkingUpdate(const std::string &scene);                      // plugin thread
    bool PcMarkingShown(void);
    bool PcMarkingOnScreen(const CTRPluginFramework::Screen &screen);    // OSD callback

    // The field's choice list and the shop's money window, in HD.
    void FieldChoiceUpdate(const std::string &scene);                    // plugin thread
    // The field's HD list takes taps itself (phones, Mac): the host's tap block can be lifted.
    bool FieldChoiceTakesTaps(void);
    // The field's HD message box takes a tap as A (phones, Mac): the tap block can be lifted.
    bool DialogueTakesTaps(void);
    bool FieldChoiceOnScreen(const CTRPluginFramework::Screen &screen);  // OSD callback

    // The Poké Mart's buy and sell list, in HD.
    void ShopUpdate(const std::string &scene);                    // plugin thread
    bool ShopCounterUp(void);                                     // plugin thread
    bool ShopOnScreen(const CTRPluginFramework::Screen &screen);  // OSD callback
    // The Bag's sell counter, in HD.
    void SellUpdate(const std::string &scene);
    bool SellOnScreen(const CTRPluginFramework::Screen &screen);
    // The PC's details page (Y in the boxes), in HD.
    void BoxDetailsUpdate(const std::string &scene);
    bool BoxDetailsOnScreen(const CTRPluginFramework::Screen &screen);
    // A Pokedex entry's description, category, height and weight, in HD.
    // Our own title screen (host-drawn) over the opening and the game's title.
    void TitleScreenUpdate(const std::string &scene);
    bool TitleScreenShown(void);
    // Test only: the HD message box's speaker tag shows `name` (or the game's again with "off").
    void DialogueSpeakerTest(const std::string &name);
    bool TitleMenuTakesTaps(void);   // the HD title menu hit-tests taps (phones, Mac)
    std::string TitleScreenDebug(void);
    bool TitleScreenOnScreen(const CTRPluginFramework::Screen &screen);
    void DexEntryUpdate(const std::string &scene);
    bool DexEntryOnScreen(const CTRPluginFramework::Screen &screen);
}
