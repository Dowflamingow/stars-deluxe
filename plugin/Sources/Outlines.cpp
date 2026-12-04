#include "Outlines.hpp"

#include <CTRPluginFramework.hpp>
#include <cstring>

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // The game sets up its edge (outline) pass through one small setter in the main image:
    //     add r0, r0, r1, lsl #2
    //     str r2, [r0, #4]        <- the store that turns a model's edge drawing on
    //     bx  lr
    // Replacing the store with a no-op leaves the models, their textures, lighting and
    // shadows as they are and only stops the edge lines (the Sun/Moon "no outlines" patch,
    // found by Kaphotics; the same code is in Ultra Sun / Ultra Moon v1.2). The plugin's own
    // 2D drawing does not go through it.
    //
    // The address differs per game and version, so the instruction is found by its bytes
    // and checked before every write.
    static const u8 Pattern[8] = { 0x01, 0x01, 0x80, 0xE0, 0x04, 0x20, 0x80, 0xE5 };
    static const u32 Store = 0xE5802004, Nop = 0xE320F000;
    static const u32 CodeStart = 0x00100000, CodeEnd = 0x006A6000;
    static const u32 KnownUltraSun12 = 0x0042FBA0;

    static u32 s_site = 0;      // address of the pattern, 0: not looked for yet, 1: not found

    static bool Matches(u32 address)
    {
        if (!Process::CheckAddress(address, MEMPERM_READ) || !Process::CheckAddress(address + 7, MEMPERM_READ))
            return false;
        // The first instruction, then either form of the second (stock or already patched).
        if (std::memcmp((const void *)address, Pattern, 4) != 0)
            return false;
        const u32 second = *(const u32 *)(address + 4);
        return second == Store || second == Nop;
    }

    static u32 Find(void)
    {
        if (Matches(KnownUltraSun12))
            return KnownUltraSun12;
        u32 found = 0;
        int count = 0;
        for (u32 a = CodeStart; a + 8 <= CodeEnd; a += 4)
        {
            if ((a & 0xFFF) == 0 && !Process::CheckAddress(a, MEMPERM_READ))
            {
                a += 0xFFC;
                continue;
            }
            if (*(const u32 *)a == 0xE0800101 && *(const u32 *)(a + 4) == Store)
            {
                found = a;
                if (++count > 1)
                    return 1;   // not unique: do not guess
            }
        }
        return count == 1 ? found : 1;
    }

    std::string SetModelOutlines(bool show)
    {
        if (s_site == 0)
            s_site = Find();
        if (s_site <= 1)
            return "outlines: edge setter not found in this game version; left as they are";
        if (!Matches(s_site))
            return Utils::Format("outlines: code at %08lX changed; left as it is", s_site);
        const u32 want = show ? Store : Nop;
        if (*(const u32 *)(s_site + 4) != want && !Process::Patch(s_site + 4, want))
            return Utils::Format("outlines: could not write %08lX", s_site + 4);
        return Utils::Format("outlines: %s (%08lX)", show ? "on, as the game draws them" : "removed", s_site + 4);
    }
}
