#include "BoxData.hpp"

#include <cstdio>

namespace OneScreen
{
    BoxCursorKind BoxCursorKindOf(u32 cursor)
    {
        if (cursor < BoxSlots)
            return BoxCursorKind::Slot;
        if (cursor < BoxCursorParty + BoxPartySlots)
            return BoxCursorKind::Party;
        if (cursor == BoxCursorName)
            return BoxCursorKind::Name;
        if (cursor == BoxCursorBoxList)
            return BoxCursorKind::BoxList;
        return BoxCursorKind::Other;
    }

    // Lands on `target` with one move the game makes the same way from anywhere: a step along
    // a box row or along a party row (30-31, 32-33, 34-35), or down from the last box slot
    // onto the Box List button.
    static BoxNavMove StepOnto(u32 target)
    {
        BoxNavMove m;
        m.remap = true;
        m.target = target;
        if (target == BoxCursorBoxList)
        {
            m.from = BoxSlots - 1;
            m.dir = BoxNavDown;
        }
        else if (target >= BoxCursorParty)
        {
            const bool right = (target - BoxCursorParty) % 2 == 1;
            m.from = right ? target - 1 : target + 1;
            m.dir = right ? BoxNavRight : BoxNavLeft;
        }
        else
        {
            const bool first = target % BoxColumns == 0;
            m.from = first ? target + 1 : target - 1;
            m.dir = first ? BoxNavLeft : BoxNavRight;
        }
        return m;
    }

    BoxNavMove BoxNavFor(u32 cursor, u32 dir)
    {
        const u32 last = BoxColumns - 1;
        switch (BoxCursorKindOf(cursor))
        {
        case BoxCursorKind::Slot:
        {
            const u32 row = cursor / BoxColumns, col = cursor % BoxColumns;
            if (dir == BoxNavDown && row == BoxRows - 1)
                return StepOnto(BoxCursorParty + col);
            if (dir == BoxNavLeft && col == 0)
                return StepOnto(cursor + last);         // round to the row's end
            if (dir == BoxNavRight && col == last)
                return StepOnto(cursor - last);
            break;
        }
        case BoxCursorKind::Party:
        {
            const u32 i = cursor - BoxCursorParty;
            if (dir == BoxNavLeft)
                return StepOnto(BoxCursorParty + (i + BoxPartySlots - 1) % BoxPartySlots);
            if (dir == BoxNavRight)
                return StepOnto(BoxCursorParty + (i + 1) % BoxPartySlots);
            if (dir == BoxNavUp)
                return StepOnto((BoxRows - 1) * BoxColumns + i);   // the box slot above it
            if (dir == BoxNavDown)
                return StepOnto(BoxCursorBoxList);
            break;
        }
        case BoxCursorKind::BoxList:
            if (dir == BoxNavUp)                        // the pill sits under the last party slot
                return StepOnto(BoxCursorParty + BoxPartySlots - 1);
            break;
        default:
            break;
        }
        return BoxNavMove();
    }

    BoxNavMove BoxNavTo(u32 target)
    {
        return StepOnto(target);
    }

    u32 BoxNavPick(u32 dirs)
    {
        for (u32 dir : { (u32)BoxNavUp, (u32)BoxNavDown, (u32)BoxNavLeft, (u32)BoxNavRight })
            if (dirs & dir)
                return dir;
        return 0;
    }

    u32 BoxNavStickDir(int x, int y)
    {
        const int dead = 40;
        const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        if (ax <= dead && ay <= dead)
            return 0;
        if (ay >= ax)
            return y > 0 ? BoxNavUp : BoxNavDown;
        return x > 0 ? BoxNavRight : BoxNavLeft;
    }

    u32 BoxNavCaptured(u32 cursor)
    {
        u32 keys = 0;
        for (u32 dir : { (u32)BoxNavUp, (u32)BoxNavDown, (u32)BoxNavLeft, (u32)BoxNavRight })
            if (BoxNavFor(cursor, dir).remap)
                keys |= dir;
        return keys;
    }

    BoxMode BoxModeFromListener(u32 offset)
    {
        switch (offset)
        {
        case BoxCroIdle:     return BoxMode::Idle;
        case BoxCroModal:
        case BoxCroMessage:  return BoxMode::Modal;
        case BoxCroCarrying: return BoxMode::Carrying;
        default:             return BoxMode::Unknown;
        }
    }

    const char *BoxModeName(BoxMode mode)
    {
        static const char *const names[] = {"unknown", "idle", "modal", "carrying"};
        return (u32)mode < 4 ? names[(u32)mode] : "?";
    }

    std::string BoxNameText(const u16 *units, u32 tray)
    {
        char utf8[3 * BoxNameUnits + 1];
        Utf16ToUtf8(units, BoxNameUnits, utf8, sizeof(utf8));
        if (utf8[0] != '\0')
            return utf8;
        char fallback[16];
        std::snprintf(fallback, sizeof(fallback), "Box %u", (unsigned)(tray + 1));
        return fallback;
    }

    std::string BoxMonLabel(const Pk7 &mon)
    {
        if (mon.form == Pk7Form::Invalid || mon.species == 0)
            return "";
        if (mon.isEgg)
            return "Egg";
        char utf8[3 * 13 + 1];
        Utf16ToUtf8(mon.nickname, 13, utf8, sizeof(utf8));
        return utf8;
    }

    u32 BoxUnlockedCount(u8 stored)
    {
        return stored == 0 ? 1 : stored > BoxCount ? BoxCount : stored;
    }
}
