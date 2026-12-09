#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <cmath>
#include "PcAnywhereRules.hpp"

namespace OneScreen
{
    // Pure policy/math shared with host tests. Unknown/busy fields fail closed.
    inline bool FieldFovAllowed(const PcWorld &world, bool mapOpen)
    {
        return world.scene == "FieldRo" && world.fieldState == 0 && !mapOpen
            && !world.eventRunning && !world.festivalPlaza
            && !world.actionRunning && !world.pending;
    }

    inline bool TopPerspective(float aspect)
    {
        return std::fabs(aspect - 400.0f / 240.0f) <= 0.001f;
    }

    inline float FieldFovY(float fovy, float scale, float incomingAspect)
    {
        const float result = fovy * scale;
        // Builder uses radians. Reject degenerate projections rather than clamp.
        return TopPerspective(incomingAspect) && std::isfinite(scale)
            && scale >= 0.8f && scale <= 1.5f && std::isfinite(fovy)
            && fovy > 0.0f && std::isfinite(result) && result > 0.0f
            && result < 3.14159265358979323846f ? result : fovy;
    }

    inline float PerspectiveAspect(float incoming, float active)
    {
        return active != 0.0f && TopPerspective(incoming) ? active : incoming;
    }

    // Live setters update session settings; reload restores the INI value.
    std::string SetFieldFov(float scale);
    std::string DescribeFieldFov(void);

    // Install once after DetectGame/VerifyHooks succeed; reports both hook results.
    bool StartWidescreen(std::string &report);

    // Zero disables rewriting; positive finite values select the active aspect.
    // Returns aspect and template status log lines. May be set before the hook is installed.
    std::string SetWidescreenAspect(float aspect);
    // Horizontal stretch relative to stock 5:3; 1 when off.
    float WidescreenSqueeze(void);

    // Current Battle scene only; enables bounded fitting of top layout roots.
    void SetBattlePanelsHud(bool enabled);
    bool BattlePanelsHudActive(void);

    // Applied before matrix calculation, guarded by the vtable and name word.
    void SetGamePaneScaleX(uint32_t pane, uint32_t vtable, uint32_t nameWord, float scaleX);
    // Restore on this pane's next matching matrix calculation, if it still exists.
    void ClearGamePaneScaleX(void);
    std::string DescribeGamePaneScaleX(void);

    // Capture unique culled panes until the next plugin frame callback (max 32).
    void RequestWidescreenCullNames(void);
    // Stars Deluxe: hide the game's own 2D panes whose names start with these (max 8).
    // Two independent lists: group 0 the battle HUD, group 1 the field dialogue.
    void SetHiddenPanes(const char *const *names, unsigned count, unsigned group = 0);
    // The field dialogue window's lines and speaker, if it is showing now.
    bool FieldDialogueLines(std::string &line1, std::string &line2, std::string &name);
    bool SurfResultShown(void);     // Mantine Surf's score card is on the top screen
    // Stars Deluxe: the place-name banner's text while it is up; hiding the game's own.
    bool PlaceBannerLines(std::string &line1, std::string &line2);
    void SetPlaceBannerHidden(bool hide);
    // The field's choice list (Yes/No, Buy/Sell...) and the shop's money window.
    bool FieldChoices(std::vector<std::string> &labels, int &cursor);
    void SetFieldChoiceHidden(bool hide);
    void SetXMenuDimHidden(bool hide);
    void SetFieldDimHidden(bool hide);
    void SetRidePromptHidden(bool hide);   // the Ride Pager's prompt bar and dim (RootPane > BG_00, BG_01)
    void SetDexQrHidden(bool hide);
    // The Pokedex search form (labels, values, whether each row can be used, the cursor's
    // row or -1); false if it is not up. Hidden while the host draws it.
    // The language screen's bottom-screen message (its help text, or a save-data error); false
    // when not seen in the last few frames.
    bool LangSelectMessage(std::string &text);
    // The battle's level-up panel: its six stat totals and gains (gain -1: the totals page);
    // false when it is not up. SetLevelUpHidden hides the game's panel (the host draws a card).
    bool BattleLevelUpStats(int total[6], int add[6]);
    // The intro's message box (Kukui's video call, the look picker, the name entry).
    bool IntroMessageLines(std::string &line1, std::string &line2);
    bool IntroLogoShown(void);   // the opening movie's game logo is up
    // The field's story captions ("Three months later...", "The next day..."), with their
    // fade alpha (0-255); SetStoryCaptionHidden hides the game's text (the host draws it).
    bool StoryCaption(std::string &line1, std::string &line2, int &alpha);
    void SetStoryCaptionHidden(bool hide);
    void SetLevelUpHidden(bool hide);
    bool DexSearchRows(std::string labels[7], std::string values[7], bool usable[7], int &cursor);
    // The search's picker (A on a row): its title, rows top to bottom (text, y, alpha; the top
    // and bottom ones are half-shown as the list scrolls) and the cursor's row; false if none.
    struct DexPickerRow { std::string text; float y = 0; unsigned char alpha = 0; bool shown = true; };
    bool DexPicker(std::string &title, std::vector<DexPickerRow> &rows, int &cursor);
    float DexPickerSlider(void);   // the picker's scroll slider y (106 at the top)
    void SetDexSearchHidden(bool hide);
    // The PC's Marking window: each mark's state (0 off, 1 blue, 2 red) and the cursor
    // (0-5 a mark, 6 Confirm, 7 Cancel, -1 unknown); false if it is not up.
    bool BoxMarking(unsigned char state[6], int &cursor);
    float BoxMarkingScale(void);   // debug: the window's scale
    std::string BoxMarkingPositions(void);   // debug: button and cursor positions
    bool DexHabitatShown(void);    // the Pokedex habitat page (its map on the bottom screen)
    bool PhotoStudioCamera(void);  // the Photo Club's camera page (scene main:00647758)
    // The Bag's party pick: the game's "Able!" / "Unable!" for party slot `slot` (0-5).
    bool BagAbleLabel(int slot, std::string &out);
    bool ShopMoney(std::string &money);
    // A button list (Button_00..03, e.g. the nickname question after a catch) and its cursor.
    bool ButtonChoices(std::vector<std::string> &labels, int &cursor);
    void SetButtonListHidden(bool hide);
    // The Poké Mart's list screen, as the game shows it now (empty strings: not shown).
    struct ShopText
    {
        std::string names[7], prices[7], money, inBag, description, amount, total;
        float rowY[7] = {}, cursorY = 0;
        // The list's scroll bar: shown with more than seven items; the slider's y (layout
        // units, top of the bar = barH / 2 - 3) steps down one item's share per row scrolled.
        bool bar = false;
        float barH = 0, sliderY = 0;
    };
    bool ShopScreenText(ShopText &out);
    // The clothing shop / dressing room (scene Kisekae): its list rows (top first), the
    // cursor row, the category tab, the message and the Y / X buttons, read from the game's
    // bottom-screen layout while SetKisekaeCapture(true).
    struct KisekaeRow
    {
        std::string name, colour, price;
        float y = 0;
        bool bought = false, fresh = false, full = false;   // full: alpha 255 (not a half-shown edge row)
        int check = -1;                                     // the fitting room's tick box: -1 none, 0 empty, 1 ticked
    };
    struct KisekaeText
    {
        std::vector<KisekaeRow> rows;
        int cursor = -1;        // index into rows
        int tab = -1, tabs = 0; // the chosen category (by the tabs' x order), how many tabs
        std::string message, buttonY, buttonX;   // by the icon the game shows (its Button_X pane shows Y)
        bool dimY = false, dimX = false;          // greyed out (nothing to change yet)
        std::vector<std::string> help;            // the mirror's key help (bottom screen), line by line
        std::string empty;                        // an empty category's sign ("No socks available.")
        bool above = false, below = false;
    };
    void SetKisekaeCapture(bool on);
    bool KisekaeScreenText(KisekaeText &out);
    // The title menu's texts while the game shows it; cursorY is the cursor's height in the
    // layout (Continue about 32, the buttons below it lower).
    struct TitleMenu
    {
        std::string player, place, dex, hours, minutes, rows[3];
        std::string dexLabel, timeLabel;   // the game's own labels (its language), e.g. "Pokédex:"
        float cursorY = 0;
        bool cursorFresh = false;
    };
    bool TitleMenuText(TitleMenu &out);
    // The PC's details page while the game shows it (empty strings: not shown).
    struct BoxDetails
    {
        std::string name, level, dex, species, ot, hp, hpMax, stats[5], nature, ability, item, moves[4], judge[6], comment;
    };
    bool BoxDetailsText(BoxDetails &out);
    // Debug: every detail text pane read (labels too while `on`), for the "boxdetails" command.
    std::string BoxDetailsDump(bool on);
    // The player's EXP gauge in battle, 0..1000 of the way to the next level.
    bool BattleExpShare(uint16_t &share);
    std::string BattleGaugeDebug(void);
    std::string FieldChoicesDebug(void);
    // The field list's own scroll marks: more rows above / below the visible ones.
    void FieldChoicesMore(bool &above, bool &below);
    // The PC's message window (bottom screen) while it shows.
    bool BoxMessageLines(std::string &line1, std::string &line2);
    // The Pokedex entry's category, height, weight and description (bottom screen).
    bool DexEntryText(std::string &category, std::string &height, std::string &weight, std::string &description);
    // The Options screen's two-line description of the row at the cursor (empty when not up).
    bool OptionsDescription(std::string &line1, std::string &line2);
    // The Vs. Recorder's intro: its title and the lines of its explanation (false when not up).
    bool VideoInfoText(std::string &title, std::vector<std::string> &lines);
    std::string VideoInfoDebug(void);
    void SetBoxDetailsHidden(bool hide);
    void SetShopHidden(bool hide);
    // The Bag's sell counter while it is up (amount and total as the game shows them).
    bool SellCounterText(std::string &question, std::string &amount, std::string &total);
    // The Bag's message window lines (TextBox_1a / 1b) while they show.
    bool SellMessage(std::string &line1, std::string &line2);
    // Debug: list every 2D pane the game lays out (name, position, size, alpha).
    void RequestPaneList(bool textOnly = false, const char *skip = nullptr);
    std::string PaneListReport(void);
    // The Battle Tree's format select (scene RegulationSelect): the rules of the highlighted
    // format and the format rows. False until both are read.
    struct RegulationView
    {
        std::string type, rule, heads[5], contents[5], description;
        std::string rowTop[6], rowMain[6];
        int rows = 0, cursor = -1;
    };
    bool RegulationSelectRead(RegulationView &out);
    void RegulationSelectReset(void);
    // The team in the middle of the Battle Tree's team select (scene TeamSelect): its name
    // ("Party", "Team 1", "?????" unset), the levels shown for its six, the message.
    bool TeamSelectRead(std::string &name, std::string levels[6], std::string &message);
    // The Battle Tree's pick screen (scene main:006481A0): tiles 0-2 the left column, 3-5 the
    // right; cursor 0-5 a tile, 6 Confirm, -1 unknown.
    struct PickTileView { bool shown = false; std::string name, level, hp, label; };
    struct PickView
    {
        PickTileView tiles[6];
        int count = 0, cursor = -1;
        std::string picked;
        bool confirmReady = false;
        // A tile's menu (A on a tile): the message, the held item, Enter / Summary / Back.
        std::string menuMessage, menuItem;
        std::vector<std::string> menu;
        int menuCursor = -1;
    };
    bool PickScreenRead(PickView &out);
    // Its question after A ("You'll battle with your Team 1." / "Is it OK?"), while it is up.
    bool TeamSelectQuestion(std::string &line1, std::string &line2);
    // A two-line question (Null_Pos > Null_Text1 > TextBox_1a / 1b) with its command list
    // (All < Command_0N > TextBox_00, e.g. Yes / No) and the cursor on it (-1 unknown).
    bool CommandQuestion(std::string &line1, std::string &line2, std::vector<std::string> &labels, int &cursor);
    // Debug: log every text pane that says "later" or "day" (the story captions), once each.
    void SetTextWatch(bool on, const char *word = nullptr);   // word: any text containing it
    std::string TextWatchReport(void);
    // The battle message window's text, if it is showing now (false: nothing to show).
    bool BattleMessageLines(std::string &line1, std::string &line2);
    // Counts movements of the game's own HP gauges (they move once a move's animation is over).
    uint32_t BattleHpGaugeMoves(void);
    void RequestTextPanes(void);
    std::string TextPanesReport(void);
    // Call once per frame before polling commands; returns captured log lines.
    std::string WidescreenFrame(void);

    // Active value (0 = off), perspective rewrites and pane culls since boot.
    std::string DescribeWidescreenAspect(void);
}
