#include "Shot.hpp"

#include "Framebuffer.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

namespace OneScreen
{
    using namespace CTRPluginFramework;

    static const char *RequestPath = "/usum-shot.req";
    static const char *TopPath     = "/usum-shot-top.ppm";
    static const char *BottomPath  = "/usum-shot-bottom.ppm";

    static u8 s_top[TopWidth * ScreenHeight * 3];
    static u8 s_bottom[BottomWidth * ScreenHeight * 3];

    // Set by ShotPoll when a request arrives; cleared by the OSD callback once
    // the matching screen has been copied.
    static volatile bool s_wantTop = false;
    static volatile bool s_wantBottom = false;
    static bool s_pending = false;

    // Burst (test): N consecutive top-screen frames, a crop of each, for frame-by-frame checks
    // (`burst X Y W H N`; written as /usum-burst-K.ppm). Allocated only while it runs.
    static u8 *s_burst = nullptr;
    static u32 s_bx = 0, s_by = 0, s_bw = 0, s_bh = 0, s_bn = 0, s_bevery = 1, s_btick = 0, s_bstride = 1;
    static volatile u32 s_bgot = 0;
    static volatile bool s_bactive = false;

    std::string ShotBurst(u32 x, u32 y, u32 w, u32 h, u32 n, u32 every, u32 stride)
    {
        s_bevery = every == 0 ? 1 : every;
        s_bstride = stride == 0 ? 1 : stride;
        s_btick = 0;
        if (s_bactive || s_burst != nullptr) return "burst: busy";
        if (n == 0 || n > 64 || w == 0 || h == 0 || x + w > TopWidth || y + h > ScreenHeight) return "burst: bad area";
        w /= s_bstride;
        h /= s_bstride;
        if (w * h * 3 * n > 1600 * 1024) return "burst: too large (keep under 1.6 MB)";
        s_burst = static_cast<u8 *>(std::malloc(w * h * 3 * n));
        if (s_burst == nullptr) return "burst: no memory";
        s_bx = x; s_by = y; s_bw = w; s_bh = h; s_bn = n; s_bgot = 0;
        s_bactive = true;
        return Utils::Format("burst: %lu frames of %lux%lu at %lu,%lu", n, w, h, x, y);
    }

    bool ShotOnScreen(const Screen &screen)
    {
        if (screen.IsTop && s_bactive && s_bgot < s_bn && (s_btick++ % s_bevery) == 0)
        {
            ReadScreen(screen, TopWidth, s_top);
            u8 *dst = s_burst + s_bgot * s_bw * s_bh * 3;
            for (u32 row = 0; row < s_bh; row++)
            {
                if (s_bstride == 1)
                {
                    std::memcpy(dst + row * s_bw * 3, s_top + ((s_by + row) * TopWidth + s_bx) * 3, s_bw * 3);
                    continue;
                }
                const u8 *src = s_top + ((s_by + row * s_bstride) * TopWidth + s_bx) * 3;
                for (u32 col = 0; col < s_bw; col++)
                    std::memcpy(dst + (row * s_bw + col) * 3, src + col * s_bstride * 3, 3);
            }
            s_bgot = s_bgot + 1;
            return true;
        }
        if (screen.IsTop && s_wantTop)
        {
            ReadScreen(screen, TopWidth, s_top);
            s_wantTop = false;
            return true;
        }
        else if (!screen.IsTop && s_wantBottom)
        {
            ReadScreen(screen, BottomWidth, s_bottom);
            s_wantBottom = false;
            return true;
        }
        return false;
    }

    // Binary PPM (P6): a short text header, then RGB888 rows.
    static void WritePpm(const char *path, const u8 *pixels, u32 width)
    {
        File file;
        if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE) != File::SUCCESS)
            return;
        const std::string header = Utils::Format("P6\n%lu %lu\n255\n", width, ScreenHeight);
        file.Write(header.c_str(), header.size());
        file.Write(pixels, width * ScreenHeight * 3);
        file.Close();
    }

    void ShotPoll(void)
    {
        static u32 frames = 0;

        if (s_bactive && s_bgot >= s_bn)
        {
            for (u32 k = 0; k < s_bn; k++)
            {
                File file;
                const std::string path = Utils::Format("/usum-burst-%lu.ppm", k);
                if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE) != File::SUCCESS)
                    continue;
                const std::string header = Utils::Format("P6\n%lu %lu\n255\n", s_bw, s_bh);
                file.Write(header.c_str(), header.size());
                file.Write(s_burst + k * s_bw * s_bh * 3, s_bw * s_bh * 3);
                file.Close();
            }
            std::free(s_burst);
            s_burst = nullptr;
            s_bactive = false;
            File file;
            if (File::Open(file, "/usum-burst.done", File::WRITE | File::CREATE | File::TRUNCATE) == File::SUCCESS)
                file.Close();
        }

        if (s_pending)
        {
            if (s_wantTop || s_wantBottom)
                return;
            WritePpm(TopPath, s_top, TopWidth);
            WritePpm(BottomPath, s_bottom, BottomWidth);
            File::Remove(RequestPath);
            s_pending = false;
            return;
        }

        // Checking the SD card costs a file-system call, so only look twice a second.
        if (++frames % 30 != 0)
            return;
        if (File::Exists(RequestPath) == 1)
        {
            s_pending = true;
            s_wantBottom = true;
            s_wantTop = true;
        }
    }
}
