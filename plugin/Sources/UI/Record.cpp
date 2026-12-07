#include "UI/Record.hpp"
#include "UI/Raster.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace OneScreen
{
namespace UI
{
namespace Record
{
    // In .data: the magic exists once in the plugin image, and the host scans for it.
    // `slots` stays 0 until Init runs: the host must not write to the plugin's memory before
    // the plugin is running (the 3GX loader checksums the image), and it waits for that.
    // Aligned so the 8-byte magic can never straddle a page: the host scans page by page.
    alignas(16) static Block s_block = { { 'S', 'D', 'X', 'O', 'V', 'L', '3', 0 }, Version, 0, 0, SlotBytes, 0, 0, 0, 0, 0, 0, {} };
    static const void *s_owner[Slots] = {};
    static uint16_t s_order = 0;
    static uint16_t s_last[Slots] = {};   // offset+1 of the slot's last fill command, 0: none

    Block &BlockForTest(void) { return s_block; }

    void Init(void) { s_block.slots = Slots; }

    bool HostActive(void) { return (s_block.hostFlags & HostDraws) != 0; }
    bool HostWatchesCommandFile(void) { return (s_block.hostFlags & HostWatchesCommands) != 0; }
    bool HostTapsOnPicture(void) { return (s_block.hostFlags & HostTouchSpansPicture) != 0; }
    bool HostFollowsAspect(void) { return (s_block.hostFlags & HostAspectFlag) != 0; }
    bool HostCommandFileWaiting(void) { return (s_block.hostFlags & HostCommandWaiting) != 0; }

    static int16_t Fx(float v)
    {
        const float scaled = v * 8.0f;
        if (scaled > 32767.0f) return 32767;
        if (scaled < -32768.0f) return -32768;
        return (int16_t)(scaled < 0 ? scaled - 0.5f : scaled + 0.5f);
    }
    static uint32_t Pack(Color c)
    {
        return (uint32_t)c.r | ((uint32_t)c.g << 8) | ((uint32_t)c.b << 16) | ((uint32_t)c.a << 24);
    }

    // Reserves `bytes` (a multiple of 4) and writes the 2-byte command header.
    static uint8_t *Emit(int slot, Op op, uint32_t bytes)
    {
        if (slot < 0 || slot >= (int)Slots)
            return nullptr;
        Slot &s = s_block.slot[slot];
        if (bytes > 255 * 4 || s.used + bytes > sizeof(s.data))
        {
            s.flags |= SlotOverflow;
            return nullptr;
        }
        uint8_t *p = s.data + s.used;
        std::memset(p, 0, bytes);
        p[0] = (uint8_t)op;
        p[1] = (uint8_t)(bytes / 4);
        s.used = (uint16_t)(s.used + bytes);
        return p;
    }
    static void Put16(uint8_t *p, int16_t v) { std::memcpy(p, &v, 2); }
    static void Put32(uint8_t *p, uint32_t v) { std::memcpy(p, &v, 4); }
    static void PutRect(uint8_t *p, const Rect &r)
    {
        Put16(p, Fx((float)r.x)); Put16(p + 2, Fx((float)r.y));
        Put16(p + 4, Fx((float)r.w)); Put16(p + 6, Fx((float)r.h));
    }

    static uint32_t s_fontInfo = 0;
    void SetFontInfo(uint32_t address) { s_fontInfo = address; }

    int Begin(const void *owner, const Rect &area, int32_t radius)
    {
        int slot = -1;
        for (uint32_t i = 0; i < Slots; i++)
            if (s_owner[i] == owner) { slot = (int)i; break; }
        if (slot < 0)
            for (uint32_t i = 0; i < Slots; i++)
                if (s_owner[i] == nullptr) { slot = (int)i; break; }
        if (slot < 0)
            return -1;
        s_owner[slot] = owner;
        Slot &s = s_block.slot[slot];
        s.flags = SlotBuilding;
        s.used = 0;
        s_last[slot] = 0;
        s.x = (int16_t)area.x; s.y = (int16_t)area.y; s.w = (int16_t)area.w; s.h = (int16_t)area.h;
        s.radius = (uint16_t)(radius < 0 ? 0 : radius);
        if (s_fontInfo != 0)
            if (uint8_t *p = Emit(slot, OpFont, 8))
                std::memcpy(p + 4, &s_fontInfo, 4);
        return slot;
    }

    // A plain motion tag id used twice in one list: the last one found (0 none). Two
    // elements with one id share one target on the host and one vanishes while it moves.
    static volatile uint16_t s_duplicateTag = 0;
    uint16_t TakeDuplicateTag(void)
    {
        const uint16_t id = s_duplicateTag;
        s_duplicateTag = 0;
        return id;
    }

    static void CheckTags(const Slot &s)
    {
        uint16_t ids[64];
        int count = 0;
        for (uint32_t at = 0; at + 4 <= s.used;)
        {
            const uint32_t size = (uint32_t)s.data[at + 1] * 4;
            if (size < 4 || at + size > s.used)
                return;
            if (s.data[at] == OpTag && size >= 8 && s.data[at + 6] != TagGroup && s.data[at + 6] != TagPage)
            {
                uint16_t id;
                std::memcpy(&id, s.data + at + 2, 2);
                for (int i = 0; i < count; i++)
                    if (ids[i] == id)
                    {
                        s_duplicateTag = id;
                        return;
                    }
                if (count < 64)
                    ids[count++] = id;
            }
            at += size;
        }
    }

    void Present(int slot, uint8_t level)
    {
        if (slot < 0 || slot >= (int)Slots)
            return;
        Slot &s = s_block.slot[slot];
        s.level = level;
        if (s.flags & SlotBuilding)
        {
            CheckTags(s);
            s.flags = (uint8_t)(s.flags & ~SlotBuilding);
            s.seq = s.seq + 1;
        }
        s.presents = s.presents + 1;
        s.order = ++s_order;
    }

    bool NewerFullSlot(int slot)
    {
        if (slot < 0 || slot >= (int)Slots)
            return false;
        const uint16_t mine = s_block.slot[slot].order;
        for (uint32_t i = 0; i < Slots; i++)
        {
            const Slot &s = s_block.slot[i];
            if ((int)i != slot && s_owner[i] != nullptr && s.w >= 360 && s.h >= 200 && s.used > 0
                && (int16_t)(s.order - mine) > 0)
                return true;
        }
        return false;
    }

    void Hide(const void *owner)
    {
        for (uint32_t i = 0; i < Slots; i++)
            if (s_owner[i] == owner)
            {
                s_owner[i] = nullptr;
                Slot &s = s_block.slot[i];
                s.used = 0;
                s.flags = 0;
                s.seq = s.seq + 1;
            }
    }

    static int16_t Get16(const uint8_t *p) { int16_t v; std::memcpy(&v, p, 2); return v; }

    // Appends r to the strip run that ends the slot, or turns the plain rectangle that ends
    // it into a run of two. True if r was taken.
    static bool Continue(int slot, const Rect &r, Color c)
    {
        Slot &s = s_block.slot[slot];
        if (s_last[slot] == 0) return false;
        uint8_t *p = s.data + (s_last[slot] - 1);
        const uint32_t bytes = (uint32_t)p[1] * 4;
        if ((uint32_t)(p - s.data) + bytes != s.used) return false;   // something came after it
        const int x = Get16(p + 4), y = Get16(p + 6), w = Get16(p + 8), h = Get16(p + 10);
        const int rx = Fx((float)r.x), ry = Fx((float)r.y), rw = Fx((float)r.w), rh = Fx((float)r.h);
        if (rw != w || rh != h) return false;
        if (p[0] == OpFillRect)
        {
            if (Get16(p + 2) != 0) return false;                      // rounded
            const bool columns = ry == y && rx == x + w, rows = rx == x && ry == y + h;
            if ((!columns && !rows) || (size_t)s.used + 4 > sizeof(s.data)) return false;
            uint32_t first; std::memcpy(&first, p + 12, 4);
            p[0] = OpStrips; p[1] = 5; p[2] = columns ? 1 : 0; p[3] = 2;
            Put32(p + 12, first);
            Put32(p + 16, Pack(c));
            s.used = (uint16_t)(s.used + 4);
            return true;
        }
        if (p[0] != OpStrips) return false;
        const int count = p[3];
        const bool columns = p[2] != 0;
        if (count >= 250 || (size_t)s.used + 4 > sizeof(s.data)) return false;
        if (columns ? (ry != y || rx != x + w * count) : (rx != x || ry != y + h * count)) return false;
        Put32(p + 12 + count * 4, Pack(c));
        p[3] = (uint8_t)(count + 1);
        p[1] = (uint8_t)(p[1] + 1);
        s.used = (uint16_t)(s.used + 4);
        return true;
    }

    void SetTextSpeed(uint8_t speed)
    {
        s_block.textSpeed = (uint8_t)((s_block.textSpeed & 0xF8) | (speed & 0x07));
    }

    void SetShinyLooks(bool crystal, bool whiteGengar, bool blueDragonite, bool purpleGarchomp, bool lavenderSlowpoke)
    {
        // Speeds are 0-4, so bit 3 is free for the fifth look.
        const uint8_t off = (uint8_t)((crystal ? 0 : 0x40) | (whiteGengar ? 0 : 0x10) | (blueDragonite ? 0 : 0x20)
                                      | (purpleGarchomp ? 0 : 0x80) | (lavenderSlowpoke ? 0 : 0x08));
        s_block.textSpeed = (uint8_t)((s_block.textSpeed & 0x07) | off);
    }

    void SetTouchBlock(bool block)
    {
        s_block.touchBlock = block ? 1 : 0;
    }

    void SetPanel(uint8_t mode, bool touching, int32_t cursorX, int32_t cursorY)
    {
        s_block.cursorX = (int16_t)cursorX;
        s_block.cursorY = (int16_t)cursorY;
        s_block.touching = touching ? 1 : 0;
        s_block.panel = mode;
    }

    void FillRect(int slot, const Rect &r, int32_t radius, Color c)
    {
        if (r.Empty() || c.a == 0) return;
        if (slot < 0 || slot >= (int)Slots) return;
        if (radius <= 0 && Continue(slot, r, c)) return;
        if (uint8_t *p = Emit(slot, OpFillRect, 16))
        {
            Put16(p + 2, Fx((float)(radius < 0 ? 0 : radius)));
            PutRect(p + 4, r);
            Put32(p + 12, Pack(c));
            s_last[slot] = (uint16_t)((p - s_block.slot[slot].data) + 1);
        }
    }

    void StrokeRect(int slot, const Rect &r, int32_t radius, Color c, int32_t thickness)
    {
        if (r.Empty() || c.a == 0 || thickness <= 0) return;
        if (uint8_t *p = Emit(slot, OpStrokeRect, 20))
        {
            Put16(p + 2, Fx((float)radius));
            PutRect(p + 4, r);
            Put32(p + 12, Pack(c));
            Put16(p + 16, Fx((float)thickness));
        }
    }

    void Line(int slot, float x0, float y0, float x1, float y1, float width, Color c)
    {
        if (uint8_t *p = Emit(slot, OpLine, 16))
        {
            Put16(p + 2, Fx(width));
            Put16(p + 4, Fx(x0)); Put16(p + 6, Fx(y0)); Put16(p + 8, Fx(x1)); Put16(p + 10, Fx(y1));
            Put32(p + 12, Pack(c));
        }
    }

    void Triangle(int slot, float ax, float ay, float bx, float by, float cx, float cy, Color c)
    {
        if (uint8_t *p = Emit(slot, OpTriangle, 20))
        {
            Put16(p + 4, Fx(ax)); Put16(p + 6, Fx(ay)); Put16(p + 8, Fx(bx)); Put16(p + 10, Fx(by));
            Put16(p + 12, Fx(cx)); Put16(p + 14, Fx(cy));
            Put32(p + 16, Pack(c));
        }
    }

    void Scale(int slot, float scale, float pivotX, float pivotY)
    {
        if (scale <= 0.f || scale > 4.f) return;
        if (uint8_t *p = Emit(slot, OpScale, 12))
        {
            const uint16_t milli = (uint16_t)(scale * 1000.f + 0.5f);
            std::memcpy(p + 2, &milli, 2);
            Put16(p + 4, Fx(pivotX)); Put16(p + 6, Fx(pivotY));
        }
    }

    void Text(int slot, const std::string &text, int32_t x, int32_t y, int32_t w, int32_t h,
              Color c, Color outline, Font font)
    {
        const size_t n = text.size() > 200 ? 200 : text.size();
        if (n == 0) return;
        const uint32_t bytes = (uint32_t)((20 + n + 3) & ~(size_t)3);
        if (uint8_t *p = Emit(slot, OpText, bytes))
        {
            p[2] = (uint8_t)font;
            p[3] = (uint8_t)n;
            PutRect(p + 4, Rect{ x, y, w, h });
            Put32(p + 12, Pack(c));
            Put32(p + 16, Pack(outline));
            std::memcpy(p + 20, text.data(), n);
        }
    }

    void Image(int slot, const ImageView &image, const Rect &src, const Rect &dst, bool bilinear,
               Color tint, bool rotate)
    {
        if (image.pixels == nullptr || src.Empty() || dst.Empty()) return;
        if (uint8_t *p = Emit(slot, OpImage, 36))
        {
            p[2] = (uint8_t)image.format;
            p[3] = (uint8_t)((bilinear ? ImageBilinear : 0) | (rotate ? ImageRotate : 0));
            PutRect(p + 4, dst);
            Put16(p + 12, (int16_t)src.x); Put16(p + 14, (int16_t)src.y);
            Put16(p + 16, (int16_t)src.w); Put16(p + 18, (int16_t)src.h);
            Put32(p + 20, (uint32_t)(uintptr_t)image.pixels);
            Put16(p + 24, (int16_t)image.width); Put16(p + 26, (int16_t)image.height);
            Put16(p + 28, (int16_t)image.stride);
            Put32(p + 32, Pack(tint));
        }
    }

    void Shadow(int slot, const Rect &r, int32_t radius)
    {
        if (uint8_t *p = Emit(slot, OpShadow, 12))
        {
            Put16(p + 2, (int16_t)(radius * 8));
            PutRect(p + 4, r);
        }
    }

    void Gradient(int slot, const Rect &r, int32_t radius, Color top, Color mid, Color bottom)
    {
        if (r.Empty() || slot < 0 || slot >= (int)Slots) return;
        if (uint8_t *p = Emit(slot, OpGradient, 24))
        {
            Put16(p + 2, Fx((float)(radius < 0 ? 0 : radius)));
            PutRect(p + 4, r);
            Put32(p + 12, Pack(top));
            Put32(p + 16, Pack(mid));
            Put32(p + 20, Pack(bottom));
        }
    }

    void Path(int slot, const float *xy, int count, Color c)
    {
        if (count < 3 || count > 250 || c.a == 0) return;
        if (uint8_t *p = Emit(slot, OpPath, (uint32_t)(8 + 4 * count)))
        {
            Put16(p + 2, (int16_t)count);
            Put32(p + 4, Pack(c));
            for (int i = 0; i < count; i++)
            {
                Put16(p + 8 + 4 * i, Fx(xy[2 * i]));
                Put16(p + 10 + 4 * i, Fx(xy[2 * i + 1]));
            }
        }
    }

    void ArtScene(int slot, const Rect &r, uint16_t art, uint32_t flags)
    {
        if (uint8_t *p = Emit(slot, OpArt, 20))
        {
            Put16(p + 2, (int16_t)art);
            PutRect(p + 4, r);
            Put32(p + 12, flags);
            Put32(p + 16, 0);
        }
    }

    void Clip(int slot, const Rect &r, int radius)
    {
        if (uint8_t *p = Emit(slot, OpClip, 12))
        {
            p[2] = (uint8_t)std::max(0, std::min(radius, 255));
            PutRect(p + 4, r);
        }
    }

    void Tag(int slot, uint16_t id, uint16_t durationMs, TagKind kind)
    {
        if (uint8_t *p = Emit(slot, OpTag, 8))
        {
            std::memcpy(p + 2, &id, 2);
            std::memcpy(p + 4, &durationMs, 2);
            p[6] = (uint8_t)kind;
        }
    }

    void Tag(int slot, uint16_t id, uint16_t durationMs, TagKind kind, int32_t track, Color high, Color half, Color low)
    {
        if (uint8_t *p = Emit(slot, OpTag, kind == TagHpFill ? 24 : 8))
        {
            std::memcpy(p + 2, &id, 2);
            std::memcpy(p + 4, &durationMs, 2);
            p[6] = (uint8_t)kind;
            if (kind == TagHpFill)
            {
                Put16(p + 8, (int16_t)(track * 8));
                Put32(p + 12, Pack(high));
                Put32(p + 16, Pack(half));
                Put32(p + 20, Pack(low));
            }
        }
    }

    std::string Status(void)
    {
        char text[160];
        std::snprintf(text, sizeof(text), "overlay: block at %08lX, host flags %lu, touch block %u, slots",
                      (unsigned long)(uintptr_t)&s_block, (unsigned long)s_block.hostFlags, (unsigned)s_block.touchBlock);
        std::string out = text;
        for (uint32_t i = 0; i < Slots; i++)
        {
            const Slot &s = s_block.slot[i];
            if (s_owner[i] == nullptr && s.used == 0) continue;
            std::snprintf(text, sizeof(text), " [%lu: %d,%d %dx%d %u bytes seq %lu shown %lu%s ops", (unsigned long)i,
                          s.x, s.y, s.w, s.h, (unsigned)s.used, (unsigned long)s.seq, (unsigned long)s.presents,
                          (s.flags & SlotOverflow) ? " OVERFLOW" : "");
            out += text;
            // The first ops (debug: is the battle HUD's OpScale there?).
            uint32_t at = 0;
            for (int k = 0; k < 3 && at + 4 <= s.used; k++)
            {
                const uint32_t size = (uint32_t)s.data[at + 1] * 4;
                if (size < 4) break;
                std::snprintf(text, sizeof(text), " %u", (unsigned)s.data[at]);
                out += text;
                at += size;
            }
            out += "]";
        }
        return out;
    }
}
}
}
