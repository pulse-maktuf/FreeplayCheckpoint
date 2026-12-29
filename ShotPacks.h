#pragma once
// The online list of shot packs, and presets as text for pasting in a chat.
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace ShotPacks {
// The open version (built with FPC_OPEN, see README.md) has no online shot packs and no
// coaching links, and never uses the internet.
#ifdef FPC_OPEN
constexpr bool Online = false;
#else
constexpr bool Online = true;
#endif

struct Pack {
    std::string file;  // Downloaded from the same place as the list.
    std::string date;
    std::string title;
    std::string video; // YouTube link, "" for none.
    std::string creator = "Maktuf";
    std::string channel = {}; // Their YouTube channel, "" for none.
};

inline bool SafeCharacters(const std::string& text, const char* extra) {
    for (unsigned char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) &&
            std::string(extra).find(static_cast<char>(c)) == std::string::npos) return false;
    return !text.empty();
}

inline bool SafeFile(const std::string& name) {
    return name.size() > 4 && name.size() <= 100 && name[0] != '.' && name.compare(name.size() - 4, 4, ".fpc") == 0 &&
        name.find("..") == std::string::npos && SafeCharacters(name, "-_.");
}

inline bool SafeVideo(const std::string& link) {
    return link.size() <= 200 && SafeCharacters(link, "-_./:?=&@") &&
        (link.rfind("https://www.youtube.com/", 0) == 0 || link.rfind("https://youtu.be/", 0) == 0);
}

// One pack per line: file.fpc|2026-12-31|Title|https://youtu.be/...|Creator|https://www.youtube.com/@creator
// The last two are only there for other creators.
// The list comes from the internet, so odd lines and links are left out.
inline std::vector<Pack> ParseIndex(const std::string& text) {
    std::vector<Pack> packs;
    std::istringstream in(text);
    std::string line;
    while (packs.size() < 500 && std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream fields(line);
        Pack pack;
        if (!std::getline(fields, pack.file, '|') || !std::getline(fields, pack.date, '|') ||
            !std::getline(fields, pack.title, '|')) continue;
        std::getline(fields, pack.video, '|');
        if (!SafeFile(pack.file) || pack.date.size() > 10 || !SafeCharacters(pack.date, "-") || pack.title.empty() || pack.title.size() > 100) continue;
        std::string creator;
        std::getline(fields, creator, '|');
        std::getline(fields, pack.channel, '|');
        for (char& c : creator) if (static_cast<unsigned char>(c) < 32) c = ' ';
        if (creator.size() > 40) continue;
        if (!creator.empty()) pack.creator = creator;
        for (char& c : pack.title) if (static_cast<unsigned char>(c) < 32) c = ' ';
        if (!SafeVideo(pack.video)) pack.video.clear();
        if (!SafeVideo(pack.channel)) pack.channel.clear();
        packs.push_back(pack);
    }
    return packs;
}

// Maktuf first, then everyone in the order of the list, newest first.
inline std::vector<std::string> Creators(const std::vector<Pack>& packs) {
    std::vector<std::string> names{Pack{}.creator};
    for (const auto& pack : packs) {
        bool known = false;
        for (const auto& name : names) known = known || name == pack.creator;
        if (!known) names.push_back(pack.creator);
    }
    return names;
}

// Which packs the player added, and of which date: file.fpc@2026-12-31|other.fpc@...
enum class Added { No, Older, Yes };

inline Added Find(const std::string& added, const Pack& pack) {
    std::istringstream in(added);
    std::string entry;
    while (std::getline(in, entry, '|')) {
        const auto at = entry.find('@');
        if (entry.substr(0, at) == pack.file)
            return at != std::string::npos && entry.substr(at + 1) == pack.date ? Added::Yes : Added::Older;
    }
    return Added::No;
}

inline std::string Remember(const std::string& added, const Pack& pack) {
    std::istringstream in(added);
    std::string entry, out;
    while (std::getline(in, entry, '|'))
        if (!entry.empty() && entry.substr(0, entry.find('@')) != pack.file) out += entry + "|";
    return out + pack.file + "@" + pack.date;
}

inline constexpr char TextStart[] = "FPCTEXT1:";
inline constexpr char Digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

inline std::string Checksum(const std::string& bytes) {
    std::uint32_t hash = 2166136261u;
    for (unsigned char b : bytes) hash = (hash ^ b) * 16777619u;
    char text[9];
    std::snprintf(text, sizeof(text), "%08x", hash);
    return text;
}

inline std::string ToText(const std::string& bytes) {
    std::string out = TextStart + Checksum(bytes) + ":";
    std::uint32_t value = 0;
    int bits = 0;
    for (unsigned char b : bytes) {
        value = (value << 8) | b;
        for (bits += 8; bits >= 6; bits -= 6) out += Digits[(value >> (bits - 6)) & 63];
    }
    if (bits > 0) out += Digits[(value << (6 - bits)) & 63];
    return out + ".";
}

// Finds the code anywhere in the text. Chats may break it into lines.
inline bool FromText(const std::string& text, std::string& bytes) {
    const auto start = text.find(TextStart);
    if (start == std::string::npos) return false;
    const std::size_t sum = start + sizeof(TextStart) - 1;
    if (text.size() < sum + 9 || text[sum + 8] != ':') return false;
    std::string result;
    std::uint32_t value = 0;
    int bits = 0;
    for (std::size_t i = sum + 9; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '.') {
            if (Checksum(result) != text.substr(sum, 8)) return false;
            bytes = result;
            return true;
        }
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        const auto digit = std::string(Digits).find(c);
        if (digit == std::string::npos) return false;
        value = (value << 6) | static_cast<std::uint32_t>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            result += static_cast<char>((value >> bits) & 255);
        }
    }
    return false;
}
} // namespace ShotPacks
