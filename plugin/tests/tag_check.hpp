// Host-test helper: record a screen's drawing into a display list (as when the overlay host
// draws) and check that no motion tag id is used twice in it. Two elements with one id get
// one target on the host, and one of them vanishes while it moves (2026-11-22: the Pokedex
// frame and the selection pointer both used 594).
#pragma once

#include "UI/Raster.hpp"
#include "UI/Record.hpp"

#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace TagCheck
{
    // Ids of plain motion tags (not groups or pages) used more than once; empty if none.
    template <typename Draw>
    std::vector<uint16_t> Duplicates(Draw draw)
    {
        using namespace OneScreen::UI;
        Record::Block &block = Record::BlockForTest();
        Record::Init();
        static std::vector<uint8_t> pixels(400 * 240 * 3, 0);
        const Surface surface{ pixels.data(), 3, 400 * 3, PixelFormat::BGR8, 400, 240 };
        static int owner = 0;
        const int slot = Record::Begin(&owner, Rect{ 0, 0, 400, 240 }, 0);
        std::vector<uint16_t> out;
        if (slot < 0)
            return out;
        Canvas canvas(surface);
        canvas.SetRecord(slot);
        draw(canvas);
        const Record::Slot &s = block.slot[slot];
        std::set<uint16_t> seen, dup;
        for (uint32_t at = 0; at + 4 <= s.used;)
        {
            const uint8_t op = s.data[at];
            const uint32_t size = (uint32_t)s.data[at + 1] * 4;
            if (size < 4 || at + size > s.used)
                break;
            if (op == Record::OpTag && size >= 8)
            {
                uint16_t id;
                std::memcpy(&id, s.data + at + 2, 2);
                const uint8_t kind = s.data[at + 6];
                if (kind != Record::TagGroup && kind != Record::TagPage && !seen.insert(id).second)
                    dup.insert(id);
            }
            at += size;
        }
        Record::Hide(&owner);
        out.assign(dup.begin(), dup.end());
        return out;
    }
}
