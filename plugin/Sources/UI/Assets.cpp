#include "UI/Assets.hpp"
#include "UI/Record.hpp"

#include <atomic>
#include <malloc.h>
#include <new>

#include <3ds.h>
#include <CTRPluginFramework.hpp>

namespace OneScreen
{
namespace UI
{
    using namespace CTRPluginFramework;

    // Current text language (0-9, 2 = English), as in Screens/Map.cpp.
    static const u32 LanguageByte = 0x671A10;

    static std::atomic<int> s_state{ (int)AssetsState::NotStarted };
    static Task *s_task = nullptr;
    static GameAssets *s_assets = nullptr;      // kept for the plugin's life once loaded

    // Written by the Task, read by the plugin thread once the state is
    // Ready or Failed.
    static std::vector<std::string> s_taskLog;
    static u32 s_loadMs = 0;
    static u32 s_keptBytes = 0;                 // computed from the parts
    static s32 s_heapDelta = 0;                 // heap in use after - before

    static bool s_logged = false;               // plugin thread

    static u32 KeptBytes(const GameAssets &a)
    {
        size_t n = a.font.Bytes();
        for (const Image &image : a.icons)
            n += image.rgba.capacity();
        for (const Image &image : a.balls)
            n += sizeof(Image) + image.rgba.capacity();
        n += a.moves.capacity() * sizeof(MoveInfo);
        for (const std::string &s : a.typeNames)
            n += sizeof(std::string) + s.capacity();
        for (const std::string &s : a.moveDescriptions)
            n += sizeof(std::string) + s.capacity();
        for (const std::string &s : a.moveNames)
            n += sizeof(std::string) + s.capacity();
        return (u32)n;
    }

    // The game's own copy of its menu font (it loads the one for its language: Latin and
    // Japanese, or Korean and Chinese too): an FFNT whose FINF/TGLP blocks have the geometry of
    // the RomFS font just read. Its glyph sheets live in the linear heap; the system's shared
    // font (another cell size) is skipped. 0 if none.
    static u32 FindResidentFont(const FfntInfo &want)
    {
        const auto get16 = [](const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); };
        const auto get32 = [](const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); };
        u32 best = 0, bestSheets = 0;
        static const u32 ranges[][2] = { { 0x14000000, 0x1C000000 }, { 0x30000000, 0x40000000 } };
        for (const auto &range : ranges)
        {
            for (u32 addr = range[0]; addr < range[1];)
            {
                MemInfo mi;
                PageInfo pi;
                if (R_FAILED(svcQueryMemory(&mi, &pi, addr)) || mi.size == 0)
                    break;
                const u32 end = mi.base_addr + mi.size;
                if (mi.state != MEMSTATE_FREE && (mi.perm & MEMPERM_READ) != 0)
                {
                    for (u32 p = (mi.base_addr + 3) & ~3u; p + 0x20 <= end; p += 4)
                    {
                        if (*reinterpret_cast<const volatile u32 *>((uintptr_t)p) != 0x464E4946)   // "FINF"
                            continue;
                        const u8 *finf = reinterpret_cast<const u8 *>((uintptr_t)p);
                        const u32 tglp = get32(finf + 0x14);
                        if (get32(finf + 4) != 0x20 || tglp < p + 0x20 || tglp + 0x18 > end)
                            continue;
                        const u8 *t = reinterpret_cast<const u8 *>((uintptr_t)tglp);
                        if (std::memcmp(t - 8, "TGLP", 4) != 0 || t[0] != want.cellW || t[1] != want.cellH
                            || get16(t + 10) != want.sheetFormat || get16(t + 12) != want.cellsPerRow
                            || get16(t + 16) != want.sheetW)
                            continue;
                        if (best == 0 || t[2] > bestSheets)
                        {
                            best = p;
                            bestSheets = t[2];
                        }
                    }
                }
                if (end <= addr)
                    break;
                addr = end;
            }
        }
        return best;
    }

    // The game's own font, found once the field is first reached (the game has loaded the font of
    // its language by then; at the title or a first boot's language list it may not have).
    static GameFont s_residentFont;
    static FontInfo s_residentInfo;
    static Task *s_residentTask = nullptr;
    static volatile int s_residentState = 0;     // 0 not tried, 1 looking, 2 done (log pending), 3 logged
    static std::string s_residentLog;
    static u32 s_residentTries = 0, s_residentChecks = 0;

    static s32 ResidentTask(void *)
    {
        const GameAssets *assets = s_assets;
        const u64 t0 = svcGetSystemTick();
        const u32 finf = assets != nullptr ? FindResidentFont(assets->font.Info()) : 0;
        const u32 scanMs = (u32)((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC);
        std::string error;
        if (finf != 0 && s_residentFont.LoadResident(finf, error))
        {
            const GameFont &f = s_residentFont;
            s_residentFont.Describe(s_residentInfo);
            __sync_synchronize();
            SetGameFontOverride(&s_residentFont);
            Record::SetFontInfo((uint32_t)(uintptr_t)&s_residentInfo);
            s_residentLog = Utils::Format("assets: font: the game's own at %08lX (%lu sheets, %lu characters: kana %lu, "
                                          "han %lu, hangul %lu, name characters %lu; found in %lu ms)",
                                          finf, (u32)f.Info().sheetCount, (u32)f.CountCodes(0, 0xFFFF),
                                          (u32)f.CountCodes(0x3040, 0x30FF), (u32)f.CountCodes(0x4E00, 0x9FFF),
                                          (u32)f.CountCodes(0xAC00, 0xD7A3), (u32)f.CountCodes(0xE800, 0xEE26), scanMs);
        }
        else
            s_residentLog = Utils::Format("assets: font: the game's own not found%s (%lu ms); Latin and kana only",
                                          finf != 0 ? (" (" + error + ")").c_str() : "", scanMs);
        s_residentState = 2;
        return 0;
    }

    static void UpdateResidentFont(const std::string &scene, std::vector<std::string> &log)
    {
        if (s_residentState == 0 && scene == "FieldRo" && s_residentTries < 3 && s_assets != nullptr)
        {
            s_residentTries++;
            s_residentState = 1;
            if (s_residentTask == nullptr)
                s_residentTask = new (std::nothrow) Task(ResidentTask, nullptr, -1);
            if (s_residentTask == nullptr || s_residentTask->Start() != 0)
            {
                log.push_back("assets: font: no task to look for the game's own");
                s_residentState = 3;
            }
            return;
        }
        if (s_residentState == 2)
        {
            log.push_back(s_residentLog);
            s_residentLog.clear();
            s_residentState = 3;
        }
        // Every ~5 s: still where the game loaded it? If not, back to the RomFS rows and look again
        // in the field (the font of another language after a first boot's language list, say).
        if (s_residentState == 3 && GameFontOverride() == &s_residentFont && ++s_residentChecks % 300 == 0
            && !s_residentFont.StillResident())
        {
            SetGameFontOverride(nullptr);
            static FontInfo s_fileInfo;
            s_assets->font.Describe(s_fileInfo);
            Record::SetFontInfo((uint32_t)(uintptr_t)&s_fileInfo);
            log.push_back("assets: font: the game's own moved; back to Latin and kana, looking again");
            s_residentState = 0;
        }
    }

    static s32 LoadTask(void *)
    {
        const s32 heapBefore = mallinfo().uordblks;
        const u64 start = svcGetSystemTick();
        u8 lang = 0xFF;
        Process::Read8(LanguageByte, lang);
        static const u32 lowPath[3] = { 0, 0, 0 };
        const FS_Path archive = { PATH_EMPTY, 1, "" };
        const FS_Path file = { PATH_BINARY, sizeof(lowPath), lowPath };
        Handle handle = 0;
        const Result res = FSUSER_OpenFileDirectly(&handle, ARCHIVE_ROMFS, archive, file, FS_OPEN_READ, 0);
        if (R_FAILED(res))
        {
            s_taskLog.push_back(Utils::Format("assets: can't open the RomFS (0x%08lX), fallback look", (u32)res));
            s_state.store((int)AssetsState::Failed, std::memory_order_release);
            return 0;
        }
        GameAssets *assets = new (std::nothrow) GameAssets();
        if (assets == nullptr)
        {
            FSFILE_Close(handle);
            s_taskLog.push_back("assets: no memory, fallback look");
            s_state.store((int)AssetsState::Failed, std::memory_order_release);
            return 0;
        }
        const RomfsRead read = [handle](uint64_t offset, void *dst, u32 size) {
            u32 got = 0;
            return R_SUCCEEDED(FSFILE_Read(handle, &got, offset, dst, size)) && got == size;
        };
        LoadGameAssets(read, lang, *assets, s_taskLog);
        FSFILE_Close(handle);
        s_loadMs = (u32)((svcGetSystemTick() - start) / CPU_TICKS_PER_MSEC);
        s_keptBytes = KeptBytes(*assets);
        s_heapDelta = (s32)mallinfo().uordblks - heapBefore;
        s_assets = assets;
        // Stars Deluxe: the host draws game-font text from this font's glyphs, in HD.
        static FontInfo s_fontInfo;
        assets->font.Describe(s_fontInfo);
        if (s_fontInfo.glyphs != 0)
            Record::SetFontInfo((uint32_t)(uintptr_t)&s_fontInfo);
        __sync_synchronize();   // the set is complete before any thread can see it
        PublishGameAssets(assets);
        s_state.store((int)AssetsState::Ready, std::memory_order_release);
        return 0;
    }

    AssetsState AssetsStatus(void)
    {
        return (AssetsState)s_state.load(std::memory_order_acquire);
    }

    const char *AssetsStateName(AssetsState state)
    {
        switch (state)
        {
            case AssetsState::NotStarted: return "not started";
            case AssetsState::Loading:    return "loading";
            case AssetsState::Ready:      return "ready";
            case AssetsState::Failed:     return "failed";
        }
        return "?";
    }

    const GameAssets *Assets(void)
    {
        return AssetsStatus() == AssetsState::Ready ? s_assets : nullptr;
    }

    bool AssetsReady(void)
    {
        return Assets() != nullptr;
    }

    const GameFont *GameFontOrNull(void)
    {
        const GameAssets *a = Assets();
        if (a == nullptr)
            return nullptr;
        if (const GameFont *own = GameFontOverride())
            return own;
        return a->font.Ready() ? &a->font : nullptr;
    }

    bool HaveGameFont(void)
    {
        return GameFontOrNull() != nullptr;
    }

    const Image *AssetIcon(GameIcon icon)
    {
        const GameAssets *a = Assets();
        return a != nullptr ? a->Icon(icon) : nullptr;
    }

    const Image *AssetBall(u16 ballItem)
    {
        const GameAssets *a = Assets();
        return a != nullptr ? a->Ball(ballItem) : nullptr;
    }

    MoveInfo AssetMove(u16 move)
    {
        const GameAssets *a = Assets();
        return a != nullptr ? a->Move(move) : MoveInfo();
    }

    std::string AssetMoveDescription(u16 move)
    {
        const GameAssets *a = Assets();
        return a != nullptr && move < a->moveDescriptions.size() ? a->moveDescriptions[move] : std::string();
    }

    std::string AssetMoveName(u16 move, const std::string &fallback)
    {
        const GameAssets *a = Assets();
        const std::string name = a != nullptr ? a->MoveName(move) : "";
        return name.empty() ? fallback : name;
    }

    std::string AssetTypeName(u8 type, const std::string &fallback)
    {
        const GameAssets *a = Assets();
        const std::string name = a != nullptr ? a->TypeName(type) : "";
        return name.empty() ? fallback : name;
    }

    void RequestAssets(void)
    {
        if (AssetsStatus() != AssetsState::NotStarted)
            return;
        s_task = new (std::nothrow) Task(LoadTask, nullptr, -1);
        if (s_task == nullptr)
        {
            s_taskLog.push_back("assets: no memory for the load task, fallback look");
            s_state.store((int)AssetsState::Failed, std::memory_order_release);
            return;
        }
        s_state.store((int)AssetsState::Loading, std::memory_order_release);
        s_task->Start();
    }

    void AssetsUpdate(const std::string &scene, std::vector<std::string> &log)
    {
        const AssetsState state = AssetsStatus();
        if (state == AssetsState::NotStarted)
        {
            // The title menu too: its HD card is drawn in the game's own font (the game is idle
            // there, so the RomFS read doesn't compete with it).
            // A first boot with no save skips the title menu: the language screen starts the intro
            // (its message box is drawn in HD too, and fell back to the larger stand-in font).
            if (scene == "FieldRo" || scene == "TitleMenu" || scene == "LangSelect")
            {
                log.push_back("assets: loading (" + scene + " reached)");
                RequestAssets();
            }
            return;
        }
        if (state == AssetsState::Ready && s_logged)
            UpdateResidentFont(scene, log);
        if (s_logged || (state != AssetsState::Ready && state != AssetsState::Failed))
            return;
        s_logged = true;
        log.insert(log.end(), s_taskLog.begin(), s_taskLog.end());
        s_taskLog.clear();
        s_taskLog.shrink_to_fit();
        if (state == AssetsState::Ready)
            log.push_back(AssetsSummary());
    }

    std::string AssetsSummary(void)
    {
        const AssetsState state = AssetsStatus();
        std::string s = std::string("assets: ") + AssetsStateName(state);
        if (state != AssetsState::Ready)
            return s;
        return s + Utils::Format(", loaded in %lu ms, %lu KB kept (heap +%ld KB), game font %s", s_loadMs,
                                 s_keptBytes / 1024, s_heapDelta / 1024, HaveGameFont() ? "on" : "off");
    }
}
}
