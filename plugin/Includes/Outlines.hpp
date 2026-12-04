#pragma once
#include <string>

namespace OneScreen
{
    // Stars Deluxe: the black edge lines the game draws around Pokémon and character models
    // ([display] outlines). Removes them when `show` is false, puts them back when true.
    // Returns a line for the log.
    std::string SetModelOutlines(bool show);
}
