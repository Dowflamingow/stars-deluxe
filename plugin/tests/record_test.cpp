// Host test for the HD overlay display lists (Includes/UI/Record.hpp). The byte layout is a
// contract with the emulator side (emulator/stars-deluxe.patch), so it is checked literally.
#include "UI/Record.hpp"
#include "UI/Raster.hpp"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace OneScreen::UI;

static int s_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

static int16_t S16(const uint8_t *p) { int16_t v; std::memcpy(&v, p, 2); return v; }
static uint32_t U32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

int main(void)
{
    Record::Block &block = Record::BlockForTest();
    CHECK(sizeof(Record::Slot) == Record::SlotBytes);
    CHECK(sizeof(Record::Block) == Record::BlockHeader + Record::Slots * Record::SlotBytes);
    CHECK(offsetof(Record::Block, hostFlags) == 12);
    CHECK(offsetof(Record::Block, slot) == Record::BlockHeader);
    CHECK(offsetof(Record::Slot, presents) == 4 && offsetof(Record::Slot, x) == 8);
    CHECK(offsetof(Record::Slot, radius) == 16 && offsetof(Record::Slot, used) == 18);
    CHECK(offsetof(Record::Slot, flags) == 20 && offsetof(Record::Slot, data) == Record::SlotHeader);
    CHECK(offsetof(Record::Slot, order) == 22);
    CHECK(std::memcmp(block.magic, "SDXOVL3", 8) == 0 && block.version == 3);
    CHECK(offsetof(Record::Block, panel) == 24 && offsetof(Record::Block, cursorX) == 26);
    Record::SetPanel(2, true, 100, 50);
    CHECK(block.panel == 2 && block.touching == 1 && block.cursorX == 100 && block.cursorY == 50);
    Record::SetPanel(0, false, 0, 0);
    CHECK(block.slots == 0);   // not announced before Init
    Record::Init();
    CHECK(block.slots == Record::Slots && block.slotBytes == Record::SlotBytes);
    CHECK(!Record::HostActive());

    // A canvas that records draws nothing and writes commands.
    std::vector<uint8_t> pixels(400 * 240 * 3, 0);
    const Surface surface{ pixels.data(), 3, 400 * 3, PixelFormat::BGR8, 400, 240 };
    int owner = 0;
    const int slot = Record::Begin(&owner, Rect{ 10, 20, 100, 50 }, 6);
    CHECK(slot == 0);
    Record::Slot &s = block.slot[slot];
    CHECK((s.flags & Record::SlotBuilding) != 0 && s.used == 0 && s.x == 10 && s.h == 50 && s.radius == 6);
    Canvas canvas(surface);
    canvas.SetRecord(slot);
    canvas.FillRoundRect(Rect{ 10, 20, 100, 50 }, 6, Rgb(1, 2, 3, 4));
    CHECK(s.used == 16);
    CHECK(s.data[0] == Record::OpFillRect && s.data[1] == 4);
    CHECK(S16(s.data + 2) == 6 * 8 && S16(s.data + 4) == 10 * 8 && S16(s.data + 6) == 20 * 8);
    CHECK(S16(s.data + 8) == 100 * 8 && S16(s.data + 10) == 50 * 8);
    CHECK(U32(s.data + 12) == (1u | (2u << 8) | (3u << 16) | (4u << 24)));
    canvas.Line(0.5f, 1.0f, 2.0f, 3.0f, 1.5f, Rgb(255, 255, 255));
    CHECK(s.used == 32 && s.data[16] == Record::OpLine && S16(s.data + 18) == 12 && S16(s.data + 20) == 4);
    Record::Text(slot, "Fight", 30, 40, 50, 16, Rgb(9, 9, 9), Rgb(0, 0, 0, 0), Record::FontGame);
    const uint8_t *text = s.data + 32;
    CHECK(text[0] == Record::OpText && text[1] == 7 && text[2] == Record::FontGame && text[3] == 5);
    CHECK(S16(text + 4) == 240 && S16(text + 10) == 128 && std::memcmp(text + 20, "Fight", 5) == 0);
    CHECK(s.used == 32 + 28);
    const uint8_t art[4 * 4 * 4] = {};
    const ImageView view{ art, 4, 4, 16 };
    canvas.DrawImage(view, Rect{ 0, 0, 4, 4 }, Rect{ 5, 6, 8, 8 }, ImageFilter::Nearest);
    const uint8_t *image = s.data + 60;
    CHECK(image[0] == Record::OpImage && image[1] == 9 && image[3] == 0);
    CHECK(S16(image + 4) == 40 && S16(image + 16) == 4 && S16(image + 24) == 4 && S16(image + 28) == 16);
    CHECK(U32(image + 20) == (uint32_t)(uintptr_t)art);
    for (uint8_t p : pixels) if (p != 0) { CHECK(!"a recording canvas drew pixels"); break; }

    // Present finishes the list once and counts frames.
    const uint32_t seq = s.seq;
    Record::Present(slot);
    CHECK(s.seq == seq + 1 && s.presents == 1 && (s.flags & Record::SlotBuilding) == 0);
    Record::Present(slot);
    CHECK(s.seq == seq + 1 && s.presents == 2);

    // The same owner gets its slot back, emptied; another owner gets the next one.
    CHECK(Record::Begin(&owner, Rect{ 0, 0, 10, 10 }, 0) == slot && s.used == 0);
    int other = 0;
    CHECK(Record::Begin(&other, Rect{ 0, 0, 10, 10 }, 0) == 1);

    // Equal rectangles side by side or stacked collapse into one strip run.
    {
        int g = 0;
        const int gs = Record::Begin(&g, Rect{ 0, 0, 100, 100 }, 0);
        Record::Slot &q = block.slot[gs];
        Canvas gc(surface);
        gc.SetRecord(gs);
        for (int i = 0; i < 5; i++) gc.FillRect(Rect{ 10, 20 + i, 30, 1 }, Rgb((uint8_t)i, 0, 0));
        CHECK(q.used == 12 + 5 * 4 && q.data[0] == Record::OpStrips && q.data[1] == 8);
        CHECK(q.data[2] == 0 && q.data[3] == 5 && S16(q.data + 6) == 20 * 8 && S16(q.data + 10) == 8);
        CHECK(U32(q.data + 12) == 0xFF000000u && U32(q.data + 28) == 0xFF000004u);
        for (int i = 0; i < 3; i++) gc.VLine(50 + i, 0, 9, Rgb(0, (uint8_t)i, 0));
        const uint8_t *col = q.data + 32;
        CHECK(col[0] == Record::OpStrips && col[2] == 1 && col[3] == 3 && S16(col + 4) == 50 * 8);
        gc.FillRect(Rect{ 53, 0, 2, 9 }, Rgb(9, 9, 9));          // different width: its own command
        CHECK(q.data[32 + 24] == Record::OpFillRect);
        gc.FillRoundRect(Rect{ 55, 0, 2, 9 }, 1, Rgb(9, 9, 9));  // rounded: never part of a run
        CHECK(q.data[32 + 24 + 16] == Record::OpFillRect && q.used == 32 + 24 + 32);
        Record::Hide(&g);
    }

    // Overflow is flagged, not written past the slot.
    for (int i = 0; i < 2400; i++) canvas.FillRoundRect(Rect{ 0, 0, 4, 4 }, 1, Rgb(1, 1, 1));
    CHECK((s.flags & Record::SlotOverflow) != 0 && s.used <= sizeof(s.data));

    Record::Hide(&owner);
    CHECK(s.used == 0 && s.flags == 0);
    int third = 0;
    CHECK(Record::Begin(&third, Rect{ 0, 0, 1, 1 }, 0) == slot);

    // Stars Deluxe motion and font instructions (contract with StarsOverlayView.kt).
    {
        int m = 0;
        Record::SetFontInfo(0x08123450);
        const int ms = Record::Begin(&m, Rect{ 0, 0, 100, 100 }, 0);
        Record::Slot &q = block.slot[ms];
        // The font comes first in every list once it is set.
        CHECK(q.used == 8 && q.data[0] == Record::OpFont && q.data[1] == 2 && U32(q.data + 4) == 0x08123450u);
        Canvas mc(surface);
        mc.SetRecord(ms);
        mc.Page(301);
        CHECK(q.data[8] == Record::OpTag && q.data[9] == 2 && S16(q.data + 10) == 301 && S16(q.data + 12) == 0
              && q.data[14] == Record::TagPage);
        mc.Tag(530, 110);
        CHECK(q.data[16] == Record::OpTag && S16(q.data + 18) == 530 && S16(q.data + 20) == 110
              && q.data[22] == Record::TagPlain);
        mc.TagNumber(400, 550);
        CHECK(q.data[24] == Record::OpTag && q.data[30] == Record::TagNumber);
        mc.TagHpFill(100, 550, 96, Rgb(0, 255, 0), Rgb(255, 255, 0), Rgb(255, 0, 0));
        CHECK(q.data[32] == Record::OpTag && q.data[33] == 6 && q.data[38] == Record::TagHpFill);
        CHECK(S16(q.data + 40) == 96 * 8 && U32(q.data + 44) == (255u << 8 | 0xFFu << 24)
              && U32(q.data + 52) == (255u | 0xFFu << 24));
        CHECK(q.used == 56);
        // Not recording: nothing is written.
        Canvas plain(surface);
        plain.Tag(1, 1);
        plain.Page(1);
        CHECK(q.used == 56);
        Record::Hide(&m);
        Record::SetFontInfo(0);
        const int ns = Record::Begin(&m, Rect{ 0, 0, 10, 10 }, 0);
        CHECK(block.slot[ns].used == 0);   // no font: no instruction
        Record::Hide(&m);
    }

    // The gradient op: one 24-byte element when recording; plain pixels say "not drawn".
    {
        int g = 0;
        const int gs = Record::Begin(&g, Rect{ 0, 0, 100, 100 }, 0);
        Record::Slot &q = block.slot[gs];
        Canvas gc(surface);
        gc.SetRecord(gs);
        CHECK(gc.Gradient(Rect{ 4, 6, 50, 14 }, 7, Rgb(255, 0, 0), Rgb(0, 255, 0), Rgb(0, 0, 255)));
        CHECK(q.used == 24 && q.data[0] == Record::OpGradient && q.data[1] == 6);
        CHECK(S16(q.data + 2) == 7 * 8 && S16(q.data + 4) == 4 * 8 && S16(q.data + 8) == 50 * 8 && S16(q.data + 10) == 14 * 8);
        CHECK(U32(q.data + 12) != U32(q.data + 16) && U32(q.data + 16) != U32(q.data + 20));
        Canvas plain(surface);
        CHECK(!plain.Gradient(Rect{ 0, 0, 10, 10 }, 2, Rgb(1, 1, 1), Rgb(2, 2, 2), Rgb(3, 3, 3)));
        Record::Hide(&g);
    }

    if (s_failures != 0)
    {
        std::printf("record_test: %d failure(s)\n", s_failures);
        return 1;
    }
    std::printf("record_test: passed (0 failures)\n");
    return 0;
}
