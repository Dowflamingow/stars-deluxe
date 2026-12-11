// Host tests for Includes/PanelWait.hpp (AutoPanel: no panel flash between two screens).
// Build and run: make -C tests.

#include "PanelWait.hpp"

#include <cstdio>

using namespace OneScreen;

static int s_failures = 0;

#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

// Frames until the panel shows, up to `limit`.
static int FramesToShow(PanelWait &wait, bool sceneUp, int limit = 1000)
{
    for (int i = 1; i <= limit; i++)
        if (wait.Show(sceneUp, false))
            return i;
    return -1;
}

int main()
{
    PanelWait opening;
    CHECK(FramesToShow(opening, true) == PanelWait::Delay);

    PanelWait noScene;
    CHECK(FramesToShow(noScene, false) == -1);

    // The HD Bag closes and its scene stays up for 97 frames more: nothing shows.
    PanelWait bag;
    bag.Closed();
    CHECK(FramesToShow(bag, true, 97) == -1);
    bag.Reset(); // the scene changed
    CHECK(FramesToShow(bag, true) == PanelWait::Delay);

    // A scene that never ends gets its panel back.
    PanelWait stuck;
    stuck.Closed();
    CHECK(FramesToShow(stuck, true) == PanelWait::ClosedMax + PanelWait::Delay);

    // The Pokédex habitat map and the summary's game page are never held back.
    PanelWait page;
    CHECK(page.Show(true, true));
    page.Closed();
    CHECK(page.Show(true, true));

    if (s_failures == 0)
        std::printf("panel_wait_test: all passed\n");
    return s_failures == 0 ? 0 : 1;
}
