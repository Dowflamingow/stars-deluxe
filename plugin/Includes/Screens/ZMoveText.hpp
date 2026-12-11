#pragma once

#include <string>
#include <vector>

namespace OneScreen
{
namespace Screens
{
    // Battle text is hidden for a Z-Move's cut-scene. Whether `line` comes after it, so the text
    // shows again: a plain "X used Y!", or, once the "full-force" line has been up, anything that
    // is not the Z-Move's own name (the game types it out, so the start of one counts too).
    // A Z-Move that does no damage moves no HP bar: without this the rest of the turn's text
    // stayed hidden (an SOS call's "Its help didn't appear!").
    inline bool AfterZCutscene(std::string line, bool fullForceSeen, const std::vector<std::string> *moveNames)
    {
        if (line.find("Z-Power") != std::string::npos || line.find("full-force") != std::string::npos)
            return false;
        if (line.find(" used ") != std::string::npos)
            return true;
        if (!fullForceSeen)
            return false;
        const size_t first = line.find_first_not_of(' ');
        if (first == std::string::npos)
            return false;
        line = line.substr(first, line.find_last_not_of(" !") + 1 - first);
        if (moveNames != nullptr)
            for (const std::string &name : *moveNames)
                if (name.compare(0, line.size(), line) == 0)
                    return false;
        return true;
    }
}
}
