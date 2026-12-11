// Host tests: Lang without the SD card. Every TR() text is its English; Fill works as in the
// plugin (plugin/Sources/Lang.cpp), so tests see the same strings players get in English.
#include "Lang.hpp"

namespace OneScreen
{
namespace Lang
{
    const char *Get(const char *, const char *english) { return english; }
    void Update(void) {}
    void SetOverride(const std::string &) {}
    std::string Code(void) { return "en"; }
    std::string Status(void) { return "lang: en (host test)"; }

    std::string Fill(std::string text, std::initializer_list<std::pair<const char *, std::string>> values)
    {
        for (const auto &v : values)
        {
            const std::string token = std::string("{") + v.first + "}";
            for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + v.second.size()))
                text.replace(at, token.size(), v.second);
        }
        return text;
    }
}
}
