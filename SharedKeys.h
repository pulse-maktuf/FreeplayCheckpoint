#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <vector>

// One button often runs our command and something else, like changing the shot
// of a training pack: "default_left;cpt_prev_checkpoint". In Custom Training the
// other part goes behind a command of ours, so it can wait while frozen:
// "cpt_other_commands XboxTypeS_DPad_Left;cpt_prev_checkpoint".
namespace SharedKeys {
using Others = std::map<std::string, std::string>; // The other commands by key.
inline const std::string Command = "cpt_other_commands";

inline std::vector<std::string> Split(const std::string& bind) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at <= bind.size();) {
        const std::size_t end = std::min(bind.find(';', at), bind.size());
        std::string s = bind.substr(at, end - at);
        s.erase(0, s.find_first_not_of(" \t"));
        s.erase(s.find_last_not_of(" \t") + 1);
        if (!s.empty()) out.push_back(s);
        at = end + 1;
    }
    return out;
}

inline std::string Join(const std::vector<std::string>& commands) {
    std::string out;
    for (const auto& c : commands) out += (out.empty() ? "" : ";") + c;
    return out;
}

// Nothing on it but our commands and the ones BakkesMod puts there by itself.
inline bool Free(const std::string& bind) {
    for (const auto& c : Split(bind))
        if (c.rfind("cpt_", 0) != 0 && c != "default_up" && c != "default_down" && c != "default_left" && c != "default_right") return false;
    return true;
}

// Returns the new bind, or "" if this button isn't shared.
inline std::string Wrap(const std::string& key, const std::string& bind, Others& others) {
    if (key.empty() || bind.find('"') != std::string::npos || bind.find(Command) != std::string::npos) return "";
    std::vector<std::string> ours{ Command + " " + key }, rest;
    for (const auto& c : Split(bind)) (c.rfind("cpt_", 0) == 0 ? ours : rest).push_back(c);
    if (rest.empty() || ours.size() == 1) return "";
    others[key] = Join(rest);
    return Join(ours);
}

// Puts the other commands back. Whatever else changed in the meantime stays.
// Returns "" if there is nothing to put back.
inline std::string Unwrap(const std::string& key, const std::string& bind, const std::string& rest) {
    auto commands = Split(bind);
    bool found = false;
    for (auto& c : commands) {
        if (c == Command + " " + key) { c = rest; found = true; }
    }
    return found ? Join(commands) : "";
}

inline std::string Encode(const Others& others) {
    std::string out;
    for (const auto& [key, rest] : others) out += key + "=" + rest + "\n";
    return out;
}

inline Others Decode(const std::string& text) {
    Others others;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t equals = line.find('=');
        if (equals != std::string::npos && equals > 0 && equals + 1 < line.size()) others[line.substr(0, equals)] = line.substr(equals + 1);
        at = end + 1;
    }
    return others;
}
}
