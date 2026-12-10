#include "Lang.hpp"
#include "Fps60.hpp"
#include "Screens/Dialogue.hpp"
#include "Screens/FestivalPlaza.hpp"
#include "Screens/BattleTree.hpp"
#include "Outlines.hpp"
#include "UI/Record.hpp"
#include "UI/Assets.hpp"
#include "UI/GameAssets.hpp"
#include <algorithm>
#include <3ds.h>
#include <CTRPluginFramework.hpp>

#include "Game.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "Actions.hpp"
#include "AutoPanel.hpp"
#include "Battle.hpp"
#include "Box.hpp"
#include "Buttons.hpp"
#include "Controller.hpp"
#include "Cursor.hpp"
#include "InputCapture.hpp"
#include "Panel.hpp"
#include "PhotoMode.hpp"
#include "Party.hpp"
#include "PcAnywhere.hpp"
#include "Screens/Options.hpp"
#include "QuickSave.hpp"
#include "UI/LayerGpu.hpp"
#include "UI/GpuQuad.hpp"
#include "Scene.hpp"
#include "Screens/BattleScreen.hpp"
#include "Screens/Keyboard.hpp"
#include "Screens/Pokedex.hpp"
#include "Screens/SubScreens.hpp"
#include "Screens/MoveLearn.hpp"
#include "Screens/Bag.hpp"
#include "Screens/Map.hpp"
#include "Screens/PartyScreen.hpp"
#include "Screens/RotomPrompt.hpp"
#include "Screens/Boxes.hpp"
#include "Screens/XMenu.hpp"
#include "Screens/XMenuGrid.hpp"
#include "Screens/ThemeScreen.hpp"
#include "UI/Assets.hpp"
#include "UI/ScreenBuffer.hpp"
#include "Settings.hpp"
#include "ShinyOdds.hpp"
#include "SettingsFile.hpp"
#include "Shot.hpp"
#include "UI/Device.hpp"
#include "Where.hpp"
#include "Widescreen.hpp"
#include "BattleWidescreen.hpp"
#include "SidePanels.hpp"
#include "FastText.hpp"

namespace CTRPluginFramework
{
    static const OneScreen::GameInfo *s_game = nullptr;
    static char s_editName[16];   // the `partyedit` debug command's name argument
    // Test: `slowmo MS` holds the game MS milliseconds on every top-screen frame, so frame shots
    // taken a second apart land on consecutive frames (`slowmo 0` ends it).
    static volatile u32 s_slowMs = 0;
    static bool SlowmoOnScreen(const Screen &screen)
    {
        if (screen.IsTop && s_slowMs != 0)
            svcSleepThread((s64)s_slowMs * 1000000LL);
        return false;
    }

    static const char *LogPath = "/usum-onescreen.log";
    static const char *PrevLogPath = "/usum-onescreen.prev.log";
    static const char *SettingsPath = "/usum-onescreen.ini";
    static const char *QuickResetPath = "/usum-quickreset.txt";   // see TitleScreenQuickReset

    // Runs before the game starts. Keep it short: nothing else is set up yet.
    void PatchProcess(FwkSettings &settings)
    {
        s_game = OneScreen::DetectGame();
    }

    // Runs when the game is closing.
    void OnProcessExit(void)
    {
        OneScreen::PhotoModeRequest(false);
    }

    // usum-onescreen.log at the SD card root is rewritten each boot, so a test
    // run can be checked without watching the screen.
    // Time spent on the SD card (the "loop" command): log writes and command checks.
    static volatile u64 s_logTicks = 0, s_pollTicks = 0;
    static volatile u32 s_logWrites = 0, s_polls = 0;

    // Every file-system call stalls the whole game in the emulator (a log line took ~33 ms:
    // a dropped frame each time a menu opened). Lines are kept in memory and written in one
    // go: every half second while the test harness is talking to the plugin (and for the
    // first two minutes), otherwise only once 24 KB have gathered.
    static Mutex s_logLock;
    static std::string s_logBuffer;
    static volatile u32 s_logPasses = 0;          // plugin passes (see PanelEntry)
    static u32 s_harnessUntil = 7200, s_lastFlush = 0;
    static volatile bool s_logPending = false;
    static volatile u32 s_logSince = 0, s_logLast = 0;   // passes: first and last unwritten line
    static const size_t LogKeep = 24 * 1024;

    static void FlushLog(void)
    {
        s_logLock.Lock();
        std::string text;
        text.swap(s_logBuffer);
        s_logPending = false;
        s_logLock.Unlock();
        if (text.empty())
            return;
        const u64 t0 = svcGetSystemTick();
        File file;
        if (File::Open(file, LogPath, File::WRITE | File::CREATE | File::APPEND) == File::SUCCESS)
        {
            file.Write(text.data(), text.size());
            file.Close();
        }
        s_logTicks = s_logTicks + (svcGetSystemTick() - t0);
        s_logWrites = s_logWrites + 1;
        s_lastFlush = s_logPasses;
    }

    static void WriteLog(const std::string &line, bool truncate)
    {
        if (truncate)
        {
            // The last session's log is kept as usum-onescreen.prev.log: a tester who restarts
            // after a bug still has it (a Festival Plaza report lost its log to a restart, beta.8).
            static bool s_rotated = false;
            if (!s_rotated)
            {
                s_rotated = true;
                if (File::Exists(LogPath) == 1)
                {
                    File::Remove(PrevLogPath);
                    File::Rename(LogPath, PrevLogPath);
                }
            }
            s_logLock.Lock();
            s_logBuffer.clear();
            s_logPending = false;
            s_logLock.Unlock();
            File file;
            if (File::Open(file, LogPath, File::WRITE | File::CREATE | File::SYNC | File::TRUNCATE) == File::SUCCESS)
            {
                file.WriteLine(line);
                file.Close();
            }
            return;
        }
        s_logLock.Lock();
        if (s_logBuffer.empty())
            s_logSince = s_logPasses;
        s_logLast = s_logPasses;
        s_logBuffer += line;
        s_logBuffer += '\n';
        s_logPending = true;
        const bool full = s_logBuffer.size() >= LogKeep;
        s_logLock.Unlock();
        if (full)
            FlushLog();
    }

    // Once per plugin pass.
    static void LogPass(void)
    {
        s_logPasses = s_logPasses + 1;
        if (s_logPasses < s_harnessUntil && s_logPasses - s_lastFlush >= 30)
            FlushLog();
        // Without the harness lines waited for 24 KB, so a tester's log could miss the minutes
        // before a bug. Now they are written once logging has been quiet for 2 s and the oldest
        // has waited 10 s (each write stalls the game ~33 ms, so not while the field runs at
        // 60 fps unless a line has waited a minute).
        else if (s_logPending && s_logPasses - s_logLast >= 120 && s_logPasses - s_logSince >= 600
                 && (!OneScreen::Fps60Active() || s_logPasses - s_logSince >= 3600))
            FlushLog();
    }

    // Reads /usum-onescreen.ini (writing the commented default if it is
    // missing) and makes it the settings in use. Problems go to the log; a
    // file that can't be read leaves the defaults.
    static void LoadSettings(void)
    {
        std::string text;
        if (File::Exists(SettingsPath) != 1)
        {
            text = OneScreen::DefaultSettingsText();
            // A lighter phone (the app leaves /stars-light-device on the SD card for a GPU below the
            // Thor's class): the game's own 30 fps by default, since the 60 fps overworld doubles the
            // game's work and mid-range phones ran it slowly (owner, 4 Dec). A file the player has
            // already keeps their choice.
            if (File::Exists("/stars-light-device") == 1)
            {
                text = OneScreen::SetIniValue(text, "display", "fps60", "off");
                WriteLog("settings: lighter device, fps60 off by default", false);
            }
            File file;
            if (File::Open(file, SettingsPath, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC) == File::SUCCESS)
            {
                file.Write(text.data(), text.size());
                file.Close();
                WriteLog(Utils::Format("settings: wrote defaults to %s", SettingsPath), false);
            }
            else
                WriteLog(Utils::Format("settings: can't write %s, using defaults", SettingsPath), false);
        }
        else
        {
            File file;
            if (File::Open(file, SettingsPath, File::READ) == File::SUCCESS)
            {
                text.resize(file.GetSize());
                if (!text.empty())
                    file.Read(&text[0], text.size());
                file.Close();
            }
            else
                WriteLog(Utils::Format("settings: can't open %s, using defaults", SettingsPath), false);
            // A file from beta.4-6 still holding their default Rotom (vector): the game's art,
            // beta.7's default, as a fresh file has (tester, beta.9 on PC). Once; Options keeps a
            // later choice.
            if (OneScreen::MigrateOldRotomDefault(text))
            {
                File out;
                if (File::Open(out, SettingsPath, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC) == File::SUCCESS)
                {
                    out.Write(text.data(), text.size());
                    out.Close();
                }
                WriteLog("settings: the old default Rotom (vector) is now the game's art (rotom_style = game)", false);
            }
            // The 30 fps fix for lighter phones installed over an older build (owner, 5 Dec): their
            // file was written before lighter phones started at 30, so it still says 60 (testers on
            // a Helio G200 and a Dimensity 8300 ran at half speed). Once, on such a phone, the
            // overworld goes to the game's own 30; turning fps60 back on afterwards is kept.
            if (!text.empty() && File::Exists("/stars-light-device") == 1 && File::Exists("/stars-light-fps30") != 1)
            {
                std::vector<std::string> probe;
                if (OneScreen::ParseSettings(text, probe).fps60)
                {
                    text = OneScreen::SetIniValue(text, "display", "fps60", "off");
                    File out;
                    if (File::Open(out, SettingsPath, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC) == File::SUCCESS)
                    {
                        out.Write(text.data(), text.size());
                        out.Close();
                    }
                    WriteLog("settings: lighter device, fps60 switched off once (30 fps overworld)", false);
                }
                File mark;
                if (File::Open(mark, "/stars-light-fps30", File::WRITE | File::CREATE | File::TRUNCATE) == File::SUCCESS)
                    mark.Close();
            }
        }

        std::vector<std::string> warnings;
        const OneScreen::Settings settings = OneScreen::ParseSettings(text, warnings);
        for (const std::string &w : warnings)
            WriteLog(Utils::Format("settings: %s %s", SettingsPath + 1, w.c_str()), false);
        OneScreen::SetSettings(settings);
        OneScreen::ButtonsSetPhotoCombo(settings.photoKey);
        OneScreen::AutoPanelSetEnabled(settings.autoPanel);
        OneScreen::Lang::SetOverride(settings.language);
        WriteLog("settings: " + OneScreen::DescribeSettings(settings), false);
        WriteLog(OneScreen::SetWidescreenAspect(settings.aspect), false);
        WriteLog(OneScreen::SetModelOutlines(settings.outlines), false);
        OneScreen::BattleScreenSetLayout(settings.battleLayout);
        // Debug: /usum-textwatch.txt (a word) turns the text watch on from boot, for text shown
        // only once before the harness can talk to the plugin (the language screen).
        {
            File watch;
            if (File::Open(watch, "/usum-textwatch.txt", File::READ) == File::SUCCESS)
            {
                static std::string word;
                word.resize(std::min<u64>(watch.GetSize(), 23));
                if (!word.empty()) watch.Read(&word[0], word.size());
                watch.Close();
                while (!word.empty() && (word.back() == '\n' || word.back() == '\r')) word.pop_back();
                OneScreen::SetTextWatch(true, word.empty() ? nullptr : word.c_str());
                WriteLog("textwatch: on from boot, word '" + word + "'", false);
            }
        }
        WriteLog(OneScreen::ApplyFastTextSettings(s_game->offsets.sceneManager), false);
    }

    // Sets `key = value` in [section] of /usum-onescreen.ini (SetIniValue:
    // every other line and comment is kept) and writes the file back. A
    // missing file starts from the commented defaults. Logs the result;
    // `text` is the file as written, for the caller to check.
    static bool SaveSetting(const std::string &section, const std::string &key, const std::string &value,
                            std::string &text)
    {
        const std::string what = "[" + section + "] " + key + " = " + value;
        text.clear();
        if (File::Exists(SettingsPath) == 1)
        {
            File file;
            if (File::Open(file, SettingsPath, File::READ) != File::SUCCESS)
            {
                WriteLog(Utils::Format("settings: can't open %s, %s not saved", SettingsPath, what.c_str()), false);
                return false;
            }
            text.resize(file.GetSize());
            const int read = text.empty() ? (int)File::SUCCESS : file.Read(&text[0], text.size());
            file.Close();
            if (read != File::SUCCESS)
            {
                WriteLog(Utils::Format("settings: can't read %s (%d), %s not saved", SettingsPath, read, what.c_str()),
                         false);
                return false;
            }
        }
        else
            text = OneScreen::DefaultSettingsText();

        text = OneScreen::SetIniValue(text, section, key, value);

        File file;
        if (File::Open(file, SettingsPath, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC) != File::SUCCESS)
        {
            WriteLog(Utils::Format("settings: can't write %s, %s not saved", SettingsPath, what.c_str()), false);
            return false;
        }
        const int written = file.Write(text.data(), text.size());
        file.Close();
        if (written != File::SUCCESS)
        {
            WriteLog(Utils::Format("settings: write to %s failed (%d), %s may not be saved", SettingsPath, written,
                                   what.c_str()),
                     false);
            return false;
        }
        WriteLog("settings: saved " + what, false);
        return true;
    }

    // Menu entry and `battlelayout NAME`: shows `layout` now, keeps it in
    // the settings in use (View settings) and saves it to the file.
    static void SetBattleLayout(OneScreen::BattleLayout layout, const char *source)
    {
        OneScreen::BattleScreenSetLayout(layout);
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.battleLayout = layout;
        OneScreen::SetSettings(settings);
        WriteLog(Utils::Format("battle layout: %s (%s)", OneScreen::BattleLayoutName(layout), source), false);

        std::string text;
        if (!SaveSetting("battle", "layout", OneScreen::BattleLayoutName(layout), text))
            return;
        // A second `layout` line later in the file would win at the next boot.
        std::vector<std::string> warnings;
        if (OneScreen::ParseSettings(text, warnings).battleLayout != layout)
            WriteLog(Utils::Format("settings: another layout line in %s overrides it at the next boot; "
                                   "remove the extra one", SettingsPath + 1),
                     false);
    }

    // Menu entry "Party bar": menu -> always -> off, kept in the settings in use and saved.
    static void SetPartyBar(OneScreen::PartyBarMode mode)
    {
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.partyBar = mode;
        OneScreen::SetSettings(settings);
        WriteLog(std::string("party bar: ") + OneScreen::PartyBarName(mode), false);
        std::string text;
        SaveSetting("battle", "party_bar", OneScreen::PartyBarName(mode), text);
    }

    // Menu entry "Battle size": medium <-> small, kept in the settings in use and saved.
    static void SetBattleSize(OneScreen::BattleSize size)
    {
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.battleSize = size;
        OneScreen::SetSettings(settings);
        const char *name = OneScreen::BattleSizeName(size);
        WriteLog(std::string("battle size: ") + name, false);
        std::string text;
        SaveSetting("battle", "battle_size", name, text);
    }

    static void OptionsBattleSize(OneScreen::BattleSize size) { SetBattleSize(size); }
    // X menu > Options > Menu Size: kept in the settings in use and saved.
    static void OptionsMenuSize(OneScreen::MenuSize size)
    {
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.menuSize = size;
        OneScreen::SetSettings(settings);
        const char *name = OneScreen::MenuSizeName(size);
        WriteLog(std::string("menu size: ") + name, false);
        std::string text;
        SaveSetting("display", "menu_size", name, text);
    }
    // X menu > Options > Rotom: the pop-up's vector or pixel art, kept and saved.
    static void OptionsRotomStyle(int style)
    {
        static const char *const names[3] = { "game", "vector", "pixel" };
        if (style < 0 || style > 2) style = 0;
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.rotomStyle = (u8)style;
        OneScreen::SetSettings(settings);
        WriteLog(std::string("rotom style: ") + names[style], false);
        std::string text;
        SaveSetting("display", "rotom_style", names[style], text);
    }
    // X menu > Options > the shiny looks (Crystal Onix & Steelix, White Gengar, Blue Dragonite):
    // each on or off, kept and saved.
    static void OptionsShinyLook(int look, bool on)
    {
        static const char *const keys[5] = { "crystal_onix", "white_gengar", "blue_dragonite", "purple_garchomp",
                                             "lavender_slowpoke" };
        if (look < 0 || look > 4) return;
        OneScreen::Settings settings = OneScreen::GetSettings();
        (look == 0 ? settings.crystalOnix : look == 1 ? settings.whiteGengar : look == 2 ? settings.blueDragonite
         : look == 3 ? settings.purpleGarchomp : settings.lavenderSlowpoke) = on;
        OneScreen::SetSettings(settings);
        OneScreen::UI::Record::SetShinyLooks(settings.crystalOnix, settings.whiteGengar, settings.blueDragonite,
                                             settings.purpleGarchomp, settings.lavenderSlowpoke);
        WriteLog(std::string(keys[look]) + ": " + (on ? "on" : "off"), false);
        std::string text;
        SaveSetting("display", keys[look], on ? "on" : "off", text);
    }
    // X menu > Options > Screen Shape (only where the host follows [display] aspect): saved as
    // aspect = 16:9 or 21:9. The host sees the ini change within a second, sizes the picture and
    // sends the screen's exact shape, which widens the camera and the 2D layout.
    static void OptionsScreenShape(bool fill)
    {
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.aspect = fill ? 21.0f / 9.0f : 16.0f / 9.0f;
        OneScreen::SetSettings(settings);
        WriteLog(std::string("screen shape: ") + (fill ? "fill (aspect 21:9)" : "16:9"), false);
        std::string text;
        SaveSetting("display", "aspect", fill ? "21:9" : "16:9", text);
    }
    static struct InstallOptionsHandler
    {
        InstallOptionsHandler()
        {
            OneScreen::g_optionsSetBattleSize = OptionsBattleSize;
            OneScreen::g_optionsSetMenuSize = OptionsMenuSize;
            OneScreen::g_optionsSetRotomStyle = OptionsRotomStyle;
            OneScreen::g_optionsSetShinyLook = OptionsShinyLook;
            OneScreen::g_optionsSetScreenShape = OptionsScreenShape;
        }
    } s_installOptionsHandler;

    static void SaveSpeedSetting(const std::string &key, const std::string &value)
    {
        std::string text;
        if (!SaveSetting("speed", key, value, text)) return;
        std::vector<std::string> warnings;
        const auto saved = OneScreen::ParseSettings(text, warnings);
        const auto &current = OneScreen::GetSettings();
        const bool matches = key == "instant_text" ? saved.instantText == current.instantText
            : key == "battle_messages" ? saved.battleMessages == current.battleMessages
            : saved.battleBars == current.battleBars;
        if (!matches)
            WriteLog("settings: another " + key + " line overrides it at next boot; remove the extra one", false);
    }

    static void SetInstantText(bool enabled)
    {
        auto settings = OneScreen::GetSettings();
        settings.instantText = enabled;
        OneScreen::SetSettings(settings);
        WriteLog(OneScreen::ApplyFastTextSettings(s_game->offsets.sceneManager), false);
        SaveSpeedSetting("instant_text", enabled ? "on" : "off");
    }

    static void SetBattleSpeed(OneScreen::BattleSpeed speed)
    {
        auto settings = OneScreen::GetSettings();
        settings.battleMessages = settings.battleBars = speed;
        OneScreen::SetSettings(settings);
        WriteLog(OneScreen::ApplyFastTextSettings(s_game->offsets.sceneManager), false);
        WriteLog(std::string("battle speed: ") + OneScreen::BattleSpeedName(speed), false);
        SaveSpeedSetting("battle_messages", OneScreen::BattleSpeedName(speed));
        SaveSpeedSetting("battle_bars", OneScreen::BattleSpeedName(speed));
    }

    // Test commands, one per line, in /usum-cmd.txt on the SD card. The file is
    // removed once read, and each command plus the resulting state is logged:
    //   move X Y | touch on | touch off | tap FRAMES | mode off|panel|full | status
    //   press KEY [FRAMES] | hold KEY | release KEY   (KEY: a b x y l r start select up down left right)
    //     (default 3 frames: menus start key repeat by 8, so one press moved two steps)
    //   stick X Y [FRAMES]   (circle pad, up is +Y, ~156 full tilt; default 30 frames)
    //   snap NAME   (dump global data to /usum-snap-NAME.bin)
    //   peek ADDR [COUNT]   (log COUNT words at hex ADDR, default 4)
    //   poke ADDR VALUE | pokef ADDR FLOAT   (write data memory; hex ADDR/VALUE, decimal FLOAT)
    //   vtscan NAME   (global -> object -> vtable scan to /usum-vt-NAME.bin)
    //   scene   (log the current scene's module name)
    //   panels [off|battle|field|both] (optional party strips)
    //   fov SCALE|status    (idle overworld fovy multiplier, 0.8..1.5)
    //   aspect [VALUE|off]   (inspect / set perspective aspect; docs/WIDESCREEN.md)
    //   cullnames            (log culled pane names for the next frame, max 32)
    //   battle   (log the battle state, docs/RE1-battle.md; also logged on change)
    //   where   (log the zone, position and facing, docs/RE4-map.md)
    //   party | bag   (log the party / the bag pockets, docs/RE3-party-bag.md)
    //   box [N]   (log PC box N, default the one on screen, and the Box screen, docs/RE6-boxes.md)
    //   memmap | dump ADDR SIZE NAME   (readable blocks; raw memory to /usum-dump-NAME.bin)
    //   auto on | auto off   (panel follows the scene, or stays as set)
    //   perf on | perf off | perf   (panel and uidemo timing; perf logs and restarts the window)
    //   uidemo off|on|shade|direct | uifont   (UI layer test menu; system font info)
    //   capture on|off [KEY|stick|touch ...]   (hide input from the game as a plugin
    //     menu would; on adds, off removes; no list = everything)
    //   action NAME | action status | action cancel | action list   (drive the bottom
    //     screen: open-pokedex, open-party, open-bag, battle-run, close; Actions.hpp)
    //   battleui on | battleui off | battleui   (native battle menu on the top screen,
    //     Screens/BattleScreen.hpp; on by default)
    //   fasttext [on|off] | battlespeed normal|fast|instant (apply and save [speed])
    //   battlelayout | battlelayout classic|bar|rail   (log / set the battle menu's look;
    //     setting it also saves [battle] layout to /usum-onescreen.ini)
    //   xmenu on|off|status | xmenu select NAME | xmenu open NAME   (native X menu,
    //     Screens/XMenu.hpp; NAME as in XMenuGrid.cpp: pokemon, pokedex, ..., map, save)
    //   keyboard on|off|status|read   (native keyboard, Screens/Keyboard.hpp; read
    //     looks for the game's keyboard now and logs its text)
    //   pokedex on|off|status|rows   (native Pokedex, Screens/Pokedex.hpp; rows logs
    //     the seen entries of each dex)
    //   screens on|off|status   (native Options, Trainer Passport, Battle Video;
    //     Screens/SubScreens.hpp)
    //   bagui on|off|status|read | bagui select N   (native Bag, Screens/Bag.hpp;
    //     read logs what the plugin reads of the game's Bag; select moves the list cursor)
    //   map on|off|open|close|status   (native top-screen map, Screens/Map.hpp)
    //   rotom on|off|status|read|select N|answer [N]|talk|next   (Rotom's field prompts, Screens/RotomPrompt.hpp)
    //   partyui on|off|status   (native Party screen and summary, Screens/PartyScreen.hpp)
    //   pc | pc status   (open the PC boxes from the field, PcAnywhere.hpp;
    //     logs pc: opened / pc: refused (reason))
    //   boxes on|off|status|details|pick|drop|prev|next   (native PC boxes, Screens/Boxes.hpp;
    //     pick/drop/prev/next as A / L / R)
    //   uitheme on|off|load|status|page N|select N   (USUM theme demo with the game's own
    //     font and icons, Screens/ThemeScreen.hpp)
    static const char *CommandPath = "/usum-cmd.txt";

    // Global data + bss of USUM v1.2 (from the exheader): 0x669000 .. 0x6D5F44.
    static const u32 SnapStart = 0x00669000;
    static const u32 SnapEnd   = 0x006D6000;

    // Writes the game's global data to /usum-snap-NAME.bin for offline diffing.
    static void WriteSnapshot(const std::string &name)
    {
        File file;
        const std::string path = "/usum-snap-" + name + ".bin";
        if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE) != File::SUCCESS)
            return;
        file.Write((const void *)SnapStart, SnapEnd - SnapStart);
        file.Close();
    }

    static bool IsHeapPointer(u32 v)
    {
        return (v >= 0x08000000 && v < 0x10000000) || (v >= 0x30000000 && v < 0x40000000);
    }

    static bool IsVtable(u32 v)
    {
        return v >= 0x005BC000 && v < 0x00669000 && (v & 3) == 0;
    }

    // For every global word that points into the heap, looks at the first 64
    // words of that object; for each of those that points to another heap
    // object whose first word is a rodata address (a vtable), records
    // (global, offset, vtable). Written to /usum-vt-NAME.bin as u32 triples.
    static void WriteVtableScan(const std::string &name)
    {
        std::vector<u32> records;
        for (u32 g = SnapStart; g < SnapEnd; g += 4)
        {
            const u32 p = *(const u32 *)g;
            if (!IsHeapPointer(p) || (p & 3) != 0)
                continue;
            if (!Process::CheckAddress(p, MEMPERM_READ) || !Process::CheckAddress(p + 0xFC, MEMPERM_READ))
                continue;
            for (u32 off = 0; off < 0x100; off += 4)
            {
                const u32 q = *(const u32 *)(p + off);
                if (!IsHeapPointer(q) || (q & 3) != 0)
                    continue;
                u32 vt = 0;
                if (!Process::Read32(q, vt) || !IsVtable(vt))
                    continue;
                records.push_back(g);
                records.push_back(off);
                records.push_back(vt);
            }
        }

        File file;
        const std::string path = "/usum-vt-" + name + ".bin";
        if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE) != File::SUCCESS)
            return;
        file.Write(records.data(), records.size() * 4);
        file.Close();
        WriteLog(Utils::Format("vtscan %s: %u records", name.c_str(), records.size() / 3), false);
    }

    // "capture on|off [KEY|stick|touch ...]": parses the list into a request
    // word (InputCapture.hpp); false on an unknown name.
    static bool RunCapture(const std::string &args, bool on)
    {
        u32 mask = 0;
        size_t start = 0;
        while (start < args.size())
        {
            size_t end = args.find(' ', start);
            if (end == std::string::npos)
                end = args.size();
            const std::string name = args.substr(start, end - start);
            start = end + 1;
            if (name.empty())
                continue;
            const u32 key = name == "stick" ? OneScreen::CaptureStickBits
                          : name == "touch" ? OneScreen::CaptureTouchBit
                          : OneScreen::ButtonFromName(name);
            if (key == 0)
                return false;
            mask |= key;
        }
        if (mask == 0)
            mask = ~0u;

        const u32 current = OneScreen::InputCaptureRequest();
        const u32 next = on ? (current | mask) : (current & ~mask);
        OneScreen::InputCaptureBegin(next, (next & OneScreen::CaptureStickBits) != 0,
                                     (next & OneScreen::CaptureTouchBit) != 0);
        return true;
    }

    // Profiling (the "prof" command; owner, 5 Dec: performance on mid-range phones): emulated time
    // between checkpoints in PanelEntryBody, per checkpoint label (the time since the previous one).
    static const int ProfMax = 64;
    static const char *s_profName[ProfMax];
    static u64 s_profTicks[ProfMax];
    static int s_profN = 0;
    static u64 s_profLast = 0;
    static u32 s_profPasses = 0;
    static bool s_profOn = false;     // "prof on": checkpoints cost a system call each, so off in play
    static void ProfStart(void)
    {
        OneScreen::g_framePass = OneScreen::g_framePass + 1;
        if (!s_profOn) return;
        s_profLast = svcGetSystemTick();
        s_profPasses++;
    }
    static void ProfMark(const char *name)
    {
        if (!s_profOn) return;
        const u64 now = svcGetSystemTick();
        int i = 0;
        while (i < s_profN && s_profName[i] != name) i++;
        if (i == s_profN && s_profN < ProfMax) s_profName[s_profN++] = name;
        if (i < s_profN) s_profTicks[i] += now - s_profLast;
        s_profLast = now;
    }
    // Loop timing (the "loop" command): passes of PanelEntry and how long each takes.
    static volatile u32 s_loopPasses = 0, s_slow20 = 0, s_slow50 = 0;
    static volatile u64 s_loopTicks = 0, s_loopMaxTicks = 0;

    // The Stars menu's entries (InitMenu); their names are kept by RefreshMenuNames.
    static MenuEntry *s_autoEntry = nullptr;
    static MenuEntry *s_layoutEntry = nullptr;
    static MenuEntry *s_partyBarEntry = nullptr;
    static MenuEntry *s_battleSizeEntry = nullptr;
    static MenuEntry *s_textEntry = nullptr;
    static MenuEntry *s_speedEntry = nullptr;

    static MenuEntry *s_shinyEntry = nullptr;
    static MenuEntry *s_quickEntry = nullptr;
    static MenuEntry *s_bottomEntry = nullptr;
    static MenuEntry *s_panelEntry = nullptr, *s_resetNowEntry = nullptr, *s_pcEntry = nullptr, *s_photoEntry = nullptr,
                     *s_saveEntry = nullptr, *s_viewEntry = nullptr, *s_reloadEntry = nullptr;
    static void RefreshMenuNames(void);

    static void RunCommand(const std::string &line)
    {
        if (line == "photo on" || line == "photo off" || line == "photo status")
        {
            if (line != "photo status") OneScreen::PhotoModeRequest(line == "photo on");
            WriteLog(OneScreen::PhotoModeStatus(), false);
            return;
        }
        if (OneScreen::PhotoModeActive())
        {
            WriteLog("cmd: refused while photo mode is active: " + line, false);
            return;
        }
        unsigned a = 0, b = 0;
        char word[16] = {};
        int fields = 0;

        if ((fields = std::sscanf(line.c_str(), "press %15s %u", word, &a)) >= 1
            && OneScreen::ButtonFromName(word) != 0)
            OneScreen::ButtonsPress(OneScreen::ButtonFromName(word), fields == 2 ? a : 3);
        else if ((fields = std::sscanf(line.c_str(), "rpress %15s %u %u", word, &a, &b)) == 3
                 && OneScreen::ButtonFromName(word) != 0)
            OneScreen::ButtonsRealPress(OneScreen::ButtonFromName(word), a, b);
        else if (line == "padfix on" || line == "padfix off")
            OneScreen::ButtonsDeferSet(line == "padfix on");
        else if (line == "padlog")
            WriteLog(OneScreen::ButtonsPadLog(), false);
        else if (std::sscanf(line.c_str(), "hold %15s", word) == 1 && OneScreen::ButtonFromName(word) != 0)
            OneScreen::ButtonsPress(OneScreen::ButtonFromName(word), 0);
        else if (std::sscanf(line.c_str(), "release %15s", word) == 1 && OneScreen::ButtonFromName(word) != 0)
            OneScreen::ButtonsRelease(OneScreen::ButtonFromName(word));
        else if (std::sscanf(line.c_str(), "snap %15s", word) == 1)
            WriteSnapshot(word);
        else if (std::sscanf(line.c_str(), "vtscan %15s", word) == 1)
            WriteVtableScan(word);
        else if (line == "battle")
        {
            const OneScreen::BattleState state = OneScreen::ReadBattle(s_game->offsets.sceneManager);
            std::string out = OneScreen::DescribeBattle(state);
            // For the soak: a wild shiny that turns up by chance is caught, not fought.
            if (state.valid && state.opponent.pokemonParam != 0)
            {
                const OneScreen::Pk7 foe = OneScreen::ReadPokemonParam(state.opponent.pokemonParam);
                if (foe.form != OneScreen::Pk7Form::Invalid && foe.species == state.opponent.species)
                    out += Utils::Format("\n  foe shiny %u", foe.shiny ? 1u : 0u);
            }
            // Each client's party (0 and 2 are the player's side, 1 and 3 the foes'; 2 and 3
            // only have Pokémon in Multi battles and Battle Royals).
            if (state.valid)
                for (u32 c = 0; c < 4; c++)
                {
                    out += Utils::Format("\n  client %lu count %u:", c, (unsigned)state.partyCount[c]);
                    for (u32 r = 0; r < 6 && r < state.partyCount[c]; r++)
                        out += Utils::Format(" %u(%u/%u)", (unsigned)state.clients[c][r].species,
                                             (unsigned)state.clients[c][r].hp, (unsigned)state.clients[c][r].maxHp);
                }
            // Every foe record with a Pokémon (an SOS battle has two at once, and the ally
            // record changes as allies come): its identity (PID), HP, moves and whether it is
            // shiny, from its own data ("shiny ?" when that could not be read or checked).
            // The game's target list puts record 1 first: "target" is its index there.
            if (state.valid)
                for (u32 r = 0; r < 6; r++)
                {
                    const OneScreen::BattleMon &m = state.clients[1][r];
                    if (m.address == 0 || m.species == 0)
                        continue;
                    const OneScreen::Pk7 pk = m.pokemonParam ? OneScreen::ReadPokemonParam(m.pokemonParam) : OneScreen::Pk7();
                    const bool known = pk.form != OneScreen::Pk7Form::Invalid && pk.species == m.species;
                    out += Utils::Format("\n  foe rec %lu target %d sp %u L%u hp %u/%u shiny %s pid %08lX param %08lX moves",
                                         r, r == 1 ? 0 : r == 0 ? 1 : -1, (unsigned)m.species, (unsigned)m.level,
                                         (unsigned)m.hp, (unsigned)m.maxHp, known ? (pk.shiny ? "1" : "0") : "?",
                                         known ? pk.personality : 0ul, m.pokemonParam);
                    for (int k = 0; k < 4; k++)
                        if (m.moves[k] != 0)
                            out += Utils::Format(" %u:%u/%u", (unsigned)m.moves[k], (unsigned)m.pp[k], (unsigned)m.maxPp[k]);
                }
            WriteLog(out, false);
        }
        else if (line == "picker")
        {
            std::string title;
            std::vector<OneScreen::DexPickerRow> rows;
            int cursor = -1;
            const bool up = OneScreen::DexPicker(title, rows, cursor);
            std::string out = Utils::Format("picker: %s \"%s\" cursor %d slider %.1f:", up ? "up" : "none", title.c_str(),
                                            cursor, (double)OneScreen::DexPickerSlider());
            for (const auto &r : rows)
                out += Utils::Format(" [%s y%.0f a%u%s]", r.text.c_str(), (double)r.y, (unsigned)r.alpha, r.shown ? "" : " hidden");
            WriteLog(out + " | " + OneScreen::DexSearchDebug(), false);
        }
        else if (line.compare(0, 9, "warp auto") == 0)
            WriteLog(OneScreen::WarpAutoCommand(line.size() > 10 ? line.substr(10) : std::string()), false);
        else if (line == "refresh")
            WriteLog(Utils::Format("refresh: tray %d case %d back %d switch %d picker %d | ",
                                   (int)OneScreen::RefreshBeanTrayOpen(), (int)OneScreen::RefreshIconShown(0),
                                   (int)OneScreen::RefreshIconShown(1), (int)OneScreen::RefreshIconShown(2),
                                   (int)OneScreen::RefreshPickerUp()) + OneScreen::RefreshDebug(), false);
        else if (line == "introlog")
            WriteLog(Utils::Format("introlog: logo %d title %d", (int)OneScreen::IntroLogoShown(), (int)OneScreen::TitleScreenShown()), false);
        else if (line == "caption")
        {
            std::string l1, l2; int al = 0;
            const bool up = OneScreen::StoryCaption(l1, l2, al);
            WriteLog(Utils::Format("caption: %s \"%s\" \"%s\" alpha %d scene %s", up ? "up" : "none", l1.c_str(), l2.c_str(), al,
                                   OneScreen::SceneModule(s_game->offsets.sceneManager).c_str()), false);
        }
        else if (line == "introtalk")
        {
            std::string l1, l2;
            const bool up = OneScreen::IntroMessageLines(l1, l2);
            std::string hex;
            for (unsigned char c : l1) hex += Utils::Format("%02X ", c);
            WriteLog(Utils::Format("introtalk: %s \"%s\" \"%s\" | %s", up ? "up" : "none", l1.c_str(), l2.c_str(), hex.c_str()), false);
        }
        else if (line == "talk")
        {
            // The field's message window and any choice list open with it (for scripted play).
            std::string l1, l2, who;
            const bool up = OneScreen::FieldDialogueLines(l1, l2, who);
            std::vector<std::string> labels;
            int cursor = -1;
            const bool choice = OneScreen::FieldChoices(labels, cursor);
            std::string out = Utils::Format("talk: %s \"%s\" \"%s\" name \"%s\"", up ? "up" : "none", l1.c_str(), l2.c_str(), who.c_str());
            if (choice)
            {
                out += Utils::Format(" | choice cursor %d:", cursor);
                for (const auto &l : labels) out += " [" + l + "]";
            }
            WriteLog(out, false);
        }
        else if (line == "boxdetails" || line == "boxdetails off")
            WriteLog(OneScreen::BoxDetailsDump(line == "boxdetails"), false);
        else if (line == "boxmsg")
        {
            std::string l1, l2;
            const bool up = OneScreen::BoxMessageLines(l1, l2);
            WriteLog(Utils::Format("boxmsg: %s \"%s\" \"%s\"", up ? "up" : "none", l1.c_str(), l2.c_str()), false);
        }
        else if (line == "prof on" || line == "prof off")
        {
            s_profOn = line == "prof on";
            s_profPasses = 0;
            for (int i = 0; i < s_profN; i++) s_profTicks[i] = 0;
            WriteLog(std::string("prof: ") + (s_profOn ? "on" : "off"), false);
        }
        else if (line == "prof")
        {
            // Per-checkpoint emulated time per pass since the last "prof", largest first.
            int order[ProfMax];
            for (int i = 0; i < s_profN; i++) order[i] = i;
            std::sort(order, order + s_profN, [](int a, int b) { return s_profTicks[a] > s_profTicks[b]; });
            const double passes = s_profPasses ? (double)s_profPasses : 1.0;
            std::string out = Utils::Format("prof: %lu passes;", (unsigned long)s_profPasses);
            for (int k = 0; k < s_profN; k++)
            {
                const int i = order[k];
                if (s_profTicks[i] == 0) continue;
                out += Utils::Format(" %s %.0fus", s_profName[i], (double)s_profTicks[i] / passes / 268.111856);
                s_profTicks[i] = 0;
            }
            s_profPasses = 0;
            WriteLog(out, false);
        }
        else if (line == "loop")
        {
            // Passes since the last "loop" and the time they took (268 MHz system ticks).
            static u32 lastPasses = 0, lastWrites = 0, lastPolls = 0, lastSlow20 = 0, lastSlow50 = 0;
            static u64 lastTicks = 0, lastAt = 0, lastLog = 0, lastPoll = 0;
            const u32 writes = s_logWrites - lastWrites, polls = s_polls - lastPolls;
            const u64 logT = s_logTicks - lastLog, pollT = s_pollTicks - lastPoll;
            const u64 now = svcGetSystemTick();
            const u32 passes = s_loopPasses - lastPasses;
            const u64 ticks = s_loopTicks - lastTicks;
            const double secs = lastAt ? (double)(now - lastAt) / 268111856.0 : 0.0;
            WriteLog(Utils::Format("loop: %lu passes in %.2f s (%.1f/s), %.2f ms each, longest %.2f ms", passes, secs,
                                   secs > 0 ? passes / secs : 0.0, passes ? (double)ticks / passes / 268111.856 : 0.0,
                                   (double)s_loopMaxTicks / 268111.856), false);
            WriteLog(Utils::Format("loop: %lu log writes, %.2f ms each; %lu command checks, %.2f ms each; slow passes >20 ms %lu, >50 ms %lu",
                                   writes, writes ? (double)logT / writes / 268111.856 : 0.0, polls,
                                   polls ? (double)pollT / polls / 268111.856 : 0.0, s_slow20 - lastSlow20, s_slow50 - lastSlow50), false);
            lastSlow20 = s_slow20;
            lastSlow50 = s_slow50;
            lastWrites = s_logWrites;
            lastPolls = s_polls;
            lastLog = s_logTicks;
            lastPoll = s_pollTicks;
            lastPasses = s_loopPasses;
            lastTicks = s_loopTicks;
            lastAt = now;
            s_loopMaxTicks = 0;
        }
        else if (line == "marking")
        {
            u8 marks[6] = {};
            int cursor = -1;
            const bool up = OneScreen::BoxMarking(marks, cursor);
            WriteLog(Utils::Format("marking: %s, marks %u %u %u %u %u %u, cursor %d, scale %.2f", up ? "up" : "not up",
                                   marks[0], marks[1], marks[2], marks[3], marks[4], marks[5], cursor,
                                   (double)OneScreen::BoxMarkingScale()) + " | " + OneScreen::BoxMarkingPositions(), false);
        }
        else if (line == "powerprobe")
            WriteLog(OneScreen::PowerProbeReport(), false);
        else if (line == "where")
            WriteLog(OneScreen::DescribeWhere(OneScreen::ReadWhere()), false);
        else if (unsigned c = 0, d = 0, e = 0; line.compare(0, 10, "partyedit ") == 0
                 && std::sscanf(line.c_str(), "partyedit %u %u %u %u %15s %u", &a, &b, &c, &d, s_editName, &e) == 6)
            WriteLog(OneScreen::EditPartyMonForTest(s_game->offsets.sceneManager, a, (u16)b, (u8)c, d, s_editName, (u16)e), false);
        else if (std::sscanf(line.c_str(), "slowmo %u", &a) == 1)
        {
            static bool s_slowRegistered = false;
            if (!s_slowRegistered)
                OSD::Run(SlowmoOnScreen), s_slowRegistered = true;
            s_slowMs = a > 3000 ? 3000 : a;
            WriteLog(Utils::Format("slowmo: %lu ms per frame", (unsigned long)s_slowMs), false);
        }
        else if (std::sscanf(line.c_str(), "partyform %u %u", &a, &b) == 2)
            WriteLog(OneScreen::EditPartyFormForTest(s_game->offsets.sceneManager, a, (u8)b), false);
        else if (unsigned c = 0; std::sscanf(line.c_str(), "bagput %u %u %u", &a, &b, &c) == 3)
            WriteLog(OneScreen::BagPutForTest(a, (u16)b, (u16)c), false);
        else if (std::sscanf(line.c_str(), "itemnames %u %u", &a, &b) == 2)
            WriteLog(OneScreen::ItemNamesForTest((u16)a, (u16)b), false);
        else if (unsigned f1 = 0, f2 = 0, f3 = 0, f4 = 0; std::sscanf(line.c_str(), "foemoves %u %u %u %u", &f1, &f2, &f3, &f4) == 4)
        {
            const u16 mv[4] = { (u16)f1, (u16)f2, (u16)f3, (u16)f4 };
            WriteLog(OneScreen::EditFoeMovesForTest(s_game->offsets.sceneManager, mv), false);
        }
        else if (unsigned f1 = 0, f2 = 0, f3 = 0, f4 = 0; std::sscanf(line.c_str(), "mymoves %u %u %u %u", &f1, &f2, &f3, &f4) == 4)
        {
            const u16 mv[4] = { (u16)f1, (u16)f2, (u16)f3, (u16)f4 };   // test only, Mac instance
            WriteLog(OneScreen::EditFoeMovesForTest(s_game->offsets.sceneManager, mv, 0), false);
        }
        else if (line == "movelist")
            WriteLog(OneScreen::MoveListDumpForTest(s_game->offsets.sceneManager), false);
        else if (std::sscanf(line.c_str(), "partyhp %u %u", &a, &b) == 2)
            WriteLog(OneScreen::EditPartyHpForTest(s_game->offsets.sceneManager, a, (u16)b), false);
        else if (std::sscanf(line.c_str(), "partyitem %u %u", &a, &b) == 2)
            WriteLog(OneScreen::EditPartyItemForTest(s_game->offsets.sceneManager, a, (u16)b), false);
        else if (unsigned m1 = 0, m2 = 0, m3 = 0, m4 = 0; std::sscanf(line.c_str(), "partymoves %u %u %u %u %u", &a, &m1, &m2, &m3, &m4) == 5)
        {
            const u16 mv[4] = { (u16)m1, (u16)m2, (u16)m3, (u16)m4 };
            const u8 pp[4] = { 20, 20, 20, 20 };
            WriteLog(OneScreen::EditPartyMovesForTest(s_game->offsets.sceneManager, a, mv, pp), false);
        }
        else if (line == "choices")
            WriteLog(OneScreen::FieldChoicesDebug(), false);
        else if (line == "accel")   // test: the emulated accelerometer as the game would read it
        {
            HIDUSER_EnableAccelerometer();
            accelVector v = {};
            hidAccelRead(&v);
            WriteLog(Utils::Format("accel: x %d y %d z %d", v.x, v.y, v.z), false);
        }
        else if (line == "party")
            WriteLog(OneScreen::DescribeParty(OneScreen::ReadParty(s_game->offsets.sceneManager)), false);
        else if (line == "bag")
            WriteLog(OneScreen::DescribeBag(OneScreen::ReadBag()), false);
        else if (line == "box" || std::sscanf(line.c_str(), "box %u", &a) == 1)
            WriteLog(OneScreen::DescribeBox(s_game->offsets.sceneManager, line == "box" ? 0 : (int)a), false);
        else if (line == "memmap")
            WriteLog(OneScreen::MemoryMap(), false);
        else if (std::sscanf(line.c_str(), "dump %x %x %15s", &a, &b, word) == 3)
            WriteLog(OneScreen::DumpMemory(a, b, word), false);
        else if (line == "glyphs status")
            WriteLog(std::string("glyphs: ") + OneScreen::GlyphFamilyName(OneScreen::GetSettings().glyphs), false);
        else if (line.compare(0, 7, "glyphs ") == 0)
        {
            OneScreen::Settings settings = OneScreen::GetSettings();
            const std::string arg = line.substr(7);
            if (arg == "auto" || !OneScreen::ParseGlyphFamily(arg, settings.glyphs))
                WriteLog("cmd: use glyphs 3ds|xbox|playstation|nintendo|status", false);
            else
            {
                OneScreen::SetSettings(settings);
                WriteLog(std::string("glyphs: ") + OneScreen::GlyphFamilyName(settings.glyphs), false);
            }
        }
        else if (line == "panels")
            WriteLog(std::string("panels: ") + OneScreen::SidePanelModeName(OneScreen::GetSettings().sidePanels), false);
        else if (line.compare(0, 7, "panels ") == 0 || line.compare(0, 7, "panels\t") == 0)
        {
            auto settings = OneScreen::GetSettings();
            if (OneScreen::ParseSidePanelMode(line.substr(7), settings.sidePanels))
            {
                OneScreen::SetSettings(settings);
                WriteLog(std::string("panels: ") + OneScreen::SidePanelModeName(settings.sidePanels), false);
            }
            else WriteLog("panels: invalid mode (use off, battle, field or both)", false);
        }
        else if (line == "fov" || line == "fov status")
            WriteLog(OneScreen::DescribeFieldFov(), false);
        else if (line.compare(0, 4, "fov ") == 0 || line.compare(0, 4, "fov\t") == 0)
        {
            float scale;
            WriteLog(OneScreen::ParseFieldFov(line.substr(4), scale)
                ? OneScreen::SetFieldFov(scale)
                : "fov: invalid scale (use 0.8..1.5; 1 = stock)", false);
        }
        else if (line == "aspect")
            WriteLog(OneScreen::DescribeWidescreenAspect(), false);
        else if (line == "cullnames")
            OneScreen::RequestWidescreenCullNames();
        else if (line == "partybar always" || line == "partybar menu" || line == "partybar off")
            SetPartyBar(line == "partybar always" ? OneScreen::PartyBarMode::Always
                        : line == "partybar off" ? OneScreen::PartyBarMode::Off : OneScreen::PartyBarMode::Menu);
        else if (line == "typebadges full" || line == "typebadges quiet")
            OneScreen::BattleScreenSetFullTypeBadges(line == "typebadges full");
        else if (line == "battlesize small" || line == "battlesize medium" || line == "battlesize minimal" || line == "battlesize extrasmall")
            SetBattleSize(line == "battlesize small" ? OneScreen::BattleSize::Small
                          : line == "battlesize extrasmall" ? OneScreen::BattleSize::ExtraSmall
                          : line == "battlesize minimal" ? OneScreen::BattleSize::Minimal : OneScreen::BattleSize::Medium);
        else if (line == "fps60")
            WriteLog(OneScreen::Fps60Status(), false);
        else if (line.compare(0, 6, "burst ") == 0)
        {   // burst X Y W H N: N consecutive top-screen crops (Shot.hpp)
            unsigned bx = 0, by = 0, bw = 0, bh = 0, bn = 0, be = 1, bs = 1;
            if (std::sscanf(line.c_str() + 6, "%u %u %u %u %u %u %u", &bx, &by, &bw, &bh, &bn, &be, &bs) >= 5)
                WriteLog(OneScreen::ShotBurst(bx, by, bw, bh, bn, be, bs), false);
        }
        else if (line == "fps60mode" || line.compare(0, 10, "fps60mode ") == 0)
            WriteLog(OneScreen::Fps60StepMode(line.size() > 10 ? line.substr(10) : std::string()), false);
        else if (line.compare(0, 10, "fps60test ") == 0)
        {   // fps60test SCALE MODE   (e.g. "1.0 0": 60 Hz, unscaled; "0.5 1": 30 Hz, half step; "-1 -1" auto)
            float sc = -1.0f; int md = -1;
            std::sscanf(line.c_str() + 10, "%f %d", &sc, &md);
            WriteLog(OneScreen::Fps60Test(sc, md), false);
        }
        else if (std::sscanf(line.c_str(), "movedesc %u", &a) == 1)
        {   // debug: a move description's bytes, to see the game's control characters
            const std::string d = OneScreen::UI::AssetMoveDescription((u16)a);
            std::string hex;
            for (unsigned char c : d) hex += Utils::Format("%02X ", c);
            WriteLog("movedesc: " + d + "\nmovedesc hex: " + hex, false);
        }
        else if (std::sscanf(line.c_str(), "zonedump %u %u", &a, &b) == 2)
            WriteLog(OneScreen::ZoneDump(a, b), false);
        else if (std::sscanf(line.c_str(), "moveraw %u", &a) == 1)
        {   // debug: a move record's first 0x28 bytes (MoveData.cpp)
            const auto m = OneScreen::UI::AssetMove((u16)a);
            std::string hex;
            for (unsigned i = 0; i < 0x28; i++) hex += Utils::Format("%02X ", m.raw[i]);
            WriteLog(Utils::Format("moveraw %u: target %u | ", a, m.target) + hex, false);
        }
        else if (line == "langmsg")
        {
            std::string m;
            const bool ok = OneScreen::LangSelectMessage(m);
            WriteLog(std::string("langmsg: ") + (ok ? "\"" + m + "\"" : "none " + m), false);
        }
        else if (line == "panes" || line == "panes text")
            OneScreen::RequestPaneList(line == "panes text");
        else if (line.compare(0, 11, "panes skip ") == 0)
            OneScreen::RequestPaneList(false, line.c_str() + 11);
        else if (line == "titledbg")
            WriteLog(OneScreen::TitleScreenDebug(), false);
        else if (line == "textwatch on" || line == "textwatch off")
            OneScreen::SetTextWatch(line == "textwatch on");
        else if (line.compare(0, 13, "textwatch on ") == 0)
        {
            static std::string word;
            word = line.substr(13);
            OneScreen::SetTextWatch(true, word.c_str());
        }
        else if (line == "dexentry")
        {
            std::string c, h, w, d;
            const bool ok = OneScreen::DexEntryText(c, h, w, d);
            WriteLog(Utils::Format("dexentry: %d '%s' '%s' '%s' '%.60s'", (int)ok, c.c_str(), h.c_str(), w.c_str(), d.c_str()), false);
        }
        else if (line == "statusscan")
            WriteLog(OneScreen::StatusParamScan(s_game->offsets.sceneManager), false);
        else if (line == "treedbg")
        {
            OneScreen::RegulationView v;
            const bool ok = OneScreen::RegulationSelectRead(v);
            std::string out = Utils::Format("treedbg: %d rows %d cursor %d type '%s' rule '%s' shown %d", (int)ok, v.rows, v.cursor,
                                            v.type.c_str(), v.rule.c_str(), (int)OneScreen::BattleTreeShown());
            for (int i = 0; i < v.rows; i++) out += " | " + v.rowTop[i] + " / " + v.rowMain[i];
            WriteLog(out, false);
        }
        else if (line == "textpanes")
            OneScreen::RequestTextPanes();
        else if (line.compare(0, 5, "hide ") == 0)
        {   // test: hide the game's panes whose names start with any of up to 8 words ("hide -" clears)
            static std::string words[8];
            const char *names[8] = {};
            unsigned count = 0;
            std::string rest = line.substr(5);
            for (size_t at = 0; count < 8 && at < rest.size();)
            {
                const size_t end = rest.find(' ', at);
                const std::string w = rest.substr(at, end == std::string::npos ? std::string::npos : end - at);
                if (!w.empty() && w != "-") { words[count] = w; names[count] = words[count].c_str(); count++; }
                if (end == std::string::npos) break;
                at = end + 1;
            }
            OneScreen::SetHiddenPanes(names, count);
        }
        else if (line.compare(0, 7, "aspect ") == 0 || line.compare(0, 7, "aspect\t") == 0)
        {
            float aspect;
            WriteLog(OneScreen::ParseAspect(line.substr(7), aspect)
                ? OneScreen::SetWidescreenAspect(aspect)
                : "widescreen: invalid aspect (use 0, off, a positive float, 16:9 or 21:9)", false);
        }
        else if (line == "scene")
            WriteLog("scene: " + OneScreen::SceneModule(s_game->offsets.sceneManager), false);
        else if (line.compare(0, 7, "uidemo ") == 0)
        {
            static const char *modes[] = { "off", "on", "shade", "direct" };
            const std::string arg = line.substr(7);
            int mode = 3;
            while (mode >= 0 && arg != modes[mode])
                mode--;
            if (mode < 0)
            {
                WriteLog("cmd: unknown uidemo mode in '" + line + "'", false);
                return;
            }
            OneScreen::UiDemoSetMode((OneScreen::UiDemoMode)mode);
        }
        else if (line == "uifont")
            WriteLog(OneScreen::UiFontInfo(), false);
        else if (line.compare(0, 9, "fontcode ") == 0)
        {   // test: the HD font's glyph for code points (hex, comma-separated): index, widths
            const OneScreen::UI::GameFont *font = OneScreen::UI::GameFontOrNull();
            std::string out = font ? "fontcode:" : "fontcode: no game font";
            for (size_t at = 9; font && at < line.size();)
            {
                const u32 code = (u32)std::strtoul(line.c_str() + at, nullptr, 16);
                s32 left = 0, glyphW = 0, advance = 0;
                const int index = font->IndexOf(code);
                font->Widths(index, left, glyphW, advance);
                out += Utils::Format(" %04lX>%d (%ld,%ld,%ld)", code, index, left, glyphW, advance);
                const size_t comma = line.find(',', at);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
            WriteLog(out, false);
        }
        else if (line == "overlay host on" || line == "overlay host off")
        {   // test only: pretend the host emulator draws the UI (it normally sets this itself)
            OneScreen::UI::Record::BlockForTest().hostFlags = line == "overlay host on" ? 1 : 0;
            WriteLog(OneScreen::UI::Record::Status(), false);
        }
        else if (line == "overlay")
            WriteLog(OneScreen::UI::Record::Status(), false);
        else if (line == "menunames")   // the Stars menu's names now, in our menus' language (Lang.hpp)
        {
            RefreshMenuNames();
            for (MenuEntry *e : { s_panelEntry, s_bottomEntry, s_autoEntry, s_layoutEntry, s_partyBarEntry, s_battleSizeEntry, s_textEntry,
                                  s_resetNowEntry, s_quickEntry, s_shinyEntry, s_speedEntry, s_pcEntry, s_photoEntry, s_saveEntry,
                                  s_viewEntry, s_reloadEntry })
                if (e != nullptr)
                    WriteLog("menu: " + e->Name(), false);
        }
        else if (line == "reload")   // Stars Deluxe: re-read usum-onescreen.ini without the Select menu
            LoadSettings();
        else if (line == "battleui on" || line == "battleui off")
            OneScreen::BattleScreenSetEnabled(line == "battleui on");
        else if (line == "battleui")
            WriteLog(OneScreen::BattleScreenStatus(), false);
        else if (line == "plates")
            WriteLog(OneScreen::BattlePlatesStatus(), false);
        else if (line == "fasttext")
            WriteLog(OneScreen::FastTextStatus(), false);
        else if (line == "fasttext on" || line == "fasttext off")
            SetInstantText(line == "fasttext on");
        else if (line.compare(0, 12, "battlespeed ") == 0)
        {
            OneScreen::BattleSpeed speed;
            if (!OneScreen::ParseBattleSpeed(line.substr(12), speed))
            {
                WriteLog("cmd: use battlespeed normal|fast|instant", false);
                return;
            }
            SetBattleSpeed(speed);
        }
        else if (line == "battlelayout")
            WriteLog(std::string("battle layout: ") + OneScreen::BattleLayoutName(OneScreen::BattleScreenLayout()),
                     false);
        else if (line.compare(0, 13, "battlelayout ") == 0)
        {
            OneScreen::BattleLayout layout = OneScreen::BattleLayout::Classic;
            if (!OneScreen::ParseBattleLayout(line.substr(13), layout))
            {
                WriteLog("cmd: unknown battle layout in '" + line + "' (use classic, bar or rail)", false);
                return;
            }
            SetBattleLayout(layout, "cmd");
        }
        else if (line == "auto on" || line == "auto off")
            OneScreen::AutoPanelSetEnabled(line == "auto on");
        else if (line == "perf on" || line == "perf off")
            OneScreen::PanelPerfSetEnabled(line == "perf on");
        else if (line == "perf")
        {
            WriteLog(OneScreen::PanelPerfReport(), false);
            WriteLog(OneScreen::UiPerfReport(), false);
        }
        else if (line.compare(0, 11, "capture on ") == 0 || line == "capture on"
                 || line.compare(0, 12, "capture off ") == 0 || line == "capture off")
        {
            const bool on = line.compare(0, 10, "capture on") == 0;
            if (!RunCapture(line.substr(on ? 10 : 11), on))
            {
                WriteLog("cmd: unknown key in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 7, "action ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::ActionCommand(line.substr(7), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown action in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 6, "xmenu ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::XMenuCommand(line.substr(6), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown xmenu command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 9, "keyboard ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::KeyboardCommand(line.substr(9), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown keyboard command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 8, "pokedex ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::PokedexCommand(line.substr(8), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown pokedex command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 8, "screens ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::SubScreensCommand(line.substr(8), log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown screens command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 6, "bagui ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::BagCommandLine(line.substr(6), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown bagui command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 4, "map ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::MapCommand(line.substr(4), log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown map command in '" + line + "'", false);
                return;
            }
        }
        else if (line == "rotom talk" && (OneScreen::SceneModule(s_game->offsets.sceneManager).empty()
                                          || OneScreen::SceneModule(s_game->offsets.sceneManager) == "TitleMenu"))
        {
            // A click on the game (PC and Mac, bottom screen hidden) sends "rotom talk". On the title
            // ("Press Start": no scene yet, then TitleMenu) there is no Rotom and the bottom screen
            // isn't shown, so the click got nowhere: it presses A, as a tap on the 3DS's bottom
            // screen starts the game (tester, Windows, 5 Dec). No scene also covers loading
            // frames, where A does nothing.
            OneScreen::ButtonsPress(Key::A, 4);
            WriteLog("cmd: click on the title -> A", false);
            return;
        }
        else if (line.compare(0, 6, "rotom ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::RotomPromptCommand(line.substr(6), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown rotom command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 4, "ctl ") == 0)
        {
            std::vector<std::string> log;
            if (!OneScreen::ControllerCommand(line.substr(4), s_game->offsets.sceneManager, log))
            {
                WriteLog("cmd: unknown ctl command in '" + line + "'", false);
                return;
            }
            for (const std::string &l : log)
                WriteLog(l, false);
        }
        else if (line.compare(0, 8, "partyui ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::PartyScreenCommand(line.substr(8), log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown partyui command in '" + line + "'", false);
                return;
            }
        }
        else if (line == "filter" || line.compare(0, 7, "filter ") == 0 || line.compare(0, 7, "filter\t") == 0)
            WriteLog(OneScreen::UI::FilterCommand(line == "filter" ? "" : line.substr(7)), false);
        else if (line.compare(0, 6, "hires ") == 0)
            WriteLog(OneScreen::UI::HiResCommand(line.substr(6)), false);
        else if (line.compare(0, 8, "gpuquad ") == 0)
            WriteLog(OneScreen::UI::GpuQuadCommand(line.substr(8)), false);
        else if (line == "layergpu on" || line == "layergpu off" || line == "layergpu status")
        {
            if (line != "layergpu status")
                OneScreen::UI::SetLayerGpu(line == "layergpu on");
            WriteLog(OneScreen::UI::LayerGpuStatus(), false);
        }
        else if (line == "save")
        {
            std::vector<std::string> log;
            OneScreen::QuickSaveRequest(s_game->offsets.sceneManager, log);
            for (const std::string &l : log) WriteLog(l, false);
        }
        else if (line == "pc" || line.compare(0, 3, "pc ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::PcAnywhereCommand(line == "pc" ? "" : line.substr(3),
                                                            s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown pc command in '" + line + "' (use pc or pc status)", false);
                return;
            }
        }
        else if (line.compare(0, 6, "boxes ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::BoxesRunCommand(line.substr(6), s_game->offsets.sceneManager, log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown boxes command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 8, "uitheme ") == 0)
        {
            std::vector<std::string> log;
            const bool known = OneScreen::ThemeScreenCommand(line.substr(8), log);
            for (const std::string &l : log)
                WriteLog(l, false);
            if (!known)
            {
                WriteLog("cmd: unknown uitheme command in '" + line + "'", false);
                return;
            }
        }
        else if (line.compare(0, 5, "poke ") == 0 && std::sscanf(line.c_str(), "poke %x %x", &a, &b) == 2)
        {
            u32 old = 0, value = 0;
            if (a < 0x08000000)
                WriteLog("poke: refusing code address", false);
            else if (!Process::CheckAddress(a, MEMPERM_WRITE)
                || !Process::Read32(a, old) || !Process::Write32(a, b)
                || !Process::Read32(a, value))
                WriteLog(Utils::Format("poke: %08X not writable", a), false);
            else
                WriteLog(Utils::Format("poke: %08X old %08lX -> new %08lX", a, old, value), false);
        }
        else if (int offset = 0; std::sscanf(line.c_str(), "pokef %x %n", &a, &offset) == 1)
        {
            if (a < 0x08000000)
                WriteLog("poke: refusing code address", false);
            else
            {
                const char *start = line.c_str() + offset;
                char *end = nullptr;
                const float target = std::strtof(start, &end);
                if (end == start || !std::isfinite(target)
                    || line.find_first_not_of(" \t\r\n", end - line.c_str()) != std::string::npos)
                    WriteLog("pokef: invalid float", false);
                else
                {
                    u32 bits = 0, old = 0, value = 0;
                    std::memcpy(&bits, &target, sizeof(bits));
                    if (!Process::CheckAddress(a, MEMPERM_WRITE)
                        || !Process::Read32(a, old) || !Process::Write32(a, bits)
                        || !Process::Read32(a, value))
                        WriteLog(Utils::Format("pokef: %08X not writable", a), false);
                    else
                    {
                        float oldFloat = 0.0f, newFloat = 0.0f;
                        std::memcpy(&oldFloat, &old, sizeof(oldFloat));
                        std::memcpy(&newFloat, &value, sizeof(newFloat));
                        WriteLog(Utils::Format("pokef: %08X %f -> %f", a, oldFloat, newFloat), false);
                    }
                }
            }
        }
        else if (line == "sceneobj")
        {
            // Test: the current scene object, its vtable, and the offsets (to +0x400) that point at
            // an object with vtable 0x647F9C (App::PokeList::StaticWork).
            u32 manager = 0, scene = 0, vt = 0;
            Process::Read32(s_game->offsets.sceneManager, manager);
            if (manager) Process::Read32(manager, scene);
            if (scene) Process::Read32(scene, vt);
            std::string out = Utils::Format("sceneobj %08lX vt %08lX:", scene, vt);
            for (u32 off = 4; scene && off < 0x400; off += 4)
            {
                u32 p = 0, pv = 0;
                if (Process::Read32(scene + off, p) && p >= 0x08000000 && p < 0x40000000 && Process::Read32(p, pv)
                    && pv == 0x647F9C)
                    out += Utils::Format(" +%03lX->%08lX", off, p);
            }
            WriteLog(out, false);
        }
        else if ((fields = std::sscanf(line.c_str(), "peek %x %u", &a, &b)) >= 1)
        {
            // Logs COUNT words (default 4) at ADDR, if readable.
            const u32 count = fields == 2 && b > 0 && b <= 64 ? b : 4;
            std::string out = Utils::Format("peek %08X:", a);
            for (u32 i = 0; i < count; i++)
            {
                u32 value = 0;
                if (!Process::Read32(a + i * 4, value))
                {
                    out += " ????????";
                    break;
                }
                out += Utils::Format(" %08lX", value);
            }
            WriteLog(out, false);
        }
        else if (int sx = 0, sy = 0; (fields = std::sscanf(line.c_str(), "stick %d %d %u", &sx, &sy, &a)) >= 2)
            OneScreen::ButtonsStick(sx, sy, fields == 3 ? a : 30);
        else if (u32 x1 = 0, y1 = 0, fr = 0; std::sscanf(line.c_str(), "drag %u %u %u %u %u", &a, &b, &x1, &y1, &fr) == 5)
            OneScreen::CursorDrag(a, b, x1, y1, fr);
        else if (std::sscanf(line.c_str(), "move %u %u", &a, &b) == 2)
            OneScreen::CursorMoveTo(a, b);
        else if (line == "touch on")
            OneScreen::CursorSetTouching(true);
        else if (line == "touch off")
            OneScreen::CursorSetTouching(false);
        else if (line.compare(0, 12, "speakertest ") == 0)
            OneScreen::DialogueSpeakerTest(line.substr(12));
        else if (line.compare(0, 9, "linetest ") == 0)
            OneScreen::DialogueLineTest(line.substr(9));
        else if (std::sscanf(line.c_str(), "rotomtest %u", &a) == 1)
            OneScreen::DialogueRotomTest((int)a);
        else if (std::sscanf(line.c_str(), "codepatch %x %x", &a, &b) == 2)
        {
            // Test only: write one code word and drop the JIT's compiled copies.
            u32 old = 0;
            Process::Read32(a, old);
            Process::Patch(a, b);
            __asm__ volatile("svc 0x94" ::: "r0", "memory");
            WriteLog(Utils::Format("codepatch %08lX: %08lX -> %08lX", (unsigned long)a, (unsigned long)old, (unsigned long)b), false);
        }
        else if (line == "shinytest force" || line == "shinytest normal")
        {
            // Test only: every PID roll comes out shiny, or back to the settings' odds.
            OneScreen::ShinyOddsForce(line == "shinytest force");
            WriteLog(std::string("shinytest: ") + line.substr(10), false);
        }
        else if (line == "shinyodds")
            WriteLog(OneScreen::ShinyOddsStatus(), false);
        else if (line == "menusize medium" || line == "menusize small" || line == "menusize minimal")
            OptionsMenuSize(line == "menusize small" ? OneScreen::MenuSize::Small
                            : line == "menusize minimal" ? OneScreen::MenuSize::Minimal : OneScreen::MenuSize::Medium);
        else if (line == "marks off")
            OneScreen::SetMarksTest(0xFF, 0xFF);
        else if (std::sscanf(line.c_str(), "marks %x %x", &a, &b) == 2)
        {
            // Test only: every party / battle Pokémon shows this status (1 PAR ... 5 PSN, 0 none)
            // and Pokérus byte (0x11 infected, 0x10 cured), to check the pills by eye.
            OneScreen::SetMarksTest(a, b);
            WriteLog(Utils::Format("marks: status %x pokerus %02x", a, b), false);
        }
        else if (std::sscanf(line.c_str(), "tap %u", &a) == 1)
            OneScreen::CursorTap(a);
        else if (line == "panel cycle")
        {
            // From the host's own key (Mac: F9), like L+R but in every scene (the Poke Finder too).
            OneScreen::CyclePanelMode();
            OneScreen::AutoPanelManualOverride();
            WriteLog(OneScreen::PanelStatus(), false);
        }
        else if (std::sscanf(line.c_str(), "mode %15s", word) == 1)
        {
            const std::string mode = word;
            if (mode == "off")        OneScreen::SetPanelMode(OneScreen::PanelMode::Off);
            else if (mode == "panel") OneScreen::SetPanelMode(OneScreen::PanelMode::Panel);
            else if (mode == "full")  OneScreen::SetPanelMode(OneScreen::PanelMode::Full);
        }
        else if (line != "status")
        {
            WriteLog("cmd: unknown '" + line + "'", false);
            return;
        }

        WriteLog("cmd: " + line, false);
    }

    static void PollCommands(void)
    {
        static u32 frames = 0;

        // Checking the SD card costs a file-system call, so only look twice a second, and
        // with the Stars Deluxe app only when it has seen the file (it watches for it).
        // With the app watching, its flag is a memory read: look every frame (commands answer at
        // once, and timings measured through them are not off by up to half a second).
        ++frames;
        if (OneScreen::UI::Record::HostWatchesCommandFile())
        {
            if (!OneScreen::UI::Record::HostCommandFileWaiting())
                return;
        }
        else if (frames % 30 != 0)
            return;
        const u64 t0 = svcGetSystemTick();
        const int exists = File::Exists(CommandPath);
        s_pollTicks = s_pollTicks + (svcGetSystemTick() - t0);
        s_polls = s_polls + 1;
        if (exists != 1)
            return;

        File file;
        if (File::Open(file, CommandPath, File::READ) != File::SUCCESS)
            return;
        std::string text(file.GetSize(), '\0');
        file.Read(&text[0], text.size());
        file.Close();
        File::Remove(CommandPath);
        s_harnessUntil = s_logPasses + 60 * 120;   // flush often while the harness is here

        size_t start = 0;
        while (start < text.size())
        {
            size_t end = text.find('\n', start);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(start, end - start);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (!line.empty())
                RunCommand(line);
            start = end + 1;
        }

        WriteLog(OneScreen::AutoPanelStatus(), false);
        WriteLog(OneScreen::PanelStatus(), false);
        WriteLog(OneScreen::CursorStatus(), false);
        WriteLog(OneScreen::ButtonsStatus(), false);
        FlushLog();   // the harness waits for these lines
    }

    // Runs every frame while the menu is closed. panel_key (L+R) cycles the
    // panel by hand (off -> panel -> full). With auto on, the panel follows the
    // scene (AutoPanel) and a hand choice holds until the next scene change.
    // C-stick moves the touch cursor and ZL touches (cursor_move, touch_key).
    // Scene and panel changes go to the log.
    // True on the plugin's own threads, whose stacks are in the plugin's
    // memory (0x06000000-0x07FFFFFF). CTRPF also runs the menu entries from
    // its LoadCRO hook, on the game thread that loads a CRO; that thread's
    // stack is small and sits in the game's heap. PanelEntry's work needs
    // more stack than that: on a wild battle's Battle.cro load it overflowed
    // into the game's ExpHeap mutex (gm + 0x15C) and the game froze
    // (docs/PC-ANYWHERE.md, "The battle freeze").
    static bool OnPluginStack(void)
    {
        u32 sp;
        __asm__ volatile("mov %0, sp" : "=r"(sp));
        return sp >= 0x06000000 && sp < 0x08000000;
    }

    static void PanelEntryBody(MenuEntry *entry);
    static void RefreshMenuNames(void);
    static void PanelEntry(MenuEntry *entry)
    {
        if (!OnPluginStack())
            return;
        const u64 start = svcGetSystemTick();
        PanelEntryBody(entry);
        LogPass();
        const u64 spent = svcGetSystemTick() - start;
        s_loopPasses = s_loopPasses + 1;
        s_loopTicks = s_loopTicks + spent;
        if (spent > s_loopMaxTicks) s_loopMaxTicks = spent;
        if (spent > 20 * 268111ull) s_slow20 = s_slow20 + 1;
        if (spent > 50 * 268111ull) s_slow50 = s_slow50 + 1;
    }

    static void PanelEntryBody(MenuEntry *entry)
    {
        ProfStart();
        {
            // Our menus' language: the game's, or the ini's (Lang.hpp). Logged when it changes.
            OneScreen::Lang::Update();
            static std::string s_langLogged;
            const std::string status = OneScreen::Lang::Status();
            if (status != s_langLogged)
            {
                s_langLogged = status;
                WriteLog(status, false);
                RefreshMenuNames();
            }
        }
        static u32 frames = 0;
        static std::string scene;

        if (OneScreen::PhotoModeUpdate(s_game->offsets.sceneManager, PollCommands))
            return; // Do not replay the exit chord into other plugin controls.

        const u32 panelKey = OneScreen::GetSettings().panelKey;
        // Not in the camera and surf minigames, where L and R are the game's own controls (the Poke
        // Finder's shutter: L+R took a photo and resized the window at once; tester, Mac).
        static u32 s_sceneCheck = 0;
        static bool s_lrIsGame = false;
        if (s_sceneCheck++ % 15 == 0)
        {
            const std::string mod = OneScreen::SceneModule(s_game->offsets.sceneManager);
            s_lrIsGame = mod == "Finder" || mod == "FinderStudioCapture" || mod == "MantainSurf"
                         || (mod.compare(0, 5, "main:") == 0 && OneScreen::PhotoStudioCamera());
        }
        if (!OneScreen::QuickSaveRunning() && panelKey != 0 && !s_lrIsGame && Controller::IsKeysPressed(panelKey))
        {
            OneScreen::CyclePanelMode();
            OneScreen::AutoPanelManualOverride();
            WriteLog(OneScreen::PanelStatus(), false);
        }

        {
            // The game's Text Speed (or instant_text) for the host's type-on of HD text.
            static u32 s_speedCheck = 0;
            if (s_speedCheck++ % 30 == 0)
            {
                const int sp = OneScreen::GameTextSpeed();
                OneScreen::UI::Record::SetTextSpeed(OneScreen::GetSettings().instantText ? 4 : sp < 0 ? 0 : (u8)(sp + 1));
                const OneScreen::Settings &looks = OneScreen::GetSettings();
                OneScreen::UI::Record::SetShinyLooks(looks.crystalOnix, looks.whiteGengar, looks.blueDragonite,
                                                     looks.purpleGarchomp, looks.lavenderSlowpoke);
            }
            if (s_speedCheck % 6 == 1)
            {
                // Taps on a phone's screen go to the game's hidden bottom screen: in battle that was
                // Run under our "Pokemon" (tester, Galaxy S23), in the field the Rotom Dex, and on the
                // HD Bag, Party, PC or Pokedex whatever game button lay under the finger (none of them
                // line up with ours). While the bottom screen isn't shown the host keeps taps, except
                // where an HD screen takes them itself (battle commands, the field's list and message
                // box, the X menu, the name keyboard).
                OneScreen::UI::Record::SetTouchBlock(OneScreen::GetPanelMode() == OneScreen::PanelMode::Off
                                                     && !OneScreen::BattleScreenTakesTaps()
                                                     && !OneScreen::FieldChoiceTakesTaps()
                                                     && !OneScreen::ShopTakesTaps()
                                                     && !OneScreen::DialogueTakesTaps()
                                                     && !OneScreen::XMenuTakesTaps()
                                                     && !OneScreen::PartyScreenTakesTaps()
                                                     && !OneScreen::BagTakesTaps()
                                                     && !OneScreen::SubScreenTakesTaps()
                                                     && !OneScreen::MoveLearnTakesTaps()
                                                     && !OneScreen::TitleMenuTakesTaps()
                                                     && !OneScreen::PokedexTakesTaps()
                                                     && !OneScreen::BoxesTakesTaps()
                                                     && !OneScreen::RotomPromptTakesTaps()
                                                     && !OneScreen::KeyboardShown());
            }
        }
        OneScreen::CursorUpdate();
        ProfMark("CursorUpdate");
        {
            std::vector<std::string> ctlLog;
            OneScreen::ControllerFrame(s_game->offsets.sceneManager, ctlLog);
            ProfMark("ControllerFrame");
            for (const std::string &l : ctlLog)
                WriteLog(l, false);
        }
        OneScreen::ButtonsUpdate();
        ProfMark("ButtonsUpdate");

        const std::string speedLog = OneScreen::FastTextFrame(s_game->offsets.sceneManager);
        ProfMark("FastTextFrame");
        if (!speedLog.empty())
            WriteLog(speedLog, false);

        const std::string battleWideLog = OneScreen::BattleWidescreenFrame(s_game->offsets.sceneManager);
        ProfMark("BattleWidescreenFrame");
        if (!battleWideLog.empty())
            WriteLog(battleWideLog, false);

        const std::string cullLog = OneScreen::WidescreenFrame();
        ProfMark("WidescreenFrame");
        {
            const std::string paneLog = OneScreen::PaneListReport();
            ProfMark("PaneListReport");
            if (!paneLog.empty())
                WriteLog(paneLog, false);
            const std::string watchLog = OneScreen::TextWatchReport();
            ProfMark("TextWatchReport");
            if (!watchLog.empty())
                WriteLog(watchLog, false);
            const std::string textLog = OneScreen::TextPanesReport();
            ProfMark("TextPanesReport");
            if (!textLog.empty())
                WriteLog(textLog, false);
        }
        if (!cullLog.empty())
            WriteLog(cullLog, false);

        std::vector<std::string> actionLog;
        OneScreen::ActionsUpdate(s_game->offsets.sceneManager, actionLog);
        ProfMark("ActionsUpdate");
        for (const std::string &line : actionLog)
            WriteLog(line, false);

        std::vector<std::string> saveLog;
        OneScreen::QuickSaveUpdate(s_game->offsets.sceneManager, saveLog);
        ProfMark("QuickSaveUpdate");
        for (const std::string &line : saveLog) WriteLog(line, false);

        if (++frames == 300)
        {
            WriteLog(OneScreen::PanelStatus(), false);
            WriteLog(OneScreen::CursorStatus(), false);
        }

        // Scene changes are checked four times a second.
        if (frames % 15 == 0)
        {
            const std::string now = OneScreen::SceneModule(s_game->offsets.sceneManager);
            if (now != scene)
            {
                scene = now;
                WriteLog("scene: " + (now.empty() ? std::string("(none)") : now), false);
            }

            static std::string battle;
            const std::string state = scene == "Battle"
                ? OneScreen::DescribeBattle(OneScreen::ReadBattle(s_game->offsets.sceneManager)) : "";
            if (state != battle)
            {
                battle = state;
                if (!state.empty())
                    WriteLog(state, false);
            }
        }

        std::vector<std::string> battleLog;
        OneScreen::BattleScreenUpdate(s_game->offsets.sceneManager, scene, battleLog);
        ProfMark("BattleScreenUpdate");
        OneScreen::DialogueUpdate(s_game->offsets.sceneManager, scene);
        ProfMark("DialogueUpdate");
        OneScreen::PlaceBannerUpdate(scene);
        ProfMark("PlaceBannerUpdate");
        OneScreen::TitleScreenUpdate(scene);
        ProfMark("TitleScreenUpdate");
        OneScreen::FieldChoiceUpdate(scene);
        ProfMark("FieldChoiceUpdate");
        OneScreen::ShopUpdate(scene);
        ProfMark("ShopUpdate");
        OneScreen::SellUpdate(scene);
        ProfMark("SellUpdate");
        OneScreen::KisekaeUpdate(scene);
        ProfMark("KisekaeUpdate");
        OneScreen::WarpRideScene(scene == "LunaSolDive");
        OneScreen::BoxDetailsUpdate(scene);
        ProfMark("BoxDetailsUpdate");
        OneScreen::DexEntryUpdate(scene);
        ProfMark("DexEntryUpdate");
        OneScreen::DexSearchUpdate(scene);
        ProfMark("DexSearchUpdate");
        OneScreen::BattleTreeUpdate(scene, s_game->offsets.sceneManager);
        ProfMark("BattleTreeUpdate");
        OneScreen::PcMarkingUpdate(scene);
        ProfMark("PcMarkingUpdate");
        // Stars Deluxe: Pokémon Refresh is touch only; buttons for what it does most.
        //   B   leave (taps its back button, bottom left), or shut the bean tray if it is open
        //   Y   open / shut the Poké Bean tray (its case, top left)
        //   X   the switch-Pokémon picker (bottom right)
        //   </> tray open: the hand onto the previous / next bean (six shown);
        //       picker up: the previous / next Pokémon
        //   A   tray open: feed the bean under the hand (a drag onto the Pokémon);
        //       picker up: "Switch Pokémon!"
        // Petting stays on ZL held + C-stick (the hand cursor). The game hides the icons a few
        // seconds after the last touch, and a tap then only brings them back: then tap it again
        // once it shows (Actions.cpp samples them).
        {
            static u32 prev = 0;
            static int slot = 0, toSlot = 0, pick = 0;
            static int again = 0, againIcon = 0;
            static const u32 beanX[6] = { 77, 119, 160, 201, 243, 285 };
            static const u32 pickX[6] = { 45, 92, 140, 187, 235, 279 };
            static const u32 iconX[3] = { 31, 14, 300 }, iconY[3] = { 31, 222, 222 };
            static const char *const iconName[3] = { "bean case", "back", "switch" };
            const u32 held = OneScreen::ButtonsGameHeld();
            const auto edge = [&](Key k) { return (held & (u32)k) && !(prev & (u32)k); };
            const auto tapAt = [](u32 x, u32 y) { OneScreen::CursorMoveTo(x, y); OneScreen::CursorTap(4); };
            const auto tapIcon = [&](int icon) {
                tapAt(iconX[icon], iconY[icon]);
                again = OneScreen::RefreshIconShown(icon) ? 0 : 24;
                againIcon = icon;
                WriteLog(Utils::Format("refresh: tap %s (tray %d, picker %d, shown %d)%s", iconName[icon],
                                       (int)OneScreen::RefreshBeanTrayOpen(), (int)OneScreen::RefreshPickerUp(),
                                       (int)OneScreen::RefreshIconShown(icon), again ? ", again once it shows" : ""), false);
            };
            const bool refresh = scene == "Kawaigari" || scene == "ParurePokeList";
            if (refresh && !OneScreen::CursorDragging())
            {
                const bool tray = OneScreen::RefreshBeanTrayOpen();
                const bool picker = OneScreen::RefreshPickerUp();
                // Again only if the first tap did not do it: the tray still shut (Y), the
                // picker not up (X), or still in Refresh (B).
                if (again > 0 && --again < 16 && OneScreen::RefreshIconShown(againIcon)
                    && (againIcon == 1 || (againIcon == 0 && !tray) || (againIcon == 2 && !picker)))
                {
                    tapAt(iconX[againIcon], iconY[againIcon]);
                    WriteLog(std::string("refresh: tap ") + iconName[againIcon] + " again", false);
                    if (againIcon == 0)
                        toSlot = 20;
                    again = 0;
                }
                if (toSlot > 0 && --toSlot == 0 && tray)
                    OneScreen::CursorMoveTo(beanX[slot], 32);
                const bool left = edge(Key::DPadLeft), right = edge(Key::DPadRight);
                if (picker)
                {
                    if (left || right)
                    {
                        pick = left ? (pick + 5) % 6 : (pick + 1) % 6;
                        tapAt(pickX[pick], 140);
                        WriteLog(Utils::Format("refresh: pick Pokémon %d", pick + 1), false);
                    }
                    else if (edge(Key::A))
                    {
                        tapAt(160, 184);
                        WriteLog("refresh: Switch Pokémon!", false);
                    }
                    else if (edge(Key::B))
                        tapAt(14, 222);
                }
                else if (edge(Key::Y))
                {
                    tapIcon(0);
                    toSlot = tray ? 0 : 20;         // once it has opened: the hand on a bean
                }
                else if (edge(Key::X) && !tray)
                    tapIcon(2);
                else if (tray && (left || right))
                {
                    slot = left ? (slot + 5) % 6 : (slot + 1) % 6;
                    OneScreen::CursorMoveTo(beanX[slot], 32);
                }
                else if (tray && edge(Key::A))
                {
                    OneScreen::CursorDrag(beanX[slot], 32, 160, 105, 24);
                    WriteLog(Utils::Format("refresh: feed bean %d", slot + 1), false);
                }
                else if (edge(Key::B))
                    tapIcon(tray ? 0 : 1);
            }
            else if (!refresh)
                slot = toSlot = again = pick = 0;
            prev = held;
        }
        for (const std::string &line : battleLog)
            WriteLog(line, false);
        // Stars Deluxe: a motion tag id used twice in one display list (see UI/Record.hpp).
        if (const u16 dup = OneScreen::UI::Record::TakeDuplicateTag())
            WriteLog(Utils::Format("overlay: motion tag %u used twice in one list (scene %s)", (unsigned)dup, scene.c_str()), false);

        const int fieldState = scene == "FieldRo" ? OneScreen::FieldState(s_game->offsets.sceneManager) : -1;
        {
            // The game's screen-edge blur (overworld): upscaled by the emulator it shows as a ghosted
            // border (tester, Mac alpha.8). v1.2 0x42F33C is "beq +8" (0A000000) before the branch to
            // the effect; "b +8" (EA000000) always skips it (the community's cheat). Only one of
            // those two words is ever replaced.
            static int s_edgeApplied = -1;
            const int wantOff = OneScreen::GetSettings().edgeBlur ? 0 : 1;
            if (wantOff != s_edgeApplied)
            {
                u32 word = 0;
                if (Process::Read32(0x42F33C, word) && (word == 0x0A000000 || word == 0xEA000000))
                {
                    Process::Patch(0x42F33C, wantOff ? 0xEA000000 : 0x0A000000);
                    WriteLog(Utils::Format("edge blur %s", wantOff ? "off (0x42F33C b)" : "on (0x42F33C beq)"), false);
                }
                else
                    WriteLog(Utils::Format("edge blur: 0x42F33C reads %08lX, left alone", (unsigned long)word), false);
                s_edgeApplied = wantOff;
            }
            // Stars Deluxe (owner + hex, 4 Dec): the postgame Cosmog becomes Lunala, so one save can
            // hold both legends. Cosmoem's evolution (method 36, "level up in a version") checks the
            // game version against each entry's version: v1.2 0x4AE3F4 "beq true" (0A000013) after
            // that compare; "bne" (1A000013) takes the other version's entry, Lunala. Only Cosmoem
            // uses method 36, and the story Cosmog becomes Solgaleo by an event, not this check.
            static bool s_lunalaApplied = false;
            if (!s_lunalaApplied)
            {
                u32 word = 0;
                if (Process::Read32(0x4AE3F4, word) && word == 0x0A000013)
                {
                    Process::Patch(0x4AE3F4, 0x1A000013);
                    WriteLog("cosmoem: evolves into Lunala (0x4AE3F4 bne)", false);
                }
                else
                    WriteLog(Utils::Format("cosmoem: 0x4AE3F4 reads %08lX, left alone", (unsigned long)word), false);
                s_lunalaApplied = true;
            }
            // Quick reset: L + R held (the start of the game's soft reset) leaves a note with the time on
            // the SD card; the plugin that starts after the reset finds it (TitleScreenQuickReset).
            {
                static u64 s_noteAt = 0;
                // L + R is enough: the game resets the moment Start joins them, before this loop sees
                // it. A note left by L + R alone (the panel key) expires in a minute unused.
                const u32 combo = Key::L | Key::R;
                if (OneScreen::GetSettings().quickReset && (OneScreen::ButtonsGameHeld() & combo) == combo
                    && osGetTime() - s_noteAt > 2000)
                {
                    s_noteAt = osGetTime();
                    File note;
                    const int opened = File::Open(note, QuickResetPath, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC);
                    if (opened == File::SUCCESS)
                    {
                        const std::string t = std::to_string(s_noteAt);
                        note.Write(t.c_str(), t.size());
                        note.Close();
                    }
                    if (opened != File::SUCCESS)
                        WriteLog("quick reset: note NOT written", false);
                }
            }
            // Stars Deluxe (owner, 4 Dec): shiny odds from the settings, the old lock gone (ShinyOdds).
            OneScreen::ShinyOddsSet(OneScreen::GetSettings().shinyOdds);
            {
                // The Shiny Charm (key item 632), checked about once a second.
                static u32 s_charmTick = 0;
                if (++s_charmTick >= 60)
                {
                    s_charmTick = 0;
                    const OneScreen::BagState bag = OneScreen::ReadBag();
                    bool charm = false;
                    for (u32 i = 0; bag.valid && i < bag.capacity[(int)OneScreen::Pocket::KeyItems] && !charm; i++)
                        charm = OneScreen::ReadBagSlot(bag, OneScreen::Pocket::KeyItems, i).item == 632;
                    if (bag.valid)
                        OneScreen::ShinyOddsSetCharm(charm);
                }
            }
            OneScreen::Fps60SetPlayerSteady(OneScreen::GetSettings().fps60PlayerSteady);
            const std::string fpsLog = OneScreen::Fps60Update(OneScreen::GetSettings().fps60, scene, fieldState);
            ProfMark("Fps60Update");
            if (!fpsLog.empty())
                WriteLog(fpsLog, false);
        }
        // The first screen (LangSelect) keeps the game's bottom screen hidden: it holds only help
        // text. But a missing or damaged save makes the game put its save-data error there and
        // stop, so the player saw only the ocean (found on the Thor, 28 Nov): that message is
        // shown large. (English message text; the game uses the system language here.)
        bool saveError = false;
        if (scene == "LangSelect")
        {
            std::string message;
            saveError = OneScreen::LangSelectMessage(message)
                        && (message.find("saved game") != std::string::npos || message.find("save data") != std::string::npos
                            || message.find("corrupt") != std::string::npos);
            static bool s_saveErrorLogged = false;
            if (saveError && !s_saveErrorLogged)
                WriteLog("langselect: the game shows a save-data error on the bottom screen: \"" + message + "...\" -> shown large", false);
            s_saveErrorLogged = saveError;
        }
        OneScreen::PanelSetCenterLarge(scene == "Kawaigari" || scene == "MyAlbum" || scene == "TownMap"
                                       || (scene == "FieldRo" && (OneScreen::MapIsOpen()
                                           || OneScreen::FestivalPlazaDetected(s_game->offsets.sceneManager, scene))));
        // The summary's game page: its moves (and the move order) are on the game's bottom screen.
        OneScreen::AutoPanelSetLargePage((scene == "Zukan" && OneScreen::DexHabitatShown()) || saveError
                                         || (scene == "Status" && OneScreen::PartySummaryGamePage()));
        // The Photo Club's camera runs in the game's main code (scene "main:00647758", which also
        // covers its menus): its page counts as FinderStudioCapture (the corner window).
        const std::string panelScene = scene.compare(0, 5, "main:") == 0 && OneScreen::PhotoStudioCamera()
                                       ? std::string("FinderStudioCapture") : scene;
        if (OneScreen::AutoPanelUpdate(panelScene, OneScreen::ButtonsGameHeld(), fieldState))
            WriteLog(OneScreen::AutoPanelStatus() + " -> " + OneScreen::PanelStatus(), false);

        std::vector<std::string> xmenuLog;
        OneScreen::XMenuUpdate(s_game->offsets.sceneManager, scene, fieldState, xmenuLog);
        ProfMark("XMenuUpdate");
        for (const std::string &line : xmenuLog)
            WriteLog(line, false);

        std::vector<std::string> keyboardLog;
        OneScreen::KeyboardUpdate(s_game->offsets.sceneManager, keyboardLog);
        ProfMark("KeyboardUpdate");
        for (const std::string &line : keyboardLog)
            WriteLog(line, false);

        std::vector<std::string> dexLog;
        OneScreen::PokedexUpdate(s_game->offsets.sceneManager, scene, dexLog);
        ProfMark("PokedexUpdate");
        for (const std::string &line : dexLog)
            WriteLog(line, false);

        std::vector<std::string> screensLog;
        OneScreen::SubScreensUpdate(s_game->offsets.sceneManager, scene, screensLog);
        ProfMark("SubScreensUpdate");
        for (const std::string &line : screensLog)
            WriteLog(line, false);

        std::vector<std::string> bagLog;
        OneScreen::BagUpdate(s_game->offsets.sceneManager, scene, bagLog);
        ProfMark("BagUpdate");
        for (const std::string &line : bagLog)
            WriteLog(line, false);

        std::vector<std::string> mapLog;
        OneScreen::MapUpdate(s_game->offsets.sceneManager, scene, fieldState, mapLog);
        ProfMark("MapUpdate");
        for (const std::string &line : mapLog)
            WriteLog(line, false);

        std::vector<std::string> rotomLog;
        OneScreen::RotomPromptUpdate(s_game->offsets.sceneManager, scene, fieldState, rotomLog);
        ProfMark("RotomPromptUpdate");
        for (const std::string &line : rotomLog)
            WriteLog(line, false);

        std::vector<std::string> partyLog;
        OneScreen::PartyScreenUpdate(s_game->offsets.sceneManager, scene, partyLog);
        ProfMark("PartyScreenUpdate");
        for (const std::string &line : partyLog)
            WriteLog(line, false);

        std::vector<std::string> boxesLog;
        OneScreen::BoxesUpdate(s_game->offsets.sceneManager, scene, boxesLog);
        ProfMark("BoxesUpdate");
        for (const std::string &line : boxesLog)
            WriteLog(line, false);

        std::vector<std::string> pcLog;
        OneScreen::PcAnywhereUpdate(s_game->offsets.sceneManager, scene, pcLog);
        ProfMark("PcAnywhereUpdate");
        for (const std::string &line : pcLog)
            WriteLog(line, false);

        std::vector<std::string> assetsLog;
        OneScreen::UI::AssetsUpdate(scene, assetsLog);
        for (const std::string &line : assetsLog)
            WriteLog(line, false);

        std::vector<std::string> themeLog;
        OneScreen::ThemeScreenUpdate(s_game->offsets.sceneManager, themeLog);
        ProfMark("ThemeScreenUpdate");
        for (const std::string &line : themeLog)
            WriteLog(line, false);

        OneScreen::SidePanelsUpdate(s_game->offsets.sceneManager);
        ProfMark("SidePanelsUpdate");
        // Screenshot requests come from the test harness only (tools/thor.sh bshot sends a
        // command first): no file-system look otherwise.
        if (s_logPasses < s_harnessUntil)
            OneScreen::ShotPoll();
        PollCommands();
        ProfMark("tail");
    }

    // Menu entries below are actions: A in the plugin menu (opened with
    // Select, CTRPF's default menu hotkey) runs them. Their names show the
    // current state and are refreshed each time the menu opens.

    static std::string OnOff(bool on)
    {
        return on ? TR("stars.value.on", "on", "Stars menu value: switched on (lower case). Max 8")
                  : TR("stars.value.off", "off", "Stars menu value: switched off (lower case). Max 8");
    }

    static std::string Titled(const char *label, const std::string &value)
    {
        return OneScreen::Lang::Fill(label, { { "value", value } });
    }

    // The Stars (Select) menu's names and descriptions, in our menus' language (Lang.hpp). Called
    // after each change and when the language changes.
    static void RefreshMenuNames(void)
    {
        const auto note = [](MenuEntry *entry, const char *text) { if (entry != nullptr) entry->Note() = text; };
        if (s_panelEntry != nullptr)
            s_panelEntry->Name() = TR("stars.panel.name", "Bottom screen on top", "Stars menu entry (always-on switch). Max 30");
        note(s_panelEntry, TR("stars.panel.note", "Shows the bottom screen on the top screen. The panel combo cycles: off, small panel, full view. "
                                                  "Cursor controls and keys are set in usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_bottomEntry != nullptr)
        {
            const OneScreen::PanelMode mode = OneScreen::GetPanelMode();
            s_bottomEntry->Name() = Titled(TR("stars.bottom.name", "Bottom screen: {value} (L + R)", "Stars menu entry; {value} is off/small panel/full view. Max 34"),
                mode == OneScreen::PanelMode::Off ? OnOff(false)
                : mode == OneScreen::PanelMode::Panel ? TR("stars.bottom.panel", "small panel", "Stars menu value: bottom screen as a small corner panel. Max 12")
                                                      : TR("stars.bottom.full", "full view", "Stars menu value: bottom screen filling the view. Max 12"));
        }
        note(s_bottomEntry, TR("stars.bottom.note", "Show the game's own bottom screen on the top screen: off, a small panel, or the full "
                                                    "view (L + R does the same anywhere). For the Rotom Dex map, or when the game asks you "
                                                    "to tap Rotom.", "Stars menu description. Max 200"));
        if (s_shinyEntry != nullptr)
            s_shinyEntry->Name() = Titled(TR("stars.shiny.name", "Shiny odds: {value}", "Stars menu entry; {value} is like 1/4096. Max 30"),
                                          Utils::Format("1/%u", OneScreen::GetSettings().shinyOdds));
        note(s_shinyEntry, TR("stars.shiny.note", "Shiny odds per roll: 1/8192, 1/4096 (the game's), 1/2048, 1/1365 (the Shiny Charm's), 1/1024, 1/512. "
                                                  "The Shiny Charm and SOS chains still add their rolls.", "Stars menu description. Max 200"));
        if (s_quickEntry != nullptr)
            s_quickEntry->Name() = Titled(TR("stars.quick_reset.name", "Quick reset: {value}", "Stars menu entry; {value} is on/off. Max 30"),
                                          OnOff(OneScreen::GetSettings().quickReset));
        note(s_quickEntry, TR("stars.quick_reset.note", "On: L + R + Start resets straight back to your save. Off: the normal title.", "Stars menu description. Max 200"));
        if (s_resetNowEntry != nullptr)
            s_resetNowEntry->Name() = TR("stars.reset_now.name", "Quick reset now", "Stars menu entry: soft reset now. Max 30");
        note(s_resetNowEntry, TR("stars.reset_now.note", "Soft reset straight back to your save (the opening, title and Continue are pressed for you). "
                                                         "Hold B to stop at the title.", "Stars menu description. Max 200"));
        const auto &settings = OneScreen::GetSettings();
        if (s_textEntry)
            s_textEntry->Name() = Titled(TR("stars.instant_text.name", "Instant text: {value}", "Stars menu entry; {value} is on/off. Max 30"), OnOff(settings.instantText));
        note(s_textEntry, TR("stars.instant_text.note", "Toggle instant typing. Page ends still need a press. Saved to usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_speedEntry)
        {
            const OneScreen::BattleSpeed speed = settings.battleMessages;
            s_speedEntry->Name() = Titled(TR("stars.battle_speed.name", "Battle speed: {value}", "Stars menu entry; {value} is Normal/Fast/Instant/Custom. Max 30"),
                settings.battleMessages != settings.battleBars ? TR("stars.battle_speed.custom", "Custom", "Stars menu value: battle speed set by hand in the ini. Max 10")
                : speed == OneScreen::BattleSpeed::Fast ? TR("stars.battle_speed.fast", "Fast", "Stars menu value (battle speed). Max 10")
                : speed == OneScreen::BattleSpeed::Instant ? TR("stars.battle_speed.instant", "Instant", "Stars menu value (battle speed). Max 10")
                                                           : TR("stars.battle_speed.normal", "Normal", "Stars menu value (battle speed). Max 10"));
        }
        note(s_speedEntry, TR("stars.battle_speed.note", "Cycle Normal, Fast, Instant for message waits and HP/EXP bars. Saved to usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_autoEntry != nullptr)
            s_autoEntry->Name() = Titled(TR("stars.auto_panel.name", "Auto panel: {value}", "Stars menu entry; {value} is on/off. Max 30"), OnOff(OneScreen::AutoPanelEnabled()));
        note(s_autoEntry, TR("stars.auto_panel.note", "Switch between following the scene and staying as set. "
                                                      "Lasts until the next boot; set auto in usum-onescreen.ini to keep it.", "Stars menu description. Max 200"));
        if (s_layoutEntry != nullptr)
        {
            const OneScreen::BattleLayout layout = OneScreen::BattleScreenLayout();
            s_layoutEntry->Name() = Titled(TR("stars.battle_layout.name", "Battle layout: {value}", "Stars menu entry; {value} is Classic/Bar/Rail. Max 30"),
                layout == OneScreen::BattleLayout::Bar ? TR("stars.battle_layout.bar", "Bar", "Stars menu value: battle menu layout name. Max 10")
                : layout == OneScreen::BattleLayout::Rail ? TR("stars.battle_layout.rail", "Rail", "Stars menu value: battle menu layout name. Max 10")
                                                          : TR("stars.battle_layout.classic", "Classic", "Stars menu value: battle menu layout name. Max 10"));
        }
        note(s_layoutEntry, TR("stars.battle_layout.note", "Change how the battle menu looks. Saved to usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_battleSizeEntry != nullptr)
        {
            const OneScreen::BattleSize size = OneScreen::GetSettings().battleSize;
            s_battleSizeEntry->Name() = Titled(TR("stars.battle_size.name", "Battle size: {value}", "Stars menu entry; {value} is the size. Max 30"),
                size == OneScreen::BattleSize::Small ? TR("options.value.small", "Small", "Options value (Battle/Menu Size). Max 12")
                : size == OneScreen::BattleSize::ExtraSmall ? TR("options.value.extra_small", "Extra Small", "Options value (Battle Size). Max 12")
                : size == OneScreen::BattleSize::Minimal ? TR("options.value.minimal", "Minimal", "Options value (Battle/Menu Size). Max 12")
                                                         : TR("options.value.medium", "Medium", "Options value (Battle/Menu Size). Max 12"));
        }
        note(s_battleSizeEntry, TR("stars.battle_size.note", "The battle display: medium, or small (80 %, each part toward its corner). "
                                                             "Saved to usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_partyBarEntry != nullptr)
        {
            const OneScreen::PartyBarMode mode = OneScreen::GetSettings().partyBar;
            s_partyBarEntry->Name() = Titled(TR("stars.party_bar.name", "Party bar: {value}", "Stars menu entry; {value} is Always/Off/Choosing a command. Max 34"),
                mode == OneScreen::PartyBarMode::Always ? TR("stars.party_bar.always", "Always", "Stars menu value (party bar). Max 20")
                : mode == OneScreen::PartyBarMode::Off ? TR("stars.party_bar.off", "Off", "Stars menu value (party bar). Max 20")
                                                       : TR("stars.party_bar.choosing", "Choosing a command", "Stars menu value: party bar shows while choosing a battle command. Max 20"));
        }
        note(s_partyBarEntry, TR("stars.party_bar.note", "The party bar in battle: only while choosing a command, always, or off. "
                                                         "Saved to usum-onescreen.ini.", "Stars menu description. Max 200"));
        if (s_pcEntry != nullptr)
            s_pcEntry->Name() = TR("stars.pc.name", "Open PC (Boxes)", "Stars menu entry. Max 30");
        note(s_pcEntry, TR("stars.pc.note", "Open the PC boxes here, as at a Pokemon Center PC. Works in the overworld "
                                            "when nothing else is going on; they open when this menu closes. "
                                            "pc_key in usum-onescreen.ini sets a button combo for it.", "Stars menu description. Max 200"));
        if (s_photoEntry != nullptr)
            s_photoEntry->Name() = TR("stars.photo.name", "Photo mode (close menu to enter)", "Stars menu entry. Max 34");
        note(s_photoEntry, TR("stars.photo.note", "Freeze the game and hide plugin overlays after closing this menu. "
                                                  "Exit with photo_key, or B when no combo is configured. photo on|off|status also works.", "Stars menu description. Max 200"));
        if (s_saveEntry != nullptr)
            s_saveEntry->Name() = TR("stars.save.name", "Quick save", "Stars menu entry. Max 30");
        note(s_saveEntry, TR("stars.save.note", "Save your adventure through the game's save flow after closing this menu. "
                                                "Only available in the idle overworld. save_key sets an optional combo.", "Stars menu description. Max 200"));
        if (s_viewEntry != nullptr)
            s_viewEntry->Name() = TR("stars.view_settings.name", "View settings", "Stars menu entry. Max 30");
        note(s_viewEntry, TR("stars.view_settings.note", "Show the settings in use, read from /usum-onescreen.ini at boot.", "Stars menu description. Max 200"));
        if (s_reloadEntry != nullptr)
            s_reloadEntry->Name() = TR("stars.reload_settings.name", "Reload settings file", "Stars menu entry. Max 30");
        note(s_reloadEntry, TR("stars.reload_settings.note", "Read /usum-onescreen.ini again. Problems go to usum-onescreen.log.", "Stars menu description. Max 200"));
    }

    // Stars Deluxe is not active (an unsupported title or version, or code that doesn't match:
    // no v1.2 update): a card in the app's HD layer and on-screen notices for a minute. The card
    // also ends the app's title cover (on its own the notices stayed hidden under it: Windows
    // tester without the update, 4 Dec).
    static void ShowNotActive(const char *const lines[3])
    {
        // Also as a card in the app's HD layer: the app covers the game with its title until the
        // plugin shows something, so on their own these notices were hidden for the cover's
        // full minute (alpha.1 tester whose game had no v1.2 update). A shown card ends it.
        static int s_unsupportedCard = 0;
        int card = 0;   // the card's slot + 1
        // Recorded at once: the app picks it up whenever it finds the plugin's display list.
        OneScreen::UI::Record::Init();
        {
            namespace R = OneScreen::UI::Record;
            const OneScreen::UI::Rect area = { 30, 66, 340, 108 };
            const int slot = R::Begin(&s_unsupportedCard, area, 14);
            if (slot >= 0)
            {
                const OneScreen::UI::Color none = OneScreen::UI::Rgb(0, 0, 0, 0);
                R::Shadow(slot, area, 14);
                R::FillRect(slot, area, 14, OneScreen::UI::Rgb(0x0E, 0x1B, 0x2E, 0xF2));
                R::StrokeRect(slot, area, 14, OneScreen::UI::Rgb(0xF2, 0x6B, 0x5B), 2);
                R::Text(slot, lines[0], area.x + 14, area.y + 14, area.w - 28, 22, OneScreen::UI::Rgb(0xFF, 0xD8, 0x6A), none, R::FontSystem);
                R::Text(slot, lines[1], area.x + 14, area.y + 50, area.w - 28, 17, OneScreen::UI::Rgb(0xFF, 0xFF, 0xFF), none, R::FontSystem);
                R::Text(slot, lines[2], area.x + 14, area.y + 74, area.w - 28, 17, OneScreen::UI::Rgb(0xC8, 0xD4, 0xE8), none, R::FontSystem);
                R::Present(slot, 1);
                card = slot + 1;
            }
        }
        // The app shows a layer only while it keeps being presented (normally every frame).
        for (int round = 0; round < 10; round++)
        {
            for (int i = 0; i < 3; i++)
                OSD::Notify(lines[i]);
            for (int tick = 0; tick < 120; tick++)
            {
                if (card) OneScreen::UI::Record::Present(card - 1, 1);
                Sleep(Milliseconds(50));
            }
        }
        if (card)
            OneScreen::UI::Record::Hide(&s_unsupportedCard);
    }

    static bool OnMenuOpening(void)
    {
        if (!OneScreen::PhotoModeCanOpenMenu()) return false;
        const u32 photoKey = OneScreen::GetSettings().photoKey;
        if (photoKey != 0 && (Controller::GetKeysDown() & photoKey) == photoKey)
        {
            OneScreen::PhotoModeRequest(true);
            return false; // photo_key may include CTRPF's default Select hotkey
        }
        RefreshMenuNames();
        return true;
    }

    // Until the next boot or reload; the file's `auto` is not rewritten.
    // The game's bottom screen (the Rotom Dex map, Rotom's face to tap) on the top screen: off,
    // small panel, full view, the same as L + R (tester, 5 Dec: L + R wasn't easy to find).
    static void CycleBottomScreen(MenuEntry *entry)
    {
        OneScreen::CyclePanelMode();
        OneScreen::AutoPanelManualOverride();
        RefreshMenuNames();
        WriteLog(OneScreen::PanelStatus() + " (menu)", false);
    }

    static void ToggleAutoPanel(MenuEntry *entry)
    {
        OneScreen::AutoPanelSetEnabled(!OneScreen::AutoPanelEnabled());
        RefreshMenuNames();
        WriteLog(OneScreen::AutoPanelStatus() + " (menu)", false);
    }

    // Classic -> Bar -> Rail -> Classic; saved to the file (the first setting
    // the plugin writes back).
    static void CycleBattleLayout(MenuEntry *entry)
    {
        SetBattleLayout(OneScreen::NextBattleLayout(OneScreen::BattleScreenLayout()), "menu");
        RefreshMenuNames();
    }

    static void ToggleQuickReset(MenuEntry *entry)
    {
        (void)entry;
        OneScreen::Settings settings = OneScreen::GetSettings();
        settings.quickReset = !settings.quickReset;
        OneScreen::SetSettings(settings);
        std::string text;
        SaveSetting("display", "quick_reset", settings.quickReset ? "on" : "off", text);
        if (s_quickEntry != nullptr)
            s_quickEntry->Name() = std::string("Quick reset: ") + (settings.quickReset ? "on" : "off");
    }
    static const unsigned ShinyChoices[6] = { 8192, 4096, 2048, 1365, 1024, 512 };
    static void CycleShinyOdds(MenuEntry *entry)
    {
        (void)entry;
        OneScreen::Settings settings = OneScreen::GetSettings();
        int at = 0;
        for (int i = 0; i < 6; i++)
            if (ShinyChoices[i] == settings.shinyOdds) at = i;
        settings.shinyOdds = ShinyChoices[(at + 1) % 6];
        OneScreen::SetSettings(settings);
        OneScreen::ShinyOddsSet(settings.shinyOdds);
        std::string text;
        SaveSetting("display", "shiny_odds", std::to_string(settings.shinyOdds), text);
        WriteLog(Utils::Format("shiny odds: 1/%u", settings.shinyOdds), false);
        if (s_shinyEntry != nullptr)
            s_shinyEntry->Name() = Utils::Format("Shiny odds: 1/%u", settings.shinyOdds);
    }

    static void ToggleBattleSize(MenuEntry *entry)
    {
        const OneScreen::BattleSize now = OneScreen::GetSettings().battleSize;
        SetBattleSize(now == OneScreen::BattleSize::Medium ? OneScreen::BattleSize::Small
                      : now == OneScreen::BattleSize::Small ? OneScreen::BattleSize::ExtraSmall
                      : now == OneScreen::BattleSize::ExtraSmall ? OneScreen::BattleSize::Minimal : OneScreen::BattleSize::Medium);
        RefreshMenuNames();
    }

    static void CyclePartyBar(MenuEntry *entry)
    {
        const OneScreen::PartyBarMode mode = OneScreen::GetSettings().partyBar;
        SetPartyBar(mode == OneScreen::PartyBarMode::Menu ? OneScreen::PartyBarMode::Always
                    : mode == OneScreen::PartyBarMode::Always ? OneScreen::PartyBarMode::Off
                    : OneScreen::PartyBarMode::Menu);
        RefreshMenuNames();
    }

    static void ToggleInstantText(MenuEntry *entry)
    {
        SetInstantText(!OneScreen::GetSettings().instantText);
        RefreshMenuNames();
    }

    static void CycleBattleSpeed(MenuEntry *entry)
    {
        const auto &s = OneScreen::GetSettings();
        const auto next = s.battleMessages != s.battleBars ? OneScreen::BattleSpeed::Normal
            : s.battleMessages == OneScreen::BattleSpeed::Normal ? OneScreen::BattleSpeed::Fast
            : s.battleMessages == OneScreen::BattleSpeed::Fast ? OneScreen::BattleSpeed::Instant
            : OneScreen::BattleSpeed::Normal;
        SetBattleSpeed(next);
        RefreshMenuNames();
    }

    // Asks for the PC boxes; they open once the plugin menu closes.
    static void OpenPc(MenuEntry *entry)
    {
        std::vector<std::string> log;
        OneScreen::PcAnywhereRequest(s_game->offsets.sceneManager, "menu", log);
        for (const std::string &line : log)
            WriteLog(line, false);
        if (!log.empty())
        {
            MessageBox box("Open PC (Boxes)", log.back());
            box();
        }
    }

    static void QuickSave(MenuEntry *)
    {
        std::vector<std::string> log;
        OneScreen::QuickSaveRequest(s_game->offsets.sceneManager, log);
        for (const std::string &line : log) WriteLog(line, false);
    }

    static void ShowSettings(MenuEntry *entry)
    {
        const std::string text = OneScreen::DescribeSettings(OneScreen::GetSettings())
                                 + "\nauto panel now: " + (OneScreen::AutoPanelEnabled() ? "on" : "off");
        MessageBox box("Settings (/usum-onescreen.ini)", text);
        box();
    }

    static void ReloadSettings(MenuEntry *entry)
    {
        LoadSettings();
        RefreshMenuNames();
        const std::string text = OneScreen::DescribeSettings(OneScreen::GetSettings())
                                 + "\nProblems, if any, are in usum-onescreen.log.";
        MessageBox box("Settings reloaded", text);
        box();
    }

    static void RequestPhoto(MenuEntry *)
    {
        OneScreen::PhotoModeRequest(true);
        WriteLog("photo: requested (menu; close menu to enter)", false);
    }

    static void InitMenu(PluginMenu &menu)
    {
        MenuEntry *panel = s_panelEntry = new MenuEntry("Bottom screen on top", PanelEntry,
                                         "Shows the bottom screen on the top screen. The panel combo cycles: off, small panel, full view. "
                                         "Cursor controls and keys are set in usum-onescreen.ini.");
        menu += panel;
        panel->Enable();

        s_bottomEntry = new MenuEntry("Bottom screen", nullptr, CycleBottomScreen,
                                      "Show the game's own bottom screen on the top screen: off, a small panel, or the full "
                                      "view (L + R does the same anywhere). For the Rotom Dex map, or when the game asks you "
                                      "to tap Rotom.");
        menu += s_bottomEntry;
        s_autoEntry = new MenuEntry("Auto panel", nullptr, ToggleAutoPanel,
                                    "Switch between following the scene and staying as set. "
                                    "Lasts until the next boot; set auto in usum-onescreen.ini to keep it.");
        menu += s_autoEntry;
        s_layoutEntry = new MenuEntry("Battle layout", nullptr, CycleBattleLayout,
                                      "Change how the battle menu looks. Saved to usum-onescreen.ini.");
        menu += s_layoutEntry;
        s_partyBarEntry = new MenuEntry("Party bar", nullptr, CyclePartyBar,
                                        "The party bar in battle: only while choosing a command, always, or off. "
                                        "Saved to usum-onescreen.ini.");
        menu += s_partyBarEntry;
        s_battleSizeEntry = new MenuEntry("Battle size", nullptr, ToggleBattleSize,
                                          "The battle display: medium, or small (80 %, each part toward its corner). "
                                          "Saved to usum-onescreen.ini.");
        menu += s_battleSizeEntry;
        s_textEntry = new MenuEntry("Instant text", nullptr, ToggleInstantText,
            "Toggle instant typing. Page ends still need a press. Saved to usum-onescreen.ini.");
        menu += s_textEntry;
        menu += s_resetNowEntry = new MenuEntry("Quick reset now", nullptr, [](MenuEntry *) {
                                  // The game's own soft reset (L + R + Start), held for a moment.
                                  OneScreen::ButtonsPress(Key::L | Key::R | Key::Start, 30);
                              },
                              "Soft reset straight back to your save (the opening, title and Continue are pressed for you). Hold B to stop at the title.");
        s_quickEntry = new MenuEntry("Quick reset", nullptr, ToggleQuickReset,
                                     "On: L + R + Start resets straight back to your save. Off: the normal title.");
        menu += s_quickEntry;
        s_shinyEntry = new MenuEntry("Shiny odds", nullptr, CycleShinyOdds,
                                     "Shiny odds per roll: 1/8192, 1/4096 (the game's), 1/2048, 1/1365 (the Shiny Charm's), 1/1024, 1/512. The Shiny Charm and SOS chains still add their rolls.");
        menu += s_shinyEntry;
        s_speedEntry = new MenuEntry("Battle speed", nullptr, CycleBattleSpeed,
            "Cycle Normal, Fast, Instant for message waits and HP/EXP bars. Saved to usum-onescreen.ini.");
        menu += s_speedEntry;
        menu += s_pcEntry = new MenuEntry("Open PC (Boxes)", nullptr, OpenPc,
                              "Open the PC boxes here, as at a Pokemon Center PC. Works in the overworld "
                              "when nothing else is going on; they open when this menu closes. "
                              "pc_key in usum-onescreen.ini sets a button combo for it.");
        menu += s_photoEntry = new MenuEntry("Photo mode (close menu to enter)", nullptr, RequestPhoto,
            "Freeze the game and hide plugin overlays after closing this menu. "
            "Exit with photo_key, or B when no combo is configured. photo on|off|status also works.");
        menu += s_saveEntry = new MenuEntry("Quick save", nullptr, QuickSave,
                              "Save your adventure through the game's save flow after closing this menu. "
                              "Only available in the idle overworld. save_key sets an optional combo.");
        menu += s_viewEntry = new MenuEntry("View settings", nullptr, ShowSettings,
                              "Show the settings in use, read from /usum-onescreen.ini at boot.");
        menu += s_reloadEntry = new MenuEntry("Reload settings file", nullptr, ReloadSettings,
                              "Read /usum-onescreen.ini again. Problems go to usum-onescreen.log.");
        RefreshMenuNames();
    }

    int main(void)
    {
        // First, before the heap fragments (UI/ScreenBuffer.hpp).
        const bool bufferOk = OneScreen::UI::ScreenBuffer::Init();
#ifdef STARS_TEST_UNSUPPORTED
        s_game = nullptr;
#endif
        if (s_game == nullptr)
        {
            // Unsupported title or version: show what was detected so the
            // offset table can be checked, then stay out of the game's way.
            std::string msg = Utils::Format("USUM One Screen: unsupported game %016llX v%u (0x%04X)",
                                            Process::GetTitleID(), Process::GetVersion(), Process::GetVersion());
            WriteLog(msg, true);
            // Stars Deluxe: say what is wrong in words a player can act on (it said only the title
            // id and version, under the plugin's old name, for a few seconds). Shown for a minute;
            // the game runs unchanged meanwhile.
            const u64 tid = Process::GetTitleID();
            const bool ultraSun = tid == 0x00040000001B5000ULL, ultraMoon = tid == 0x00040000001B5100ULL;
            const char *const lines[] = {
                "Stars Deluxe is not active.",
                ultraSun ? "It needs the Pokemon Ultra Sun v1.2 update."
                         : ultraMoon ? "It needs the Pokemon Ultra Moon v1.2 update." : "It works with Pokemon Ultra Sun only.",
                ultraSun || ultraMoon ? "Install the update in the app, then start the game again."
                                      : "This game runs without Stars Deluxe.",
            };
            ShowNotActive(lines);
            // The plain game needs its bottom screen (the name keyboard at New Game, the menus):
            // the app shows only the top one until the plugin asks, so ask for the corner panel
            // (testers stuck at "Your name?" without the v1.2 update, alpha.9).
            OneScreen::UI::Record::SetPanel(1, false, 0, 0);
            return 0;
        }

        std::string msg = Utils::Format("USUM One Screen: %s %016llX v%u (0x%04X)",
                                        s_game->name, s_game->titleId, s_game->version, s_game->version);
        std::string hooks;
        const bool hooksOk = OneScreen::VerifyHooks(*s_game, hooks);
        WriteLog(msg + "\n" + hooks + (hooksOk ? "hooks: all ok" : "hooks: FAILED, nothing will be patched"), true);
        WriteLog(Utils::Format("screen buffer: %u KB%s; ", (unsigned)(OneScreen::UI::ScreenBuffer::Bytes / 1024),
                               bufferOk ? "" : ", NO MEMORY (native screens stay hidden)")
                     + OneScreen::UI::ScreenBuffer::HeapStatus(),
                 false);
        // Stars Deluxe: the version line stays in the log; nothing over the game at startup.
        if (!hooksOk)
        {
            static const char *const lines[] = { "Stars Deluxe is not active.", "It needs the Pokemon Ultra Sun v1.2 update.",
                                                 "Install the update in the app, then start the game again." };
            ShowNotActive(lines);
            OneScreen::UI::Record::Init();
            OneScreen::UI::Record::SetPanel(1, false, 0, 0);   // the plain game's bottom screen, as above
            return 0;
        }

        LoadSettings();

        OneScreen::BattleScreenSetEnabled(true);
        // Before the panel: its callback takes the screenshots, so it must
        // run after the native menus have drawn.
        OneScreen::StartXMenu();
        OneScreen::StartKeyboard();
        OneScreen::StartPokedex();
        OneScreen::StartSubScreens();
        OneScreen::StartBag();
        OneScreen::StartMap();
        OneScreen::StartRotomPrompt();
        OneScreen::StartPartyScreen();
        OneScreen::StartBoxes();
        OneScreen::StartThemeScreen();
        OneScreen::StartSidePanels();
        OneScreen::StartPanel(OneScreen::PanelMode::Off, s_game->offsets.gxDisplayTransfer.address,
                              s_game->offsets.gxTextureCopy.address);
        OneScreen::StartActions();
        WriteLog(OneScreen::UI::StartGpuQuad(s_game->offsets.gxDisplayTransfer.address), false);

        std::string cursorReport;
        OneScreen::StartCursor(s_game->offsets.hidTouchRead.address, cursorReport);
        WriteLog(cursorReport, false);

        std::string buttonsReport;
        OneScreen::StartButtons(s_game->offsets.hidPadRead.address, buttonsReport);
        WriteLog(buttonsReport, false);

        std::string pcReport;
        OneScreen::StartPcAnywhere(pcReport);
        WriteLog(pcReport, false);

        std::string widescreenReport;
        OneScreen::StartWidescreen(widescreenReport);
        WriteLog(widescreenReport, false);

        // A soft reset a moment ago (its note is under a minute old): straight back to the save.
        if (File::Exists(QuickResetPath) == 1)
        {
            File note;
            std::string t(24, '\0');
            if (File::Open(note, QuickResetPath, File::READ) == File::SUCCESS)
            {
                note.Read(&t[0], (u32)std::min<u64>(note.GetSize(), 23));
                note.Close();
            }
            File::Remove(QuickResetPath);
            const u64 at = std::strtoull(t.c_str(), nullptr, 10);
            const bool quick = OneScreen::GetSettings().quickReset && at != 0 && osGetTime() >= at && osGetTime() - at < 60000;
            OneScreen::TitleScreenQuickReset(quick);
            WriteLog(quick ? "quick reset: on (back to Continue)" : "quick reset: note too old, normal title", false);
        }

        std::string shinyReport;
        OneScreen::StartShinyOdds(shinyReport);
        OneScreen::ShinyOddsSet(OneScreen::GetSettings().shinyOdds);
        WriteLog(shinyReport, false);

        PluginMenu *menu = new PluginMenu("Stars Deluxe", 0, 1, 0,
                                          "Top-screen-only play for Ultra Sun / Ultra Moon.");

        menu->SynchronizeWithFrame(true);
        menu->OnOpening = OnMenuOpening;

        InitMenu(*menu);

        menu->Run();

        delete menu;

        return 0;
    }
}
