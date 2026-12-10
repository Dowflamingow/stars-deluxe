#include "Widescreen.hpp"
#include "BattleWidescreen.hpp"
#include "SidePanels.hpp"
#include "Game.hpp"
#include "PcAnywhere.hpp"
#include "Settings.hpp"
#include "Screens/Map.hpp"
#include <atomic>

#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cctype>
#include <vector>

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static constexpr u32 PerspectiveAddress = 0x3631CC;
    static constexpr u32 CalculateMtxAddress = 0x2A22EC;
    static Hook s_perspectiveHook;
    static Hook s_calculateMtxHook;
    static volatile bool s_battlePanelsHud = false;
    void SetBattlePanelsHud(bool enabled) { s_battlePanelsHud = enabled; }
    bool BattlePanelsHudActive(void) { return s_battlePanelsHud; }

    static_assert(std::atomic<float>::is_always_lock_free, "FOV publication must be lock-free");
    static_assert(std::atomic<uint32_t>::is_always_lock_free, "FOV counter must be lock-free");
    static std::atomic<float> s_fieldScale{1.0f};
    static std::atomic<uint32_t> s_fovRewritten{0};
    static u32 s_sceneManager = 0;
    static volatile float s_aspect = 0.0f;
    static volatile u32 s_rewritten = 0;
    static volatile u32 s_culled = 0;
    static volatile u32 s_hudRoots = 0, s_hudFits = 0;
    static volatile float s_lastHudFit = 1.f;
    static Mutex s_scaleLock;
    static volatile u32 s_scalePane = 0;
    static volatile u32 s_scaleVtable = 0;
    static volatile u32 s_scaleNameWord = 0;
    static volatile float s_scaleX = 1.0f;
    static float s_savedScaleX = 1.0f;
    static volatile bool s_restoreScaleX = false;
    // nw::lyt::Pane fields, USUM v1.2 (both games).
    static constexpr u32 PaneScaleX = 0x34, PaneFlags = 0x44, PaneName = 0x80;
    static constexpr u8 PaneMatrixDirty = 0x10;

    // Debug capture only: never allocate or log from the game hook.
    struct CulledPane
    {
        const void *pane;
        char name[24];
        float gx;
    };
    static CulledPane s_cullNames[32];
    static volatile bool s_captureCullNames = false;
    static unsigned s_cullNameCount = 0;

    // Stars Deluxe: panes of the game's own 2D that the HD overlay replaces. A pane whose
    // name starts with one of these is made invisible (alpha 0) after its matrix is built,
    // which also hides its children. Set from the plugin thread, read by the game hook.
    static constexpr unsigned HideMax = 8, HideGroups = 2;   // group 0: battle, 1: field dialogue
    static char s_hide[HideGroups * HideMax][24] = {};
    static volatile unsigned s_hideCount = 0;                // slots in use, across the groups
    static unsigned s_groupCount[HideGroups] = {};
    static volatile u32 s_hidden = 0;

    void SetHiddenPanes(const char *const *names, unsigned count, unsigned group)
    {
        if (group >= HideGroups) return;
        if (count > HideMax) count = HideMax;
        s_hideCount = 0;    // the hook skips the list while it is rewritten
        for (unsigned i = 0; i < HideMax; i++)
        {
            char *slot = s_hide[group * HideMax + i];
            slot[0] = 0;
            if (i < count)
            {
                std::strncpy(slot, names[i], 23);
                slot[23] = 0;
            }
        }
        s_groupCount[group] = count;
        s_hideCount = s_groupCount[0] || s_groupCount[1] ? HideGroups * HideMax : 0;
    }

    // Debug: every pane visited in one frame (the "panes" command), to find names.
    struct SeenPane { const void *pane; u32 parent; char name[24]; float x, y, w, h; u8 alpha; u16 text[20]; char up1[16], up2[16]; };
    static SeenPane s_seen[384];
    static volatile unsigned s_seenCount = 0;
    static volatile int s_seenFrames = 0;   // > 0: capturing

    // Stars Deluxe: the battle message window's two lines, copied inside the game's layout
    // pass every frame (nw::lyt::TextBox keeps its UTF-16 string at +0xA4), so the HD
    // overlay can show the message itself. `tick` is the plugin frame it was last seen on.
    static constexpr u32 TextBoxString = 0xA4;
    static u16 s_msgText[2][72];
    static volatile u32 s_msgSeen[2] = {};
    static volatile u8 s_msgAlpha = 0;
    // Each line pane's height on screen (global matrix, +0x64; up is +y). When a message
    // scrolls, the game moves the panes instead of their text: after a scroll the first
    // pane (TextMsg_00 / TextBox_01) is the bottom line, so lines go in order of height.
    static constexpr u32 PaneGlobalY = 0x64;
    static volatile float s_msgY[2] = {};
    static volatile float s_talkY[2] = {};
    static volatile u32 s_tick = 1;
    static volatile u32 s_surfResultSeen = 0;   // Mantine Surf's score card, last drawn

    // The field's dialogue window (root Pos_TalkWindow): TextMsg_00 / TextMsg_01 are its
    // two lines, Text_Name the speaker. Index 0, 1: lines; 2: the name.
    static u16 s_talkText[3][72];
    static volatile u32 s_talkSeen[3] = {};
    static volatile u8 s_talkAlpha[3] = {};

    // The place-name banner (layout All > wave_set_00 + Text_1_Line / Text_2_Line): its
    // text panes are text_00..text_02. The layout is only laid out while the banner shows.
    static u16 s_placeText[3][48];
    static volatile u32 s_placeSeen[3] = {};
    static volatile bool s_placeHide = false;

    void SetPlaceBannerHidden(bool hide) { s_placeHide = hide; }

    // The field's choice list (root > win_00 > label_00..03, cursor Null_arrow) and the
    // shop's money window (Pos_TalkWindow > MoneyWindow > TextMsg_02).
    static constexpr int ChoiceSlots = 10;   // label_00..label_09 (long lists scroll through more rows)
    static u16 s_choiceText[ChoiceSlots][40];
    static volatile u32 s_choiceSeen[ChoiceSlots] = {};
    static volatile float s_choiceY[ChoiceSlots] = {};
    static volatile bool s_choiceShown[ChoiceSlots] = {};
    // The window's own scroll marks (cursor_up / cursor_down under win_00): shown while a long
    // list (Battle Tree music, hairstyles) goes on above or below the four rows.
    static volatile u32 s_choiceUpSeen = 0, s_choiceDownSeen = 0;
    static volatile bool s_choiceUpShown = false, s_choiceDownShown = false;
    static volatile float s_choiceCursorY = 0;
    static volatile u32 s_choiceCursorSeen = 0;
    static volatile bool s_choiceHide = false;
    static u16 s_moneyText[24];
    static volatile u32 s_moneySeen = 0;
    static volatile bool s_moneyShown = false;

    void SetFieldChoiceHidden(bool hide) { s_choiceHide = hide; }

    // The field's dim behind the X menu: RootPane (400 x 240) > BG_00, the same size. It is
    // only 400 wide, so at 16:9 it left bright strips at both sides; and the dock should
    // leave the world in view, so it goes while the host draws the dock.
    static volatile bool s_xmenuDimHide = false;

    void SetXMenuDimHidden(bool hide) { s_xmenuDimHide = hide; }
    // In the field with the HD host up, the X menu's dim (BG_00 at y -120, alone under a 400 x 240
    // RootPane) is hidden from its first frame: the X press reaches the plugin a frame or two late,
    // and the game's dim showed for 2 frames with bright strips at the sides (owner's playtest #6).
    static volatile bool s_fieldDimHide = false;
    void SetFieldDimHidden(bool hide) { s_fieldDimHide = hide; }

    // The Ride Pager's prompt ("Which Ride Pokemon would you like to ride?"): RootPane (400 x
    // 240) > BG_01 (400 x 48) with its text, beside the same BG_00 dim as the X menu's.
    static volatile bool s_rideHide = false;
    void SetRidePromptHidden(bool hide) { s_rideHide = hide; }

    // The Pokedex's QR code button (Btn_X > ButtonIcon_X, Picturebook_Qr_Back) at the
    // bottom right: QR codes have no use on this device, so it goes in HD.
    static volatile bool s_dexQrHide = false;

    void SetDexQrHidden(bool hide) { s_dexQrHide = hide; }

    // Button lists (Button_00..03 > ... > TextBox_00, e.g. the nickname question after a
    // catch) and the shared arrow (Cur_Main > Common_Cursor_L) that points at them.
    static u16 s_btnText[4][40];
    static volatile u32 s_btnSeen[4] = {};
    static volatile float s_btnY[4] = {};
    static volatile bool s_btnShown[4] = {};
    static volatile float s_arrowY = 0;
    static volatile u32 s_arrowSeen = 0;
    static volatile bool s_btnHide = false;
    void SetButtonListHidden(bool hide) { s_btnHide = hide; }
    // The generic command list (root > All > Command_00..07 > All > TextBox_00), used for
    // the shop's "Is that OK?" and similar; its cursor is the shared arrow (Cur_Main >
    // Common_Cursor_L) on its right side.
    static u16 s_cmdText[8][40];
    static volatile u32 s_cmdSeen[8] = {};
    static volatile float s_cmdY[8] = {};
    static volatile bool s_cmdShown[8] = {};
    static volatile float s_cmdCursorY = 0;
    static volatile u32 s_cmdCursorSeen = 0;

    // The Poké Mart's buy/sell screen (root > All > Null_MainFlame with the list,
    // Icon_Wallet, Window_Message, Null_Cur). Slots: 0-6 names, 7-13 prices, 14 money,
    // 15 in bag, 16 description, 17-18 counter amount and total.
    // The clothing shop (scene Kisekae): one slot per list row, keyed by the row part's root pane.
    static constexpr int KiseSlots = 8, KiseChars = 40;
    struct KiseSlot { u32 key; u16 text[3][KiseChars]; float y; u32 seen[3]; bool shown[3]; bool full; u32 boughtSeen, newSeen, boxSeen, tickSeen; };
    static KiseSlot s_kise[KiseSlots];
    static volatile bool s_kiseOn = false;
    static volatile float s_kiseCurY = 0, s_kiseSliderY = 0, s_kiseBarY = 0, s_kiseBarH = 0;
    static volatile u32 s_kiseCurSeen = 0, s_kiseSliderSeen = 0;
    static float s_kiseTabX[12], s_kiseTabY[12];
    static u32 s_kiseTabSeen[12];
    static u16 s_kiseMsg[64], s_kiseBtn[2][24], s_kiseHelp[200];
    static volatile u32 s_kiseHelpSeen = 0, s_kiseEmptySeen = 0;
    static u16 s_kiseEmpty[48];
    static volatile u32 s_kiseMsgSeen = 0, s_kiseBtnSeen[2] = {};
    static volatile bool s_kiseBtnDim[2] = {};
    void SetKisekaeCapture(bool on) { s_kiseOn = on; }
    static constexpr int ShopSlots = 19, ShopChars = 160;
    static u16 s_shopText[ShopSlots][ShopChars];
    static volatile u32 s_shopSeen[ShopSlots] = {};
    static volatile bool s_shopShown[ShopSlots] = {};
    static volatile float s_shopRowY[7] = {};
    static volatile float s_shopCursorY = 0;
    // The list's scroll bar (Scroll_00 > Icon_Slider under the list frame): shown when the
    // shop has more items than its seven rows; the slider's y runs down the bar.
    static volatile float s_shopSliderY = 0, s_shopBarH = 0;
    static volatile bool s_shopBarShown = false;
    static volatile u32 s_shopBarSeen = 0;
    static volatile bool s_shopHide = false;

    void SetShopHidden(bool hide) { s_shopHide = hide; }

    // The title menu (Continue / Mystery Gift / Live Competition): the report card's texts
    // under Button_Report > Main, the two buttons' TextBox_00 under Button_00 / Button_01, and
    // the cursor's height (Cur_Main). Slots: 0 player name, 1 place, 2 Pokédex count, 3 hours,
    // 4 minutes, 5 "Continue", 6 first button, 7 second button, 8 the Pokédex label, 9 the play
    // time label. The Pokédex count is kept only while the game shows it: a save without the
    // Pokédex yet keeps the layout's placeholder "999" in a hidden pane (Dept Cenk, beta.13).
    static std::string Utf8(const u16 *text, unsigned max);
    static constexpr int TitleSlots = 10, TitleChars = 40;
    static u16 s_titleText[TitleSlots][TitleChars];
    static volatile u32 s_titleSeen[TitleSlots] = {};
    static volatile bool s_titleShown[TitleSlots] = {};
    static volatile float s_titleCursorY = 0;
    static volatile u32 s_titleCursorSeen = 0;

    bool TitleMenuText(TitleMenu &out)
    {
        const u32 now = s_tick;
        out = TitleMenu();
        bool any = false;
        for (int i = 0; i < TitleSlots; i++)
        {
            if (now - s_titleSeen[i] > 3) continue;
            u16 copy[TitleChars];
            std::memcpy(copy, s_titleText[i], sizeof(copy));
            copy[TitleChars - 1] = 0;
            std::string *dst[TitleSlots] = { &out.player, &out.place, &out.dex, &out.hours, &out.minutes,
                                             &out.rows[0], &out.rows[1], &out.rows[2], &out.dexLabel, &out.timeLabel };
            if ((i == 2 || i == 8) && !s_titleShown[i])
                continue;
            *dst[i] = Utf8(copy, TitleChars);
            any = true;
        }
        // No Pokédex count is ever above the National Dex (807); anything more is the placeholder.
        if (!out.dex.empty() && std::atoi(out.dex.c_str()) > 807)
            out.dex.clear();
        out.cursorY = s_titleCursorY;
        out.cursorFresh = now - s_titleCursorSeen <= 3;
        return any;
    }

    // The player's EXP gauge in battle: Gauge_Exp's width within its Gauge_01 frame (read even
    // while hidden). Thousandths; the game itself animates the width.
    static volatile u16 s_expShare = 0;
    static volatile u32 s_expSeen = 0;
    static std::string Utf8(const u16 *text, unsigned max);
    // The PC's message window (Plt_Message_L1 > All > TextBox_00 / TextBox_01).
    static u16 s_boxMsg[2][72];
    static volatile u32 s_boxMsgSeen[2] = {};
    bool BoxMessageLines(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        std::string *out[2] = { &line1, &line2 };
        for (int i = 0; i < 2; i++)
        {
            out[i]->clear();
            if (now - s_boxMsgSeen[i] > 3) continue;
            u16 copy[72];
            std::memcpy(copy, s_boxMsg[i], sizeof(copy));
            copy[71] = 0;
            *out[i] = Utf8(copy, 72);
        }
        return !line1.empty() || !line2.empty();
    }

    // Stars Deluxe: the game's own HP gauges (hidden under the HD plates) only move once a move's
    // animation is over (the damage itself is computed before it): each change counts here, so
    // the HUD knows when to come back after a move (BattleScreen's cinematic moves).
    static volatile u32 s_gaugeMoves = 0;
    static u32 s_gaugePane[8] = {};
    static float s_gaugeW[8] = {};
    static float s_gaugeX[8] = {};
    static char s_gaugeName[8] = {};
    uint32_t BattleHpGaugeMoves(void) { return s_gaugeMoves; }
    std::string BattleGaugeDebug(void)
    {
        std::string out;
        for (int k = 0; k < 8; k++)
            if (s_gaugePane[k])
                out += Utils::Format(" [%c x %.0f w %.1f]", s_gaugeName[k] ? s_gaugeName[k] : '?', (double)s_gaugeX[k], (double)s_gaugeW[k]);
        return out;
    }

    bool BattleExpShare(uint16_t &share)
    {
        share = s_expShare;
        return s_tick - s_expSeen <= 3;
    }

    // The PC's details page (top screen): RootPane > All (s_detailsAll) > Status_All with
    // TextBox_NN, Skill_0N > TextBox_00 (moves), Chart_All > TextValue_0N (the judge), and
    // the header TextBox_00 / TextBox_02 (name, level) directly under All.
    // Slots: 0-31 Status_All TextBox_NN, 32-35 moves, 36-41 judge, 42 name, 43 level, 44 judge comment.
    static constexpr int DetailSlots = 45;
    static u16 s_detailText[DetailSlots][32];
    static volatile u32 s_detailSeen[DetailSlots] = {};
    static volatile bool s_detailShown[DetailSlots] = {};
    static volatile u32 s_detailsAll = 0;
    static volatile bool s_detailDebug = false;
    static volatile u32 s_detailsAllSeen = 0;
    static volatile bool s_detailsHide = false;
    void SetBoxDetailsHidden(bool hide) { s_detailsHide = hide; }

    // The Pokedex entry's info, on the bottom screen: RootPane > Bg_WXYZ > Bg_ZA (category,
    // TextBox_00), Bg_Y (height TextBox_04, weight TextBox_05), Bg_W (description TextBox_06).
    // The Pokedex search form (Y in the list, bottom screen): seven rows Frame_00..06 > Main >
    // TextBox (label) and Item > Main > TextBox (value) at y 142, 100, ... -110 (42 apart;
    // alpha 127 when the row cannot be used), the shared arrow Cur_Main > Common_Cursor_L at
    // the selected row's y, and Btn_X / Btn_Y > TextBox_00 (Reset, Confirm).
    // The battle's level-up panel (Plt_Lv < Null_00 < Set_0N: ParamTotal_0N, ParamAdd_0N).
    static u16 s_lvTotal[6][8], s_lvAdd[6][8];
    static volatile u32 s_lvSeen[6] = {};
    static volatile bool s_lvAddShown[6] = {};  // the gain's visible flag (the totals page hides it)
    static volatile bool s_lvHide = false;
    static volatile u32 s_lvPanelSeen = 0;      // Plt_Lv visible (flag bit 0), with its alpha
    static volatile u8 s_lvPanelAlpha = 0;
    // The intro's message box (Kukui's video call, the look picker, the name entry): TextMsg_00 /
    // TextMsg_01 directly under a RootPane, with BG_00 and the arrow Cur_00 beside them.
    static u16 s_introMsg[2][72];
    static volatile u32 s_introSeen[2] = {};
    static volatile u8 s_introAlpha[2] = {};
    // The field's story captions ("Three months later...", "The next day..."): Text_00 / Text_01
    // in an unnamed pane under a RootPane, centred on black.
    static u16 s_capText[2][48];
    static volatile u32 s_capSeen[2] = {};
    static volatile u8 s_capAlpha = 0;
    static volatile bool s_capHide = false;
    static bool s_capHidLast = false;
    static u32 s_capRoot = 0;           // the caption layout's RootPane (its BG is widened)
    // The Battle Tree's format select (scene RegulationSelect): the rules on its top screen
    // (All < RootPane: Text_BattleType / Text_BattleRule, TextHead_0N / TextContent_0N,
    // Text_Description) and the format buttons on its bottom screen (ButtonCheck_0N > Main >
    // TextBox_00 the facility, TextBox_01 the format). Last read values; cleared on leaving.
    static constexpr int RegSlots = 12, RegRows = 8;
    static u16 s_regText[RegSlots][40];      // 0 type, 1 rule, 2-6 heads, 7-11 contents
    static u16 s_regDesc[160];
    static u16 s_regRow[RegRows][2][32];
    static volatile u8 s_regRowAlpha[RegRows];
    static volatile bool s_regAny = false;
    // The Battle Tree's team select (scene TeamSelect): a carousel of teams; the one in the middle
    // is drawn at full alpha (the others 127). Its name (All < Team_0N: Text_TeamName_00) and the
    // levels of its six (Poke_0K > TextLv_0K > TextLvNumb_0K), and the message (Message_L1).
    static u16 s_teamName[24];
    static u16 s_teamLv[6][6];
    static volatile u32 s_teamLvSeen[6] = {};
    static u16 s_teamMsg[64];
    static volatile u32 s_teamNameSeen = 0;
    static u16 s_teamAsk[2][48];             // its question (Null_Pos > Null_Text1 > TextBox_1a / 1b)
    // The Battle Tree's pick screen (scene main:006481A0): six tiles Parts_00..05 (left column 0-2,
    // right 3-5) with the name (Main > TextBox_00), level (Visible_Egg > TextBox_01 > TextBox_02),
    // HP (Null_Text > TextBox_01 > TextBox_00), the pick label (Visible_Egg > Window_00 >
    // TextBox_04: "First"...) and the cursor anchor (Null_Cur, where Cur_Main moves to); the count
    // (NullVisible_01 > TextBox_00 "1/4") and Confirm (Parts_OK, faded until the team is full).
    struct PickTile { u16 name[16], lv[6], hp[6], label[16]; float curX, curY, nameX, nameY; };
    // HP texts (Null_Text > TextBox_01 > TextBox_00) sit outside the tiles: matched to a tile by
    // place (each 20-30 px below and right of its name).
    struct PickHp { u16 text[6]; float x, y; u32 seen; };
    static PickHp s_treeHp[8];
    static PickTile s_tree[6];
    static volatile u32 s_treeSeen[6] = {}, s_treeLabelSeen[6] = {};
    static u16 s_treeCount[8];
    static volatile u32 s_treeCountSeen = 0;
    static volatile u8 s_treeOkAlpha = 0;
    static volatile float s_treeCurX = 0, s_treeCurY = 0;
    static volatile u32 s_treeCurSeen = 0;
    // A tile's menu: the message (Null_Pos > TextBox_2), the held item (Null_ItemName > TextBox_00)
    // and the commands (Command_0N > All > TextBox_00: Enter / Summary / Back).
    static u16 s_treeMsg[96], s_treeItem[24], s_treeCmd[4][16];
    static volatile u32 s_treeMsgSeen = 0, s_treeItemSeen = 0, s_treeCmdSeen[4] = {};
    static volatile float s_treeCmdY[4] = {};
    // The commands' own x (All < Command_0N) and the cursor sitting on them: a screen can have a
    // second Cur_Main (the Pokedex search's rows) at another x, so the commands' one is told
    // apart by x.
    static volatile float s_treeCmdX[4] = {};
    static volatile float s_cmdCurY = 0;
    static volatile u32 s_cmdCurSeen = 0;
    static volatile u32 s_teamAskSeen[2] = {};
    // The opening movie's game logo (TitleLogo_00 visible).
    static volatile u32 s_introLogoSeen = 0;
    static u16 s_langMsg[40];
    static volatile u32 s_langMsgSeen = 0, s_langDbg = 0, s_langDbg2 = 0;
    static u16 s_searchLabel[7][24], s_searchValue[7][24];
    static volatile u8 s_searchAlpha[7] = {};
    static volatile u32 s_searchSeen[7] = {};
    static volatile float s_searchCursorY = 9999.f;
    static volatile u32 s_searchCursorSeen = 0;
    static volatile bool s_searchHide = false;
    void SetDexSearchHidden(bool hide) { s_searchHide = hide; }

    // The PC's Marking window (bottom screen): RootPane > Null_Command > Plt_Mark >
    // Btn_Mark_0N > Main > Icon_Mark (the mark; its material colour at +0x70 is grey when
    // off, blue or red), Null_Command > Btn_Command_00/01 > Main (Confirm, Cancel), and
    // RootPane > Cursor, which sits on the selected button's Main.
    static volatile u32 s_markColor[6] = {}, s_markSeen[6] = {};
    static volatile float s_markX[8] = {}, s_markY[8] = {};
    static volatile u32 s_markPosSeen[8] = {};
    static volatile u32 s_markPanelSeen = 0;
    static volatile float s_markScale = 0;
    static volatile float s_markCurX = 0, s_markCurY = 0;
    static volatile u32 s_markCurSeen = 0;

    static u8 MarkState(u32 color)
    {
        // Memory order r, g, b, a: grey (120, 122, 124) off, (58, 141, 255) blue, (255, 50, 175) red.
        const int r = color & 0xFF, b = (color >> 16) & 0xFF;
        return b > r + 60 ? 1 : r > b + 40 ? 2 : 0;
    }

    bool BoxMarking(unsigned char state[6], int &cursor)
    {
        const u32 now = s_tick;
        cursor = -1;
        if (now - s_markPanelSeen > 3)
            return false;
        for (int i = 0; i < 6; i++)
            state[i] = now - s_markSeen[i] <= 3 ? MarkState(s_markColor[i]) : 0;
        if (now - s_markCurSeen <= 3)
        {
            float best = 8.f;
            for (int i = 0; i < 8; i++)
            {
                if (now - s_markPosSeen[i] > 3) continue;
                // On Confirm / Cancel (wide buttons, stacked under the marks) the game's cursor
                // sits at the button's left end, 57 px left of its centre (measured 7 Dec: button
                // 94,-38, cursor 37,-37). Both axes still count: the boxes' own cursor is a
                // RootPane > Cursor too, and a height-only match took it for Confirm.
                const float x = i >= 6 ? s_markX[i] - 57.f : s_markX[i];
                const float d = std::fabs(x - s_markCurX) + std::fabs(s_markY[i] - s_markCurY);
                if (d < best)
                {
                    best = d;
                    cursor = i;
                }
            }
        }
        // The window's panes stay "visible" while it is closed: it is only up at full size
        // with the game's cursor on one of its buttons.
        // Confirm / Cancel are the slot menu's first two buttons too: they count only where
        // the Marking window puts them, under the marks.
        if (cursor >= 6 && !(now - s_markPosSeen[4] <= 3 && s_markY[cursor] < s_markY[4] - 10.f))
            cursor = -1;
        return cursor >= 0;
    }

    float BoxMarkingScale(void) { return s_markScale; }

    std::string BoxMarkingPositions(void)
    {
        std::string out = Utils::Format("cur %.1f,%.1f age %lu |", (double)s_markCurX, (double)s_markCurY,
                                        (unsigned long)(s_tick - s_markCurSeen));
        for (int i = 0; i < 8; i++)
            out += Utils::Format(" %d:%.1f,%.1f/%lu", i, (double)s_markX[i], (double)s_markY[i],
                                 (unsigned long)(s_tick - s_markPosSeen[i]));
        return out;
    }

    // The Pokedex habitat page (A on an entry): its bottom screen has the zoom button.
    static volatile u32 s_habitatSeen = 0;
    bool DexHabitatShown(void) { return s_tick - s_habitatSeen <= 3; }

    // The Photo Club's camera page (its bottom screen has the "Reset" button, ResetButton): the
    // Photo Club runs in the game's main code, so its scene has no module name to go by.
    static volatile u32 s_studioCamSeen = 0;
    bool PhotoStudioCamera(void) { return s_studioCamSeen != 0 && s_tick - s_studioCamSeen <= 10; }

    // The Pokedex search's pickers (A on a search row, bottom screen): the title
    // (list_null_01's sibling TextBox_S_00), seven recycled rows Frame_S_00..06 > Main > Item >
    // TextBox (text; a type row shows Waza_type > Icon_SkillType), their y (scrolling), and
    // the shared arrow (Cur_Main > Common_Cursor_L at x about -32) at the chosen row's y.
    static u16 s_pickTitle[24];
    static volatile u32 s_pickTitleSeen = 0;
    static u16 s_pickText[7][32];
    static volatile float s_pickY[7] = {};
    static volatile u8 s_pickAlpha[7] = {};
    static volatile bool s_pickShown[7] = {};
    static volatile u32 s_pickSeen[7] = {};
    static volatile float s_pickCursorY = 9999.f;
    static volatile float s_pickSliderY = 0;     // Scroll_S_00 > Icon_Slider: 106 at the top
    static volatile u32 s_pickCursorSeen = 0;

    bool DexPicker(std::string &title, std::vector<DexPickerRow> &rows, int &cursor)
    {
        const u32 now = s_tick;
        rows.clear();
        cursor = -1;
        if (now - s_pickTitleSeen > 3)
            return false;
        u16 t[24];
        std::memcpy(t, s_pickTitle, sizeof(t));
        t[23] = 0;
        title = Utf8(t, 24);
        for (int i = 0; i < 7; i++)
        {
            if (now - s_pickSeen[i] > 3) continue;
            DexPickerRow row;
            u16 copy[32];
            std::memcpy(copy, s_pickText[i], sizeof(copy));
            copy[31] = 0;
            row.text = Utf8(copy, 32);
            row.y = s_pickY[i];
            row.alpha = s_pickAlpha[i];
            row.shown = s_pickShown[i];
            rows.push_back(row);
        }
        // Top of the list first (pane y grows upward).
        std::sort(rows.begin(), rows.end(), [](const DexPickerRow &a, const DexPickerRow &b) { return a.y > b.y; });
        if (now - s_pickCursorSeen <= 3)
            for (size_t i = 0; i < rows.size(); i++)
                if (std::fabs(rows[i].y - s_pickCursorY) < 4.f)
                    cursor = (int)i;
        return rows.size() >= 3;
    }

    float DexPickerSlider(void) { return s_pickSliderY; }

    // The Bag's party plates while picking (bottom screen): PartsPoke_0N > Main > TextBox_03
    // holds the game's "Able!" / "Unable!" (shown only for items that check it).
    static u16 s_ableText[6][24];
    static volatile u32 s_ableSeen[6] = {};
    bool BagAbleLabel(int slot, std::string &out)
    {
        out.clear();
        if (slot < 0 || slot >= 6 || s_tick - s_ableSeen[slot] > 3)
            return false;
        u16 copy[24];
        std::memcpy(copy, s_ableText[slot], sizeof(copy));
        copy[23] = 0;
        // Keep the words: the game's colour codes (0x10 escapes) come out as junk.
        for (const char c : Utf8(copy, 24))
            if (std::isalpha((unsigned char)c) || c == '!' || c == ' ' || c == '\'')
                out += c;
        while (!out.empty() && out[0] == ' ') out.erase(0, 1);
        return !out.empty();
    }

    static int SearchRowAt(float y)
    {
        const float r = (142.f - y) / 42.f;
        const int i = (int)(r + (r >= 0 ? .5f : -.5f));
        // Within 3 px: the pickers' rows (same panes) sit 7 px lower and must not count.
        return i >= 0 && i < 7 && std::fabs(r - i) * 42.f < 3.f ? i : -1;
    }

    void SetLevelUpHidden(bool hide) { s_lvHide = hide; }

    // Held 45 frames past the last sighting: the layout can go still for a moment.
    bool IntroLogoShown(void) { return s_introLogoSeen != 0 && s_tick - s_introLogoSeen <= 45; }

    bool StoryCaption(std::string &line1, std::string &line2, int &alpha)
    {
        const u32 now = s_tick;
        line1.clear(); line2.clear();
        u16 copy[2][48];
        std::memcpy(copy, s_capText, sizeof(copy));
        std::string *out[2] = { &line1, &line2 };
        for (int i = 0; i < 2; i++)
        {
            copy[i][47] = 0;
            if (s_capSeen[i] != 0 && now - s_capSeen[i] <= 3)
                *out[i] = Utf8(copy[i], 48);
        }
        alpha = s_capAlpha;
        return !line1.empty() || !line2.empty();
    }

    void SetStoryCaptionHidden(bool hide) { s_capHide = hide; }

    bool IntroMessageLines(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        line1.clear(); line2.clear();
        u16 copy[2][72];
        std::memcpy(copy, s_introMsg, sizeof(copy));
        std::string *out[2] = { &line1, &line2 };
        for (int i = 0; i < 2; i++)
        {
            copy[i][71] = 0;
            if (now - s_introSeen[i] <= 3 && s_introAlpha[i] != 0)
                *out[i] = Utf8(copy[i], 72);
        }
        return !line1.empty() || !line2.empty();
    }

    bool BattleLevelUpStats(int total[6], int add[6])
    {
        const u32 now = s_tick;
        // The panel is loaded (with "123 +99" placeholders) the whole battle: only while shown.
        if (now - s_lvPanelSeen > 3 || s_lvPanelAlpha < 8) return false;
        for (int i = 0; i < 6; i++)
        {
            if (now - s_lvSeen[i] > 3) return false;
            u16 t[8], a[8];
            std::memcpy(t, s_lvTotal[i], sizeof(t));
            std::memcpy(a, s_lvAdd[i], sizeof(a));
            const std::string ts = Utf8(t, 8), as = Utf8(a, 8);
            total[i] = 0;
            add[i] = -1;    // none shown (the totals page)
            bool any = false;
            for (char c : ts) if (c >= '0' && c <= '9') { total[i] = total[i] * 10 + (c - '0'); any = true; }
            if (!any) return false;
            if (s_lvAddShown[i])
                for (char c : as) if (c >= '0' && c <= '9') add[i] = (add[i] < 0 ? 0 : add[i] * 10) + (c - '0');
        }
        return true;
    }

    // Like Utf8, but the game's line breaks become spaces (for text that is wrapped again).
    static std::string Utf8Flow(const u16 *text, unsigned max)
    {
        u16 copy[160];
        unsigned n = 0;
        for (; n < max && n < 159 && text[n] != 0; n++)
            copy[n] = text[n] == 0x0A ? (u16)' ' : text[n];
        copy[n] = 0;
        return Utf8(copy, n + 1);
    }

    bool RegulationSelectRead(RegulationView &out)
    {
        out = RegulationView();
        if (!s_regAny) return false;
        out.type = Utf8(s_regText[0], 40);
        out.rule = Utf8(s_regText[1], 40);
        for (int i = 0; i < 5; i++)
        {
            out.heads[i] = Utf8(s_regText[2 + i], 40);
            out.contents[i] = Utf8(s_regText[7 + i], 40);
        }
        out.description = Utf8Flow(s_regDesc, 160);
        for (int r = 0; r < RegRows; r++)
        {
            const std::string top = Utf8(s_regRow[r][0], 32), main = Utf8(s_regRow[r][1], 32);
            // The list's spare rows (above and below the shown ones) read "??????????", faded.
            if (main.empty() || main[0] == '?' || s_regRowAlpha[r] < 200) continue;
            if (out.rows >= 6) break;
            out.rowTop[out.rows] = top;
            out.rowMain[out.rows] = main;
            if (top == out.type && main == out.rule) out.cursor = out.rows;
            out.rows++;
        }
        return out.rows > 0 && !out.rule.empty();
    }

    bool PickScreenRead(PickView &out)
    {
        const u32 now = s_tick;
        out = PickView();
        for (int i = 0; i < 6; i++)
        {
            if (s_treeSeen[i] == 0 || now - s_treeSeen[i] > 20) continue;
            PickTileView &t = out.tiles[i];
            t.shown = true;
            t.name = Utf8(s_tree[i].name, 16);
            t.level = Utf8(s_tree[i].lv, 6);
            t.hp.clear();
            for (int k = 0; k < 8; k++)
            {
                const PickHp &h = s_treeHp[k];
                const float dx = h.x - s_tree[i].nameX, dy = s_tree[i].nameY - h.y;
                if (now - h.seen <= 20 && dx > -5.f && dx < 40.f && dy > 15.f && dy < 35.f) { t.hp = Utf8(h.text, 6); break; }
            }
            if (s_treeLabelSeen[i] != 0 && now - s_treeLabelSeen[i] <= 3)
                t.label = Utf8(s_tree[i].label, 16);
            if (s_treeCurSeen != 0 && now - s_treeCurSeen <= 3
                && std::fabs(s_tree[i].curX - s_treeCurX) < 4.f && std::fabs(s_tree[i].curY - s_treeCurY) < 4.f)
                out.cursor = i;
            out.count++;
        }
        if (s_treeCountSeen != 0 && now - s_treeCountSeen <= 20)
            out.picked = Utf8(s_treeCount, 8);
        out.confirmReady = s_treeOkAlpha >= 200;
        if (out.cursor < 0 && s_treeCurSeen != 0 && now - s_treeCurSeen <= 3 && s_treeCurY < -80.f)
            out.cursor = 6;          // on Confirm, below the tiles
        // A tile's menu, while it is up.
        if (s_treeMsgSeen != 0 && now - s_treeMsgSeen <= 3)
        {
            out.menuMessage = Utf8Flow(s_treeMsg, 96);
            if (s_treeItemSeen != 0 && now - s_treeItemSeen <= 3)
                out.menuItem = Utf8(s_treeItem, 24);
            float best = 1e9f;
            for (int k = 0; k < 4; k++)
            {
                if (s_treeCmdSeen[k] == 0 || now - s_treeCmdSeen[k] > 3) continue;
                const std::string label = Utf8(s_treeCmd[k], 16);
                if (label.empty()) continue;
                const float d = std::fabs(s_treeCmdY[k] - s_treeCurY);
                if (s_treeCurSeen != 0 && now - s_treeCurSeen <= 3 && d < best) { best = d; out.menuCursor = (int)out.menu.size(); }
                out.menu.push_back(label);
            }
            out.cursor = -1;
        }
        return out.count > 0;
    }

    bool TeamSelectQuestion(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        line1 = s_teamAskSeen[0] != 0 && now - s_teamAskSeen[0] <= 3 ? Utf8(s_teamAsk[0], 48) : std::string();
        line2 = s_teamAskSeen[1] != 0 && now - s_teamAskSeen[1] <= 3 ? Utf8(s_teamAsk[1], 48) : std::string();
        // The layout keeps a placeholder (not letters) in these while no question is up.
        bool letters = false;
        for (char c : line1) letters = letters || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!letters) line1.clear(), line2.clear();
        return !line1.empty();
    }

    bool CommandQuestion(std::string &line1, std::string &line2, std::vector<std::string> &labels, int &cursor)
    {
        const u32 now = s_tick;
        labels.clear();
        cursor = -1;
        if (!TeamSelectQuestion(line1, line2))
            return false;
        float best = 1e9f;
        for (int k = 0; k < 4; k++)
        {
            if (s_treeCmdSeen[k] == 0 || now - s_treeCmdSeen[k] > 3) continue;
            const std::string label = Utf8(s_treeCmd[k], 16);
            if (label.empty()) continue;
            const float d = std::fabs(s_treeCmdY[k] - s_cmdCurY);
            if (s_cmdCurSeen != 0 && now - s_cmdCurSeen <= 3 && d < 6.f && d < best) { best = d; cursor = (int)labels.size(); }
            labels.push_back(label);
        }
        return labels.size() >= 2;
    }

    bool TeamSelectRead(std::string &name, std::string levels[6], std::string &message)
    {
        const u32 now = s_tick;
        if (s_teamNameSeen == 0 || now - s_teamNameSeen > 20) return false;
        name = Utf8(s_teamName, 24);
        for (int k = 0; k < 6; k++)
            levels[k] = s_teamLvSeen[k] != 0 && now - s_teamLvSeen[k] <= 20 ? Utf8(s_teamLv[k], 6) : std::string();
        message = Utf8Flow(s_teamMsg, 64);
        return !name.empty();
    }

    void RegulationSelectReset(void)
    {
        s_regAny = false;
        std::memset(s_regText, 0, sizeof(s_regText));
        std::memset(s_regDesc, 0, sizeof(s_regDesc));
        std::memset(s_regRow, 0, sizeof(s_regRow));
        for (int r = 0; r < RegRows; r++) s_regRowAlpha[r] = 0;
    }

    bool LangSelectMessage(std::string &text)
    {
        // Static text: the game recalculates the pane only when it changes, so the last text read
        // stands (the caller asks only while the language screen is up; it comes once per boot).
        if (s_langMsgSeen == 0)
        {
            text = Utils::Format("(dbg %u %u)", (unsigned)s_langDbg, (unsigned)s_langDbg2);
            return false;
        }
        u16 copy[40];
        std::memcpy(copy, s_langMsg, sizeof(copy));
        copy[39] = 0;
        text = Utf8(copy, 40);
        return true;
    }

    bool DexSearchRows(std::string labels[7], std::string values[7], bool usable[7], int &cursor)
    {
        const u32 now = s_tick;
        int found = 0;
        for (int i = 0; i < 7; i++)
        {
            labels[i].clear();
            values[i].clear();
            usable[i] = false;
            if (now - s_searchSeen[i] > 3) continue;
            u16 a[24], b[24];
            std::memcpy(a, s_searchLabel[i], sizeof(a));
            std::memcpy(b, s_searchValue[i], sizeof(b));
            a[23] = b[23] = 0;
            labels[i] = Utf8(a, 24);
            values[i] = Utf8(b, 24);
            usable[i] = s_searchAlpha[i] > 200;
            found++;
        }
        cursor = now - s_searchCursorSeen <= 3 ? SearchRowAt(s_searchCursorY) : -1;
        return found >= 5;
    }

    // The Options screen's description (Config: TextBox_01 / TextBox_02 in Null_Text1 < Null_Text).
    // [0], [1]: the two-pane form (Text Speed); [2]: the one two-line box the other rows use
    // (TextBox_00 in Null_Text < All).
    static u16 s_optText[3][128];
    static volatile u32 s_optSeen[3] = {};
    static volatile bool s_optShown[3] = {};
    // The Vs. Recorder's explanation (BattleVideoPlayer: TextBox_00 in All < Parts_01 is the
    // title, in All < Parts_00 the text).
    static u16 s_videoText[2][400];
    static volatile u32 s_videoSeen[2] = {};
    static volatile bool s_videoShown[2] = {};
    static u16 s_dexText[4][200];
    static volatile u32 s_dexSeen[4] = {};
    static volatile bool s_dexShown[4] = {};

    // The Bag's sell counter (bottom screen): its question (TextBox_1a), amount
    // (TextCounter_01) and total (TextCounter_02).
    // Slot 3: the message's second line (TextBox_1b).
    static u16 s_sellText[4][64];
    static volatile u32 s_sellSeen[4] = {};
    static volatile bool s_sellShown[4] = {};

    static std::string Utf8(const u16 *text, unsigned max);

    bool SellCounterText(std::string &question, std::string &amount, std::string &total)
    {
        const u32 now = s_tick;
        std::string *out[3] = { &question, &amount, &total };
        for (int i = 0; i < 3; i++)
        {
            out[i]->clear();
            if (now - s_sellSeen[i] > 3 || !s_sellShown[i]) continue;
            u16 copy[64];
            std::memcpy(copy, s_sellText[i], sizeof(copy));
            copy[63] = 0;
            *out[i] = Utf8(copy, 64);
        }
        return !amount.empty() && !total.empty();
    }

    bool SellMessage(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        std::string *out[2] = { &line1, &line2 };
        const int slots[2] = { 0, 3 };
        for (int i = 0; i < 2; i++)
        {
            out[i]->clear();
            const int k = slots[i];
            if (now - s_sellSeen[k] > 3 || !s_sellShown[k]) continue;
            u16 copy[64];
            std::memcpy(copy, s_sellText[k], sizeof(copy));
            copy[63] = 0;
            *out[i] = Utf8(copy, 64);
        }
        return !line1.empty();
    }

    std::string BoxDetailsDump(bool on)
    {
        s_detailDebug = on;
        std::string out = "boxdetails:";
        for (int i = 0; i < DetailSlots; i++)
        {
            if (s_tick - s_detailSeen[i] > 3) continue;
            u16 copy[32];
            std::memcpy(copy, s_detailText[i], sizeof(copy));
            copy[31] = 0;
            out += Utils::Format(" [%d%s]\"", i, s_detailShown[i] ? "" : " hidden") + Utf8(copy, 32) + "\"";
        }
        return out;
    }

    bool BoxDetailsText(BoxDetails &out)
    {
        const u32 now = s_tick;
        out = BoxDetails();
        if (now - s_detailsAllSeen > 3)
            return false;
        std::string text[DetailSlots];
        for (int i = 0; i < DetailSlots; i++)
        {
            if (now - s_detailSeen[i] > 3 || !s_detailShown[i]) continue;
            u16 copy[32];
            std::memcpy(copy, s_detailText[i], sizeof(copy));
            copy[31] = 0;
            text[i] = Utf8(copy, 32);
        }
        out.dex = text[7]; out.species = text[8]; out.ot = text[9];
        out.hp = text[16]; out.hpMax = text[18];
        out.stats[0] = text[19]; out.stats[1] = text[20]; out.stats[2] = text[21];
        out.stats[3] = text[22]; out.stats[4] = text[23];
        out.nature = text[27]; out.ability = text[28]; out.item = text[29];
        for (int i = 0; i < 4; i++) out.moves[i] = text[32 + i];
        for (int i = 0; i < 6; i++) out.judge[i] = text[36 + i];
        out.name = text[42]; out.level = text[43]; out.comment = text[44];
        return !out.species.empty() || !out.name.empty();
    }

    std::string VideoInfoDebug(void)
    {
        return Utils::Format("seen %lu/%lu ago, shown %d/%d", (unsigned long)(s_tick - s_videoSeen[0]),
                             (unsigned long)(s_tick - s_videoSeen[1]), (int)s_videoShown[0], (int)s_videoShown[1]);
    }

    bool VideoInfoText(std::string &title, std::vector<std::string> &lines)
    {
        const u32 now = s_tick;
        title.clear();
        lines.clear();
        // Read only while the Vs. Recorder's intro is the screen (SubScreens): its text panes don't
        // carry the visible bit, so being seen this frame is the test.
        if (now - s_videoSeen[1] > 3)
            return false;
        u16 copy[400];
        if (now - s_videoSeen[0] <= 3)
        {
            std::memcpy(copy, s_videoText[0], sizeof(copy));
            copy[399] = 0;
            title = Utf8(copy, 400);
        }
        std::memcpy(copy, s_videoText[1], sizeof(copy));
        copy[399] = 0;
        // One entry per line of the game's text (Utf8 drops the line breaks themselves).
        unsigned start = 0;
        for (unsigned i = 0; i <= 399; i++)
            if (i == 399 || copy[i] == 0 || copy[i] == 0x000A)
            {
                lines.push_back(Utf8(copy + start, i - start));
                if (i == 399 || copy[i] == 0)
                    break;
                start = i + 1;
            }
        while (!lines.empty() && lines.back().empty())
            lines.pop_back();
        return !lines.empty();
    }

    bool OptionsDescription(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        line1.clear();
        line2.clear();
        // The one-box form when it is the one shown (the other is "???..." then).
        if (now - s_optSeen[2] <= 3 && s_optShown[2])
        {
            u16 copy[128];
            std::memcpy(copy, s_optText[2], sizeof(copy));
            copy[127] = 0;
            const std::string all = Utf8(copy, 128);
            if (!all.empty() && all.find_first_not_of('?') != std::string::npos)
            {
                // Split at the game's line break (Utf8 drops control characters, 0x0A among them).
                unsigned nl = 0;
                while (nl < 128 && copy[nl] != 0 && copy[nl] != 0x000A)
                    nl++;
                line1 = Utf8(copy, nl);
                line2 = nl < 127 && copy[nl] == 0x000A ? Utf8(copy + nl + 1, 127 - nl) : std::string();
                return true;
            }
        }
        std::string *out[2] = { &line1, &line2 };
        for (int i = 0; i < 2; i++)
        {
            if (now - s_optSeen[i] > 3 || !s_optShown[i]) continue;
            u16 copy[128];
            std::memcpy(copy, s_optText[i], sizeof(copy));
            copy[127] = 0;
            *out[i] = Utf8(copy, 128);
        }
        return !line1.empty();
    }

    bool DexEntryText(std::string &category, std::string &height, std::string &weight, std::string &description)
    {
        const u32 now = s_tick;
        std::string *out[4] = { &category, &height, &weight, &description };
        for (int i = 0; i < 4; i++)
        {
            out[i]->clear();
            if (now - s_dexSeen[i] > 3 || !s_dexShown[i]) continue;
            u16 copy[200];
            std::memcpy(copy, s_dexText[i], sizeof(copy));
            copy[199] = 0;
            for (int k = 0; k < 200 && copy[k]; k++)
                if (copy[k] == 0x0A) copy[k] = ' ';
            *out[i] = Utf8(copy, 200);
        }
        return !description.empty() || !category.empty();
    }

    bool KisekaeScreenText(KisekaeText &out)
    {
        const u32 now = s_tick;
        out = KisekaeText();
        for (int i = 0; i < KiseSlots; i++)
        {
            const KiseSlot &k = s_kise[i];
            if (k.key == 0 || now - k.seen[0] > 3 || !k.shown[0]) continue;
            KisekaeRow r;
            u16 copy[KiseChars];
            std::string *f[3] = { &r.name, &r.colour, &r.price };
            for (int j = 0; j < 3; j++)
            {
                if (now - k.seen[j] > 3 || !k.shown[j]) continue;
                std::memcpy(copy, k.text[j], sizeof(copy));
                copy[KiseChars - 1] = 0;
                *f[j] = Utf8(copy, KiseChars);
            }
            // The rows past the ends of the list hold "???..." (and the layout's sample text).
            if (r.name.empty() || r.name.find_first_not_of('?') == std::string::npos || r.price == "123456789") continue;
            r.y = k.y;
            r.full = k.full;
            r.bought = now - k.boughtSeen <= 3;
            r.fresh = now - k.newSeen <= 3;
            if (now - k.boxSeen <= 3) r.check = now - k.tickSeen <= 3 ? 1 : 0;
            out.rows.push_back(r);
        }
        std::sort(out.rows.begin(), out.rows.end(), [](const KisekaeRow &a, const KisekaeRow &b) { return a.y > b.y; });
        if (now - s_kiseCurSeen <= 3)
        {
            float best = 30.f;
            for (int i = 0; i < (int)out.rows.size(); i++)
            {
                // A row's name sits 11 units above its centre, where the cursor bar is.
                const float d = std::fabs(out.rows[i].y - 11.f - s_kiseCurY);
                if (d < best) { best = d; out.cursor = i; }
            }
        }
        // Tabs: in x order; the chosen one is lower (or higher) than all the others.
        int idx[12], n = 0;
        for (int i = 0; i < 12; i++)
            if (now - s_kiseTabSeen[i] <= 3) idx[n++] = i;
        for (int a = 1; a < n; a++)
            for (int b = a; b > 0 && s_kiseTabX[idx[b]] < s_kiseTabX[idx[b - 1]]; b--)
                std::swap(idx[b], idx[b - 1]);
        out.tabs = n;
        for (int i = 0; i < n && n >= 3; i++)
        {
            int same = 0;
            for (int j = 0; j < n; j++)
                if (j != i && std::fabs(s_kiseTabY[idx[j]] - s_kiseTabY[idx[i]]) < 2.f) same++;
            if (same == 0) { out.tab = i; break; }
        }
        if (now - s_kiseMsgSeen <= 3)
        {
            u16 copy[64];
            std::memcpy(copy, s_kiseMsg, sizeof(copy));
            copy[63] = 0;
            for (int k = 0; k < 64 && copy[k]; k++)
                if (copy[k] == 0x0A) copy[k] = ' ';
            out.message = Utf8(copy, 64);
        }
        for (int b = 0; b < 2; b++)
            if (now - s_kiseBtnSeen[b] <= 3)
            {
                u16 copy[24];
                std::memcpy(copy, s_kiseBtn[b], sizeof(copy));
                copy[23] = 0;
                (b == 0 ? out.buttonY : out.buttonX) = Utf8(copy, 24);
                (b == 0 ? out.dimY : out.dimX) = s_kiseBtnDim[b];
            }
        // The scroll bar: the slider at the top of the bar = the first item, at the bottom = the last.
        if (now - s_kiseSliderSeen <= 3 && s_kiseBarH > 20.f)
        {
            const float top = s_kiseBarY + s_kiseBarH / 2, bottom = s_kiseBarY - s_kiseBarH / 2;
            out.above = s_kiseSliderY < top - 16.f;
            out.below = s_kiseSliderY > bottom + 16.f;
        }
        if (now - s_kiseHelpSeen <= 3)
        {
            u16 copy[200];
            std::memcpy(copy, s_kiseHelp, sizeof(copy));
            copy[199] = 0;
            int start = 0;
            for (int k = 0; k <= 199; k++)
                if (copy[k] == 0 || copy[k] == 0x0A || copy[k] == 0x0D)
                {
                    const bool end = copy[k] == 0;
                    copy[k] = 0;
                    std::string line = Utf8(copy + start, (unsigned)(k - start + 1));
                    while (!line.empty() && line[0] == ' ') line.erase(0, 1);
                    if (!line.empty()) out.help.push_back(line);
                    start = k + 1;
                    if (end) break;
                }
        }
        if (now - s_kiseEmptySeen <= 3)
        {
            u16 copy[48];
            std::memcpy(copy, s_kiseEmpty, sizeof(copy));
            copy[47] = 0;
            out.empty = Utf8(copy, 48);
        }
        // An empty category in the fitting room has no rows, only its tabs; the mirror neither.
        return !out.rows.empty() || out.tabs >= 3 || !out.help.empty();
    }

    bool ShopScreenText(ShopText &out)
    {
        const u32 now = s_tick;
        out = ShopText();
        if (now - s_shopSeen[0] > 3)
            return false;
        for (int i = 0; i < ShopSlots; i++)
        {
            if (now - s_shopSeen[i] > 3 || !s_shopShown[i]) continue;
            u16 copy[ShopChars];
            std::memcpy(copy, s_shopText[i], sizeof(copy));
            copy[ShopChars - 1] = 0;
            for (int k = 0; k < ShopChars && copy[k]; k++)
                if (copy[k] == 0x0A) copy[k] = ' ';    // line breaks: the host rewraps
            const std::string text = Utf8(copy, ShopChars);
            if (i < 7) { out.names[i] = text; out.rowY[i] = s_shopRowY[i]; }
            else if (i < 14) out.prices[i - 7] = text;
            else if (i == 14) out.money = text;
            else if (i == 15) out.inBag = text;
            else if (i == 16) out.description = text;
            else if (i == 17) out.amount = text;
            else out.total = text;
        }
        out.cursorY = s_shopCursorY;
        out.bar = now - s_shopBarSeen <= 3 && s_shopBarShown;
        out.barH = s_shopBarH;
        out.sliderY = s_shopSliderY;
        return true;
    }

    static std::string Utf8(const u16 *text, unsigned max)
    {
        std::string out;
        for (unsigned i = 0; i < max && text[i] != 0; i++)
        {
            const u16 c = text[i];
            if (c == 0x0010)            // a control tag: its length in the next unit
            {
                if (i + 1 >= max) break;
                i += 1 + text[i + 1];
                continue;
            }
            if (c < 0x20) continue;
            // The game's button symbols (3DS private use area): no glyph in the HD font, so
            // they vanished ("If you dash with !"). Written as the button's name.
            if (c >= 0xE000 && c <= 0xE00F)
            {
                static const char *const buttons[16] = { "A", "B", "X", "Y", "L", "R", "+Control Pad", "Circle Pad",
                                                         "START", "SELECT", "ZL", "ZR", "C Stick", "HOME", "", "" };
                out += buttons[c - 0xE000];
                continue;
            }
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        }
        return out;
    }

    bool BattleMessageLines(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        line1.clear(); line2.clear();
        if (s_msgAlpha < 32 || now - s_msgSeen[0] > 3)
            return false;
        u16 copy[2][72];
        std::memcpy(copy, s_msgText, sizeof(copy));   // may tear mid-frame: read again next frame
        copy[0][71] = copy[1][71] = 0;
        line1 = Utf8(copy[0], 72);
        if (now - s_msgSeen[1] <= 3)
            line2 = Utf8(copy[1], 72);
        if (!line2.empty() && s_msgY[1] > s_msgY[0])
            line1.swap(line2);
        return !line1.empty() || !line2.empty();
    }

    bool PlaceBannerLines(std::string &line1, std::string &line2)
    {
        const u32 now = s_tick;
        line1.clear(); line2.clear();
        u16 copy[3][48];
        std::memcpy(copy, s_placeText, sizeof(copy));
        for (int i = 0; i < 3; i++)
        {
            copy[i][47] = 0;
            if (now - s_placeSeen[i] > 3) continue;
            const std::string text = Utf8(copy[i], 48);
            if (text.empty()) continue;
            if (line1.empty()) line1 = text;
            else if (line2.empty()) line2 = text;
        }
        return !line1.empty();
    }

    bool SurfResultShown(void)
    {
        return s_surfResultSeen != 0 && s_tick - s_surfResultSeen <= 6;
    }

    bool FieldChoices(std::vector<std::string> &labels, int &cursor)
    {
        const u32 now = s_tick;
        labels.clear();
        cursor = -1;
        if (now - s_choiceCursorSeen > 3)
        {
            // No win_00 list: the command list, if one is up.
            float best = 1e9f;
            for (int i = 0; i < 8; i++)
            {
                if (now - s_cmdSeen[i] > 3 || !s_cmdShown[i]) continue;
                u16 copy[40];
                std::memcpy(copy, s_cmdText[i], sizeof(copy));
                copy[39] = 0;
                const std::string text = Utf8(copy, 40);
                if (text.empty()) continue;
                const float d = std::fabs(s_cmdY[i] - s_cmdCursorY);
                if (now - s_cmdCursorSeen <= 3 && d < best) { best = d; cursor = (int)labels.size(); }
                labels.push_back(text);
            }
            return !labels.empty();
        }
        // The rows in screen order (top first), not label order: a long list (hairstyles) reuses its
        // label panes while it scrolls, so label order stopped matching the screen (tester, Mac).
        struct Row { float y; int slot; std::string text; };
        Row rows[ChoiceSlots];
        int n = 0;
        for (int i = 0; i < ChoiceSlots; i++)
        {
            if (now - s_choiceSeen[i] > 3 || !s_choiceShown[i]) continue;
            u16 copy[40];
            std::memcpy(copy, s_choiceText[i], sizeof(copy));
            copy[39] = 0;
            const std::string text = Utf8(copy, 40);
            if (text.empty()) continue;
            rows[n++] = Row{ s_choiceY[i], i, text };
        }
        for (int a = 1; a < n; a++)   // by y, highest first (layout y points up)
            for (int b = a; b > 0 && rows[b].y > rows[b - 1].y; b--)
                std::swap(rows[b], rows[b - 1]);
        float best = 1e9f;
        for (int i = 0; i < n; i++)
        {
            const float d = std::fabs(rows[i].y - s_choiceCursorY);
            if (d < best) { best = d; cursor = (int)labels.size(); }
            labels.push_back(rows[i].text);
        }
        return !labels.empty();
    }

    void FieldChoicesMore(bool &above, bool &below)
    {
        const u32 now = s_tick;
        above = now - s_choiceUpSeen <= 3 && s_choiceUpShown;
        below = now - s_choiceDownSeen <= 3 && s_choiceDownShown;
    }

    std::string FieldChoicesDebug(void)
    {
        const u32 now = s_tick;
        bool above, below;
        FieldChoicesMore(above, below);
        std::string out = Utils::Format("choices: cursor y %.1f (seen %lu ago), more above %d below %d; shop bar %d h %.0f slider y %.1f (seen %lu ago):",
                                        (double)s_choiceCursorY, now - s_choiceCursorSeen, (int)above, (int)below,
                                        (int)s_shopBarShown, (double)s_shopBarH, (double)s_shopSliderY, now - s_shopBarSeen);
        for (int i = 0; i < ChoiceSlots; i++)
        {
            if (s_choiceSeen[i] == 0) continue;
            u16 copy[40];
            std::memcpy(copy, s_choiceText[i], sizeof(copy));
            copy[39] = 0;
            out += Utils::Format(" | %d y %.1f %s %lu ago \"", i, (double)s_choiceY[i], s_choiceShown[i] ? "shown" : "hidden", now - s_choiceSeen[i])
                   + Utf8(copy, 40) + "\"";
        }
        return out;
    }

    bool ButtonChoices(std::vector<std::string> &labels, int &cursor)
    {
        const u32 now = s_tick;
        labels.clear();
        cursor = -1;
        float best = 1e9f;
        for (int i = 0; i < 4; i++)
        {
            if (now - s_btnSeen[i] > 3 || !s_btnShown[i]) continue;
            u16 copy[40];
            std::memcpy(copy, s_btnText[i], sizeof(copy));
            copy[39] = 0;
            const std::string text = Utf8(copy, 40);
            if (text.empty()) continue;
            const float d = std::fabs(s_btnY[i] - s_arrowY);
            if (now - s_arrowSeen <= 3 && d < best) { best = d; cursor = (int)labels.size(); }
            labels.push_back(text);
        }
        return labels.size() >= 2;
    }

    bool ShopMoney(std::string &money)
    {
        money.clear();
        if (s_tick - s_moneySeen > 3 || !s_moneyShown)
            return false;
        u16 copy[24];
        std::memcpy(copy, s_moneyText, sizeof(copy));
        copy[23] = 0;
        money = Utf8(copy, 24);
        return !money.empty();
    }

    bool FieldDialogueLines(std::string &line1, std::string &line2, std::string &name)
    {
        const u32 now = s_tick;
        line1.clear(); line2.clear(); name.clear();
        u16 copy[3][72];
        std::memcpy(copy, s_talkText, sizeof(copy));
        std::string *out[3] = { &line1, &line2, &name };
        for (int i = 0; i < 3; i++)
        {
            copy[i][71] = 0;
            if (now - s_talkSeen[i] <= 3 && s_talkAlpha[i] >= 32)
                *out[i] = Utf8(copy[i], 72);
        }
        if (name == "123456")   // the layout's placeholder: no speaker
            name.clear();
        // The layout's sample line ("\u3042234567890...", ASCII or full-width digits), if one
        // got past the capture: never a line of dialogue, so show nothing rather than it.
        for (std::string *line : { &line1, &line2 })
            if (line->find("234567890") != std::string::npos
                || line->find("\xEF\xBC\x92\xEF\xBC\x93\xEF\xBC\x94\xEF\xBC\x95") != std::string::npos)   // \uFF12-\uFF15
                line->clear();
        if (!line1.empty() && !line2.empty() && s_talkY[1] > s_talkY[0])
            line1.swap(line2);
        return !line1.empty() || !line2.empty();
    }

    // Debug ("textpanes"): the raw fields of the message window's text panes and what
    // their pointers point at, captured inside the game's layout pass.
    struct TextProbe { char name[24]; u32 pane; u32 words[40]; u16 text[40][24]; bool has[40]; };
    static TextProbe s_probe[3];
    static volatile unsigned s_probeCount = 0;
    static volatile bool s_probeWanted = false;

    void RequestTextPanes(void) { s_probeCount = 0; s_probeWanted = true; }

    std::string TextPanesReport(void)
    {
        if (!s_probeWanted || s_probeCount == 0) return {};
        s_probeWanted = false;
        std::string out;
        for (unsigned i = 0; i < s_probeCount; i++)
        {
            const TextProbe &p = s_probe[i];
            out += Utils::Format("textpane %08lX %.24s\n", p.pane, p.name);
            for (int k = 0; k < 40; k++)
            {
                if (!p.has[k]) continue;
                std::string text;
                for (int c = 0; c < 24 && p.text[k][c] != 0; c++)
                    text += p.text[k][c] >= 32 && p.text[k][c] < 127 ? (char)p.text[k][c] : '?';
                out += Utils::Format("  +%03X -> %08lX \"%s\"\n", 0x98 + k * 4, p.words[k], text.c_str());
            }
        }
        return out;
    }

    static volatile bool s_seenTextOnly = false;
    // "panes skip A,B,C": leave out panes whose names start with any of these prefixes (an
    // icon grid that would fill the 384 entries); "" lists everything.
    static char s_seenSkip[64] = {};
    static bool SkipPane(const char *name)
    {
        const char *p = s_seenSkip;
        while (*p != 0)
        {
            const char *end = std::strchr(p, ',');
            const size_t n = end != nullptr ? (size_t)(end - p) : std::strlen(p);
            if (n > 0 && std::strncmp(name, p, n) == 0)
                return true;
            if (end == nullptr) break;
            p = end + 1;
        }
        return false;
    }
    void RequestPaneList(bool textOnly, const char *skip)
    {
        s_seenCount = 0; s_seenTextOnly = textOnly; s_seenFrames = 4;
        std::memset(s_seenSkip, 0, sizeof(s_seenSkip));
        if (skip != nullptr) std::strncpy(s_seenSkip, skip, sizeof(s_seenSkip) - 1);
    }

    // Text watch (debug): text panes whose string contains "later" or " day", noted once each
    // with the two panes above them; reported from the plugin thread.
    static volatile bool s_textWatch = false;
    struct WatchHit { u32 pane; char name[24], up1[16], up2[16]; char text[40]; u8 alpha, visible, upAlpha; };
    static WatchHit s_watch[16];
    static volatile u32 s_watchCount = 0, s_watchReported = 0;
    static char s_watchWord[24] = { 0 };   // empty: "later" or " day"
    void SetTextWatch(bool on, const char *word)
    {
        std::memset(s_watchWord, 0, sizeof(s_watchWord));
        if (word != nullptr) std::strncpy(s_watchWord, word, sizeof(s_watchWord) - 1);
        s_textWatch = on;
        if (on) s_watchCount = s_watchReported = 0;
    }
    std::string TextWatchReport(void)
    {
        std::string out;
        while (s_watchReported < s_watchCount)
        {
            const WatchHit &h = s_watch[s_watchReported++];
            out += Utils::Format("%stextwatch: %08lX %s < %s < %s alpha %u vis %u up-alpha %u \"%s\"",
                                 out.empty() ? "" : "\n", h.pane, h.name, h.up1, h.up2, h.alpha, h.visible, h.upAlpha, h.text);
        }
        return out;
    }
    static void WatchTextPane(const u8 *pane)
    {
        const u32 str = *reinterpret_cast<const u32 *>(pane + TextBoxString);
        if (str < 0x08000000 || str >= 0x40000000 || (str & 1) != 0
            || !Process::CheckAddress(str, MEMPERM_READ) || !Process::CheckAddress(str + 79, MEMPERM_READ))
            return;
        const u16 *t = reinterpret_cast<const u16 *>(str);
        char ascii[40];
        int n = 0;
        for (; n < 39 && t[n] != 0; n++)
            ascii[n] = t[n] >= 32 && t[n] < 127 ? (char)t[n] : '?';
        ascii[n] = 0;
        if (s_watchWord[0] != 0 ? std::strstr(ascii, s_watchWord) == nullptr
                                : std::strstr(ascii, "later") == nullptr && std::strstr(ascii, " day") == nullptr)
            return;
        for (u32 i = 0; i < s_watchCount; i++)
            if (s_watch[i].pane == (u32)pane && std::strncmp(s_watch[i].text, ascii, 39) == 0
                && s_watch[i].visible == (pane[PaneFlags] & 1))
                return;
        if (s_watchCount >= 16) return;
        WatchHit &h = s_watch[s_watchCount];
        h.pane = (u32)pane;
        std::memcpy(h.name, pane + PaneName, 23); h.name[23] = 0;
        h.up1[0] = h.up2[0] = 0; h.upAlpha = 0;
        const u8 *p1 = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(pane + 0xC));
        if (p1 != nullptr && Process::CheckAddress((u32)p1 + PaneName + 23, MEMPERM_READ))
        {
            std::memcpy(h.up1, p1 + PaneName, 15); h.up1[15] = 0;
            h.upAlpha = p1[0x46];
            const u8 *p2 = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(p1 + 0xC));
            if (p2 != nullptr && Process::CheckAddress((u32)p2 + PaneName + 23, MEMPERM_READ))
            {
                std::memcpy(h.up2, p2 + PaneName, 15); h.up2[15] = 0;
            }
        }
        std::memcpy(h.text, ascii, sizeof(h.text));
        h.alpha = pane[0x46];
        h.visible = pane[PaneFlags] & 1;
        s_watchCount = s_watchCount + 1;
    }

    std::string PaneListReport(void)
    {
        if (s_seenFrames <= 0) return {};
        if (--s_seenFrames > 0) return {};
        std::string out = Utils::Format("panes: %u seen", (unsigned)s_seenCount);
        for (unsigned i = 0; i < s_seenCount; i++)
        {
            const SeenPane &e = s_seen[i];
            out += Utils::Format("\npane %08lX parent %08lX %-24.24s x %.0f y %.0f w %.0f h %.0f a %u",
                                 (u32)e.pane, e.parent, e.name, (double)e.x, (double)e.y, (double)e.w, (double)e.h,
                                 (unsigned)e.alpha);
            if (s_seenTextOnly)
                out += Utils::Format(" in %.15s < %.15s", e.up1, e.up2);
            if (e.text[0])
            {
                std::string t = " \"";
                for (int k = 0; k < 20 && e.text[k]; k++)
                    t += e.text[k] >= 32 && e.text[k] < 127 ? std::string(1, (char)e.text[k])
                                                             : Utils::Format("\\u%04X", (unsigned)e.text[k]);
                out += t + "\"";
            }
        }
        return out;
    }

    static u32 FloatBits(float value)
    {
        u32 bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    // Preflight BOTH templates before writing either. Only the horizontal
    // bounds may differ from stock, and only by an exact pair we last wrote.
    static std::string PatchLayoutTemplates(float halfWidth)
    {
        static const u32 addresses[] = { 0x5C3180, 0x5E8468 };
        static const u32 stock[][7] = {
            { 2, 0xC3480000, 0x43480000, 0xC2F00000, 0x42F00000, 0x3F800000, 0x447A0000 },
            { 2, 0xC3480000, 0x43480000, 0xC2F00000, 0x42F00000, 0x3DCCCCCD, 0x44480000 }
        };
        static u32 last[2][2] = {
            { 0xC3480000, 0x43480000 }, { 0xC3480000, 0x43480000 }
        };
        for (unsigned i = 0; i < 2; i++)
        {
            u32 current[7];
            for (unsigned j = 0; j < 7; j++)
                if (!Process::Read32(addresses[i] - 4 + j * 4, current[j]))
                    return "widescreen: 2d templates MISMATCH (unreadable); no writes";
            const bool stockPair = current[1] == stock[i][1] && current[2] == stock[i][2];
            const bool lastPair = current[1] == last[i][0] && current[2] == last[i][1];
            if ((!stockPair && !lastPair) || current[0] != stock[i][0]
                || std::memcmp(current + 3, stock[i] + 3, 4 * sizeof(u32)) != 0)
                return Utils::Format("widescreen: 2d templates MISMATCH at 0x%lX; no writes", addresses[i]);
        }
        u32 bounds[] = { FloatBits(-halfWidth), FloatBits(halfWidth) };
        for (unsigned i = 0; i < 2; i++)
        {
            if (!Process::Patch(addresses[i], bounds, sizeof(bounds)))
                return Utils::Format("widescreen: 2d templates PATCH FAILED at 0x%lX (may be partial)", addresses[i]);
            std::memcpy(last[i], bounds, sizeof(bounds));
        }
        return Utils::Format("widescreen: 2d templates 0x5C3180 0x5E8468 left/right ±%.7g", (double)halfWidth);
    }

    float WidescreenSqueeze(void)
    {
        const float aspect = s_aspect;
        return aspect == 0.0f ? 1.0f : aspect / (400.0f / 240.0f);
    }

    void SetGamePaneScaleX(u32 pane, u32 vtable, u32 nameWord, float scaleX)
    {
        Lock lock(s_scaleLock);
        if (pane != s_scalePane || vtable != s_scaleVtable || nameWord != s_scaleNameWord)
        {
            // Drop the old restore on replacement; the game rewrites its scale.
            s_savedScaleX = 1.0f;
        }
        s_scalePane = 0;
        s_scaleX = scaleX;
        s_scaleVtable = vtable;
        s_scaleNameWord = nameWord;
        s_restoreScaleX = false;
        // Publish only after all fields are ready; the lock protects both threads.
        s_scalePane = pane;
    }

    void ClearGamePaneScaleX(void)
    {
        Lock lock(s_scaleLock);
        if (s_scalePane != 0)
            s_restoreScaleX = true;
    }

    std::string DescribeGamePaneScaleX(void)
    {
        Lock lock(s_scaleLock);
        const u32 pane = s_scalePane;
        if (pane == 0)
            return "bottom squeeze off";
        if (s_restoreScaleX)
            return Utils::Format("bottom squeeze restoring %.4f (All %08lX)", (double)s_savedScaleX, pane);
        return Utils::Format("bottom squeeze %.4f (All %08lX)", (double)s_scaleX, pane);
    }

    // Opaque output matrix: the hook only forwards the game's pointer.
    struct Matrix34or44;

    // Plain C++ preserves the game's hard-float ABI: out/pivot in r0/r1,
    // fovy/aspect/near/far in s0-s3 (including the typed original call).
    static void PerspectiveHook(Matrix34or44 *out, u32 pivot, float fovy,
                                float aspect, float near, float far)
    {
        const float active = s_aspect;
        if (active != 0.0f && TopPerspective(aspect))
        {
            aspect = PerspectiveAspect(aspect, active);
            s_rewritten++;
        }
        HookContext::GetCurrent().OriginalFunction<void>(out, pivot, fovy, aspect, near, far);
    }

    // CalculateMtx recursively visits children before returning. Fit only at
    // the outer top root, AFTER that traversal; force dirty on the next call
    // so adjusted global matrices are never multiplied into the next frame.
    // Intrusive child node = pane+4; parent=+0xC; child sentinel=+0x14.
    template<class Visit>
    static bool VisitBattlePanes(u8 *root, Visit visit)
    {
        return VisitSidePanelPanes((uintptr_t)root,
            [](uintptr_t address) { return (uintptr_t)*reinterpret_cast<const u32 *>(address); },
            [&](uintptr_t pane) { visit(reinterpret_cast<u8 *>(pane)); });
    }

    static void FitBattleTopLayout(u8 *root)
    {
        float left = -200.f, right = 200.f;
        if (!VisitBattlePanes(root, [&](u8 *pane) {
            if (!pane[0x46]) return;
            const float *matrix = reinterpret_cast<const float *>(pane+0x48);
            const float width = *reinterpret_cast<const float *>(pane+0x3C) * std::fabs(matrix[0]);
            if (!std::isfinite(width) || width < 1.f || width > 400.f
                || std::fabs(matrix[1]) > .01f * std::fabs(matrix[0])) return;
            const float x = matrix[3];
            const unsigned anchor = pane[0x47] & 3;
            const float l = x - (anchor == 1 ? 0.f : anchor == 2 ? width : width*.5f);
            const float r = l + width;
            // Ignore parked/animating panes. This bounded fit is for the HUD's
            // small decorative overflow, not arbitrary cut-in/fade geometry.
            if (!std::isfinite(l) || l < -256.f || r > 256.f) return;
            const float inside = std::min(r,200.f) - std::max(l,-200.f);
            if (inside < .3f*width) return;
            left = std::min(left,l); right = std::max(right,r);
        })) return;
        const float scale = SidePanelsHudFit(left,right);
        s_lastHudFit = scale;
        if (scale == 1.f) return;
        ++s_hudFits;
        VisitBattlePanes(root, [&](u8 *pane) {
            SidePanelsScaleHud(reinterpret_cast<float *>(pane+0x48),scale);
        });
    }

    // Only code.bin uses this wrapper. Battle keeps the aspect-only callback,
    // even if a scene transition occurs between plugin frame publications.
    static void FieldPerspectiveHook(Matrix34or44 *out, u32 pivot, float fovy,
                                     float aspect, float near, float far)
    {
        const float scaled = FieldFovY(fovy, s_fieldScale.load(std::memory_order_relaxed), aspect);
        if (scaled != fovy && std::isfinite(fovy))
            s_fovRewritten.fetch_add(1, std::memory_order_relaxed);
        PerspectiveHook(out, pivot, scaled, aspect, near, far);
    }

    struct DrawInfo;

    static void CalculateMtxHook(u8 *pane, const DrawInfo *info, u32 dirty)
    {
        // Never wait on the plugin thread from the game's matrix calculation.
        if (!s_scaleLock.TryLock())
        {
            const u32 target = s_scalePane;
            if (target != 0 && (u32)pane == target
                && *reinterpret_cast<const u32 *>(pane) == s_scaleVtable
                && *reinterpret_cast<const u32 *>(pane + PaneName) == s_scaleNameWord)
            {
                float &scale = *reinterpret_cast<float *>(pane + PaneScaleX);
                if (s_restoreScaleX)
                {
                    scale = s_savedScaleX;
                    s_scalePane = 0;
                    s_restoreScaleX = false;
                }
                else
                {
                    const float overrideScale = s_scaleX;
                    // Keep the game's last value if our previous write is still there.
                    if (std::fabs(scale - overrideScale) > 0.00001f)
                        s_savedScaleX = scale;
                    scale = overrideScale;
                }
                pane[PaneFlags] |= PaneMatrixDirty;
            }
            s_scaleLock.Unlock();
        }
        const bool fitBattle = s_battlePanelsHud && WidescreenSqueeze() > 1.f
            && *reinterpret_cast<const u32 *>(pane) == 0x646B28
            && SidePanelsTopRoot(reinterpret_cast<const char *>(pane+0x80),
                *reinterpret_cast<const u32 *>(pane+0xC),
                *reinterpret_cast<const float *>(pane+0x3C),
                *reinterpret_cast<const float *>(pane+0x40));
        if (fitBattle) { pane[PaneFlags] |= PaneMatrixDirty; dirty = 1; }
        HookContext::GetCurrent().OriginalFunction<void>(pane, info, dirty);
        if (fitBattle)
        {
            ++s_hudRoots;
            FitBattleTopLayout(pane);
            pane[PaneFlags] |= PaneMatrixDirty; // also rebuild once after panels turn off
        }
        if (s_textWatch && Process::CheckAddress((u32)pane + TextBoxString + 3, MEMPERM_READ))
            WatchTextPane(pane);
        if (s_seenFrames > 0 && s_seenCount < 384
            && (!s_seenTextOnly || std::memcmp(pane + PaneName, "Text", 4) == 0 || std::memcmp(pane + PaneName, "label", 5) == 0)
            && !SkipPane(reinterpret_cast<const char *>(pane + PaneName)))
        {
            bool have = false;
            for (unsigned i = 0; i < s_seenCount && !have; i++) have = s_seen[i].pane == pane;
            if (!have)
            {
                SeenPane &e = s_seen[s_seenCount];
                e.pane = pane;
                e.parent = *reinterpret_cast<const u32 *>(pane + 0xC);
                std::memcpy(e.name, pane + PaneName, sizeof(e.name));
                e.x = *reinterpret_cast<const float *>(pane + 0x54);
                e.y = *reinterpret_cast<const float *>(pane + 0x64);
                e.w = *reinterpret_cast<const float *>(pane + 0x3C);
                e.h = *reinterpret_cast<const float *>(pane + 0x40);
                e.alpha = pane[0x46];
                // Text boxes: the start of their string, for finding which pane says what, and
                // (text dump) the names of the two panes above, to see which layout it is in.
                e.text[0] = 0;
                e.up1[0] = e.up2[0] = 0;
                const u8 *p1 = reinterpret_cast<const u8 *>(e.parent);
                if (p1 != nullptr && Process::CheckAddress((u32)p1 + PaneName + 23, MEMPERM_READ))
                {
                    std::memcpy(e.up1, p1 + PaneName, 15); e.up1[15] = 0;
                    const u8 *p2 = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(p1 + 0xC));
                    if (p2 != nullptr && Process::CheckAddress((u32)p2 + PaneName + 23, MEMPERM_READ))
                    {
                        std::memcpy(e.up2, p2 + PaneName, 15); e.up2[15] = 0;
                    }
                }
                if (std::memcmp(pane + PaneName, "Text", 4) == 0 || std::memcmp(pane + PaneName, "label", 5) == 0)
                {
                    const u32 str = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (str >= 0x08000000 && str < 0x40000000 && (str & 1) == 0
                        && Process::CheckAddress(str, MEMPERM_READ) && Process::CheckAddress(str + 39, MEMPERM_READ))
                    {
                        std::memcpy(e.text, (const void *)str, sizeof(e.text));
                        e.text[19] = 0;
                    }
                }
                s_seenCount = s_seenCount + 1;
            }
        }
        // Mantine Surf's score card (the "panes" dump on the Mac, 8 Dec): the corner window
        // steps aside while it shows (it hid the total, PuggyPup, Windows beta.11).
        if (pane[PaneName] == 's' && std::memcmp(pane + PaneName, "surf_result_00", 15) == 0
            && (pane[PaneFlags] & 1) && pane[0x46] != 0)
        {
            const u8 *parent = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(pane + 0xC));
            if (parent == nullptr || (Process::CheckAddress((u32)parent + PaneFlags, MEMPERM_READ) && (parent[PaneFlags] & 1)))
                s_surfResultSeen = s_tick;
        }
        // The message window: its alpha at its own visit (before any hiding below), and
        // the two lines from TextBox_01 / TextBox_02 beneath it.
        if (std::memcmp(pane + PaneName, "Plt_Msg", 8) == 0)
            s_msgAlpha = pane[0x46];
        else if (std::memcmp(pane + PaneName, "TextBox_0", 9) == 0
                 && (pane[PaneName + 9] == '1' || pane[PaneName + 9] == '2') && pane[PaneName + 10] == 0)
        {
            const u8 *at = pane;
            bool message = false;
            for (int depth = 0; depth < 6 && at != nullptr && !message; depth++)
            {
                if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                message = std::memcmp(at + PaneName, "Plt_Msg", 8) == 0;
                at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
            }
            const u32 text = message ? *reinterpret_cast<const u32 *>(pane + TextBoxString) : 0;
            if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 143, MEMPERM_READ))
            {
                const int line = pane[PaneName + 9] - '1';
                std::memcpy(s_msgText[line], (const void *)text, 142);
                s_msgText[line][71] = 0;
                s_msgY[line] = *reinterpret_cast<const float *>(pane + PaneGlobalY);
                s_msgSeen[line] = s_tick;
            }
        }
        {
            const char *name = reinterpret_cast<const char *>(pane + PaneName);
            const int slot = std::memcmp(name, "TextMsg_00", 11) == 0 ? 0 : std::memcmp(name, "TextMsg_01", 11) == 0 ? 1
                           : std::memcmp(name, "Text_Name", 10) == 0 ? 2 : -1;
            if (slot >= 0)
            {
                const u8 *at = pane;
                bool talk = false;
                for (int depth = 0; depth < 7 && at != nullptr && !talk; depth++)
                {
                    if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                    talk = std::memcmp(at + PaneName, "Pos_TalkWindow", 15) == 0;
                    at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                }
                u32 text = talk ? *reinterpret_cast<const u32 *>(pane + TextBoxString) : 0;
                // A talk window the scene loads but doesn't use keeps the layout's sample text,
                // "\u3042234567890..." (a restaurant counter's Yes/No showed it in the HD box;
                // tester, Windows beta.10): not a line of dialogue, so the real window's stays.
                // Some windows have it with full-width digits, "\u3042\uFF12\uFF13\uFF14..."
                // (Kichou, beta.14: Po Town grunt's "Sounds good, yo / No thanks, yo" and other
                // two-answer questions), so both forms count.
                if (text != 0 && Process::CheckAddress(text + 7, MEMPERM_READ))
                {
                    const u16 *t = reinterpret_cast<const u16 *>(text);
                    const auto digit = [](u16 c, char d) { return c == (u16)d || c == (u16)(0xFF10 + (d - '0')); };
                    if (t[0] == 0x3042 && digit(t[1], '2') && digit(t[2], '3') && digit(t[3], '4'))
                        text = 0;
                }
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 143, MEMPERM_READ))
                {
                    std::memcpy(s_talkText[slot], (const void *)text, 142);
                    s_talkText[slot][71] = 0;
                    // The speaker tag is switched off through the visible flag (bit 0 of the
                    // pane flags) of the name pane or its holder, not through alpha.
                    bool visible = true;
                    const u8 *up = pane;
                    for (int depth = 0; slot == 2 && depth < 3 && up != nullptr && visible; depth++)
                    {
                        if (!Process::CheckAddress((u32)up + PaneName + 23, MEMPERM_READ)) break;
                        visible = (up[PaneFlags] & 1) != 0;
                        up = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(up + 0xC));
                    }
                    s_talkAlpha[slot] = visible ? pane[0x46] : 0;
                    if (slot < 2)
                        s_talkY[slot] = *reinterpret_cast<const float *>(pane + PaneGlobalY);
                    s_talkSeen[slot] = s_tick;
                }
            }
        }
        {
            const char *name = reinterpret_cast<const char *>(pane + PaneName);
            const u8 *parent = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(pane + 0xC));
            if (parent != nullptr && Process::CheckAddress((u32)parent + PaneName + 23, MEMPERM_READ))
            {
                const char *up = reinterpret_cast<const char *>(parent + PaneName);
                if (std::memcmp(name, "text_0", 6) == 0 && name[6] >= '0' && name[6] <= '2' && name[7] == 0
                    && std::memcmp(up, "Text_", 5) == 0 && std::memcmp(up + 6, "_Line", 6) == 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 95, MEMPERM_READ))
                    {
                        const int slot = name[6] - '0';
                        std::memcpy(s_placeText[slot], (const void *)text, 94);
                        s_placeText[slot][47] = 0;
                        s_placeSeen[slot] = s_tick;
                        if (s_placeHide) pane[0x46] = 0;
                    }
                }
                else if (s_placeHide && std::memcmp(name, "place_wave_", 11) == 0
                         && std::memcmp(up, "wave_set_00", 12) == 0)
                    pane[0x46] = 0;
            }
        }
        {
            const char *name = reinterpret_cast<const char *>(pane + PaneName);
            const u8 *parent = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(pane + 0xC));
            const bool parentOk = parent != nullptr && Process::CheckAddress((u32)parent + PaneName + 23, MEMPERM_READ);
            const char *up = parentOk ? reinterpret_cast<const char *>(parent + PaneName) : "";
            const u8 *grand = parentOk ? reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(parent + 0xC)) : nullptr;
            const bool grandOk = grand != nullptr && Process::CheckAddress((u32)grand + PaneName + 23, MEMPERM_READ);
            const char *up2 = grandOk ? reinterpret_cast<const char *>(grand + PaneName) : "";
            // The logo itself is only recalculated while it moves; the flares around it animate
            // every frame for as long as the logo is up.
            if ((std::memcmp(name, "TitleLogo_0", 11) == 0 || std::memcmp(name, "Flare_", 6) == 0
                 || std::memcmp(name, "V_titleSun", 10) == 0)
                && (pane[PaneFlags] & 1) && pane[0x46] > 0)
                s_introLogoSeen = s_tick;
            // The field's story captions (see StoryCaption): Text_00 (and _01) right under the
            // caption layout's RootPane ("Three months later...", found with `textwatch on`).
            if (parentOk && std::memcmp(up, "RootPane", 9) == 0
                && std::memcmp(name, "Text_0", 6) == 0 && (name[6] == '0' || name[6] == '1') && name[7] == 0)
            {
                const int line = name[6] - '0';
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 95, MEMPERM_READ))
                {
                    std::memcpy(s_capText[line], (const void *)text, 94);
                    s_capText[line][47] = 0;
                    s_capSeen[line] = (pane[PaneFlags] & 1) ? s_tick : 0;
                    s_capRoot = (u32)parent;
                    // Its fade: the pane's own alpha times the root's. Ours is 0 after we hide it;
                    // an animated fade writes it again each frame, a still caption keeps the last.
                    if (line == 0)
                    {
                        const u8 own = pane[0x46];
                        if (!(own == 0 && s_capHidLast))
                            s_capAlpha = own * parent[0x46] / 255;
                    }
                }
                if (s_capHide)
                    pane[0x46] = 0;
                if (name[6] == '0') s_capHidLast = s_capHide;
            }
            // The Battle Tree's format select (see RegulationSelectRead).
            if (parentOk && grandOk && std::memcmp(up, "All", 4) == 0 && std::memcmp(up2, "RootPane", 9) == 0)
            {
                int slot = -1;
                if (std::memcmp(name, "Text_BattleType", 16) == 0) slot = 0;
                else if (std::memcmp(name, "Text_BattleRule", 16) == 0) slot = 1;
                else if (std::memcmp(name, "TextHead_0", 10) == 0 && name[10] >= '0' && name[10] <= '4' && name[11] == 0)
                    slot = 2 + (name[10] - '0');
                else if (std::memcmp(name, "TextContent_0", 13) == 0 && name[13] >= '0' && name[13] <= '4' && name[14] == 0)
                    slot = 7 + (name[13] - '0');
                const bool desc = std::memcmp(name, "Text_Description", 17) == 0;
                if (slot >= 0 || desc)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    const u32 bytes = desc ? sizeof(s_regDesc) : sizeof(s_regText[0]);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + bytes - 1, MEMPERM_READ))
                    {
                        u16 *to = desc ? s_regDesc : s_regText[slot];
                        std::memcpy(to, (const void *)text, bytes - 2);
                        to[bytes / 2 - 1] = 0;
                        s_regAny = true;
                    }
                }
            }
            if (parentOk && grandOk && std::memcmp(up2, "ButtonCheck_0", 13) == 0 && up2[13] >= '0' && up2[13] < '0' + RegRows
                && up2[14] == 0 && std::memcmp(up, "Main", 5) == 0
                && std::memcmp(name, "TextBox_0", 9) == 0 && (name[9] == '0' || name[9] == '1') && name[10] == 0)
            {
                const int row = up2[13] - '0', line = name[9] - '0';
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 63, MEMPERM_READ))
                {
                    std::memcpy(s_regRow[row][line], (const void *)text, 62);
                    s_regRow[row][line][31] = 0;
                    s_regRowAlpha[row] = pane[0x46];
                    s_regAny = true;
                }
            }
            // The Battle Tree's team select (see TeamSelectRead).
            if (parentOk && grandOk && pane[0x46] >= 200)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                const bool readable = text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 127, MEMPERM_READ);
                if (readable && std::memcmp(name, "Text_TeamName_00", 17) == 0 && std::memcmp(up, "All", 4) == 0
                    && (std::memcmp(up2, "Team_0", 6) == 0 || std::memcmp(up2, "TeamPlate", 10) == 0))
                {
                    std::memcpy(s_teamName, (const void *)text, sizeof(s_teamName) - 2);
                    s_teamName[23] = 0;
                    s_teamNameSeen = s_tick;
                }
                else if (readable && std::memcmp(name, "TextLvNumb_0", 12) == 0 && name[12] >= '0' && name[12] <= '5' && name[13] == 0
                         && std::memcmp(up, "TextLv_0", 8) == 0 && std::memcmp(up2, "Poke_0", 6) == 0)
                {
                    const int k = name[12] - '0';
                    std::memcpy(s_teamLv[k], (const void *)text, sizeof(s_teamLv[k]) - 2);
                    s_teamLv[k][5] = 0;
                    s_teamLvSeen[k] = s_tick;
                }
                else if (readable && std::memcmp(name, "TextBox_1", 9) == 0 && (name[9] == 'a' || name[9] == 'b') && name[10] == 0
                         && std::memcmp(up, "Null_Text1", 11) == 0 && std::memcmp(up2, "Null_Pos", 9) == 0)
                {
                    const int k = name[9] - 'a';
                    std::memcpy(s_teamAsk[k], (const void *)text, sizeof(s_teamAsk[k]) - 2);
                    s_teamAsk[k][47] = 0;
                    s_teamAskSeen[k] = (pane[PaneFlags] & 1) ? s_tick : 0;
                }
                else if (readable && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "All", 4) == 0
                         && std::memcmp(up2, "Message_L1", 11) == 0)
                {
                    std::memcpy(s_teamMsg, (const void *)text, sizeof(s_teamMsg) - 2);
                    s_teamMsg[63] = 0;
                }
            }
            // The Battle Tree's pick screen (see PickScreenRead).
            {
                // The tile (Parts_0N, 0-5; Parts_OK 6) a pane is in, up to six levels up.
                int tile = -1;
                const u8 *at = parent;
                for (int depth = 0; depth < 6 && at != nullptr && Process::CheckAddress((u32)at + PaneName + 12, MEMPERM_READ); depth++)
                {
                    const char *n = reinterpret_cast<const char *>(at + PaneName);
                    if (std::memcmp(n, "Parts_0", 7) == 0 && n[7] >= '0' && n[7] <= '5' && n[8] == 0) { tile = n[7] - '0'; break; }
                    if (std::memcmp(n, "Parts_OK", 9) == 0) { tile = 6; break; }
                    at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                }
                const u32 text = std::memcmp(name, "TextBox_0", 9) == 0 ? *reinterpret_cast<const u32 *>(pane + TextBoxString) : 0;
                const bool readable = text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 39, MEMPERM_READ);
                if (tile >= 0 && tile < 6)
                {
                    PickTile &t = s_tree[tile];
                    if (readable && name[9] == '0' && name[10] == 0 && parentOk && std::memcmp(up, "Main", 5) == 0)
                    {
                        std::memcpy(t.name, (const void *)text, 30); t.name[15] = 0;
                        t.nameX = *reinterpret_cast<const float *>(pane + 0x54);
                        t.nameY = *reinterpret_cast<const float *>(pane + 0x64);
                        s_treeSeen[tile] = s_tick;
                    }
                    else if (readable && name[9] == '2' && name[10] == 0 && grandOk && std::memcmp(up, "TextBox_01", 11) == 0
                             && std::memcmp(up2, "Visible_Egg", 12) == 0)
                    {
                        std::memcpy(t.lv, (const void *)text, 10); t.lv[5] = 0;
                    }
                    else if (readable && name[9] == '0' && name[10] == 0 && grandOk && std::memcmp(up, "TextBox_01", 11) == 0
                             && std::memcmp(up2, "Null_Text", 10) == 0)
                    {
                        std::memcpy(t.hp, (const void *)text, 10); t.hp[5] = 0;
                    }
                    else if (readable && name[9] == '4' && name[10] == 0 && grandOk && std::memcmp(up, "Window_00", 10) == 0
                             && std::memcmp(up2, "Visible_Egg", 12) == 0)
                    {
                        std::memcpy(t.label, (const void *)text, 30); t.label[15] = 0;
                        s_treeLabelSeen[tile] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) ? s_tick : 0;
                    }
                    else if (std::memcmp(name, "Null_Cur", 9) == 0)
                    {
                        t.curX = *reinterpret_cast<const float *>(pane + 0x54);
                        t.curY = *reinterpret_cast<const float *>(pane + 0x64);
                    }
                }
                else if (tile == 6 && readable && name[9] == '0' && name[10] == 0)
                    s_treeOkAlpha = pane[0x46];
                else if (tile < 0 && readable && name[9] == '0' && name[10] == 0 && grandOk && std::memcmp(up, "TextBox_01", 11) == 0
                         && std::memcmp(up2, "Null_Text", 10) == 0)
                {
                    const float x = *reinterpret_cast<const float *>(pane + 0x54), y = *reinterpret_cast<const float *>(pane + 0x64);
                    int slot = -1;
                    for (int k = 0; k < 8 && slot < 0; k++)
                        if (std::fabs(s_treeHp[k].x - x) < 1.f && std::fabs(s_treeHp[k].y - y) < 1.f) slot = k;
                    for (int k = 0; k < 8 && slot < 0; k++)
                        if (s_tick - s_treeHp[k].seen > 20) slot = k;
                    if (slot >= 0)
                    {
                        std::memcpy(s_treeHp[slot].text, (const void *)text, 10); s_treeHp[slot].text[5] = 0;
                        s_treeHp[slot].x = x; s_treeHp[slot].y = y; s_treeHp[slot].seen = s_tick;
                    }
                }
                if (readable && name[9] == '0' && name[10] == 0 && parentOk && std::memcmp(up, "NullVisible_01", 15) == 0)
                {
                    std::memcpy(s_treeCount, (const void *)text, 14); s_treeCount[7] = 0;
                    s_treeCountSeen = s_tick;
                }
                if (readable && name[9] == '0' && name[10] == 0 && parentOk && std::memcmp(up, "Null_ItemName", 14) == 0)
                {
                    std::memcpy(s_treeItem, (const void *)text, 46); s_treeItem[23] = 0;
                    s_treeItemSeen = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) ? s_tick : 0;
                }
                if (readable && name[9] == '0' && name[10] == 0 && grandOk && std::memcmp(up, "All", 4) == 0
                    && std::memcmp(up2, "Command_0", 9) == 0 && up2[9] >= '0' && up2[9] <= '3' && up2[10] == 0)
                {
                    const int k = up2[9] - '0';
                    std::memcpy(s_treeCmd[k], (const void *)text, 30); s_treeCmd[k][15] = 0;
                    s_treeCmdY[k] = *reinterpret_cast<const float *>(pane + 0x64);
                    s_treeCmdX[k] = *reinterpret_cast<const float *>(grand + 0x54);
                    s_treeCmdSeen[k] = (pane[PaneFlags] & 1) && (grand[PaneFlags] & 1) && grand[0x46] > 0 ? s_tick : 0;
                }
                if (std::memcmp(name, "TextBox_2", 10) == 0 && parentOk && std::memcmp(up, "Null_Pos", 9) == 0
                    && Process::CheckAddress(*reinterpret_cast<const u32 *>(pane + TextBoxString) + 191, MEMPERM_READ))
                {
                    const u16 *t = reinterpret_cast<const u16 *>(*reinterpret_cast<const u32 *>(pane + TextBoxString));
                    bool letters = false;
                    for (int i = 0; i < 95 && t[i] != 0 && !letters; i++)
                        letters = (t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= 'a' && t[i] <= 'z');
                    if (letters && (pane[PaneFlags] & 1))
                    {
                        std::memcpy(s_treeMsg, t, 190); s_treeMsg[95] = 0;
                        s_treeMsgSeen = s_tick;
                    }
                }
                if (std::memcmp(name, "Cur_Main", 9) == 0 && (pane[PaneFlags] & 1))
                {
                    if (std::fabs(*reinterpret_cast<const float *>(pane + 0x54) - s_treeCmdX[0]) < 2.f && s_treeCmdSeen[0] != 0
                        && s_tick - s_treeCmdSeen[0] <= 3)
                    {
                        s_cmdCurY = *reinterpret_cast<const float *>(pane + 0x64);
                        s_cmdCurSeen = s_tick;
                    }
                    s_treeCurX = *reinterpret_cast<const float *>(pane + 0x54);
                    s_treeCurY = *reinterpret_cast<const float *>(pane + 0x64);
                    s_treeCurSeen = s_tick;
                }
            }
            // Screen transitions (the field's camera cuts and doors: the fade_anime_* full-screen
            // fades and the wipe shapes) drew at the 3DS's width: the 2D space is wider in
            // widescreen, so for a moment the screen's sides showed the new view while the middle
            // held the old one (a dark band at the edges, owner's-save playtest, 29 Nov). The
            // full-screen ones are stretched to the whole width.
            // Not the door/camera-cut still (cross_fade > cross_texture, the game's copy of the last
            // frame): it already covers the whole screen. Stretching the group and the copy inside
            // it made the picture 14% too wide for the moment a door opened, until the wipe
            // (Thruma0212 on Windows, 8 Dec; measured on the Thor: 1.140, then 1.000 without).
            const bool crossStill = parentOk && std::memcmp(up, "cross_fade", 11) == 0;
            if (parentOk && s_aspect != 0.0f && std::memcmp(up, "RootPane", 9) == 0
                && *reinterpret_cast<const float *>(parent + 0x3C) == 400.f
                && (std::memcmp(name, "fade_anime_", 11) == 0
                    // Also any other full-screen plate at the layout's root (400 x 240 at 0,0): on
                    // Route 1 by Kukui's lab a camera spot lays a dimming plate (BG_White4x4_00, alpha
                    // 120) and an effect root over the field, which left the 13 px at each edge
                    // undimmed (29 Nov).
                    || (*reinterpret_cast<const float *>(pane + 0x3C) == 400.f && *reinterpret_cast<const float *>(pane + 0x40) == 240.f
                        && *reinterpret_cast<const float *>(pane + 0x54) == 0.f && *reinterpret_cast<const float *>(pane + 0x64) == 0.f)))
            {
                const float wide = s_aspect / (400.0f / 240.0f);
                float &sx = *reinterpret_cast<float *>(pane + PaneScaleX);
                if (wide > 1.0f && sx != wide) { sx = wide; pane[PaneFlags] |= PaneMatrixDirty; }
            }
            // One level down too: a full-screen plate inside a full-screen group at the root (the
            // intro's video call: intro_bg, intro_bg_00..02 under the null group "All"; Mac testers on
            // alpha.1 saw the game's 3D scene and grey at the edges). Only the plate is stretched,
            // not the group, so the call window and its buttons keep their shape.
            if (grandOk && s_aspect != 0.0f && !crossStill && std::memcmp(up2, "RootPane", 9) == 0
                && *reinterpret_cast<const float *>(grand + 0x3C) == 400.f
                // the group: a null pane ("All", 0 x 0) or itself full-screen, at the centre
                && ((*reinterpret_cast<const float *>(parent + 0x3C) == 400.f && *reinterpret_cast<const float *>(parent + 0x40) == 240.f)
                    || (*reinterpret_cast<const float *>(parent + 0x3C) == 0.f && *reinterpret_cast<const float *>(parent + 0x40) == 0.f))
                && *reinterpret_cast<const float *>(parent + 0x54) == 0.f && *reinterpret_cast<const float *>(parent + 0x64) == 0.f
                && *reinterpret_cast<const float *>(pane + 0x3C) == 400.f && *reinterpret_cast<const float *>(pane + 0x40) == 240.f
                && *reinterpret_cast<const float *>(pane + 0x54) == 0.f && *reinterpret_cast<const float *>(pane + 0x64) == 0.f)
            {
                const float wide = s_aspect / (400.0f / 240.0f);
                float &sx = *reinterpret_cast<float *>(pane + PaneScaleX);
                if (wide > 1.0f && sx != wide) { sx = wide; pane[PaneFlags] |= PaneMatrixDirty; }
            }
            // The caption's black backdrop (BG, 400 x 240 under the same RootPane) ended at the 3DS
            // screen's edges: the scene behind showed at the sides in widescreen (owner's playtest,
            // 28 Nov: "weird cutoffs and black bars at the side"). Stretched past both edges.
            if (parentOk && (u32)parent == s_capRoot && name[0] == 'B' && name[1] == 'G' && name[2] == 0
                && *reinterpret_cast<const float *>(pane + 0x3C) == 400.f)
            {
                float &sx = *reinterpret_cast<float *>(pane + PaneScaleX);
                if (sx != 1.6f) { sx = 1.6f; pane[PaneFlags] |= PaneMatrixDirty; }
            }
            // The intro's message box (see IntroMessageLines).
            if (parentOk && std::memcmp(up, "RootPane", 9) == 0 && std::memcmp(name, "TextMsg_0", 9) == 0
                && (name[9] == '0' || name[9] == '1') && name[10] == 0)
            {
                const int line = name[9] - '0';
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 143, MEMPERM_READ))
                {
                    std::memcpy(s_introMsg[line], (const void *)text, 142);
                    s_introMsg[line][71] = 0;
                    s_introAlpha[line] = (pane[PaneFlags] & 1) ? 255 : 0;
                    s_introSeen[line] = s_tick;
                }
            }
            // The battle's level-up panel: its six stat rows, and the panel hidden while the host
            // draws an HD card for it (BattleScreen).
            if (parentOk && grandOk && std::memcmp(up, "Set_0", 5) == 0 && std::memcmp(up2, "Null_00", 8) == 0
                && (std::memcmp(name, "ParamTotal_0", 12) == 0 || std::memcmp(name, "ParamAdd_0", 10) == 0))
            {
                const bool total = name[5] == 'T';
                const int row = name[total ? 12 : 10] - '0';
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (row >= 0 && row < 6 && text != 0 && Process::CheckAddress(text, MEMPERM_READ)
                    && Process::CheckAddress(text + 15, MEMPERM_READ))
                {
                    std::memcpy(total ? s_lvTotal[row] : s_lvAdd[row], (const void *)text, 14);
                    (total ? s_lvTotal[row] : s_lvAdd[row])[7] = 0;
                    if (total) s_lvSeen[row] = s_tick;
                    else s_lvAddShown[row] = (pane[PaneFlags] & 1) != 0;
                }
            }
            if (std::memcmp(name, "Plt_Lv", 7) == 0)
            {
                if (pane[PaneFlags] & 1)
                {
                    s_lvPanelSeen = s_tick;
                    s_lvPanelAlpha = pane[0x46];
                }
            }
            if (s_lvHide && parentOk && grandOk
                && ((std::memcmp(up, "Null_00", 8) == 0 && std::memcmp(up2, "Plt_Lv", 7) == 0)
                    || (std::memcmp(up, "Set_0", 5) == 0 && std::memcmp(up2, "Null_00", 8) == 0)))
                pane[0x46] = 0;
            // The language screen's bottom-screen message (LangSelect: TextBox_00 < All < Message,
            // found with the text watch): its help text, or the save-data error shown there instead.
            if (parentOk && std::memcmp(up, "All", 4) == 0)
                s_langDbg = s_langDbg + 1;
            if (parentOk && grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "All", 4) == 0
                && std::memcmp(up2, "Message", 8) == 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                // The string's buffer can end inside the page it starts on: read what is readable.
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ))
                {
                    const bool full = Process::CheckAddress(text + 79, MEMPERM_READ);
                    std::memset(s_langMsg, 0, sizeof(s_langMsg));
                    std::memcpy(s_langMsg, (const void *)text, full ? 78 : 38);
                    s_langMsg[39] = 0;
                    s_langMsgSeen = 1;
                }
                s_langDbg2 = s_langDbg2 + 1;
            }
            const bool inChoice = parentOk && std::memcmp(up, "win_00", 7) == 0
                                  && grandOk && std::memcmp(up2, "RootPane", 9) == 0;
            if (inChoice && std::memcmp(name, "label_0", 7) == 0 && name[7] >= '0' && name[7] <= '9' && name[8] == 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 79, MEMPERM_READ))
                {
                    const int slot = name[7] - '0';
                    std::memcpy(s_choiceText[slot], (const void *)text, 78);
                    s_choiceText[slot][39] = 0;
                    s_choiceY[slot] = *reinterpret_cast<const float *>(pane + 0x64);
                    s_choiceShown[slot] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1);
                    s_choiceSeen[slot] = s_tick;
                }
            }
            else if (inChoice && (std::memcmp(name, "cursor_up", 10) == 0 || std::memcmp(name, "cursor_down", 12) == 0))
            {
                const bool shown = (pane[PaneFlags] & 1) && pane[0x46] > 0;
                if (name[7] == 'u') { s_choiceUpShown = shown; s_choiceUpSeen = s_tick; }
                else { s_choiceDownShown = shown; s_choiceDownSeen = s_tick; }
            }
            else if (inChoice && std::memcmp(name, "Null_arrow", 11) == 0)
            {
                s_choiceCursorY = *reinterpret_cast<const float *>(pane + 0x64);
                s_choiceCursorSeen = s_tick;
            }
            // The whole list (win_00 and everything under it) while the host draws it.
            if (s_choiceHide)
            {
                const u8 *at = pane;
                for (int depth = 0; depth < 4 && at != nullptr; depth++)
                {
                    if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                    if (std::memcmp(at + PaneName, "win_00", 7) == 0)
                    {
                        const u8 *root = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                        if (root != nullptr && Process::CheckAddress((u32)root + PaneName + 23, MEMPERM_READ)
                            && std::memcmp(root + PaneName, "RootPane", 9) == 0)
                            pane[0x46] = 0;
                        break;
                    }
                    at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                }
            }
            {
                // Button lists: TextBox_00 under Button_0N (directly or one level down).
                const u8 *button = nullptr;
                if (std::memcmp(name, "TextBox_00", 11) == 0)
                {
                    if (parentOk && std::memcmp(up, "Button_0", 8) == 0 && up[8] >= '0' && up[8] <= '3' && up[9] == 0)
                        button = parent;
                    else if (grandOk && std::memcmp(up2, "Button_0", 8) == 0 && up2[8] >= '0' && up2[8] <= '3' && up2[9] == 0)
                        button = grand;
                    // The Battle Tree's Yes / No (ButtonS_0N > Main > TextBox_00).
                    else if (grandOk && std::memcmp(up2, "ButtonS_0", 9) == 0 && up2[9] >= '0' && up2[9] <= '3' && up2[10] == 0
                             && std::memcmp(up, "Main", 5) == 0)
                        button = grand;
                }
                if (button != nullptr)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 79, MEMPERM_READ))
                    {
                        const int slot = button[PaneName + (button[PaneName + 6] == 'S' ? 9 : 8)] - '0';
                        std::memcpy(s_btnText[slot], (const void *)text, 78);
                        s_btnText[slot][39] = 0;
                        s_btnY[slot] = *reinterpret_cast<const float *>(button + 0x64);
                        s_btnShown[slot] = (pane[PaneFlags] & 1) && (button[PaneFlags] & 1) && button[0x46] > 0;
                        s_btnSeen[slot] = s_tick;
                    }
                }
                if (std::memcmp(name, "Common_Cursor_L", 16) == 0 && parentOk && std::memcmp(up, "Cur_Main", 9) == 0
                    && (pane[PaneFlags] & 1))
                {
                    s_arrowY = *reinterpret_cast<const float *>(pane + 0x64);
                    s_arrowSeen = s_tick;
                }
            }
            if (grandOk && std::memcmp(up, "Null_Text1", 11) == 0 && std::memcmp(up2, "Null_Text", 10) == 0
                && std::memcmp(name, "TextBox_0", 9) == 0 && (name[9] == '1' || name[9] == '2') && name[10] == 0)
            {
                const int line = name[9] - '1';
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 255, MEMPERM_READ))
                {
                    std::memcpy(s_optText[line], (const void *)text, 254);
                    s_optText[line][127] = 0;
                    s_optShown[line] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && (grand[PaneFlags] & 1);
                    s_optSeen[line] = s_tick;
                }
            }
            if (grandOk && std::memcmp(up, "Null_Text", 10) == 0 && std::memcmp(up2, "All", 4) == 0
                && std::memcmp(name, "TextBox_00", 11) == 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 255, MEMPERM_READ))
                {
                    std::memcpy(s_optText[2], (const void *)text, 254);
                    s_optText[2][127] = 0;
                    s_optShown[2] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && (grand[PaneFlags] & 1);
                    s_optSeen[2] = s_tick;
                }
            }
            if (grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "All", 4) == 0
                && std::memcmp(up2, "Parts_0", 7) == 0 && (up2[7] == '0' || up2[7] == '1') && up2[8] == 0)
            {
                const int part = up2[7] == '1' ? 0 : 1;
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                // Other (hidden) panes share these names: empty, "???..." or "１２３..." placeholders
                // (full-width digits). Only a real text counts.
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 799, MEMPERM_READ)
                    && *reinterpret_cast<const u16 *>(text) >= 0x20 && *reinterpret_cast<const u16 *>(text) != u'?'
                    && !(*reinterpret_cast<const u16 *>(text) >= 0xFF10 && *reinterpret_cast<const u16 *>(text) <= 0xFF19)
                    && !(*reinterpret_cast<const u16 *>(text + 2) >= 0xFF10 && *reinterpret_cast<const u16 *>(text + 2) <= 0xFF19))
                {
                    std::memcpy(s_videoText[part], (const void *)text, 798);
                    s_videoText[part][399] = 0;
                    // (The text's own flag: its holder's visible bit is off while the page shows.)
                    s_videoShown[part] = (pane[PaneFlags] & 1) != 0;
                    s_videoSeen[part] = s_tick;
                }
            }
            if (grandOk && std::memcmp(up2, "Bg_WXYZ", 8) == 0 && std::memcmp(name, "TextBox_0", 9) == 0 && name[10] == 0)
            {
                const int dex = std::memcmp(up, "Bg_ZA", 6) == 0 && name[9] == '0' ? 0
                              : std::memcmp(up, "Bg_Y", 5) == 0 && name[9] == '4' ? 1
                              : std::memcmp(up, "Bg_Y", 5) == 0 && name[9] == '5' ? 2
                              : std::memcmp(up, "Bg_W", 5) == 0 && name[9] == '6' ? 3 : -1;
                const u32 text = dex >= 0 ? *reinterpret_cast<const u32 *>(pane + TextBoxString) : 0;
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 399, MEMPERM_READ))
                {
                    std::memcpy(s_dexText[dex], (const void *)text, 398);
                    s_dexText[dex][199] = 0;
                    s_dexShown[dex] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && (grand[PaneFlags] & 1);
                    s_dexSeen[dex] = s_tick;
                }
            }
            if (grandOk && std::memcmp(up, "All", 4) == 0 && std::memcmp(up2, "Plt_Message_L1", 15) == 0
                && std::memcmp(name, "TextBox_0", 9) == 0 && (name[9] == '0' || name[9] == '1') && name[10] == 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                const bool shown = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && (grand[PaneFlags] & 1) && grand[0x46] > 0;
                if (shown && text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 143, MEMPERM_READ))
                {
                    const int line = name[9] - '0';
                    std::memcpy(s_boxMsg[line], (const void *)text, 142);
                    s_boxMsg[line][71] = 0;
                    s_boxMsgSeen[line] = s_tick;
                }
            }
            if (std::memcmp(name, "Btn_Zoom", 9) == 0 && (pane[PaneFlags] & 1) && pane[0x46] > 0)
                s_habitatSeen = s_tick;
            if (std::memcmp(name, "ResetButton", 12) == 0 && (pane[PaneFlags] & 1) && pane[0x46] > 0)
                s_studioCamSeen = s_tick;
            // The PC's Marking window (see BoxMarking).
            if (grandOk && std::memcmp(name, "Icon_Mark", 10) == 0 && std::memcmp(up, "Main", 5) == 0
                && std::memcmp(up2, "Btn_Mark_0", 10) == 0 && up2[10] >= '0' && up2[10] <= '5' && up2[11] == 0)
            {
                const u32 material = *reinterpret_cast<const u32 *>(pane + 0xA4);
                if (material != 0 && Process::CheckAddress(material + 0x73, MEMPERM_READ))
                {
                    s_markColor[up2[10] - '0'] = *reinterpret_cast<const u32 *>(material + 0x70);
                    s_markSeen[up2[10] - '0'] = s_tick;
                }
            }
            else if (grandOk && std::memcmp(name, "Main", 5) == 0)
            {
                int slot = -1;
                if (std::memcmp(up, "Btn_Mark_0", 10) == 0 && up[10] >= '0' && up[10] <= '5' && up[11] == 0
                    && std::memcmp(up2, "Plt_Mark", 9) == 0)
                    slot = up[10] - '0';
                else if (std::memcmp(up, "Btn_Command_0", 13) == 0 && (up[13] == '0' || up[13] == '1') && up[14] == 0
                         && std::memcmp(up2, "Null_Command", 13) == 0)
                    slot = 6 + up[13] - '0';
                const float y = *reinterpret_cast<const float *>(pane + 0x64);
                // The slot menu beside the window (Move, Summary...) has Btn_Command_00/01 too, and
                // read after the window's it took over Confirm / Cancel's place: with the cursor on
                // Confirm the HD card then went (7 Dec). Only the pair under the marks counts.
                if (slot >= 6 && !(s_tick - s_markPosSeen[4] <= 3 && y < s_markY[4] - 10.f))
                    slot = -1;
                if (slot >= 0)
                {
                    s_markX[slot] = *reinterpret_cast<const float *>(pane + 0x54);
                    s_markY[slot] = y;
                    s_markPosSeen[slot] = s_tick;
                }
            }
            else if (parentOk && std::memcmp(name, "Plt_Mark", 9) == 0 && std::memcmp(up, "Null_Command", 13) == 0)
            {
                s_markScale = *reinterpret_cast<const float *>(pane + PaneScaleX);
                if ((pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && pane[0x46] > 0 && parent[0x46] > 0)
                    s_markPanelSeen = s_tick;
            }
            else if (parentOk && std::memcmp(name, "Cursor", 7) == 0 && std::memcmp(up, "RootPane", 9) == 0)
            {
                s_markCurX = *reinterpret_cast<const float *>(pane + 0x54);
                s_markCurY = *reinterpret_cast<const float *>(pane + 0x64);
                s_markCurSeen = s_tick;
            }
            // The Pokedex search form's rows: the label is TextBox < Main < Frame_0N, the value
            // TextBox < Item < Main; the row from the pane's y.
            // The Bag's Able / Unable labels (see BagAbleLabel).
            if (grandOk && std::memcmp(name, "TextBox_03", 11) == 0 && std::memcmp(up, "Main", 5) == 0
                && std::memcmp(up2, "PartsPoke_0", 11) == 0 && up2[11] >= '0' && up2[11] <= '5' && up2[12] == 0
                && (pane[PaneFlags] & 1) && pane[0x46] > 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 47, MEMPERM_READ))
                {
                    const int slot = up2[11] - '0';
                    std::memcpy(s_ableText[slot], (const void *)text, 46);
                    s_ableText[slot][23] = 0;
                    s_ableSeen[slot] = s_tick;
                }
            }
            // The search's pickers (see DexPicker).
            if (parentOk && std::memcmp(name, "Icon_Slider", 12) == 0 && std::memcmp(up, "Scroll_S_00", 12) == 0)
                s_pickSliderY = *reinterpret_cast<const float *>(pane + 0x64);
            if (std::memcmp(name, "TextBox_S_00", 13) == 0 && parentOk && (pane[PaneFlags] & 1))
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 47, MEMPERM_READ))
                {
                    std::memcpy(s_pickTitle, (const void *)text, 46);
                    s_pickTitle[23] = 0;
                    s_pickTitleSeen = s_tick;
                }
            }
            if (grandOk && std::memcmp(name, "TextBox", 8) == 0 && std::memcmp(up, "Item", 5) == 0
                && std::memcmp(up2, "Main", 5) == 0)
            {
                const u8 *frame = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(grand + 0xC));
                if (frame != nullptr && Process::CheckAddress((u32)frame + PaneName + 23, MEMPERM_READ)
                    && std::memcmp(frame + PaneName, "Frame_S_0", 9) == 0 && frame[PaneName + 9] >= '0'
                    && frame[PaneName + 9] <= '6')
                {
                    const int i = frame[PaneName + 9] - '0';
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 63, MEMPERM_READ))
                    {
                        std::memcpy(s_pickText[i], (const void *)text, 62);
                        s_pickText[i][31] = 0;
                        s_pickY[i] = *reinterpret_cast<const float *>(pane + 0x64);
                        s_pickAlpha[i] = frame[0x46];
                        s_pickShown[i] = (pane[PaneFlags] & 1) != 0;
                        s_pickSeen[i] = s_tick;
                    }
                }
            }
            const bool searchLabel = grandOk && std::memcmp(up, "Main", 5) == 0 && std::memcmp(up2, "Frame_0", 7) == 0;
            const bool searchValue = grandOk && std::memcmp(up, "Item", 5) == 0 && std::memcmp(up2, "Main", 5) == 0;
            if (std::memcmp(name, "TextBox", 8) == 0 && (searchLabel || searchValue))
            {
                const int row = SearchRowAt(*reinterpret_cast<const float *>(pane + 0x64));
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (row >= 0 && text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 47, MEMPERM_READ))
                {
                    const bool label = searchLabel;
                    std::memcpy(label ? s_searchLabel[row] : s_searchValue[row], (const void *)text, 46);
                    (label ? s_searchLabel[row] : s_searchValue[row])[23] = 0;
                    if (label)
                    {
                        s_searchAlpha[row] = pane[0x46];
                        s_searchSeen[row] = s_tick;
                    }
                }
                // Hidden while the host draws the form (the frames and buttons below too).
                if (s_searchHide)
                    pane[0x46] = 0;
            }
            if (s_searchHide && parentOk && (std::memcmp(name, "S_Frame", 7) == 0 || std::memcmp(name, "Search_icon", 12) == 0
                                            || std::memcmp(name, "Scroll_S_prog", 14) == 0
                                            || (std::memcmp(name, "Common_Cursor_L", 16) == 0 && std::memcmp(up, "Cur_Main", 9) == 0
                                                && *reinterpret_cast<const float *>(pane + 0x54) < -120.f)
                                            || ((std::memcmp(name, "Btn_X", 6) == 0 || std::memcmp(name, "Btn_Y", 6) == 0)
                                                && std::memcmp(up, "Null_01", 8) == 0)))
                pane[0x46] = 0;
            if (s_dexQrHide && parentOk && std::memcmp(up, "Btn_X", 6) == 0
                && (std::memcmp(name, "ButtonIcon_X", 13) == 0 || std::memcmp(name, "Picturebook_Qr_Back", 20) == 0))
                pane[0x46] = 0;
            if (s_rideHide && parentOk && std::memcmp(up, "RootPane", 9) == 0
                && *reinterpret_cast<const float *>(parent + 0x3C) == 400.f && *reinterpret_cast<const float *>(pane + 0x3C) == 400.f
                && (std::memcmp(name, "BG_00", 6) == 0 || std::memcmp(name, "BG_01", 6) == 0))
                pane[0x46] = 0;
            if (s_rideHide && grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "BG_01", 6) == 0
                && std::memcmp(up2, "RootPane", 9) == 0 && *reinterpret_cast<const float *>(parent + 0x3C) == 400.f)
                pane[0x46] = 0;
            if ((s_xmenuDimHide || (s_fieldDimHide && *reinterpret_cast<const float *>(pane + 0x64) == -120.f))
                && parentOk && std::memcmp(name, "BG_00", 6) == 0 && std::memcmp(up, "RootPane", 9) == 0
                && *reinterpret_cast<const float *>(pane + 0x3C) == 400.f && *reinterpret_cast<const float *>(pane + 0x40) == 240.f
                && *reinterpret_cast<const float *>(parent + 0x3C) == 400.f)
                pane[0x46] = 0;
            // The HP bars' fill panes (Battle_Hpgauge_01 / _02; _00 is the frame). The old test, names
            // starting "Gauge", only matched the fixed-width Gauge_00 frames, so this never counted
            // (tester, Mac alpha.4: no HP drain seen; found 1 Dec with `panes`).
            if (std::memcmp(name, "Battle_Hpgauge_0", 16) == 0 && (name[16] == '1' || name[16] == '2') && name[17] == 0)
            {
                const float gw = *reinterpret_cast<const float *>(pane + 0x3C) * *reinterpret_cast<const float *>(pane + 0x34);
                int slot = -1, free = -1;
                for (int k = 0; k < 8; k++)
                {
                    if (s_gaugePane[k] == (u32)pane) { slot = k; break; }
                    if (free < 0 && s_gaugePane[k] == 0) free = k;
                }
                if (slot < 0 && free >= 0) { slot = free; s_gaugePane[slot] = (u32)pane; s_gaugeW[slot] = gw; }
                if (slot >= 0)
                {
                    s_gaugeX[slot] = *reinterpret_cast<const float *>(pane + 0x60);
                    s_gaugeName[slot] = name[16];
                    // A known bar whose drawn width changed: it is draining (or filling). This
                    // check sat in an `else` after `slot >= 0` and never ran, so the count stayed 0
                    // and the HUD never came back for the drain (tester, Mac alpha.8, 3 Dec).
                    if (std::fabs(gw - s_gaugeW[slot]) > 0.25f)
                    {
                        s_gaugeW[slot] = gw;
                        s_gaugeMoves = s_gaugeMoves + 1;
                    }
                }
                else
                {
                    s_gaugePane[s_tick & 7] = (u32)pane;
                    s_gaugeW[s_tick & 7] = gw;
                }
            }
            if (parentOk && std::memcmp(name, "Gauge_Exp", 10) == 0 && std::memcmp(up, "Gauge_01", 9) == 0)
            {
                const float w = *reinterpret_cast<const float *>(pane + 0x3C) * *reinterpret_cast<const float *>(pane + 0x34);
                const float full = *reinterpret_cast<const float *>(parent + 0x3C);
                if (full > 1.f && w >= 0.f && w <= full * 1.05f)
                {
                    s_expShare = (u16)std::min(1000.f, w * 1000.f / full);
                    s_expSeen = s_tick;
                }
            }
            {
                // The PC details page.
                if (std::memcmp(name, "Status_All", 11) == 0 && parentOk && std::memcmp(up, "All", 4) == 0)
                {
                    s_detailsAll = (u32)parent;
                    if ((pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && parent[0x46] > 0)
                        s_detailsAllSeen = s_tick;
                }
                int slot = -1;
                const u32 all = s_detailsAll;
                if (all != 0 && parentOk)
                {
                    // HP is TextBox_16 / 18 inside TextBox_17 (the slash), the rest directly in Status_All.
                    const bool status = std::memcmp(up, "Status_All", 11) == 0
                                        || (std::memcmp(up, "TextBox_17", 11) == 0 && grandOk && std::memcmp(up2, "Status_All", 11) == 0);
                    if (status && std::memcmp(name, "TextBox_", 8) == 0
                        && name[8] >= '0' && name[8] <= '3' && name[9] >= '0' && name[9] <= '9' && name[10] == 0)
                        slot = (name[8] - '0') * 10 + (name[9] - '0');
                    else if (std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "Skill_0", 7) == 0
                             && up[7] >= '0' && up[7] <= '3' && up[8] == 0)
                        slot = 32 + (up[7] - '0');
                    else if (std::memcmp(name, "TextValue_0", 11) == 0 && name[11] >= '0' && name[11] <= '5'
                             && std::memcmp(up, "Chart_All", 10) == 0)
                        slot = 36 + (name[11] - '0');
                    else if ((u32)parent == all && std::memcmp(name, "TextBox_0", 9) == 0 && name[10] == 0)
                    {
                        const float y = *reinterpret_cast<const float *>(pane + 0x64);
                        if (name[9] == '0') slot = y > 50.f ? 42 : 44;
                        else if (name[9] == '2') slot = 43;
                    }
                    else if (std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "Chart_All", 10) == 0)
                        slot = 44;
                    if (slot >= 0 && slot < 32 && slot != 7 && slot != 8 && slot != 9 && (slot < 16 || slot > 29)
                        && !s_detailDebug)
                        slot = -1;     // labels ("Name", "HP"...): the host has its own
                }
                if (slot >= 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 63, MEMPERM_READ))
                    {
                        std::memcpy(s_detailText[slot], (const void *)text, 62);
                        s_detailText[slot][31] = 0;
                        s_detailShown[slot] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && parent[0x46] > 0;
                        s_detailSeen[slot] = s_tick;
                    }
                }
                if (s_detailsHide && all != 0)
                {
                    const u8 *at = pane;
                    for (int depth = 0; depth < 6 && at != nullptr; depth++)
                    {
                        if ((u32)at == all) { pane[0x46] = 0; break; }
                        if (!Process::CheckAddress((u32)at + 0xF, MEMPERM_READ)) break;
                        at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                    }
                }
            }
            {
                const int sell = std::memcmp(name, "TextBox_1a", 11) == 0 ? 0
                               : std::memcmp(name, "TextCounter_01", 15) == 0 ? 1
                               : std::memcmp(name, "TextCounter_02", 15) == 0 ? 2
                               : std::memcmp(name, "TextBox_1b", 11) == 0 ? 3 : -1;
                if (sell >= 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 127, MEMPERM_READ))
                    {
                        std::memcpy(s_sellText[sell], (const void *)text, 126);
                        s_sellText[sell][63] = 0;
                        bool shown = true;
                        const u8 *at = pane;
                        for (int depth = 0; depth < 4 && at != nullptr && shown; depth++)
                        {
                            if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                            shown = (at[PaneFlags] & 1) != 0 && at[0x46] > 0;
                            at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                        }
                        s_sellShown[sell] = shown;
                        s_sellSeen[sell] = s_tick;
                    }
                }
            }
            {
                // The title menu.
                int slot = -1;
                if (parentOk && std::memcmp(up, "Main", 5) == 0)
                {
                    if (std::memcmp(name, "Text_PlayerName", 16) == 0) slot = 0;
                    else if (std::memcmp(name, "Text_PlaceName", 15) == 0) slot = 1;
                    else if (std::memcmp(name, "Text_ZukanNumb", 15) == 0) slot = 2;
                    else if (std::memcmp(name, "Text_Zukan", 11) == 0) slot = 8;
                    else if (std::memcmp(name, "Text_PlayTime", 14) == 0) slot = 9;
                    else if (grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up2, "Button_00", 10) == 0) slot = 6;
                    else if (grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up2, "Button_01", 10) == 0) slot = 7;
                }
                else if (parentOk && std::memcmp(up, "Text_TimeColon", 15) == 0)
                {
                    if (std::memcmp(name, "Text_TimeHour", 14) == 0) slot = 3;
                    else if (std::memcmp(name, "Text_TimeMin", 13) == 0) slot = 4;
                }
                else if (parentOk && std::memcmp(up, "Tag", 4) == 0 && std::memcmp(name, "Text_SelectContinue", 20) == 0)
                    slot = 5;
                if (slot >= 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 2 * TitleChars - 1, MEMPERM_READ))
                    {
                        std::memcpy(s_titleText[slot], (const void *)text, 2 * TitleChars - 2);
                        s_titleText[slot][TitleChars - 1] = 0;
                        s_titleShown[slot] = (pane[PaneFlags] & 1) != 0 && pane[0x46] > 0;
                        s_titleSeen[slot] = s_tick;
                    }
                }
                if (std::memcmp(name, "Cur_Main", 9) == 0)
                {
                    s_titleCursorY = *reinterpret_cast<const float *>(pane + 0x64);
                    s_titleCursorSeen = s_tick;
                }
            }
            if (s_kiseOn)
            {
                // The clothing shop's panes (names from the "panes" dump in a boutique, 6 Dec).
                const float gy = *reinterpret_cast<const float *>(pane + PaneGlobalY);
                const float gx = *reinterpret_cast<const float *>(pane + 0x54);
                auto shownChain = [&](const u8 *at, int depth) {
                    for (int d = 0; d < depth && at != nullptr; d++)
                    {
                        if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                        if (!(at[PaneFlags] & 1) || at[0x46] == 0) return false;
                        at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                    }
                    return true;
                };
                auto slotFor = [&](u32 key) {
                    int free = -1, stale = 0;
                    for (int i = 0; i < KiseSlots; i++)
                    {
                        if (s_kise[i].key == key) return i;
                        const u32 last = std::max(s_kise[i].seen[0], std::max(s_kise[i].seen[1], s_kise[i].seen[2]));
                        if (free < 0 && (s_kise[i].key == 0 || s_tick - last > 3)) free = i;
                        if (last < std::max(s_kise[stale].seen[0], s_kise[stale].seen[1])) stale = i;
                    }
                    const int i = free >= 0 ? free : stale;
                    std::memset(&s_kise[i], 0, sizeof(KiseSlot));
                    s_kise[i].key = key;
                    return i;
                };
                const int field = !(grandOk && std::memcmp(up, "Null_Passive", 13) == 0 && std::memcmp(up2, "Main", 5) == 0) ? -1
                                : std::memcmp(name, "TextBox_00", 11) == 0 ? 0
                                : std::memcmp(name, "TextBox_02", 11) == 0 ? 1
                                : std::memcmp(name, "TextBox_01", 11) == 0 ? 2 : -1;
                if (field >= 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 2 * KiseChars - 1, MEMPERM_READ))
                    {
                        KiseSlot &k = s_kise[slotFor((u32)grand)];
                        std::memcpy(k.text[field], (const void *)text, 2 * KiseChars - 2);
                        k.text[field][KiseChars - 1] = 0;
                        k.shown[field] = shownChain(pane, 4);
                        k.seen[field] = s_tick;
                        if (field == 0)
                        {
                            k.y = gy;
                            k.full = pane[0x46] >= 200;
                        }
                    }
                }
                else if (parentOk && std::memcmp(name, "BoughtMark", 11) == 0 && std::memcmp(up, "Main", 5) == 0)
                {
                    if (shownChain(pane, 2)) s_kise[slotFor((u32)parent)].boughtSeen = s_tick;
                }
                else if (grandOk && std::memcmp(name, "NewIcon", 8) == 0 && std::memcmp(up, "Null_Passive", 13) == 0)
                {
                    if (shownChain(pane, 2)) s_kise[slotFor((u32)grand)].newSeen = s_tick;
                }
                else if (grandOk && std::memcmp(up, "Null_Passive", 13) == 0
                         && (std::memcmp(name, "CheckMark_BG", 13) == 0 || std::memcmp(name, "CheckMark", 10) == 0))
                {
                    if (shownChain(pane, 2))
                    {
                        KiseSlot &k = s_kise[slotFor((u32)grand)];
                        (name[9] == '_' ? k.boxSeen : k.tickSeen) = s_tick;
                    }
                }
                else if (std::memcmp(name, "Cur_Main", 9) == 0 && parentOk && std::memcmp(up, "RootPane", 9) == 0 && gx < 40.f)
                {
                    // The list's cursor (x -3, straight under the root); the Yes / No box has a
                    // Cur_Main of its own (x 97), which put the gold row on the wrong piece.
                    s_kiseCurY = gy;
                    s_kiseCurSeen = s_tick;
                }
                else if (std::memcmp(name, "WearIcon_Color", 15) == 0)
                {
                    // One per tab: the chosen tab sits lower than the others (layout y up).
                    for (int i = 0; i < 12; i++)
                        if (s_tick - s_kiseTabSeen[i] > 3 || std::fabs(s_kiseTabX[i] - gx) < 4.f)
                        {
                            s_kiseTabX[i] = gx;
                            s_kiseTabY[i] = gy;
                            s_kiseTabSeen[i] = s_tick;
                            break;
                        }
                }
                else if (parentOk && std::memcmp(name, "Icon_Slider", 12) == 0 && std::memcmp(up, "Scroll", 7) == 0)
                {
                    s_kiseSliderY = gy;
                    s_kiseBarY = *reinterpret_cast<const float *>(parent + PaneGlobalY);
                    s_kiseBarH = *reinterpret_cast<const float *>(parent + 0x40);
                    s_kiseSliderSeen = shownChain(parent, 1) ? s_tick : 0;
                }
                else if (grandOk && std::memcmp(name, "ErrorMessage", 13) == 0 && std::memcmp(up, "All", 4) == 0
                         && std::memcmp(up2, "RootPane", 9) == 0)
                {
                    // An empty category's sign ("No socks available.").
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 95, MEMPERM_READ) && shownChain(pane, 3))
                    {
                        std::memcpy(s_kiseEmpty, (const void *)text, 94);
                        s_kiseEmpty[47] = 0;
                        s_kiseEmptySeen = s_tick;
                    }
                }
                else if (grandOk && std::memcmp(name, "TextBox_00", 11) == 0 && std::memcmp(up, "All", 4) == 0
                         && std::memcmp(up2, "Message_L10", 12) == 0)
                {
                    // The mirror's key help (Y zoom, L / R turn, up / down move).
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 399, MEMPERM_READ) && shownChain(pane, 4))
                    {
                        std::memcpy(s_kiseHelp, (const void *)text, 398);
                        s_kiseHelp[199] = 0;
                        s_kiseHelpSeen = s_tick;
                    }
                }
                else if (grandOk && std::memcmp(name, "TextBox_00", 11) == 0
                         && ((std::memcmp(up, "All", 4) == 0 && std::memcmp(up2, "Message_L1", 11) == 0)
                             || (std::memcmp(up, "Main", 5) == 0 && (std::memcmp(up2, "Button_Y", 9) == 0 || std::memcmp(up2, "Button_X", 9) == 0))))
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 127, MEMPERM_READ) && shownChain(pane, 4))
                    {
                        if (up2[7] == 'Y' || up2[7] == 'X')
                        {
                            // The pane names and the icons drawn on them cross over: Button_X
                            // carries the Y icon ("Check mirror"), Button_Y the X ("Change clothes").
                            const int b = up2[7] == 'X' ? 0 : 1;
                            s_kiseBtnDim[b] = parent[0x46] < 200;
                            std::memcpy(s_kiseBtn[b], (const void *)text, 46);
                            s_kiseBtn[b][23] = 0;
                            s_kiseBtnSeen[b] = s_tick;
                        }
                        else
                        {
                            std::memcpy(s_kiseMsg, (const void *)text, 126);
                            s_kiseMsg[63] = 0;
                            s_kiseMsgSeen = s_tick;
                        }
                    }
                }
            }
            {
                // The shop: which slot this pane is, if any.
                int slot = -1;
                const bool inList = parentOk && std::memcmp(up, "Null_MainFlame", 15) == 0;
                if (inList && std::memcmp(name, "Text_ItemName_0", 15) == 0 && name[15] >= '0' && name[15] <= '6' && name[16] == 0)
                {
                    slot = name[15] - '0';
                    s_shopRowY[slot] = *reinterpret_cast<const float *>(pane + 0x64);
                }
                else if (inList && std::memcmp(name, "Scroll_00", 10) == 0)
                {
                    s_shopBarH = *reinterpret_cast<const float *>(pane + 0x40);
                    s_shopBarShown = (pane[PaneFlags] & 1) && pane[0x46] > 0;
                    s_shopBarSeen = s_tick;
                }
                else if (parentOk && std::memcmp(up, "Scroll_00", 10) == 0 && std::memcmp(name, "Icon_Slider", 12) == 0)
                    s_shopSliderY = *reinterpret_cast<const float *>(pane + 0x64);
                else if (inList && std::memcmp(name, "Text_ItemPrice_0", 16) == 0 && name[16] >= '0' && name[16] <= '6' && name[17] == 0)
                    slot = 7 + name[16] - '0';
                else if (grandOk && std::memcmp(name, "TextBox_01", 11) == 0 && std::memcmp(up, "TextBox_00", 11) == 0
                         && std::memcmp(up2, "Icon_Wallet", 12) == 0)
                    slot = 14;
                else if (std::memcmp(name, "TextBox_03", 11) == 0 && parentOk && std::memcmp(up, "TextAlpha_01", 13) == 0)
                    slot = 15;
                else if (std::memcmp(name, "Text_Message", 13) == 0 && parentOk && std::memcmp(up, "Window_Message", 15) == 0)
                    slot = 16;
                else if (grandOk && std::memcmp(up, "All", 4) == 0 && std::memcmp(up2, "Plt_Counter", 12) == 0
                         && std::memcmp(name, "TextBox_0", 9) == 0 && (name[9] == '1' || name[9] == '2') && name[10] == 0)
                    slot = 17 + name[9] - '1';
                else if (std::memcmp(name, "Common_Cursor_L", 16) == 0 && parentOk && std::memcmp(up, "Cur_Main", 9) == 0)
                {
                    // The shared arrow: on the shop's list (left half) or on a command list.
                    const float x = *reinterpret_cast<const float *>(pane + 0x54);
                    const float y = *reinterpret_cast<const float *>(pane + 0x64);
                    // ... or on the Pokedex search form (x about -147).
                    if (x < -10.f && x > -60.f && (pane[PaneFlags] & 1))
                    {
                        s_pickCursorY = y;
                        s_pickCursorSeen = s_tick;
                    }
                    if (x < -120.f && x > -170.f && (pane[PaneFlags] & 1))
                    {
                        s_searchCursorY = y;
                        s_searchCursorSeen = s_tick;
                    }
                    if (x < -30.f)
                        s_shopCursorY = y;
                    else if (x > 30.f && (pane[PaneFlags] & 1))
                    {
                        s_cmdCursorY = y;
                        s_cmdCursorSeen = s_tick;
                    }
                }
                if (slot >= 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 2 * ShopChars - 1, MEMPERM_READ))
                    {
                        std::memcpy(s_shopText[slot], (const void *)text, 2 * ShopChars - 2);
                        s_shopText[slot][ShopChars - 1] = 0;
                        // Shown: this pane and its ancestors up to the layout's All have the
                        // visible flag (the counter and description come and go that way).
                        bool shown = true;
                        const u8 *at = pane;
                        for (int depth = 0; depth < 4 && at != nullptr && shown; depth++)
                        {
                            if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                            shown = (at[PaneFlags] & 1) != 0;
                            if (std::memcmp(at + PaneName, "Null_MainFlame", 15) == 0) break;
                            at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                        }
                        s_shopShown[slot] = shown;
                        s_shopSeen[slot] = s_tick;
                    }
                }
                if (s_shopHide)
                {
                    bool hide = std::memcmp(name, "BG_White4x4", 12) == 0 || std::memcmp(name, "Window_IconShadow", 18) == 0
                                || (std::memcmp(name, "Common_Cursor_", 14) == 0 && parentOk && std::memcmp(up, "Cur_Main", 9) == 0);
                    const u8 *at = pane;
                    for (int depth = 0; depth < 5 && at != nullptr && !hide; depth++)
                    {
                        if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                        const char *n = reinterpret_cast<const char *>(at + PaneName);
                        hide = std::memcmp(n, "Null_MainFlame", 15) == 0 || std::memcmp(n, "Icon_Wallet", 12) == 0
                               || std::memcmp(n, "Window_Message", 15) == 0 || std::memcmp(n, "Null_Cur", 9) == 0;
                        at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                    }
                    if (hide)
                        pane[0x46] = 0;
                }
            }
            {
                // Command list labels: TextBox_00 > All > Command_0N > All > RootPane.
                const u8 *cmd = grandOk ? grand : nullptr;
                const bool isCmd = cmd != nullptr && std::memcmp(up, "All", 4) == 0
                                   && std::memcmp(cmd + PaneName, "Command_0", 9) == 0
                                   && cmd[PaneName + 9] >= '0' && cmd[PaneName + 9] <= '7' && cmd[PaneName + 10] == 0;
                if (isCmd && std::memcmp(name, "TextBox_00", 11) == 0)
                {
                    const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                    if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 79, MEMPERM_READ))
                    {
                        const int slot = cmd[PaneName + 9] - '0';
                        std::memcpy(s_cmdText[slot], (const void *)text, 78);
                        s_cmdText[slot][39] = 0;
                        s_cmdY[slot] = *reinterpret_cast<const float *>(cmd + 0x64);
                        s_cmdShown[slot] = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1) && (cmd[PaneFlags] & 1)
                                           && cmd[0x46] > 0 && (*reinterpret_cast<const float *>(cmd + 0x54) != 0.f
                                                                || *reinterpret_cast<const float *>(cmd + 0x64) != 0.f);
                        s_cmdSeen[slot] = s_tick;
                    }
                }
                if (s_choiceHide)
                {
                    bool hide = false;
                    const u8 *at = pane;
                    for (int depth = 0; depth < 4 && at != nullptr && !hide; depth++)
                    {
                        if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                        if (std::memcmp(at + PaneName, "Command_0", 9) == 0 && at[PaneName + 9] >= '0' && at[PaneName + 9] <= '7')
                        {
                            const u8 *all = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                            hide = all != nullptr && Process::CheckAddress((u32)all + PaneName + 23, MEMPERM_READ)
                                   && std::memcmp(all + PaneName, "All", 4) == 0;
                        }
                        at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
                    }
                    // The shared arrow while it points at a command list.
                    if (!hide && s_tick - s_cmdCursorSeen <= 3 && std::memcmp(name, "Common_Cursor_", 14) == 0
                        && parentOk && std::memcmp(up, "Cur_Main", 9) == 0)
                        hide = true;
                    if (hide)
                        pane[0x46] = 0;
                }
            }
            if (parentOk && std::memcmp(name, "TextMsg_02", 11) == 0 && std::memcmp(up, "MoneyWindow", 12) == 0)
            {
                const u32 text = *reinterpret_cast<const u32 *>(pane + TextBoxString);
                if (text != 0 && Process::CheckAddress(text, MEMPERM_READ) && Process::CheckAddress(text + 47, MEMPERM_READ))
                {
                    std::memcpy(s_moneyText, (const void *)text, 46);
                    s_moneyText[23] = 0;
                    s_moneyShown = (pane[PaneFlags] & 1) && (parent[PaneFlags] & 1);
                    s_moneySeen = s_tick;
                }
            }
        }
        if (s_probeWanted && s_probeCount < 3 && std::memcmp(pane + PaneName, "TextBox_0", 9) == 0)
        {
            // Only the message window's (an ancestor named Plt_Msg).
            const u8 *at = pane;
            bool message = false;
            for (int depth = 0; depth < 6 && at != nullptr && !message; depth++)
            {
                if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                message = std::memcmp(at + PaneName, "Plt_Msg", 7) == 0;
                at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
            }
            if (message)
            {
                TextProbe &p = s_probe[s_probeCount];
                std::memcpy(p.name, pane + PaneName, 24);
                p.pane = (u32)pane;
                for (int k = 0; k < 40; k++)
                {
                    const u32 v = *reinterpret_cast<const u32 *>(pane + 0x98 + k * 4);
                    p.words[k] = v;
                    p.has[k] = v >= 0x08000000 && v < 0x40000000 && (v & 1) == 0
                               && Process::CheckAddress(v, MEMPERM_READ) && Process::CheckAddress(v + 47, MEMPERM_READ);
                    if (p.has[k])
                        std::memcpy(p.text[k], (const void *)v, 48);
                }
                s_probeCount = s_probeCount + 1;
            }
        }
        if (const unsigned n = s_hideCount)
        {
            // This pane or an ancestor (children are laid out before their parent returns,
            // so each pane checks its own chain; the layouts are at most a few levels deep).
            const u8 *at = pane;
            bool hide = false;
            for (int depth = 0; depth < 6 && at != nullptr && !hide; depth++)
            {
                if (!Process::CheckAddress((u32)at + PaneName + 23, MEMPERM_READ)) break;
                const char *name = reinterpret_cast<const char *>(at + PaneName);
                for (unsigned i = 0; i < n && !hide; i++)
                {
                    const char *want = s_hide[i];
                    if (want[0] == 0) continue;
                    unsigned k = 0;
                    while (want[k] != 0 && k < 23 && name[k] == want[k]) k++;
                    hide = want[k] == 0 && k > 0;
                }
                at = reinterpret_cast<const u8 *>(*reinterpret_cast<const u32 *>(at + 0xC));
            }
            if (hide)
            {
                pane[0x46] = 0;
                s_hidden = s_hidden + 1;
            }
        }
        if (WidescreenSqueeze() <= 1.0f)
            return;

        const float gx = *reinterpret_cast<const float *>(pane + 0x54);
        const float sx = std::fabs(*reinterpret_cast<const float *>(pane + 0x48));
        const float sy = std::fabs(*reinterpret_cast<const float *>(pane + 0x4C));
        const float width = *reinterpret_cast<const float *>(pane + 0x3C) * sx;
        if (sy > 0.01f * sx || width < 1.0f)
            return;

        const u8 anchor = pane[0x47] & 3;
        const float left = gx - (anchor == 1 ? 0.0f : anchor == 2 ? width : width * 0.5f);
        const float right = left + width;
        const float clippedLeft = left > -200.0f ? left : -200.0f;
        const float clippedRight = right < 200.0f ? right : 200.0f;
        const float inside = clippedRight > clippedLeft ? clippedRight - clippedLeft : 0.0f;
        // Hand check (sx=1, sy=0): inside/W for Totaltime=43/188,
        // Battle_BaseTimer_02=0/76, TexTime_00=3/80, Battle_BaseTimer_01=0/64:
        // all < 30%, so cull (anchor 9 & 3 = left).
        // Battle_Hpgauge_01=86/86, Battle_Hpgauge_02=86/86, TextBox_00=198/370,
        // Gauge_Exp=38/38, IconBall_00=10/10: all >= 30%, so keep.
        if (!(inside < 0.3f * width))
            return;
        pane[0x46] = 0;
        s_culled++;

        if (!s_captureCullNames || s_cullNameCount == 32)
            return;
        for (unsigned i = 0; i < s_cullNameCount; i++)
            if (s_cullNames[i].pane == pane)
                return;
        CulledPane &entry = s_cullNames[s_cullNameCount++];
        entry.pane = pane;
        std::memcpy(entry.name, pane + 0x80, sizeof(entry.name));
        entry.gx = gx;
    }

    void RequestWidescreenCullNames(void)
    {
        s_captureCullNames = false;
        s_cullNameCount = 0;
        s_captureCullNames = true;
    }

    std::string WidescreenFrame(void)
    {
        // Fresh scene/event reads on the plugin thread, never the 15-frame
        // logging cache. Publish only one scalar for the game thread.
        s_tick = s_tick + 1;
        const float requested = GetSettings().fieldFov;
        const bool allowed = s_sceneManager != 0 && requested != 1.0f
            && FieldFovAllowed(ReadPcWorld(s_sceneManager), MapIsOpen());
        s_fieldScale.store(allowed ? requested : 1.0f, std::memory_order_relaxed);
        if (!s_captureCullNames)
            return {};
        s_captureCullNames = false;
        std::string report;
        for (unsigned i = 0; i < s_cullNameCount; i++)
        {
            const CulledPane &entry = s_cullNames[i];
            if (!report.empty())
                report += '\n';
            report += Utils::Format("widescreen: culled %.24s gx=%.7g", entry.name, (double)entry.gx);
        }
        return report;
    }

    bool StartWidescreen(std::string &report)
    {
        const GameInfo *game = DetectGame();
        s_sceneManager = game ? game->offsets.sceneManager : 0;
        s_perspectiveHook.InitializeForMitm(PerspectiveAddress, (u32)FieldPerspectiveHook);
        const HookResult result = s_perspectiveHook.Enable();
        report = Utils::Format("widescreen: perspective hook at %08lX -> %d",
                               PerspectiveAddress, (int)result);
        s_calculateMtxHook.InitializeForMitm(CalculateMtxAddress, (u32)CalculateMtxHook);
        const HookResult cullResult = s_calculateMtxHook.Enable();
        report += Utils::Format("\nwidescreen: pane CalculateMtx hook at %08lX -> %d",
                                CalculateMtxAddress, (int)cullResult);
        report += "\n" + StartBattleWidescreen((u32)PerspectiveHook);
        return result == HookResult::Success && cullResult == HookResult::Success;
    }

    std::string DescribeFieldFov(void)
    {
        return Utils::Format("fov: scale %.7g; published %.7g; rewritten %lu since boot",
            (double)GetSettings().fieldFov, (double)s_fieldScale.load(std::memory_order_relaxed),
            (unsigned long)s_fovRewritten.load(std::memory_order_relaxed));
    }

    std::string SetFieldFov(float scale)
    {
        if (!std::isfinite(scale) || scale < 0.8f || scale > 1.5f)
            return "fov: invalid scale (use 0.8..1.5; 1 = stock)";
        Settings settings = GetSettings();
        settings.fieldFov = scale;
        SetSettings(settings);
        return DescribeFieldFov();
    }

    std::string DescribeWidescreenAspect(void)
    {
        return Utils::Format("widescreen: aspect %.7g; rewritten %lu since boot; culled %lu panes since boot; battle HUD roots %lu fits %lu last %.4f",
                             (double)s_aspect, s_rewritten, s_culled, s_hudRoots, s_hudFits, (double)s_lastHudFit);
    }

    std::string SetWidescreenAspect(float aspect)
    {
        const float halfWidth = aspect == 0.0f ? 200.0f : 200.0f * (aspect / (400.0f / 240.0f));
        if (!std::isfinite(aspect) || aspect < 0.0f || !std::isfinite(halfWidth) || halfWidth <= 0.0f)
            return "widescreen: invalid aspect";
        if (aspect <= 400.0f / 240.0f)
            ClearGamePaneScaleX();
        s_aspect = aspect;
        const std::string status = aspect == 0.0f ? "widescreen: off"
            : Utils::Format("widescreen: aspect %.7g", (double)aspect);
        return status + "\n" + PatchLayoutTemplates(halfWidth);
    }
}
