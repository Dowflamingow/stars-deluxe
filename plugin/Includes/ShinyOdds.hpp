#pragma once

#include <string>

namespace OneScreen
{
    // Stars Deluxe (owner, 4 Dec): shiny odds per roll as 1 in `odds` (4096 is the game's own),
    // for every Pokemon the game rolls a PID for (wild, gifts, and the fixed encounters it used
    // to lock); the game's roll count (Shiny Charm, SOS chains) stacks on top. Hooks Ultra Sun
    // v1.2's PID roll (0x320D30) and its old lock (0x320D58) through a code cave.
    bool StartShinyOdds(std::string &report);
    void ShinyOddsSet(unsigned odds);          // 256 .. 16384
    void ShinyOddsForce(bool on);              // test only: every roll comes out shiny
    // Whether the player has the Shiny Charm (main loop, from the Bag): the fixed encounters (the
    // legendaries), which the game rolled once whatever, then get its two extra rolls.
    void ShinyOddsSetCharm(bool has);
    // What the last rolls asked for (game roll counts) and gave, for the log.
    std::string ShinyOddsStatus(void);
}
