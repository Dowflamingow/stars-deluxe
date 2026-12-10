#include "Lang.hpp"

#include <CTRPluginFramework.hpp>

#include <atomic>
#include <cstring>
#include <unordered_map>

namespace OneScreen
{
namespace Lang
{
    using namespace CTRPluginFramework;

    // The game's text language (0-9): which message GARC it reads, a/0/3/<lang>
    // (as Screens/Map.cpp and UI/Assets.cpp). 2 = English.
    static const u32 LanguageByte = 0x671A10;
    static const char *const GameCodes[10] = { "ja", "ja", "en", "fr", "it", "de", "es", "ko", "zh-Hans", "zh-Hant" };
    static const char *const Folder = "/luma/plugins/00040000001B5000/lang/";

    struct Table
    {
        std::string code;
        std::unordered_map<std::string, std::string> text;
    };
    static std::atomic<const Table *> s_table(nullptr);   // never freed: Get's pointers stay valid
    static std::string s_override;                        // plugin thread
    static std::atomic<bool> s_overrideChanged(true);
    static std::string s_wanted;                          // the code last looked for (plugin thread)
    static std::string s_status = "lang: English (built in)";

    const char *Get(const char *key, const char *english)
    {
        const Table *table = s_table.load(std::memory_order_acquire);
        if (table == nullptr)
            return english;
        const auto it = table->text.find(key);
        return it != table->text.end() && !it->second.empty() ? it->second.c_str() : english;
    }

    void SetOverride(const std::string &code)
    {
        s_override = code == "auto" ? std::string() : code;
        s_overrideChanged.store(true, std::memory_order_release);
    }

    std::string Code(void)
    {
        const Table *table = s_table.load(std::memory_order_acquire);
        return table != nullptr ? table->code : std::string("en");
    }

    std::string Status(void) { return s_status; }

    // --- A small JSON reader: { "key": { "text": "...", "note": "..." }, ... } -----------------
    // (also "key": "text"). Enough for the table's own shape; anything else ends the read.

    struct Reader
    {
        const char *p, *end;
        void Space(void) { while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
        bool Take(char c) { Space(); if (p < end && *p == c) { p++; return true; } return false; }
        static void Utf8(std::string &out, u32 c)
        {
            if (c < 0x80) out += (char)c;
            else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
            else { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
        }
        bool String(std::string &out)
        {
            out.clear();
            if (!Take('"')) return false;
            while (p < end && *p != '"')
            {
                if (*p != '\\') { out += *p++; continue; }
                if (++p >= end) return false;
                const char e = *p++;
                switch (e)
                {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': break;
                case 'b': case 'f': break;
                case 'u':
                {
                    if (end - p < 4) return false;
                    u32 c = 0;
                    for (int i = 0; i < 4; i++)
                    {
                        const char h = *p++;
                        c = c * 16 + (h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10
                                      : h >= 'A' && h <= 'F' ? h - 'A' + 10 : 0);
                    }
                    Utf8(out, c);
                    break;
                }
                default: out += e; break;   // \" \\ \/
                }
            }
            return Take('"');
        }
        // Skips any value (for keys we don't use, like "note").
        bool Skip(void)
        {
            Space();
            if (p >= end) return false;
            if (*p == '"') { std::string s; return String(s); }
            if (*p == '{' || *p == '[')
            {
                const char open = *p, close = open == '{' ? '}' : ']';
                p++;
                Space();
                if (Take(close)) return true;
                do
                {
                    if (open == '{') { std::string k; if (!String(k) || !Take(':')) return false; }
                    if (!Skip()) return false;
                } while (Take(','));
                return Take(close);
            }
            while (p < end && *p != ',' && *p != '}' && *p != ']') p++;
            return true;
        }
    };

    static bool Parse(const std::string &json, Table &out, std::string &error)
    {
        Reader r{ json.data(), json.data() + json.size() };
        if (json.size() >= 3 && (u8)json[0] == 0xEF && (u8)json[1] == 0xBB && (u8)json[2] == 0xBF) r.p += 3;   // BOM
        if (!r.Take('{')) { error = "not a JSON object"; return false; }
        if (r.Take('}')) return true;
        do
        {
            std::string key, text;
            if (!r.String(key) || !r.Take(':')) { error = "bad key near entry " + std::to_string(out.text.size() + 1); return false; }
            r.Space();
            if (r.p < r.end && *r.p == '"')
            {
                if (!r.String(text)) { error = "bad text for " + key; return false; }
            }
            else if (r.Take('{'))
            {
                if (!r.Take('}'))
                {
                    do
                    {
                        std::string field;
                        if (!r.String(field) || !r.Take(':')) { error = "bad field in " + key; return false; }
                        if (field == "text") { if (!r.String(text)) { error = "bad text for " + key; return false; } }
                        else if (!r.Skip()) { error = "bad value in " + key; return false; }
                    } while (r.Take(','));
                    if (!r.Take('}')) { error = "unclosed entry " + key; return false; }
                }
            }
            else if (!r.Skip()) { error = "bad value for " + key; return false; }
            if (!text.empty())
                out.text[key] = text;
        } while (r.Take(','));
        if (!r.Take('}')) { error = "unclosed table"; return false; }
        return true;
    }

    static void Load(const std::string &code)
    {
        if (code.empty() || code == "en")
        {
            s_table.store(nullptr, std::memory_order_release);   // the built-in English (the old table leaks, on purpose)
            s_status = "lang: English (built in)";
            return;
        }
        const std::string path = std::string(Folder) + code + ".json";
        File file;
        if (File::Open(file, path, File::READ) != File::SUCCESS)
        {
            s_table.store(nullptr, std::memory_order_release);
            s_status = "lang: no " + path + ", English";
            return;
        }
        std::string json;
        json.resize(file.GetSize());
        if (!json.empty())
            file.Read(&json[0], json.size());
        file.Close();
        Table *table = new (std::nothrow) Table();
        if (table == nullptr)
        {
            s_status = "lang: no memory for " + code + ", English";
            return;
        }
        table->code = code;
        std::string error;
        if (!Parse(json, *table, error))
        {
            delete table;
            s_table.store(nullptr, std::memory_order_release);
            s_status = "lang: " + path + " unreadable (" + error + "), English";
            return;
        }
        s_table.store(table, std::memory_order_release);
        s_status = "lang: " + code + ", " + std::to_string(table->text.size()) + " texts from " + path;
    }

    void Update(void)
    {
        static u32 frames = 0;
        // The game's byte settles once the save is loaded; a look twice a second is plenty.
        if (!s_overrideChanged.load(std::memory_order_acquire) && (++frames % 30) != 0)
            return;
        s_overrideChanged.store(false, std::memory_order_release);
        std::string want = s_override;
        if (want.empty())
        {
            u8 lang = 0xFF;
            if (!Process::Read8(LanguageByte, lang) || lang > 9)
                return;   // not known yet: keep what we have
            want = GameCodes[lang];
        }
        if (want == s_wanted)
            return;
        s_wanted = want;
        Load(want);
    }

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
