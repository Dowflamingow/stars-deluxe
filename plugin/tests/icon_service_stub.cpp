// Host tests: the Pokemon icon service has no RomFS here, so no icons (screens draw without).
#include "UI/IconService.hpp"

namespace OneScreen { namespace UI { namespace Icons {
    u16 Index(u16, u8, u8, bool, std::vector<std::string> &) { return 0; }
    u16 Index(u16, u8, u8, bool) { return 0; }
    bool Load(const u16 *, u32, std::vector<std::string> &) { return false; }
    bool LoadAndCheck(const u16 *, bool *ready, u32 count, std::vector<std::string> &)
    {
        for (u32 i = 0; i < count; i++) ready[i] = false;
        return false;
    }
    void Lock(void) {}
    void Unlock(void) {}
    const PokeIcon *Find(u16) { return nullptr; }
} } }

// Tests that don't link UI/PokeIcons.cpp: drawing an icon is never reached (Find is null),
// but the calls must link. Weak, so tests that do link PokeIcons.cpp use the real ones.
namespace OneScreen { namespace UI {
    __attribute__((weak)) void DrawPokeIcon(Canvas &, const PokeIcon &, s32, s32, u8) {}
    __attribute__((weak)) void DrawPokeIconIn(Canvas &, const PokeIcon &, const Rect &, u8) {}
} }
