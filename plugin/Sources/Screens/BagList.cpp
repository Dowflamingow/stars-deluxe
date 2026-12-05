#include "Screens/BagList.hpp"
#include "UI/IconService.hpp"
#include "Screens/PartyMenu.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "UI/Icons.hpp"
#include "UI/Layout.hpp"
#include "UI/Text.hpp"
#include "UI/Theme.hpp"

namespace OneScreen
{
    using UI::Rgb;

    // HID key bits (same values as CTRPF's Key::).
    static const u32 KeyA = 1u << 0, KeyUp = 1u << 6, KeyDown = 1u << 7;

    const BagTab &BagTabAt(int tab)
    {
        // The game's tab index (Bag param +0x54) runs left to right over the
        // tabs at the bottom of its screen. The icons are the ones the tab
        // animations Bag_BTN_LOW_001_icon_NN put on the field tab (docs/BAG.md).
        static const BagTab tabs[BagTabCount] =
        {
            { "rotom_powers", "Rotom Powers", "bag.pocket_rotom_powers", "Bag_Icon_06f", "Bag_Icon_06f2" },
            { "medicine",     "Medicine",     "bag.pocket_medicine",     "Bag_Icon_01b", "Bag_Icon_01b2" },
            { "items",        "Items",        "bag.pocket_items",        "Bag_Icon_01c", "Bag_Icon_01c2" },
            { "tms",          "TMs",          "bag.pocket_tms",          "Bag_Icon_01d", "Bag_Icon_01d2" },
            { "berries",      "Berries",      "bag.pocket_berries",      "Bag_Icon_01e", "Bag_Icon_01e2" },
            { "key_items",    "Key Items",    "bag.pocket_key_items",    "Bag_Icon_01f", "Bag_Icon_01f2" },
            { "free_space",   "Free Space",   "bag.pocket_free_space",   "Bag_Icon_01g", "Bag_Icon_01g2" },
            // Only with a Z-Crystal in the Bag (Tinin, beta.8: the pocket fell back to the game's
            // own screen). The game's list as the others; its party column says Compatible.
            { "z_crystals",   "Z-Crystals",   "bag.pocket_z_crystals",   "Bag_Icon_01a", "Bag_Icon_01a_2" },
        };
        return tabs[tab < 0 || tab >= BagTabCount ? 0 : tab];
    }

    int BagTabFind(const std::string &name)
    {
        for (int i = 0; i < BagTabCount; i++)
            if (name == BagTabAt(i).name)
                return i;
        return -1;
    }

    const char *BagCommandLabel(u8 command)
    {
        switch (command)
        {
        case BagCommand::Use:       return "Use";
        case BagCommand::On:        return "On";
        case BagCommand::Off:       return "Off";
        case BagCommand::Give:      return "Give";
        case BagCommand::FreeSpace: return "Move to Free Space";
        case BagCommand::ReturnToPocket: return "Return to Pocket";
        case BagCommand::Cancel:    return "Cancel";
        case BagCommand::Yes:       return "Yes";
        case BagCommand::No:        return "No";
        }
        static char other[16];
        std::snprintf(other, sizeof(other), "Option 0x%02X", command);
        return other;
    }

    u32 BagGame::Signature(void) const
    {
        // FNV-1a over what the driver looks at.
        u32 h = 2166136261u;
        auto mix = [&h](u32 v) { for (int i = 0; i < 4; i++) { h ^= (v >> (i * 8)) & 0xFF; h *= 16777619u; } };
        mix((u32)mode);
        mix((u32)tab);
        mix((u32)scroll);
        mix((u32)cursorRow);
        mix((u32)items.size());
        mix((u32)partyCursor);
        mix(item);
        for (u8 c : commands)
            mix(c);
        return h;
    }

    // --- Native list cursor ---

    int BagMoveCursor(int cursor, int delta, int count)
    {
        if (count <= 0)
            return 0;
        int c = (cursor + delta) % count;
        return c < 0 ? c + count : c;
    }

    int BagListTop(int top, int cursor, int count, int rows)
    {
        if (count <= rows)
            return 0;
        if (cursor < top)
            top = cursor;
        if (cursor >= top + rows)
            top = cursor - rows + 1;
        if (top > count - rows)
            top = count - rows;
        return top < 0 ? 0 : top;
    }

    // --- Actions ---

    // The game's item menu grows upwards from Cancel; Layouts.hpp has its
    // entries by position from the bottom.
    static const int MenuPositions = 5;

    struct BagActionTable
    {
        std::vector<std::string> names, summaries;
        std::vector<ActionDef> defs;
        int tab, row, up, down, menu, party, yes, no, a, b, back;
    };

    static BagActionTable MakeBagActions(void)
    {
        BagActionTable t;
        t.names.reserve(64);
        t.summaries.reserve(64);
        t.defs.reserve(64);
        const ActionCond bag = InScene(SceneBag);
        auto add = [&](const std::string &name, std::vector<ActionStep> steps) {
            t.names.push_back(name);
            t.summaries.push_back(steps[0].Describe());
            t.defs.push_back(ActionDef{ nullptr, nullptr, bag, steps });
            return (int)t.defs.size() - 1;
        };
        // Button names must outlive the definitions too.
        static std::vector<std::string> buttons;
        buttons.reserve(32);
        auto button = [](const std::string &name) { buttons.push_back(name); return buttons.back().c_str(); };

        t.tab = (int)t.defs.size();
        for (int i = 0; i < BagTabCount; i++)
            add(std::string("bag-tab-") + BagTabAt(i).name, { StepTap(BagTabAt(i).button) });
        t.row = (int)t.defs.size();
        for (int r = 1; r <= 7; r++)
            add("bag-row" + std::to_string(r), { StepTap(button("bag.item_row" + std::to_string(r))) });
        t.up = add("bag-up", { StepPress(KeyUp) });
        t.down = add("bag-down", { StepPress(KeyDown) });
        t.menu = (int)t.defs.size();
        for (int p = 1; p <= MenuPositions; p++)
            add("bag-menu-" + std::to_string(p), { StepTap(button("bag_item_menu.from_bottom" + std::to_string(p))) });
        t.party = (int)t.defs.size();
        for (int s = 1; s <= 6; s++)
            add("bag-party" + std::to_string(s), { StepTap(button("bag_party.slot" + std::to_string(s))) });
        t.yes = add("bag-yes", { StepTap("bag_yes_no.yes") });
        t.no = add("bag-no", { StepTap("bag_yes_no.no") });
        t.a = add("bag-a", { StepPress(KeyA) });
        t.b = add("bag-b", { StepPress(ActionKeyB) });
        // Back returns to the X menu (or wherever the Bag was opened from).
        t.back = add("bag-back", { StepTap("bag.back"), StepWaitFor(NotInScene(SceneBag), 180) });

        for (size_t i = 0; i < t.defs.size(); i++)
        {
            t.defs[i].name = t.names[i].c_str();
            t.defs[i].summary = t.summaries[i].c_str();
        }
        return t;
    }

    const ActionDef *BagAction(const BagCmd &cmd)
    {
        static const BagActionTable t = MakeBagActions();
        const int a = cmd.arg;
        switch (cmd.step)
        {
        case BagStep::TapTab:    return a >= 0 && a < BagTabCount ? &t.defs[t.tab + a] : nullptr;
        case BagStep::TapRow:    return a >= 1 && a <= 7 ? &t.defs[t.row + a - 1] : nullptr;
        case BagStep::PressUp:   return &t.defs[t.up];
        case BagStep::PressDown: return &t.defs[t.down];
        case BagStep::TapMenu:   return a >= 1 && a <= MenuPositions ? &t.defs[t.menu + a - 1] : nullptr;
        case BagStep::TapParty:  return a >= 0 && a < 6 ? &t.defs[t.party + a] : nullptr;
        case BagStep::TapYes:    return &t.defs[t.yes];
        case BagStep::TapNo:     return &t.defs[t.no];
        case BagStep::PressA:    return &t.defs[t.a];
        case BagStep::PressB:    return &t.defs[t.b];
        case BagStep::TapBack:   return &t.defs[t.back];
        case BagStep::None:      break;
        }
        return nullptr;
    }

    bool BagEntryEnabled(const std::vector<u8> &commands, int entry)
    {
        if (entry < 0 || entry >= (int)commands.size())
            return false;
        // Yes / No have their own buttons.
        if (commands.size() == 2 && commands[0] == BagCommand::Yes)
            return true;
        const ActionDef *def = BagAction(BagCmd{ BagStep::TapMenu, (int)commands.size() - entry });
        return def != nullptr && CheckAction(*def).empty();
    }

    // --- Items with a follow-up ---

    BagItemKind BagItemKindOf(u16 item)
    {
        switch (item)
        {
        case 38: case 39: case 51: case 53:     return BagItemKind::PpOne;      // Ether, Max Ether, PP Up, PP Max
        case 40: case 41:                       return BagItemKind::PpAll;      // Elixir, Max Elixir
        case 76: case 77: case 79:              return BagItemKind::Repel;      // Super, Max, Repel
        case 50:                                return BagItemKind::RareCandy;
        case 80: case 81: case 82: case 83: case 84: case 85: case 107: case 108: case 109: case 849:
            return BagItemKind::Stone;          // Sun ... Leaf, Shiny, Dusk, Dawn, Ice Stone
        }
        if ((item >= 328 && item <= 419) || (item >= 618 && item <= 620) || (item >= 690 && item <= 694))
            return BagItemKind::Tm;             // TM01-92, TM93-95, TM96-100
        return BagItemKind::Other;
    }

    const char *BagItemKindName(BagItemKind kind)
    {
        static const char *const names[] = { "other", "pp-one", "pp-all", "repel", "stone", "rare-candy", "tm" };
        return names[(int)kind];
    }

    const char *BagPickQuestion(u16 item)
    {
        return BagItemKindOf(item) == BagItemKind::Tm ? "Which Pokémon do you want to teach it to?"
                                                      : "Which Pokémon do you want to use this item on?";
    }

    BagFollow BagFollowGame(BagMode mode, u32 busyFrames, bool usingItem, bool aside)
    {
        if (aside)
            // Back once the game waits in its list again (or asks for a
            // Pokémon, as after a Potion).
            return mode == BagMode::List || mode == BagMode::Pick ? BagFollow::Native : BagFollow::Aside;
        return usingItem && mode == BagMode::Busy && busyFrames >= BagAsideFrames ? BagFollow::Aside : BagFollow::Native;
    }

    std::string BagResultText(const BagResult &r)
    {
        const std::string &item = r.item;
        switch (r.command)
        {
        case BagCommand::FreeSpace:      return item + " moved to the Free Space";
        case BagCommand::ReturnToPocket: return item + " returned to its pocket";
        case BagCommand::On:             return item + " turned on";
        case BagCommand::Off:            return item + " turned off";
        case BagCommand::Give:
            if (!r.picked)
                return "";
            if (r.holdsItem)
                return r.mon + " now holds " + item + (r.heldBefore.empty() ? "" : " (" + r.heldBefore + " back in the Bag)");
            return r.mon + " still holds " + (r.heldAfter.empty() ? "nothing" : r.heldAfter);
        case BagCommand::Use:
            break;
        default:
            return "";
        }
        const bool used = r.countAfter < r.countBefore;
        if (!r.picked)
            return used ? "Used " + item : item + " wasn't used";
        if (r.speciesAfter != r.speciesBefore)
            return r.mon + " evolved" + (r.speciesName.empty() ? "" : " into " + r.speciesName);
        // One sentence in the game's own words, the name once: it read like a log line
        // ("Weedle grew to Lv. 2, Weedle: HP 12 -> 14/14"). A level-up raises HP as part of it,
        // so HP is only told when it is the item's point (a potion).
        std::string text;
        auto add = [&text](const std::string &part) { text += (text.empty() ? "" : ", ") + part; };
        const bool levelled = r.levelAfter > r.levelBefore;
        if (levelled)
            add(r.mon + " grew to Lv. " + std::to_string(r.levelAfter));
        for (const std::string &move : r.learned)
            add((levelled ? std::string("learned ") : r.mon + " learned ") + move);
        if (r.hpAfter != r.hpBefore && !levelled)
            add(r.mon + " recovered " + std::to_string(r.hpAfter > r.hpBefore ? r.hpAfter - r.hpBefore : 0) + " HP ("
                + std::to_string(r.hpAfter) + "/" + std::to_string(r.maxHp) + ")");
        if (r.ppAfter > r.ppBefore)
            add(text.empty() ? r.mon + "'s PP was restored" : "PP restored");
        if (!text.empty())
            return text + "!";
        if (r.kind == BagItemKind::Tm)
            return r.mon + " did not learn the move";
        if (!used)
            return item + " had no effect on " + r.mon;
        return "Used " + item + " on " + r.mon;
    }

    // --- Pocket icons and descriptions ---

    const UI::Image *BagAssets::Pocket(int tab, bool selected) const
    {
        if (tab < 0 || tab >= BagTabCount)
            return nullptr;
        const UI::Image &image = pockets[tab][selected ? 0 : 1];
        return image.Empty() ? nullptr : &image;
    }

    int BagAssets::PocketCount(void) const
    {
        int n = 0;
        for (const auto &pair : pockets)
            for (const UI::Image &image : pair)
                n += image.Empty() ? 0 : 1;
        return n;
    }

    // Message file (docs/RE2-text.md): header u16 sections, u16 lines, u32
    // size, u32 key, u32 section offset; the section: u32 size, then per line
    // {u32 offset from the section, u16 length in chars, u16 extra}.
    bool ReadMessageLine(const RomfsRead &read, uint64_t fileAt, u32 fileSize, u32 line, std::string &out,
                         std::string &error)
    {
        out.clear();
        u8 head[0x10], entry[8];
        if (fileSize < sizeof(head) || !read(fileAt, head, sizeof(head)))
        {
            error = "can't read the message file";
            return false;
        }
        const u32 count = head[2] | (head[3] << 8);
        const u32 section = head[0x0C] | (head[0x0D] << 8) | (head[0x0E] << 16) | ((u32)head[0x0F] << 24);
        if (line >= count || section + 4 + (uint64_t)(line + 1) * 8 > fileSize
            || !read(fileAt + section + 4 + line * 8, entry, sizeof(entry)))
        {
            error = "no line " + std::to_string(line);
            return false;
        }
        const u32 at = section + (entry[0] | (entry[1] << 8) | (entry[2] << 16) | ((u32)entry[3] << 24));
        u32 length = entry[4] | (entry[5] << 8);
        if (length > MsgLineMax)
            length = MsgLineMax;
        u8 bytes[MsgLineMax * 2];
        if (at + (uint64_t)length * 2 > fileSize || (length != 0 && !read(fileAt + at, bytes, length * 2)))
        {
            error = "line " + std::to_string(line) + " out of range";
            return false;
        }
        u16 encrypted[MsgLineMax], plain[MsgLineMax];
        for (u32 i = 0; i < length; i++)
            encrypted[i] = (u16)(bytes[i * 2] | (bytes[i * 2 + 1] << 8));
        DecryptMsgLine(encrypted, length, line, plain, MsgLineMax);
        char utf8[MsgLineMax * 3 + 1];
        Utf16ToUtf8(plain, MsgLineMax, utf8, sizeof(utf8));
        out = utf8;
        return true;
    }

    std::string BagReadDescription(const RomfsRead &read, const BagAssets &assets, u16 item)
    {
        std::string line, error, text;
        if (assets.descriptionsSize == 0
            || !ReadMessageLine(read, assets.descriptionsAt, assets.descriptionsSize, item, line, error))
            return "";
        // Line breaks (and runs of spaces) become one space.
        bool space = false;
        for (char c : line)
        {
            if (c == '\n' || c == '\r' || c == ' ')
            {
                space = true;
                continue;
            }
            if (space && !text.empty())
                text += ' ';
            space = false;
            text += c;
        }
        return text;
    }

    // LZ11 decoding as a stream: compressed bytes come from `read` in 4 KB
    // chunks, output goes through a ring the size of the largest copy
    // distance (4096) to `put(offset, byte)`.
    class Lz11Stream
    {
    public:
        // The buffers are on the heap: this runs in a Task with a small stack.
        Lz11Stream(const RomfsRead &read, uint64_t at, u32 size)
            : m_read(read), m_at(at), m_size(size), m_chunk(Chunk), m_ring(Ring) {}

        template <class Put>
        bool Run(Put put, std::string &error)
        {
            u8 head[4];
            if (!Next(head[0]) || head[0] != 0x11 || !Next(head[1]) || !Next(head[2]) || !Next(head[3]))
            {
                error = "not LZ11 data";
                return false;
            }
            u32 outSize = head[1] | (head[2] << 8) | (head[3] << 16);
            if (outSize == 0)
            {
                u8 b[4];
                for (u8 &v : b)
                    if (!Next(v))
                    {
                        error = "LZ11 data cut short";
                        return false;
                    }
                outSize = b[0] | (b[1] << 8) | (b[2] << 16) | ((u32)b[3] << 24);
            }
            if (outSize > (16u << 20))
            {
                error = "LZ11 output too big";
                return false;
            }
            u32 o = 0;
            auto emit = [&](u8 v) { m_ring[o & (Ring - 1)] = v; put(o, v); o++; };
            bool cut = false;
            while (o < outSize && !cut)
            {
                u8 flags;
                if (!Next(flags))
                    break;
                for (u32 bit = 0; bit < 8 && o < outSize; bit++)
                {
                    u8 b0, b1, b2, b3;
                    if (!(flags & (0x80 >> bit)))
                    {
                        if (!Next(b0))
                        {
                            cut = true;
                            break;
                        }
                        emit(b0);
                        continue;
                    }
                    if (!Next(b0) || !Next(b1))
                    {
                        cut = true;
                        break;
                    }
                    u32 length, disp;
                    const u32 kind = b0 >> 4;
                    if (kind == 0)
                    {
                        if (!Next(b2))
                        {
                            cut = true;
                            break;
                        }
                        length = (((b0 & 0xF) << 4) | (b1 >> 4)) + 0x11;
                        disp = (((b1 & 0xF) << 8) | b2) + 1;
                    }
                    else if (kind == 1)
                    {
                        if (!Next(b2) || !Next(b3))
                        {
                            cut = true;
                            break;
                        }
                        length = (((b0 & 0xF) << 12) | (b1 << 4) | (b2 >> 4)) + 0x111;
                        disp = (((b2 & 0xF) << 8) | b3) + 1;
                    }
                    else
                    {
                        length = kind + 1;
                        disp = (((b0 & 0xF) << 8) | b1) + 1;
                    }
                    if (disp > o)
                    {
                        error = "bad LZ11 data";
                        return false;
                    }
                    for (u32 i = 0; i < length && o < outSize; i++)
                        emit(m_ring[(o - disp) & (Ring - 1)]);
                }
            }
            if (o < outSize)
            {
                error = m_failed ? "can't read the entry" : "LZ11 data cut short";
                return false;
            }
            return true;
        }

    private:
        static const u32 Ring = 4096, Chunk = 4096;

        bool Next(u8 &v)
        {
            if (m_pos == m_have)
            {
                const u32 left = m_size - m_done;
                const u32 n = left < Chunk ? left : Chunk;
                if (n == 0 || !m_read(m_at + m_done, m_chunk.data(), n))
                {
                    m_failed = n != 0;
                    return false;
                }
                m_done += n;
                m_have = n;
                m_pos = 0;
            }
            v = m_chunk[m_pos++];
            return true;
        }

        const RomfsRead &m_read;
        uint64_t m_at;
        u32 m_size, m_done = 0, m_have = 0, m_pos = 0;
        bool m_failed = false;
        std::vector<u8> m_chunk, m_ring;
    };

    static u32 Le16(const std::vector<u8> &b, size_t at) { return b[at] | (b[at + 1] << 8); }
    static u32 Le32(const std::vector<u8> &b, size_t at) { return Le16(b, at) | (Le16(b, at + 2) << 16); }

    bool Lz11ArchiveFiles(const RomfsRead &read, uint64_t at, u32 size, const std::vector<std::string> &names,
                          std::vector<std::vector<u8>> &files, std::string &error)
    {
        files.assign(names.size(), std::vector<u8>());
        // The header is kept until the SARC's file data starts (its node
        // table and names are all before that); then the wanted files'
        // ranges are known, sorted by start.
        static const u32 MaxHeader = 128 * 1024;
        std::vector<u8> header;
        long sarc = -1;
        u32 dataAt = 0;
        bool keeping = true, bad = false;
        struct Range { u32 start, end; size_t file; };
        std::vector<Range> ranges;
        size_t next = 0;

        auto parse = [&](void) {
            const size_t s = (size_t)sarc;
            if (header.size() < s + 0x20 || Le16(header, s + 4) != 0x14 || std::memcmp(&header[s + 0x14], "SFAT", 4) != 0)
                return false;
            const u32 nodes = Le16(header, s + 0x14 + 6);
            const size_t sfnt = s + 0x14 + 0x0C + (size_t)nodes * 16;
            if (sfnt + 8 > header.size() || std::memcmp(&header[sfnt], "SFNT", 4) != 0)
                return false;
            for (u32 n = 0; n < nodes; n++)
            {
                const size_t node = s + 0x14 + 0x0C + n * 16;
                const u32 attr = Le32(header, node + 4);
                if ((attr >> 24) == 0)
                    continue;
                const size_t nameAt = sfnt + 8 + (size_t)(attr & 0xFFFF) * 4;
                for (size_t f = 0; f < names.size(); f++)
                    if (nameAt + names[f].size() + 1 <= header.size()
                        && std::memcmp(&header[nameAt], names[f].c_str(), names[f].size() + 1) == 0)
                    {
                        const u32 start = Le32(header, node + 8), end = Le32(header, node + 12);
                        if (end < start || end - start > (1u << 20))
                            return false;
                        ranges.push_back(Range{ (u32)(s + dataAt + start), (u32)(s + dataAt + end), f });
                    }
            }
            std::sort(ranges.begin(), ranges.end(), [](const Range &a, const Range &b) { return a.start < b.start; });
            for (size_t i = 1; i < ranges.size(); i++)
                if (ranges[i].start < ranges[i - 1].end)
                    return false;
            for (const Range &r : ranges)
                files[r.file].reserve(r.end - r.start);
            return true;
        };

        auto put = [&](u32 o, u8 v) {
            if (keeping)
            {
                header.push_back(v);
                const size_t n = header.size();
                if (sarc < 0 && n >= 4 && (n - 4) % 4 == 0 && std::memcmp(&header[n - 4], "SARC", 4) == 0)
                    sarc = (long)(n - 4);
                if (sarc >= 0 && n == (size_t)sarc + 0x10)
                    dataAt = Le32(header, (size_t)sarc + 0x0C);
                if (sarc >= 0 && dataAt != 0 && n == (size_t)sarc + dataAt)
                {
                    keeping = false;
                    bad = !parse();
                    header = std::vector<u8>();
                }
                else if (n >= MaxHeader)
                {
                    keeping = false;
                    bad = true;
                    header = std::vector<u8>();
                }
            }
            while (next < ranges.size() && o >= ranges[next].end)
                next++;
            if (next < ranges.size() && o >= ranges[next].start)
                files[ranges[next].file].push_back(v);
        };

        Lz11Stream stream(read, at, size);
        if (!stream.Run(put, error))
            return false;
        if (bad || keeping)
        {
            error = "not a layout archive";
            return false;
        }
        return true;
    }

    void LoadBagAssets(const RomfsRead &read, u32 lang, BagAssets &out, std::vector<std::string> &log)
    {
        std::string error;
        // Pocket icons, out of the Bag layout archive.
        {
            std::vector<std::string> names;
            for (int tab = 0; tab < BagTabCount; tab++)
                for (int state = 0; state < 2; state++)
                    names.push_back(std::string("timg/") + (state ? BagTabAt(tab).iconOff : BagTabAt(tab).icon) + ".bflim");
            uint64_t garc = 0, garcSize = 0, offset = 0;
            u32 size = 0;
            std::vector<std::vector<u8>> files;
            const bool found = RomfsFind(read, BagLayoutGarc, garc, garcSize, error)
                               && GarcEntry(read, garc, 0, offset, size, error)
                               && Lz11ArchiveFiles(read, offset, size, names, files, error);
            std::string missing;
            for (size_t i = 0; found && i < names.size(); i++)
            {
                std::string why;
                if (files[i].empty()
                    || !UI::DecodeFlim(files[i].data(), files[i].size(), out.pockets[i / 2][i % 2], why))
                    missing += (missing.empty() ? "" : ", ") + names[i] + (why.empty() ? "" : " (" + why + ")");
            }
            if (!found)
                log.push_back("bag assets: pocket icons not loaded (" + error + ")");
            else
                log.push_back("bag assets: pocket icons " + std::to_string(out.PocketCount()) + " of "
                              + std::to_string(BagTabCount * 2) + " from " + BagLayoutGarc
                              + (missing.empty() ? "" : ", missing " + missing));
        }
        // Item icons: each entry's place in the RomFS (read one at a time when shown).
        {
            error.clear();
            uint64_t garc = 0, garcSize = 0;
            u8 head[0x1C] = {}, chunk[12] = {};
            if (RomfsFind(read, ItemIconGarcPath, garc, garcSize, error) && read(garc, head, sizeof(head))
                && std::memcmp(head, "CRAG", 4) == 0)
            {
                const u32 headerSize = head[4] | head[5] << 8 | head[6] << 16 | (u32)head[7] << 24;
                const u32 dataAt = head[0x10] | head[0x11] << 8 | head[0x12] << 16 | (u32)head[0x13] << 24;
                std::vector<u8> btaf;
                u32 count = 0;
                if (read(garc + headerSize, chunk, 8) && std::memcmp(chunk, "OTAF", 4) == 0)
                {
                    const uint64_t btafAt = garc + headerSize + (chunk[4] | chunk[5] << 8 | chunk[6] << 16 | (u32)chunk[7] << 24);
                    if (read(btafAt, chunk, 12) && std::memcmp(chunk, "BTAF", 4) == 0)
                    {
                        count = chunk[8] | chunk[9] << 8 | chunk[10] << 16 | (u32)chunk[11] << 24;
                        if (count > 0 && count <= 2048)
                        {
                            btaf.resize(count * 16);
                            if (!read(btafAt + 12, btaf.data(), (u32)btaf.size()))
                                btaf.clear();
                        }
                    }
                }
                // One variant per entry here: bitmask, start, end, length.
                for (u32 i = 0; i < count && !btaf.empty(); i++)
                {
                    const u8 *e = &btaf[i * 16];
                    const u32 start = e[4] | e[5] << 8 | e[6] << 16 | (u32)e[7] << 24;
                    const u32 length = e[12] | e[13] << 8 | e[14] << 16 | (u32)e[15] << 24;
                    out.iconAt.push_back(garc + dataAt + start);
                    out.iconSize.push_back(length);
                }
            }
            if (out.iconAt.empty())
                log.push_back("bag assets: item icons not loaded (" + (error.empty() ? std::string("no index") : error) + ")");
            else
                log.push_back("bag assets: item icons " + std::to_string(out.iconAt.size()) + " in " + ItemIconGarcPath
                              + " (read when shown)");
        }
        // Descriptions.
        if (lang <= 9)
        {
            error.clear();
            const std::string garc = "a/0/3/" + std::to_string(lang);
            uint64_t garcAt = 0, garcSize = 0, at = 0;
            u32 size = 0;
            u8 head[4] = {};
            if (RomfsFind(read, garc, garcAt, garcSize, error) && GarcEntry(read, garcAt, BagDescriptionFile, at, size, error)
                && size >= 0x10 && read(at, head, sizeof(head)))
            {
                out.descriptionsAt = at;
                out.descriptionsSize = size;
                log.push_back("bag assets: item descriptions in " + garc + " file " + std::to_string(BagDescriptionFile)
                              + " (" + std::to_string(head[2] | (head[3] << 8)) + " lines, read when shown)");
            }
            else
                log.push_back("bag assets: descriptions not loaded (" + (error.empty() ? "file too short" : error) + ")");
        }
        else
            log.push_back("bag assets: language byte " + std::to_string(lang) + " not 0-9, no descriptions");
    }

    // --- Driver ---

    const char *BagGoalName(BagGoal goal)
    {
        static const char *const names[] = { "none", "tab", "open", "choose", "pick", "answer", "advance", "cancel", "close", "follow" };
        return names[(int)goal];
    }

    void BagDriver::Begin(BagGoal goal)
    {
        m_goal = goal;
        m_frames = 0;
        m_stable = 0;
        m_signature = 0;
        m_sent = false;
        m_commands = 0;
        m_startSignature = 0;
        m_failure.clear();
    }

    void BagDriver::Tab(int tab)          { Begin(BagGoal::Tab); m_arg = tab; }
    void BagDriver::Open(int index, u16 id) { Begin(BagGoal::Open); m_arg = index; m_id = id; }
    void BagDriver::Follow(int index, u16 id) { Begin(BagGoal::Follow); m_arg = index; m_id = id; }
    void BagDriver::Choose(int entry)     { Begin(BagGoal::Choose); m_arg = entry; }
    void BagDriver::Pick(int slot)        { Begin(BagGoal::Pick); m_arg = slot; }
    void BagDriver::Answer(bool yes)      { Begin(BagGoal::Answer); m_arg = yes ? 1 : 0; }
    void BagDriver::Advance(void)         { Begin(BagGoal::Advance); }
    void BagDriver::Cancel(void)          { Begin(BagGoal::Cancel); }
    void BagDriver::Close(void)           { Begin(BagGoal::Close); }

    void BagDriver::Done(std::vector<std::string> &log)
    {
        char line[96];
        std::snprintf(line, sizeof(line), "bag: %s done in %lu frames, %lu commands", BagGoalName(m_goal),
                      (unsigned long)m_frames, (unsigned long)m_commands);
        log.push_back(line);
        m_goal = BagGoal::None;
        m_finished++;
    }

    void BagDriver::Fail(const std::string &why, std::vector<std::string> &log)
    {
        if (m_goal == BagGoal::Follow)
        {
            m_goal = BagGoal::None;      // only a head start: the next Open does it anyway
            m_finished++;
            return;
        }
        m_failure = std::string(BagGoalName(m_goal)) + ": " + why;
        log.push_back("bag: " + m_failure + " FAILED");
        m_goal = BagGoal::None;
        m_finished++;
    }

    void BagDriver::Refused(const std::string &why, std::vector<std::string> &log)
    {
        if (m_goal != BagGoal::None)
            Fail("action refused: " + why, log);
    }

    BagCmd BagDriver::Send(BagStep step, int arg)
    {
        m_commands++;
        m_stable = 0;
        m_sent = true;
        BagCmd cmd;
        cmd.step = step;
        cmd.arg = arg;
        return cmd;
    }

    BagCmd BagDriver::Update(const BagGame &g, bool actionRunning, std::vector<std::string> &log)
    {
        if (m_goal == BagGoal::None)
            return BagCmd();
        // While an action runs (ours or not) the screen is changing anyway.
        if (actionRunning)
        {
            m_stable = 0;
            return BagCmd();
        }
        m_sent = false;
        m_frames++;
        const u32 sig = g.Signature();
        if (sig != m_signature)
        {
            m_signature = sig;
            m_stable = 0;
        }
        else
            m_stable++;

        if (m_goal == BagGoal::Close && !g.Valid())
        {
            Done(log);
            return BagCmd();
        }
        // A Use can hand over to another of the game's screens (a TM's
        // move-forget screen, an evolution, a Key Item's own screen): after
        // a command of ours, that is where the goal ended.
        if (!g.Valid() && m_commands > 0 && (m_goal == BagGoal::Choose || m_goal == BagGoal::Pick
                                             || m_goal == BagGoal::Answer || m_goal == BagGoal::Advance))
        {
            log.push_back(std::string("bag: ") + BagGoalName(m_goal) + ": the game left the Bag screen");
            Done(log);
            return BagCmd();
        }
        if (!g.Valid())
        {
            Fail("the Bag is gone", log);
            return BagCmd();
        }
        if (m_frames > Timeout)
        {
            Fail("timed out", log);
            return BagCmd();
        }
        if (m_commands >= MaxCommands)
        {
            Fail("too many taps and presses", log);
            return BagCmd();
        }
        const u32 settle = (g.mode == BagMode::Message || m_goal == BagGoal::Advance) ? MessageSettleFrames : SettleFrames;
        if (m_stable < settle || g.mode == BagMode::Busy)
            return BagCmd();

        switch (m_goal)
        {
        case BagGoal::Tab:
            if (g.mode != BagMode::List)
                break;
            if (g.tab == m_arg)
            {
                if (g.scroll >= 0)
                    Done(log);
                return BagCmd();
            }
            if (m_commands >= 3)
            {
                Fail("the game stays on another pocket", log);
                return BagCmd();
            }
            return Send(BagStep::TapTab, m_arg);

        case BagGoal::Open:
            if (g.mode == BagMode::Menu && !g.YesNo() && g.item == m_id)
            {
                Done(log);
                return BagCmd();
            }
            if (g.mode != BagMode::List)
                break;
            if (m_arg < 0 || m_arg >= (int)g.items.size() || g.items[m_arg].id != m_id)
            {
                Fail("the item isn't where it was", log);
                return BagCmd();
            }
            if (g.scroll < 0)
                return BagCmd();
            if (m_arg >= g.scroll && m_arg < g.scroll + g.visible && m_arg - g.scroll < 7)
                return Send(BagStep::TapRow, m_arg - g.scroll + 1);
            return Send(m_arg > g.Index() ? BagStep::PressDown : BagStep::PressUp);

        case BagGoal::Follow:
            if (g.mode != BagMode::List || m_arg < 0 || m_arg >= (int)g.items.size() || g.items[m_arg].id != m_id)
            {
                m_goal = BagGoal::None;
                m_finished++;
                return BagCmd();
            }
            if (g.scroll < 0)
                return BagCmd();
            if (m_arg >= g.scroll && m_arg < g.scroll + g.visible && m_arg - g.scroll < 7)
            {
                m_goal = BagGoal::None;
                m_finished++;
                return BagCmd();
            }
            return Send(m_arg > g.Index() ? BagStep::PressDown : BagStep::PressUp);

        case BagGoal::Choose:
            if (m_commands == 0)
            {
                if (g.mode != BagMode::Menu || m_arg < 0 || m_arg >= (int)g.commands.size())
                    break;
                m_startSignature = sig;
                return Send(BagStep::TapMenu, (int)g.commands.size() - m_arg);
            }
            if (g.mode != BagMode::Menu || sig != m_startSignature)
            {
                Done(log);
                return BagCmd();
            }
            if (m_commands >= 3)
            {
                Fail("the menu doesn't take the tap", log);
                return BagCmd();
            }
            return Send(BagStep::TapMenu, (int)g.commands.size() - m_arg);

        case BagGoal::Pick:
            if (g.mode != BagMode::Pick)
            {
                if (m_commands == 0)
                    break;
                Done(log);
                return BagCmd();
            }
            if (m_commands >= 4)
            {
                Fail("the party slot doesn't take the tap", log);
                return BagCmd();
            }
            // The first tap on a slot moves the cursor there, a tap on the
            // slot under the cursor chooses it.
            return Send(BagStep::TapParty, m_arg);

        case BagGoal::Answer:
            if (!g.YesNo())
            {
                if (m_commands == 0)
                    break;
                Done(log);
                return BagCmd();
            }
            if (m_commands >= 3)
            {
                Fail("Yes / No doesn't take the tap", log);
                return BagCmd();
            }
            return Send(m_arg ? BagStep::TapYes : BagStep::TapNo);

        case BagGoal::Advance:
            if (g.mode == BagMode::Message)
                return Send(BagStep::PressA);
            Done(log);
            return BagCmd();

        case BagGoal::Cancel:
            if (g.mode == BagMode::List)
            {
                Done(log);
                return BagCmd();
            }
            if (m_commands >= 6)
            {
                Fail("the game doesn't go back to the list", log);
                return BagCmd();
            }
            if (g.mode == BagMode::Message)
                return Send(BagStep::PressA);
            if (g.mode == BagMode::Menu && !g.YesNo() && !g.commands.empty() && g.commands.back() == BagCommand::Cancel)
                return Send(BagStep::TapMenu, 1);
            return Send(BagStep::PressB);

        case BagGoal::Close:
            if (g.mode != BagMode::List)
                break;
            if (m_commands >= 2)
            {
                Fail("the Bag doesn't close", log);
                return BagCmd();
            }
            return Send(BagStep::TapBack);

        case BagGoal::None:
            break;
        }

        static const char *const modes[] = { "none", "list", "menu", "pick", "message", "busy" };
        Fail(std::string("unexpected screen: ") + modes[(int)g.mode], log);
        return BagCmd();
    }

    std::string BagDriver::Status(void) const
    {
        if (m_goal == BagGoal::None)
            return m_failure.empty() ? "idle" : "idle, last failed: " + m_failure;
        char line[96];
        std::snprintf(line, sizeof(line), "%s (%lu frames, %lu commands)", BagGoalName(m_goal),
                      (unsigned long)m_frames, (unsigned long)m_commands);
        return line;
    }

    // --- Drawing ---

    // The game's Bag look (docs/VISUAL-STYLE.md): an orange background, a
    // dark window with the item's description under a green pocket tab, the
    // party on green plates, the items on the theme's green list rows with
    // the red cursor, the item menu as option pills, and the pocket icons
    // along the bottom. Shapes and text come from UI::Theme, which uses the
    // game's font and icons once they are loaded.
    namespace T = UI::Theme;
    using UI::s32;

    static constexpr UI::Color BgTop      = Rgb(0xFF, 0xD8, 0x4A);   // the Bag's orange (#FAB813), lighter at the top
    static constexpr UI::Color BgBottom   = Rgb(0xFA, 0xB8, 0x13);
    static constexpr UI::Color TabFill    = Rgb(0xC6, 0xF8, 0x8D);   // the pocket name's tab
    static constexpr UI::Color TabLine    = Rgb(0x14, 0x6E, 0x1C);
    static constexpr UI::Color PlateTop   = Rgb(0x8C, 0xE0, 0x5A);   // party plates, green as on the bottom screen
    static constexpr UI::Color PlateBottom = Rgb(0x2E, 0x9E, 0x3A);
    static constexpr UI::Color PlateLine  = Rgb(0x14, 0x5A, 0x1C);
    static constexpr UI::Color PlateText  = Rgb(0xFF, 0xFF, 0xFF);
    static constexpr UI::Color DimText    = Rgb(0x6A, 0x6A, 0x6A);
    static constexpr UI::Color NewBadge   = Rgb(0xEE, 0x22, 0x11);
    static constexpr UI::Color HeldDot    = Rgb(0xFF, 0x9E, 0x37);
    static constexpr UI::Color IconSlotOn = Rgb(0xFF, 0xFF, 0xFF, 0xE0);
    static constexpr UI::Color Shade      = Rgb(0x00, 0x00, 0x00, 0x30);
    static constexpr UI::Color ArrowColor = Rgb(0x8A, 0x4A, 0x00);

    // Geometry (top screen, 400x240).
    static const int Margin = 6;
    static const UI::Rect Window = { Margin, 14, 400 - 2 * Margin, 58 };
    static const UI::Rect PocketTab = { 140, 2, 120, 20 };
    static const int MidY = 76;
    static const int PartyX = Margin, PartyW = 144, PlatePitch = 23, PlateH = 21;
    static const int ListX = 156, ListW = 232;
    static const int MenuW = 164, MenuX = 400 - Margin - MenuW, MenuBottom = MidY + BagListRows * T::RowPitch;
    static const int FootY = 218;
    static const int IconSlot = 24;
    // With the eighth tab (Z-Crystals) the icons sit closer, so the row leaves room for the
    // A / B prompts (at 26 a step, L covered "Close").
    static int TabStep(int tabs) { return tabs > 7 ? 22 : IconSlot + 2; }
    static int TabSlot(int tabs) { return tabs > 7 ? 22 : IconSlot; }

    static int PocketIconsX(int tabs);

    BagHit BagHitTest(int x, int y, BagMode mode, int menuCount, int plates, int tabs)
    {
        BagHit hit;
        auto in = [&](int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; };
        // The footer (testers: the pocket icons and prompts didn't take taps): the A / B prompts
        // at the left, then L, the pocket icons and R.
        if (y >= FootY - 4 && y < BagArea.Bottom() + 4 && mode != BagMode::None)
        {
            const bool list = mode == BagMode::List;
            const int aW = T::PromptWidth(T::Button::A, list ? "Choose" : "OK");
            const int bW = T::PromptWidth(T::Button::B, list ? "Close" : "Back");
            if (x >= Margin && x < Margin + aW) { hit.kind = BagHit::PromptA; return hit; }
            if (x >= Margin + aW + 6 && x < Margin + aW + 6 + bW) { hit.kind = BagHit::PromptB; return hit; }
            if (list)
            {
                const int ix = PocketIconsX(tabs);
                const int lW = T::PromptWidth(T::Button::L, "");
                if (x >= ix - lW - 6 && x < ix) { hit.kind = BagHit::TabLeft; return hit; }
                for (int i = 0; i < tabs; i++)
                    if (x >= ix + i * TabStep(tabs) - 1 && x < ix + i * TabStep(tabs) + TabSlot(tabs) + 1)
                    {
                        hit.kind = BagHit::Pocket;
                        hit.index = i;
                        return hit;
                    }
                if (x >= ix + tabs * TabStep(tabs) && x < BagArea.Right()) { hit.kind = BagHit::TabRight; return hit; }
            }
        }
        if (mode == BagMode::List)
        {
            // The tab, a little taller than drawn (it is thin).
            if (in(PocketTab.x - 20, 0, PocketTab.w + 40, PocketTab.Bottom() + 8))
            {
                hit.kind = x < PocketTab.x + PocketTab.w / 2 ? BagHit::TabLeft : BagHit::TabRight;
                return hit;
            }
            for (int row = 0; row < BagListRows; row++)
                if (in(ListX, MidY + row * T::RowPitch, ListW, T::RowPitch))
                {
                    hit.kind = BagHit::Row;
                    hit.index = row;
                    return hit;
                }
        }
        else if (mode == BagMode::Menu)
        {
            for (int i = 0; i < menuCount; i++)
                if (in(MenuX, MenuBottom - (menuCount - i) * T::RowPitch + 2, MenuW, T::RowPitch))
                {
                    hit.kind = BagHit::Menu;
                    hit.index = i;
                    return hit;
                }
        }
        else if (mode == BagMode::Pick)
        {
            for (int i = 0; i < plates && i < 6; i++)
                if (in(PartyX, MidY + i * PlatePitch, PartyW, PlatePitch))
                {
                    hit.kind = BagHit::Plate;
                    hit.index = i;
                    return hit;
                }
        }
        return hit;
    }

    static std::string Count(const BagView &view, const BagItem &item)
    {
        // TMs and key items are one of a kind: the game shows no count for them.
        if (view.tab == BagTabFind("tms") || view.tab == BagTabFind("key_items"))
            return std::string();
        // "× 9" as the game; the system font has no "×".
        return (T::UsingGameFont() ? "\xC3\x97 " : "x") + std::to_string(item.count);
    }

    static std::string ItemLabel(const BagView &view, int i)
    {
        return i < (int)view.names.size() && !view.names[i].empty() ? view.names[i] : "#" + std::to_string(view.items[i].id);
    }

    static std::vector<std::string> Wrap(const std::string &text, s32 width, T::TextSize size, int maxLines)
    {
        return T::WrapText(text, width, size, maxLines);
    }

    static void DrawBackground(UI::Canvas &canvas)
    {
        if (UI::Theme::Modern(canvas))
        {
            // Solid: the game's own Bag screen showed through the empty part of a short pocket.
            // The modern Alola lagoon (DrawSolidSurface on a full-screen panel).
            UI::Theme::DrawSolidSurface(canvas, BagArea, 0);
            return;
        }
        for (int y = 0; y < BagArea.h; y++)
        {
            const int t = y * 255 / (BagArea.h - 1);
            const UI::Color c = Rgb((u8)(BgTop.r + (BgBottom.r - BgTop.r) * t / 255),
                                    (u8)(BgTop.g + (BgBottom.g - BgTop.g) * t / 255),
                                    (u8)(BgTop.b + (BgBottom.b - BgTop.b) * t / 255));
            canvas.HLine(BagArea.x, BagArea.y + y, BagArea.w, c);
        }
    }

    // The move a TM row teaches (0: not a TM, or the table is not known).
    static u16 TmMoveOf(const std::string &label)
    {
        const int tm = label.size() >= 4 && label[0] == 'T' && label[1] == 'M' && label[2] >= '0' && label[2] <= '9'
                       ? std::atoi(label.c_str() + 2) : 0;
        return UI::TmMove(tm);
    }

    // The window at the top: a heading line (the item, the question, or
    // the last result) and the item's description under it.
    static void DrawInfo(UI::Canvas &canvas, const BagView &view)
    {
        T::DrawWindow(canvas, Window);
        const UI::Rect inner = UI::Inset(Window, T::WindowPad, 4, T::WindowPad, 4);
        T::TextStyle head;
        head.color = T::WindowText;
        T::TextStyle body = head;
        body.size = T::TextSize::Small;
        const bool haveItem = view.cursor >= 0 && view.cursor < (int)view.items.size();

        std::string heading, detail = view.description;
        bool showCount = false;
        // Modern: the bare busy mark ("...") is not shown; the list's own motion covers the wait.
        if (!view.status.empty() && !(T::Modern(canvas) && view.status == "..."))
        {
            heading = T::FormatPanelHint(view.status);
            head.color = view.busy ? T::WindowText : T::Accent(canvas);
        }
        else if (view.mode == BagMode::Menu && !view.menuTitle.empty())
            heading = view.menuTitle;
        else if (view.mode == BagMode::Pick && !view.pickQuestion.empty())
            heading = view.pickQuestion;
        else if (haveItem)
        {
            heading = ItemLabel(view, view.cursor);
            showCount = true;
        }
        else
        {
            if (view.tab >= 0)
            {
                // Translated piece by piece: the joined text is not in the table.
                std::string s1, s2;
                const std::string pre = "Nothing in ", tab = BagTabAt(view.tab).label;
                heading = UI::Tr(pre, s1) + UI::Tr(tab, s2);
            }
            else
                heading.clear();
            detail.clear();
        }
        if (detail.empty() && haveItem && !showCount)
            detail = ItemLabel(view, view.cursor);

        const s32 lineH = T::LineHeight(T::TextSize::Body), smallH = T::LineHeight(T::TextSize::Small);
        s32 right = inner.Right();
        if (showCount)
        {
            T::TextStyle count = head;
            count.align = UI::Align::Right;
            const std::string text = Count(view, view.items[view.cursor]);
            T::DrawText(canvas, text, UI::Rect{ inner.x, inner.y, inner.w, lineH }, count);
            if (!text.empty())
                right -= T::MeasureText(text, T::TextSize::Body) + 12;
        }
        // Stars Deluxe: a TM's heading names its move, with the move's category, power and
        // accuracy at the right, as the game's move info shows them.
        const u16 tmMove = showCount && T::Modern(canvas) ? TmMoveOf(heading) : 0;
        const UI::GameAssets *assets = tmMove != 0 ? UI::GetGameAssets() : nullptr;
        const UI::MoveInfo info = assets != nullptr ? assets->Move(tmMove) : UI::MoveInfo();
        if (info.valid && !assets->MoveName(tmMove).empty())
        {
            heading += "  " + assets->MoveName(tmMove);
            T::TextStyle stat = body;
            stat.color = UI::Rgb(0xB8, 0xC4, 0xD6);
            stat.align = UI::Align::Right;
            const std::string power = info.power > 1 ? std::to_string(info.power) : std::string("-");
            const std::string accuracy = info.accuracy > 0 && info.accuracy <= 100 ? std::to_string(info.accuracy) : std::string("-");
            const std::string stats = "Power " + power + "   Accuracy " + accuracy;
            const s32 statsW = T::MeasureText(stats, T::TextSize::Small);
            T::DrawText(canvas, stats, UI::Rect{ right - statsW, inner.y + 3, statsW, smallH }, stat);
            right -= statsW + 6;
            T::DrawCategoryIcon(canvas, right - 42, inner.y + (lineH - 20) / 2, info.category);
            right -= 48;
        }
        T::DrawText(canvas, heading, UI::Rect{ inner.x, inner.y, right - inner.x, lineH }, head);
        const std::vector<std::string> lines = Wrap(detail, inner.w, T::TextSize::Small, 2);
        for (size_t i = 0; i < lines.size(); i++)
            T::DrawText(canvas, lines[i], UI::Rect{ inner.x, inner.y + lineH + (s32)i * smallH, inner.w, smallH }, body);

        // The pocket's name on its tab over the window.
        const bool modernTab = T::Modern(canvas);
        if (modernTab)
            canvas.FillRoundRect(PocketTab, 8, T::SunGold);
        else
        {
            canvas.FillRoundRect(PocketTab, 8, TabLine);
            canvas.FillRoundRect(UI::Inset(PocketTab, 1), 7, TabFill);
        }
        T::TextStyle tab;
        tab.size = T::TextSize::Small;
        tab.color = modernTab ? T::ListText : TabLine;
        tab.align = UI::Align::Center;
        const int shown = view.wantTab >= 0 ? view.wantTab : view.tab;
        if (shown >= 0)
            T::DrawText(canvas, BagTabAt(shown).label, UI::Inset(PocketTab, 4, 1, 4, 1), tab);
    }

    static void DrawList(UI::Canvas &canvas, const BagView &view)
    {
        const bool listing = view.mode == BagMode::List && (view.wantTab < 0 || view.wantTab == view.tab);
        for (int row = 0; row < BagListRows; row++)
        {
            const int i = view.top + row;
            if (i >= (int)view.items.size())
                break;
            const UI::Rect r = { ListX, MidY + row * T::RowPitch, ListW, T::RowHeight };
            // Stars Deluxe: each row keeps its item's id, so a scroll slides the rows.
            const u16 rowTag = (u16)(1000 + (i % 200) * 8);
            const bool modern = T::Modern(canvas);
            if (modern)
            {
                // Its background in two parts (shade, then fill): tag both.
                const s32 radius = std::min(T::RowRadius, r.h / 2);
                // Navy rows with white text, as in the Party and summary (the light cards
                // were the native look).
                canvas.Tag(rowTag, 90);
                canvas.FillRoundRect(r, radius, UI::Rgb(0x34, 0x4A, 0x6C));
                canvas.Tag((u16)(rowTag + 1), 90);
                canvas.FillRoundRect(UI::Rect{ r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, radius - 1, UI::Rgb(0x1B, 0x2C, 0x47));
            }
            else
                T::DrawRowBackground(canvas, r, T::RowKind::List);
            T::TextStyle name;
            name.color = listing || i == view.cursor ? (modern ? T::WindowText : T::ListText)
                                                     : (modern ? UI::Rgb(0x9A, 0xA6, 0xB8) : DimText);
            T::TextStyle count = name;
            count.align = UI::Align::Right;
            UI::Rect text = UI::Inset(r, T::RowTextInset, 2, 12, 4);
            // Stars Deluxe: the item's icon (the game's own), its 24 x 24 middle at full size:
            // the icons are 32 x 32 with a clear margin, and pixels stay crisp.
            if (modern && view.items[i].icon != nullptr && !view.items[i].icon->Empty())
            {
                const UI::Image &icon = *view.items[i].icon;
                const UI::ImageView pixels{ icon.rgba.data(), icon.w, icon.h, icon.w * 4 };
                const s32 cut = (icon.w - 24) / 2;
                canvas.Tag((u16)(rowTag + 6), 90);
                canvas.DrawImage(pixels, UI::Rect{ cut, cut, 24, 24 }, UI::Rect{ text.x - 4, r.y + (r.h - 2 - 24) / 2, 24, 24 },
                                 UI::ImageFilter::Nearest);
                text.x += 22;
                text.w -= 22;
            }
            s32 right = text.Right();
            if (view.items[i].isNew)
            {
                canvas.FillRoundRect(UI::Rect{ right - 8, r.y + (r.h - 2) / 2 - 4, 8, 8 }, 4, NewBadge);
                right -= 14;
            }
            const std::string countText = Count(view, view.items[i]);
            if (modern) canvas.Tag((u16)(rowTag + 2), 90);
            T::DrawText(canvas, countText, UI::Rect{ text.x, text.y, right - text.x, text.h }, count);
            if (!countText.empty())
                right -= T::MeasureText(countText, T::TextSize::Body) + 8;
            // Stars Deluxe: a TM shows the move it teaches: its number small, the move's type
            // plate and name (the game's TM table, read at run time).
            const std::string label = ItemLabel(view, i);
            const u16 tmMove = modern ? TmMoveOf(label) : 0;
            const UI::GameAssets *assets = tmMove != 0 ? UI::GetGameAssets() : nullptr;
            const UI::MoveInfo info = assets != nullptr ? assets->Move(tmMove) : UI::MoveInfo();
            const std::string moveName = info.valid ? assets->MoveName(tmMove) : std::string();
            if (!moveName.empty())
            {
                T::TextStyle num = name;
                num.size = T::TextSize::Small;
                num.color = UI::Rgb(0xB8, 0xC4, 0xD6);
                s32 x = text.x;
                canvas.Tag((u16)(rowTag + 3), 90);
                x += T::DrawText(canvas, label, UI::Rect{ x, text.y + 2, 40, text.h - 2 }, num) + 4;
                canvas.Tag((u16)(rowTag + 4), 90);
                T::DrawTypePlate(canvas, UI::Rect{ x, r.y + (r.h - 2 - T::TypePlateH) / 2, T::TypePlateW, T::TypePlateH }, info.type,
                                 T::Upper(assets->TypeName(info.type)));
                x += T::TypePlateW + 4;
                T::TextStyle move = name;
                if (T::MeasureText(moveName, T::TextSize::Body) > right + 4 - x)
                {
                    move.size = T::TextSize::Small;
                    move.align = UI::Align::Left;
                }
                canvas.Tag((u16)(rowTag + 5), 90);
                T::DrawText(canvas, moveName, UI::Rect{ x, move.size == T::TextSize::Small ? text.y + 2 : text.y, right + 4 - x, text.h }, move);
            }
            else
            {
                if (modern) canvas.Tag((u16)(rowTag + 3), 90);
                T::DrawText(canvas, label, UI::Rect{ text.x, text.y, right - text.x, text.h }, name);
            }
            if (i == view.cursor && listing)
            {
                if (T::Modern(canvas))
                {
                    // Stars Deluxe: a gold frame that glides to the new row.
                    canvas.Tag(520, 90);
                    T::DrawHighlightFrame(canvas, UI::Inset(r, -2, -2, -2, 0), T::RowRadius + 2);
                }
                T::DrawSelectionCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
            }
        }
        // Scroll marks when the list goes on.
        const int arrowX = ListX + ListW + 1;
        if (view.top > 0)
            UI::DrawIcon(canvas, UI::Icon::ArrowUp, UI::Rect{ arrowX, MidY + 4, 8, 8 }, ArrowColor);
        if (view.top + BagListRows < (int)view.items.size())
            UI::DrawIcon(canvas, UI::Icon::ArrowDown, UI::Rect{ arrowX, MenuBottom - 14, 8, 8 }, ArrowColor);
    }

    static void DrawParty(UI::Canvas &canvas, const BagView &view)
    {
        const bool picking = view.mode == BagMode::Pick;
        for (int i = 0; i < (int)view.party.size() && i < 6; i++)
        {
            const BagMon &mon = view.party[i];
            const UI::Rect r = { PartyX, MidY + i * PlatePitch, PartyW, PlateH };
            const bool modern = T::Modern(canvas);
            if (modern)
            {
                canvas.FillRoundRect(r, 7, T::SurfaceRaised);
                canvas.StrokeRoundRect(r, 7, T::SurfaceEdge, 1);
            }
            else
                canvas.FillRoundRect(r, 6, PlateLine);
            const UI::Rect in = UI::Inset(r, 1);
            for (int y = 0; !modern && y < in.h; y++)
            {
                const int t = y * 255 / (in.h > 1 ? in.h - 1 : 1);
                const UI::Color c = Rgb((u8)(PlateTop.r + (PlateBottom.r - PlateTop.r) * t / 255),
                                        (u8)(PlateTop.g + (PlateBottom.g - PlateTop.g) * t / 255),
                                        (u8)(PlateTop.b + (PlateBottom.b - PlateTop.b) * t / 255));
                const int inset = y < 4 ? 4 - y : y >= in.h - 4 ? y - (in.h - 5) : 0;   // rounded ends
                canvas.HLine(in.x + inset, in.y + y, in.w - 2 * inset, c);
            }
            T::TextStyle name;
            name.size = T::TextSize::Small;
            name.color = PlateText;
            name.outline = modern ? Rgb(0, 0, 0, 0) : PlateLine;
            // Stars Deluxe: the Pokemon's pixel icon at the left of its plate.
            s32 textX = r.x + 12;
            if (modern && mon.iconReady)
            {
                UI::Icons::Lock();
                if (const UI::PokeIcon *icon = UI::Icons::Find(mon.icon))
                {
                    UI::DrawPokeIconIn(canvas, *icon, UI::Rect{ r.x + 2, r.y - 1, 30, 22 });
                    textX = r.x + 33;
                }
                UI::Icons::Unlock();
            }
            if (!mon.held.empty())
                canvas.FillRoundRect(UI::Rect{ r.x + 4, r.y + 3, 5, 5 }, 2, HeldDot);
            if (mon.egg)
                T::DrawText(canvas, "Egg", UI::Inset(r, 12, 1, 4, 1), name);
            else
            {
                const s32 barW = modern ? 36 : 48;
                UI::Rect bar = { r.Right() - barW - 6, r.y + (r.h - T::GaugeHeight - 3) / 2, barW, T::GaugeHeight + 3 };
                if (picking && !mon.able.empty())
                {
                    // The game's "Able!" / "Unable!" as a small pill in the bar's place.
                    const bool can = mon.able.find("Un") == std::string::npos && mon.able.find("un") == std::string::npos
                                     && mon.able.find("Not") == std::string::npos && mon.able.find("not") == std::string::npos;
                    const s32 w = std::min<s32>(T::MeasureText(mon.able, T::TextSize::Small) + 10, 64);
                    bar = { r.Right() - w - 5, r.y + 3, w, r.h - 6 };
                    canvas.FillRoundRect(bar, bar.h / 2, can ? UI::Rgb(0x2E, 0xA8, 0x5A) : UI::Rgb(0x8A, 0x3A, 0x48));
                    T::TextStyle a = name;
                    a.color = UI::Rgb(0xFF, 0xFF, 0xFF);
                    a.align = UI::Align::Center;
                    a.outline = UI::Rgb(0, 0, 0, 0);
                    T::DrawText(canvas, mon.able, UI::Rect{ bar.x, bar.y - 1, bar.w, bar.h + 2 }, a);
                }
                else if (picking && mon.showLevel)
                {
                    // A Rare Candy: the level is what matters, in the bar's place.
                    T::TextStyle level = name;
                    level.align = UI::Align::Right;
                    level.color = T::SunGold;
                    bar = { r.Right() - 48, r.y + 1, 42, r.h - 2 };
                    T::DrawText(canvas, UI::Tr("Lv.") + std::to_string(mon.level), bar, level);
                }
                else
                {
                    T::DrawHpBar(canvas, bar, (u32)(mon.hp < 0 ? 0 : mon.hp), (u32)(mon.maxHp < 0 ? 0 : mon.maxHp));
                    // Stars Deluxe: the status condition (or FNT at 0 HP) as a small chip before
                    // the bar, as on the Party screen; the name gives way.
                    const bool fainted = mon.maxHp > 0 && mon.hp <= 0;
                    const char *label = fainted ? "FNT" : PartyStatusName(mon.status);
                    const s32 py = r.y + (r.h - 13) / 2;
                    if (label[0] != '\0')
                    {
                        const s32 w = T::StatusPillWidth(label);
                        T::DrawStatusPill(canvas, label, bar.x - w - 3, py);
                        bar.x -= w + 3;   // the name ends before the pill
                    }
                    // (No Pokérus mark in this narrow column: the name would go; Party shows it.)
                }
                // The name, shrunk by the host if a long nickname would not fit. (No level
                // beside it: with the bar there is no room on a 144 px plate.)
                T::TextStyle fitName = name;
                fitName.fit = true;
                T::DrawText(canvas, mon.name, UI::Rect{ textX, r.y + 1, bar.x - 6 - textX, r.h - 2 }, fitName);
            }
            if (picking && i == view.partyCursor)
            {
                T::DrawHighlightFrame(canvas, UI::Inset(r, -2), 8);
                T::DrawCursor(canvas, r.x + 10, r.y + r.h / 2);
            }
            else if (!picking && view.mode != BagMode::List)
                canvas.FillRoundRect(r, 6, Shade);
        }
    }

    static void DrawMenu(UI::Canvas &canvas, const BagView &view)
    {
        const int n = (int)view.commands.size();
        if (T::Modern(canvas))
        {
            // Stars Deluxe: the choices on their own surface, the chosen one gold.
            const UI::Rect panel = { MenuX - 6, MenuBottom - n * T::RowPitch - 4, MenuW + 12, n * T::RowPitch + 10 };
            T::DrawSurface(canvas, panel, 14);
            for (int i = 0; i < n; i++)
            {
                const UI::Rect r = { MenuX, MenuBottom - (n - i) * T::RowPitch + 2, MenuW, T::OptionHeight };
                const bool on = i == view.menuCursor, enabled = BagEntryEnabled(view.commands, i);
                const UI::Rect body = { r.x, r.y, r.w, r.h - 2 };
                // Each choice comes in after the one before it; the gold fill glides.
                canvas.Group((u16)(90 + (view.commands[i] % 40)));
                canvas.FillRoundRect(body, body.h / 2, T::SurfaceRaised);
                canvas.StrokeRoundRect(body, body.h / 2, T::SurfaceEdge, 1);
                if (on)
                {
                    canvas.Tag(595, 110);
                    canvas.FillRoundRect(body, body.h / 2, T::SunGold);
                }
                T::TextStyle style;
                style.color = on ? Rgb(0x0E, 0x1B, 0x2E) : enabled ? T::WindowText : Rgb(0x7A, 0x88, 0x9C);
                style.align = UI::Align::Center;
                T::DrawText(canvas, BagCommandLabel(view.commands[i]), UI::Inset(body, 6, 2, 6, 2), style);
            }
            canvas.Group(0);
            return;
        }
        for (int i = 0; i < n; i++)
        {
            const UI::Rect r = { MenuX, MenuBottom - (n - i) * T::RowPitch + 2, MenuW, T::OptionHeight };
            T::DrawRowBackground(canvas, r, T::RowKind::Option);
            T::TextStyle style;
            style.color = BagEntryEnabled(view.commands, i) ? T::RowText(canvas) : DimText;
            style.align = UI::Align::Center;
            T::DrawText(canvas, BagCommandLabel(view.commands[i]), UI::Inset(r, T::RowTextInset, 2, 10, 4), style);
            if (i == view.menuCursor)
                T::DrawCursor(canvas, r.x + 14, r.y + (r.h - 2) / 2);
        }
    }

    // The pocket icons along the bottom, the open one on a white slot; L
    // and R on either side.
    // Stars Deluxe: the pocket icons drawn as vectors (the game's are ~22 px paintings; scaled
    // ~4.5x to the HD screen they came out soft). One glyph per pocket, in `ink`, centred in `r`.
    static void DrawPocketGlyph(UI::Canvas &canvas, int tab, const UI::Rect &r, UI::Color ink, UI::Color hole)
    {
        const float cx = r.x + r.w / 2.0f, cy = r.y + r.h / 2.0f, u = r.w / 24.0f;
        auto rr = [&](float x, float y, float w, float h, float rad, UI::Color c) {
            const UI::Rect box{ (s32)(cx + x * u + 0.5f), (s32)(cy + y * u + 0.5f), (s32)(w * u + 0.5f), (s32)(h * u + 0.5f) };
            const s32 half = std::min(box.w, box.h) / 2;
            // A radius of half the side (or more) is a circle: keep it exactly round.
            canvas.FillRoundRect(box, rad * 2 >= std::min(w, h) ? half + 1 : (s32)(rad * u + 0.5f), c);
        };
        switch (tab)
        {
        case 0:   // Rotom Powers: a lightning bolt
            canvas.FillTriangle(cx + 2 * u, cy - 9 * u, cx - 6 * u, cy + 1.5f * u, cx + 1 * u, cy + 1.5f * u, ink);
            canvas.FillTriangle(cx - 2 * u, cy + 9 * u, cx + 6 * u, cy - 1.5f * u, cx - 1 * u, cy - 1.5f * u, ink);
            break;
        case 1:   // Medicine: a potion bottle
            rr(-3, -9, 6, 3, 1, ink);            // cap
            rr(-2, -6.5f, 4, 4, 0, ink);         // neck
            rr(-6.5f, -3.5f, 13, 12.5f, 4, ink); // body
            rr(-4, 0, 8, 2, 1, hole);            // label line
            break;
        case 2:   // Items: a bag with a handle
            canvas.StrokeRoundRect(UI::Rect{ (s32)(cx - 4 * u), (s32)(cy - 9 * u), (s32)(8 * u), (s32)(7 * u) }, (s32)(3 * u), ink,
                                   (s32)(2 * u + 0.5f));
            rr(-8, -4, 16, 13, 4, ink);
            rr(-3, 0, 6, 2, 1, hole);
            break;
        case 3:   // TMs: a disc
            rr(-8.5f, -8.5f, 17, 17, 8.5f, ink);
            rr(-3, -3, 6, 6, 3, hole);
            break;
        case 4:   // Berries: a berry with a leaf
            rr(-7, -3, 14, 12, 6, ink);
            canvas.FillTriangle(cx - 1 * u, cy - 3 * u, cx + 6 * u, cy - 9 * u, cx + 3 * u, cy - 2 * u, ink);
            canvas.Line(cx, cy - 2 * u, cx - 1 * u, cy - 8 * u, 1.6f * u, ink);
            break;
        case 5:   // Key Items: a key
            rr(-9, -6, 9, 9, 4.5f, ink);
            rr(-6.5f, -3.5f, 4, 4, 2, hole);
            rr(-1, -2.5f, 10, 3, 1, ink);
            rr(4, 0, 2.5f, 4, 0.5f, ink);
            rr(7, 0, 2, 3, 0.5f, ink);
            break;
        case 7:   // Z-Crystals: a diamond with a facet line
            canvas.FillTriangle(cx - 9 * u, cy, cx, cy - 6 * u, cx + 9 * u, cy, ink);
            canvas.FillTriangle(cx - 9 * u, cy, cx, cy + 6 * u, cx + 9 * u, cy, ink);
            canvas.FillTriangle(cx - 4 * u, cy, cx, cy - 2.6f * u, cx + 4 * u, cy, hole);
            canvas.FillTriangle(cx - 4 * u, cy, cx, cy + 2.6f * u, cx + 4 * u, cy, hole);
            break;
        default:  // Free Space: a four-point star
            canvas.FillTriangle(cx, cy - 9 * u, cx - 2.6f * u, cy, cx + 2.6f * u, cy, ink);
            canvas.FillTriangle(cx, cy + 9 * u, cx - 2.6f * u, cy, cx + 2.6f * u, cy, ink);
            canvas.FillTriangle(cx - 9 * u, cy, cx, cy - 2.6f * u, cx, cy + 2.6f * u, ink);
            canvas.FillTriangle(cx + 9 * u, cy, cx, cy - 2.6f * u, cx, cy + 2.6f * u, ink);
            break;
        }
    }

    // Right-aligned so the R badge ends at the margin (from x = 200 it ran past the screen edge).
    static int PocketIconsX(int tabs)
    {
        return std::min<int>(200, BagArea.Right() - Margin - T::PromptWidth(T::Button::R, "") - 2 - tabs * TabStep(tabs));
    }

    static void DrawPockets(UI::Canvas &canvas, const BagView &view)
    {
        const int shown = view.wantTab >= 0 ? view.wantTab : view.tab;
        const int y = FootY + (BagArea.Bottom() - FootY - IconSlot) / 2;
        const int tabs = view.tabs > 0 && view.tabs <= BagTabCount ? view.tabs : BagTabCount - 1;
        const int IconsX = PocketIconsX(tabs);
        T::DrawButtonPrompt(canvas, IconsX - T::PromptWidth(T::Button::L, "") - 4, y + 2, T::Button::L, "");
        for (int i = 0; i < tabs; i++)
        {
            const UI::Rect slot = { IconsX + i * TabStep(tabs), y + (IconSlot - TabSlot(tabs)) / 2, TabSlot(tabs), TabSlot(tabs) };
            const bool on = i == shown;
            if (on)
                canvas.FillRoundRect(UI::Inset(slot, -1), 7, T::Modern(canvas) ? T::SunGold : IconSlotOn);
            const UI::Image *icon = view.assets != nullptr ? view.assets->Pocket(i, on) : nullptr;
            if (T::Modern(canvas))
                DrawPocketGlyph(canvas, i, UI::Inset(slot, 1), on ? UI::Rgb(0x0E, 0x1B, 0x2E) : UI::Rgb(0xC8, 0xD4, 0xE8),
                                on ? T::SunGold : UI::Rgb(0x10, 0x1C, 0x30));
            else if (icon != nullptr)
                UI::DrawImage(canvas, *icon, slot.x + (slot.w - icon->w) / 2, slot.y + (slot.h - icon->h) / 2);
            else
            {
                // No game icon: a dot with the pocket's first letter.
                canvas.FillRoundRect(UI::Inset(slot, 2), 10, on ? TabLine : PlateBottom);
                T::TextStyle letter;
                letter.size = T::TextSize::Small;
                letter.color = PlateText;
                letter.align = UI::Align::Center;
                T::DrawText(canvas, std::string(1, BagTabAt(i).label[0]), slot, letter);
            }
        }
        T::DrawButtonPrompt(canvas, IconsX + tabs * TabStep(tabs) + 2, y + 2, T::Button::R, "");
    }

    static void DrawPrompts(UI::Canvas &canvas, const BagView &view)
    {
        const int y = FootY + (BagArea.Bottom() - FootY - T::PromptHeight) / 2;
        int x = Margin;
        auto prompt = [&](T::Button button, const char *label) { x += T::DrawButtonPrompt(canvas, x, y, button, label) + 6; };
        if (view.busy)
            return;
        switch (view.mode)
        {
        case BagMode::List:
            prompt(T::Button::A, "Choose");
            prompt(T::Button::B, "Close");
            break;
        case BagMode::Menu:
        case BagMode::Pick:
            prompt(T::Button::A, "OK");
            prompt(T::Button::B, "Back");
            break;
        default:
            break;
        }
    }

    static constexpr UI::Rect LevelCardArea = { 52, 16, 296, 208 };

    static void DrawLevelCard(UI::Canvas &canvas, const BagLevelCard &c)
    {
        // Stars Deluxe: a Rare Candy's level-up: the game's message, the new level, and the six
        // stats with what each gained (the game shows the gains, then the totals, in a small
        // window on its touch screen). A goes on as in the game; a Yes / No shows here.
        canvas.Group(300);
        canvas.FillRect(UI::Rect{ 0, 0, 400, 240 }, UI::Rgb(0x06, 0x0E, 0x1C, 0xA8));
        T::DrawSurface(canvas, LevelCardArea, 16);
        // Solid: the bag's bright list text showed through the translucent surface.
        canvas.FillRoundRect(LevelCardArea, 16, UI::Rgb(0x0E, 0x1B, 0x2E, 0xFF));
        canvas.StrokeRoundRect(LevelCardArea, 16, T::SurfaceEdge, 1);
        // The game's message (two lines at most), centred along the top.
        T::TextStyle msg;
        msg.color = T::WindowText;
        msg.align = UI::Align::Center;
        msg.fit = true;
        const bool two = !c.line2.empty();
        const std::string first = c.line1.empty() ? c.name + " grew to Lv. " + std::to_string(c.levelAfter) + "!" : c.line1;
        T::DrawText(canvas, first, UI::Rect{ LevelCardArea.x + 16, LevelCardArea.y + (two ? 10 : 18), LevelCardArea.w - 32, 20 }, msg);
        if (two)
            T::DrawText(canvas, c.line2, UI::Rect{ LevelCardArea.x + 16, LevelCardArea.y + 30, LevelCardArea.w - 32, 20 }, msg);
        canvas.FillRect(UI::Rect{ LevelCardArea.x + 16, LevelCardArea.y + 54, LevelCardArea.w - 32, 1 }, T::SurfaceEdge);

        // The level: old, then the new one in gold.
        T::TextStyle lv;
        lv.size = T::TextSize::Small;
        lv.color = UI::Rgb(0xA8, 0xB6, 0xCC);
        T::DrawText(canvas, c.name, UI::Rect{ LevelCardArea.x + 24, LevelCardArea.y + 62, 120, 16 }, lv);
        T::TextStyle big;
        big.color = T::SunGold;
        T::DrawText(canvas, UI::Tr("Lv. ") + std::to_string(c.levelAfter), UI::Rect{ LevelCardArea.x + 24, LevelCardArea.y + 80, 100, 20 }, big);
        T::DrawText(canvas, "from Lv. " + std::to_string(c.levelBefore), UI::Rect{ LevelCardArea.x + 24, LevelCardArea.y + 102, 110, 16 }, lv);

        // The stats: name, new value, gain.
        static const char *const names[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
        const s32 x = LevelCardArea.x + 140, w = LevelCardArea.w - 156, pitch = 19;
        for (int i = 0; i < 6; i++)
        {
            const s32 y = LevelCardArea.y + 62 + i * pitch;
            if (i % 2 == 0)
                canvas.FillRoundRect(UI::Rect{ x - 6, y - 1, w + 12, pitch - 1 }, 6, UI::Rgb(0xFF, 0xFF, 0xFF, 0x10));
            T::TextStyle label;
            label.size = T::TextSize::Small;
            label.color = UI::Rgb(0xA8, 0xB6, 0xCC);
            T::DrawText(canvas, names[i], UI::Rect{ x, y, 70, 16 }, label);
            T::TextStyle value;
            value.size = T::TextSize::Small;
            value.color = T::WindowText;
            value.align = UI::Align::Right;
            T::DrawText(canvas, std::to_string(c.after[i]), UI::Rect{ x + 64, y, 40, 16 }, value);
            const int gain = (int)c.after[i] - (int)c.before[i];
            if (gain != 0)
            {
                T::TextStyle plus;
                plus.size = T::TextSize::Small;
                plus.color = gain > 0 ? UI::Rgb(0x6C, 0xE0, 0x8E) : UI::Rgb(0xF0, 0x80, 0x80);
                plus.align = UI::Align::Right;
                T::DrawText(canvas, (gain > 0 ? "+" : "") + std::to_string(gain), UI::Rect{ x + w - 40, y, 40, 16 }, plus);
            }
        }

        // A question (a new move): the game's choices; otherwise A goes on.
        const s32 by = LevelCardArea.Bottom() - 28;
        if (!c.choices.empty())
        {
            const s32 cw = 96;
            s32 cx = LevelCardArea.x + (LevelCardArea.w - (s32)c.choices.size() * (cw + 8) + 8) / 2;
            for (int i = 0; i < (int)c.choices.size(); i++, cx += cw + 8)
                T::DrawRow(canvas, UI::Rect{ cx, by - 4, cw, T::OptionHeight }, T::RowKind::Option, c.choices[i], i == c.cursor);
            return;
        }
        const char *const ok = c.presses >= 2 ? "OK" : "Next";
        const s32 px = LevelCardArea.Right() - 20 - T::PromptWidth(T::Button::A, ok);
        T::DrawButtonPrompt(canvas, px, by, T::Button::A, ok);
    }

    void DrawBag(UI::Canvas &canvas, const BagView &view)
    {
        canvas.Page((u16)(200 + (view.tab < 0 ? 0 : view.tab)));     // pockets cross-fade
        DrawBackground(canvas);
        DrawParty(canvas, view);
        DrawList(canvas, view);
        if (view.mode == BagMode::Menu && !view.commands.empty() && !view.card.on)   // the card asks instead
            DrawMenu(canvas, view);
        DrawInfo(canvas, view);
        DrawPrompts(canvas, view);
        DrawPockets(canvas, view);
        if (view.card.on)
            DrawLevelCard(canvas, view.card);
    }
}
