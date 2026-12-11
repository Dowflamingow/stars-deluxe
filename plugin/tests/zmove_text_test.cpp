// When battle text comes back after a Z-Move. c++ -std=c++17 -IIncludes tests/zmove_text_test.cpp
#include "Screens/ZMoveText.hpp"
#include <cstdio>

static const std::vector<std::string> names = { "", "Pound", "Never-Ending Nightmare", "Iron Head" };
static int fails = 0;
static void Check(const char *line, bool fullForce, bool want, const std::vector<std::string> *n = &names)
{
    if (OneScreen::Screens::AfterZCutscene(line, fullForce, n) == want) return;
    std::printf("FAIL: \"%s\" (full-force %d) should be %d\n", line, fullForce, want);
    fails++;
}

int main()
{
    // Before and during the cut-scene: still hidden. The game types each line out.
    Check("Marshadow surrounded itself with its Z-Power! ", false, false);
    Check("Marshadow unlea ", false, false);
    Check("Marshadow unleashes its full-force Z-Move! ", false, false);
    Check("   ", true, false);
    Check("N ", true, false);
    Check("Never-Ending Ni ", true, false);
    Check("Never-Ending Nightmare! ", true, false);
    Check("I ", true, false);
    // After it, with no damage done: shown.
    Check("It doesn't affect the wild Furfrou... ", true, true);
    Check("The wild Furfrou used Charm! ", true, true);
    Check("The wild Furfrou called for help! ", true, true);
    Check("Its help didn't appear! ", true, true);
    // A status Z-Move has no full-force line; the move it becomes is a plain "used".
    Check("Marshadow boosted its Attack using its Z-Power! ", false, false);
    Check("Marshadow used Z-Bulk Up! ", false, true);
    // Move names not loaded: show the text rather than lose it.
    Check("It doesn't affect the wild Furfrou... ", true, true, nullptr);
    std::puts(fails ? "zmove_text_test: FAILED" : "zmove_text_test: ok");
    return fails != 0;
}
