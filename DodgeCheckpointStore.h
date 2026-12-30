#pragma once
// Opt-in, versioned sidecar for the original v1 .data checkpoint collection.
// The original .data file/clipboard serializers are deliberately untouched.
#include "DodgeHistory.h"
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>

namespace DodgeCheckpointStore {
inline std::filesystem::path SidecarPath(std::filesystem::path presetPath) {
    presetPath.replace_extension(".dodge");
    return presetPath;
}

// Stable hash of the exact v1 bytes, *not* of an in-memory GameState struct
// with padding or fields that the v1 serializer does not persist.
template<typename State>
std::uint64_t Fingerprint(const State& state) {
    std::ostringstream out(std::ios::out | std::ios::binary);
    state.write(out);
    const std::string bytes = out.str();
    std::uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned char b : bytes) {
        hash ^= b;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

inline void PutU8(std::ostream& out, bool value) {
    const std::uint8_t b = value ? 1 : 0;
    out.write(reinterpret_cast<const char*>(&b), 1);
}
inline bool GetU8(std::istream& in, bool& value) {
    std::uint8_t b = 0;
    if (!in.read(reinterpret_cast<char*>(&b), 1) || b > 1) return false;
    value = b != 0;
    return true;
}
inline void Put32(std::ostream& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.put(static_cast<char>((v >> (8*i)) & 255));
}
inline bool Get32(std::istream& in, std::uint32_t& v) {
    v = 0;
    for (int i = 0; i < 4; ++i) {
        const int c = in.get();
        if (c == EOF) return false;
        v |= static_cast<std::uint32_t>(c) << (8*i);
    }
    return true;
}
inline void Put64(std::ostream& out, std::uint64_t v) {
    Put32(out, static_cast<std::uint32_t>(v));
    Put32(out, static_cast<std::uint32_t>(v >> 32));
}
inline bool Get64(std::istream& in, std::uint64_t& v) {
    std::uint32_t lo = 0, hi = 0;
    if (!Get32(in, lo) || !Get32(in, hi)) return false;
    v = (static_cast<std::uint64_t>(hi) << 32) | lo;
    return true;
}
static_assert(sizeof(float) == 4, "Dodge sidecar requires IEEE 754 32-bit float");
inline void PutFloat(std::ostream& out, float f) {
    std::uint32_t bits;
    std::memcpy(&bits, &f, 4);
    Put32(out, bits);
}
inline bool GetFloat(std::istream& in, float& f) {
    std::uint32_t bits;
    if (!Get32(in, bits)) return false;
    std::memcpy(&f, &bits, 4);
    return std::isfinite(f) && std::abs(f) <= 1.0e8f;
}
inline void PutVec(std::ostream& out, const Vector& v) {
    PutFloat(out, v.X); PutFloat(out, v.Y); PutFloat(out, v.Z);
}
inline bool GetVec(std::istream& in, Vector& v) {
    return GetFloat(in, v.X) && GetFloat(in, v.Y) && GetFloat(in, v.Z);
}
inline bool ValidNumbers(const DodgeHistoryState& d) {
    auto good = [](float v) { return std::isfinite(v) && std::abs(v) <= 1.0e8f; };
    return good(d.activityTime) && good(d.direction.X) && good(d.direction.Y) &&
        good(d.direction.Z) && good(d.torque.X) && good(d.torque.Y) &&
        good(d.torque.Z) && good(d.airControlDisableTimeRemaining) &&
        good(d.flipComponentActivityTime);
}
inline void PutDodge(std::ostream& out, const DodgeHistoryState& d) {
    PutU8(out, d.active);
    PutFloat(out, d.activityTime);
    PutVec(out, d.direction);
    PutVec(out, d.torque);
    PutU8(out, d.airControlValid);
    PutFloat(out, d.airControlDisableTimeRemaining);
    PutU8(out, d.flipComponentValid);
    PutU8(out, d.flipComponentActive);
    PutFloat(out, d.flipComponentActivityTime);
}
inline bool GetDodge(std::istream& in, DodgeHistoryState& d) {
    d.valid = true;
    return GetU8(in, d.active) && GetFloat(in, d.activityTime) &&
        GetVec(in, d.direction) && GetVec(in, d.torque) &&
        GetU8(in, d.airControlValid) && GetFloat(in, d.airControlDisableTimeRemaining) &&
        GetU8(in, d.flipComponentValid) && GetU8(in, d.flipComponentActive) &&
        GetFloat(in, d.flipComponentActivityTime);
}

// The flip as text, to go after a copied shot. Versions that don't know it stop reading at
// the '-', and still get the shot. Without a flip there is no text.
inline std::string ToText(const DodgeHistoryState& d) {
    if (!d.valid || !ValidNumbers(d)) return "";
    std::ostringstream out(std::ios::out | std::ios::binary);
    PutDodge(out, d);
    std::string text = "-1";
    for (unsigned char c : out.str()) {
        text += "0123456789abcdef"[c >> 4];
        text += "0123456789abcdef"[c & 15];
    }
    return text;
}
// Reads it from a copied shot. No flip if there is none, or if anything is wrong with it.
inline DodgeHistoryState FromText(const std::string& copied) {
    const auto start = copied.find('-');
    if (start == std::string::npos || copied.compare(start, 2, "-1") != 0) return {};
    std::string bytes;
    const std::string digits = "0123456789abcdef";
    for (std::size_t i = start + 2; i < copied.size(); i += 2) {
        const auto high = digits.find(copied[i]);
        const auto low = i + 1 < copied.size() ? digits.find(copied[i + 1]) : std::string::npos;
        if (high == std::string::npos || low == std::string::npos) return {};
        bytes += static_cast<char>(high * 16 + low);
    }
    std::istringstream in(bytes, std::ios::in | std::ios::binary);
    DodgeHistoryState d{};
    return GetDodge(in, d) && in.peek() == EOF ? d : DodgeHistoryState{};
}
inline constexpr char Magic[8] = {'F','P','C','D','O','D','G','1'};
inline constexpr std::uint32_t Version = 1;
inline constexpr std::size_t MaxEntries = 100000;

template<typename State>
bool Save(const std::filesystem::path& presetPath,
          const std::vector<State>& checkpoints,
          const std::vector<DodgeHistoryState>& metadata) {
    if (checkpoints.size() != metadata.size() || checkpoints.size() > MaxEntries)
        return false;
    const auto path = SidecarPath(presetPath);
    bool any = false;
    for (const auto& d : metadata) {
        if (d.valid) {
            if (!ValidNumbers(d)) return false;
            any = true;
        }
    }
    if (!any) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        return !ec;
    }
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(Magic, 8);
        Put32(out, Version);
        Put32(out, static_cast<std::uint32_t>(checkpoints.size()));
        for (std::size_t i = 0; i < checkpoints.size(); ++i) {
            Put64(out, Fingerprint(checkpoints[i]));
            PutU8(out, metadata[i].valid);
            if (metadata[i].valid) PutDodge(out, metadata[i]);
        }
        out.flush();
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) { // Windows cannot rename over an existing file.
        std::error_code existsError;
        if (!std::filesystem::exists(path, existsError) || existsError) return false;
        std::filesystem::remove(path, ec);
        if (ec) return false;
        std::filesystem::rename(temp, path, ec);
    }
    return !ec;
}

// Invalid, missing, stale, unsupported, or truncated sidecars are nonfatal.
// Never apply unmatched metadata to a different checkpoint.
template<typename State>
bool Load(const std::filesystem::path& presetPath,
          const std::vector<State>& checkpoints,
          std::vector<DodgeHistoryState>& metadata) {
    metadata.assign(checkpoints.size(), {});
    if (checkpoints.size() > MaxEntries) return false;
    const auto path = SidecarPath(presetPath);
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[8]{};
    in.read(magic, 8);
    if (!in || std::memcmp(magic, Magic, 8) != 0) return false;
    std::uint32_t version = 0, count = 0;
    if (!Get32(in, version) || !Get32(in, count) || version != Version ||
        count != checkpoints.size()) return false;
    std::vector<DodgeHistoryState> candidate(checkpoints.size());
    for (std::size_t i = 0; i < checkpoints.size(); ++i) {
        std::uint64_t fingerprint = 0;
        bool present = false;
        if (!Get64(in, fingerprint) || !GetU8(in, present)) return false;
        if (present && !GetDodge(in, candidate[i])) return false;
        if (fingerprint != Fingerprint(checkpoints[i])) candidate[i] = {};
    }
    if (in.peek() != EOF) return false; // No trailing data / appended corruption.
    metadata = std::move(candidate);
    return true;
}
} // namespace DodgeCheckpointStore
