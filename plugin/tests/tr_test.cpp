// Host test for the menu language lookup (UI::Tr in Sources/UI/Text.cpp) and its French
// table (Includes/UI/TextFr.inc, written by tools/tr_import.py).
#include "UI/Text.hpp"

#include <cstdio>
#include <cstring>
#include <string>

using namespace OneScreen::UI;

static int s_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

struct Entry { const char *en; const char *fr; };
static const Entry s_table[] =
{
    { "", "" },
#include "UI/TextFr.inc"
};
static const size_t s_count = sizeof(s_table) / sizeof(s_table[0]);

int main(void)
{
    std::string scratch;
    const std::string unknown = "No such menu text, surely";

    // English (the default): every text comes back as it is, without a copy.
    for (size_t i = 1; i < s_count; i++)
    {
        const std::string en = s_table[i].en;
        CHECK(&Tr(en, scratch) == &en);
    }

    // Sorted strictly (binary search) and every entry found in French.
    SetTextLanguage(3);
    for (size_t i = 1; i < s_count; i++)
    {
        if (std::strcmp(s_table[i - 1].en, s_table[i].en) >= 0)
            std::printf("FAIL not sorted at \"%s\"\n", s_table[i].en), s_failures++;
        const std::string en = s_table[i].en;
        CHECK(Tr(en, scratch) == s_table[i].fr);
    }
    CHECK(&Tr(unknown, scratch) == &unknown);
    const std::string empty;
    CHECK(&Tr(empty, scratch) == &empty);

    // Other languages keep the English text.
    SetTextLanguage(5);
    if (s_count > 1)
    {
        const std::string en = s_table[1].en;
        CHECK(&Tr(en, scratch) == &en);
    }

    if (s_failures == 0)
        std::printf("tr: %u French entries sorted and found; English and other languages unchanged\n",
                    (unsigned)(s_count - 1));
    return s_failures == 0 ? 0 : 1;
}
