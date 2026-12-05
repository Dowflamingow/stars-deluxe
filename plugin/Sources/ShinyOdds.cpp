#include "ShinyOdds.hpp"

#include <CTRPluginFramework.hpp>
#include <cstdio>

using namespace CTRPluginFramework;

namespace
{
    // Ultra Sun v1.2 (see docs/research/shiny-notes.md for how these were found).
    typedef u32 (*RandFn)(void);
    typedef u32 (*RareFn)(u32 id, u32 pid);        // pml IsRare: 1 if shiny
    typedef u32 (*PidFn)(u32 id, u32 pid);         // MakeRare / MakeNotRare: the PID made (not) shiny
    const RandFn GameRand = (RandFn)0x0031C614;
    const RareFn IsRare = (RareFn)0x00323A20;
    const PidFn MakeRare = (PidFn)0x00323C70;
    const PidFn MakeNotRare = (PidFn)0x00323CD4;

    const u32 RollSite = 0x00320D30, RollWord = 0xEB000B3A;           // bl IsRare, in the roll loop
    const u32 LockSite = 0x00320D58, LockWord = 0xEB000BDD;           // bl MakeNotRare (the lock)
    const u32 LockWordOff = 0xE1A00001;                               // our earlier "mov r0, r1"
    const u32 Cave = 0x005BB880;                                      // zero padding after Fps60's cave

    volatile u32 s_odds = 4096;
    volatile bool s_force = false;
    volatile bool s_charm = false;
    volatile u32 s_rolls = 0, s_shinies = 0, s_lastCount = 0, s_lastLockedCount = 0;

    // A random number in [0, 1) scaled to 2^32, from the game's own generator.
    u32 Chance(void) { return GameRand(); }

    // One roll's verdict at the chosen odds; may turn `pid` shiny (better odds) or plain (worse).
    bool RollOnce(u32 id, u32 &pid)
    {
        s_rolls++;
        const bool natural = IsRare(id, pid) != 0;
        if (s_force)
        {
            if (!natural) pid = MakeRare(id, pid);
            s_shinies++;
            return true;
        }
        const u32 odds = s_odds;
        if (odds == 4096)
        {
            if (natural) s_shinies++;
            return natural;
        }
        if (odds < 4096)
        {
            // Better: a plain roll becomes shiny with the extra chance, so each roll is 1 in `odds`.
            if (natural) { s_shinies++; return true; }
            const u64 extra = ((u64)(4096 - odds) << 32) / ((u64)odds * 4095);   // (4096/odds - 1) / 4095
            if (Chance() < (u32)(extra > 0xFFFFFFFFull ? 0xFFFFFFFFull : extra))
            {
                pid = MakeRare(id, pid);
                s_shinies++;
                return true;
            }
            return false;
        }
        // Worse: a natural shiny stays one with probability 4096 / odds; otherwise made plain.
        if (!natural) return false;
        if (Chance() < (u32)(((u64)4096 << 32) / odds)) { s_shinies++; return true; }
        pid = MakeNotRare(id, pid);
        return false;
    }
}

namespace
{
    [[maybe_unused]] bool ExtraRolls(u32 id, u32 &pid, u32 n);
    // `n` more rolls folded into this one (each a 1-in-odds chance): the Shiny Charm's two
    // extra rolls for Pokemon the game rolls only once.
    bool ExtraRolls(u32 id, u32 &pid, u32 n)
    {
        for (u32 i = 0; i < n; i++)
        {
            s_rolls++;
            if (Chance() < (u32)(((u64)1 << 32) / s_odds))
            {
                pid = MakeRare(id, pid);
                s_shinies++;
                return true;
            }
        }
        return false;
    }
}

// From the roll loop (in place of bl IsRare): r0 id, r1 pid, r2 the spec (its PID at +8).
extern "C" u32 StarsRareRoll(u32 id, u32 pid, u8 *spec)
{
    s_lastCount = spec[35];
    u32 p = pid;
    const bool rare = RollOnce(id, p);
    // (No Shiny Charm bonus here: the game also rolls about 80 PIDs it never shows at every
    // battle start, once each, which a "one roll means a gift" rule would have boosted too.)
    if (p != pid)
    {
        *(u32 *)(spec + 8) = p;
        *(u32 *)(spec + 12) = 0;
    }
    return rare ? 1 : 0;
}

// From the old lock (in place of bl MakeNotRare): r0 id, r1 a random PID, r2 the spec. The fixed
// encounters get the same rolls as everything else: the spec's roll count (at least one).
extern "C" u32 StarsLockedPid(u32 id, u32 pid, u8 *spec)
{
    u32 count = spec[35] ? spec[35] : 1;
    if (s_charm && count < 3)
        count = 3;   // the Shiny Charm's two extra rolls, as for wild Pokemon
    s_lastLockedCount = spec[35];
    for (u32 i = 0; i < count; i++)
    {
        if (i > 0) pid = GameRand();
        if (RollOnce(id, pid)) return pid;
    }
    return pid;
}

namespace OneScreen
{
    static u32 BranchLink(u32 from, u32 to) { return 0xEB000000 | (((to - from - 8) >> 2) & 0x00FFFFFF); }

    bool StartShinyOdds(std::string &report)
    {
        u32 roll = 0, lock = 0;
        if (!Process::Read32(RollSite, roll) || !Process::Read32(LockSite, lock) || roll != RollWord
            || (lock != LockWord && lock != LockWordOff))
        {
            char t[96];
            std::snprintf(t, sizeof(t), "shiny odds: not installed (%08lX %08lX)", (unsigned long)roll, (unsigned long)lock);
            report = t;
            return false;
        }
        for (u32 i = 0; i < 6 * 4; i += 4)
            if (*(const u32 *)(Cave + i) != 0)
            {
                report = "shiny odds: cave not free, not installed";
                return false;
            }
        // Cave: "mov r2, r4; ldr pc, [pc, #-4]; .word target" twice (r4 holds the spec).
        const u32 cave[6] = { 0xE1A02004, 0xE51FF004, (u32)&StarsRareRoll,
                              0xE1A02004, 0xE51FF004, (u32)&StarsLockedPid };
        for (u32 i = 0; i < 6; i++)
            Process::Patch(Cave + i * 4, cave[i]);
        Process::Patch(RollSite, BranchLink(RollSite, Cave));
        Process::Patch(LockSite, BranchLink(LockSite, Cave + 12));
        __asm__ volatile("svc 0x94" ::: "r0", "memory");
        report = "shiny odds: installed (roll 0x320D30, lock 0x320D58)";
        return true;
    }

    void ShinyOddsSet(unsigned odds)
    {
        s_odds = odds < 256 ? 256 : odds > 16384 ? 16384 : odds;
    }

    void ShinyOddsForce(bool on) { s_force = on; }
    void ShinyOddsSetCharm(bool has) { s_charm = has; }

    std::string ShinyOddsStatus(void)
    {
        char t[160];
        std::snprintf(t, sizeof(t), "shiny odds: 1/%lu%s%s, rolls %lu, shiny %lu, last roll count %lu, last locked count %lu",
                      (unsigned long)s_odds, s_force ? " (forced)" : "", s_charm ? " charm" : "", (unsigned long)s_rolls, (unsigned long)s_shinies,
                      (unsigned long)s_lastCount, (unsigned long)s_lastLockedCount);
        return t;
    }
}
