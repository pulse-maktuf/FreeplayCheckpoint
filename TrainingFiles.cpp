/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "TrainingFiles.h"
#include "Trainer.h"

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace {
constexpr std::size_t MaxFileBytes = 4 * 1024 * 1024;
constexpr std::size_t MaxFiles = 500;
constexpr std::int32_t MaxShots = 200; // The game allows 50.

// The same for every player. Known from public tools for these files, like RocketRP.
unsigned char KEY[32] = {
    0xD7, 0x8C, 0x32, 0x4A, 0x94, 0x42, 0x94, 0x3C, 0x6D, 0x65, 0xCE, 0x98, 0x81, 0x85, 0x4C, 0x41,
    0x68, 0x99, 0x22, 0x0C, 0xC7, 0xA1, 0x46, 0x40, 0x93, 0x9B, 0x96, 0x3C, 0x93, 0x2A, 0x6F, 0xAF};

bool Decrypt(std::string& data) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, nullptr, 0) == 0) {
        wchar_t mode[] = BCRYPT_CHAIN_MODE_ECB;
        ULONG written = 0;
        auto* bytes = reinterpret_cast<unsigned char*>(&data[0]);
        const auto size = static_cast<ULONG>(data.size());
        ok = BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE, reinterpret_cast<unsigned char*>(mode), sizeof(mode), 0) == 0 &&
            BCryptGenerateSymmetricKey(algorithm, &key, nullptr, 0, KEY, sizeof(KEY), 0) == 0 &&
            BCryptDecrypt(key, bytes, size, nullptr, nullptr, 0, bytes, size, &written, 0) == 0 && written == size;
        if (key != nullptr) BCryptDestroyKey(key);
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    return ok;
}

// Never reads past the end. Anything odd sets failed.
struct Reader {
    const std::string& data;
    std::size_t at;
    bool failed = false;

    std::int32_t number() {
        std::int32_t value = 0;
        if (failed || at > data.size() || data.size() - at < 4) { failed = true; return 0; }
        std::memcpy(&value, data.data() + at, 4);
        at += 4;
        return value;
    }
    void skip(std::int64_t count) {
        if (failed || count < 0 || at > data.size() || static_cast<std::uint64_t>(count) > data.size() - at) { failed = true; return; }
        at += static_cast<std::size_t>(count);
    }
    std::string text() {
        const std::int64_t length = number();
        const std::size_t start = at;
        skip(length < 0 ? -length * 2 : length);
        if (failed || length == 0) return "";
        if (length > 0) return data.substr(start, static_cast<std::size_t>(length) - 1);
        std::wstring wide(static_cast<std::size_t>(-length) - 1, L' ');
        if (wide.empty()) return "";
        std::memcpy(&wide[0], data.data() + start, wide.size() * 2);
        const int count = static_cast<int>(wide.size());
        std::string out(static_cast<std::size_t>(std::max(0, WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, nullptr, 0, nullptr, nullptr))), ' ');
        if (!out.empty()) WideCharToMultiByte(CP_UTF8, 0, wide.data(), count, &out[0], static_cast<int>(out.size()), nullptr, nullptr);
        return out;
    }
};

// One list of named values, up to "None".
template<class Use>
void ReadValues(Reader& in, Use use) {
    while (!in.failed) {
        const std::string name = in.text();
        if (in.failed || name == "None") return;
        const std::string type = in.text();
        const std::int32_t size = in.number();
        in.number();
        if (type == "BoolProperty") { in.skip(1); continue; }
        if (type == "StructProperty" || type == "ByteProperty") in.text();
        const std::size_t start = in.at;
        in.skip(size);
        if (!in.failed) use(name, Reader{in.data, start});
    }
}

// The things in a shot are saved as text, like {"LocationX":-25.86,"RotationP":-99}.
double Field(const std::string& text, const char* name) {
    const std::string key = std::string("\"") + name + "\":";
    const auto at = text.find(key);
    const double value = at == std::string::npos ? 0 : std::strtod(text.c_str() + at + key.size(), nullptr);
    return std::isfinite(value) && std::abs(value) < 1e7 ? value : 0;
}

void Along(double pitch, double yaw, double speed, float (&out)[3]) {
    constexpr double Angle = 3.14159265358979323846 / 32768.0;
    out[0] = static_cast<float>(std::cos(pitch * Angle) * std::cos(yaw * Angle) * speed);
    out[1] = static_cast<float>(std::cos(pitch * Angle) * std::sin(yaw * Angle) * speed);
    out[2] = static_cast<float>(std::sin(pitch * Angle) * speed);
}

int Turn(double angle) { // Some packs have full turns in there.
    return static_cast<int>(std::remainder(angle, 65536.0));
}

// False without a ball and a car.
bool ReadShot(Reader things, TrainingFiles::Shot& shot) {
    bool ball = false, car = false;
    const std::int32_t count = things.number();
    for (std::int32_t i = 0; i < count && !things.failed; ++i) {
        const std::string text = things.text();
        if (!ball && text.find("Archetypes.Ball.") != std::string::npos) {
            ball = true;
            shot.ball[0] = static_cast<float>(Field(text, "StartLocationX"));
            shot.ball[1] = static_cast<float>(Field(text, "StartLocationY"));
            shot.ball[2] = static_cast<float>(Field(text, "StartLocationZ"));
            Along(Field(text, "VelocityStartRotationP"), Field(text, "VelocityStartRotationY"),
                std::min(std::max(Field(text, "VelocityStartSpeed"), 0.0), 6000.0), shot.ballSpeed);
        } else if (!car && text.find("DynamicSpawnPoint") != std::string::npos) {
            car = true;
            shot.car[0] = static_cast<float>(Field(text, "LocationX"));
            shot.car[1] = static_cast<float>(Field(text, "LocationY"));
            shot.car[2] = static_cast<float>(Field(text, "LocationZ"));
            shot.carRotation[0] = Turn(Field(text, "RotationP"));
            shot.carRotation[1] = Turn(Field(text, "RotationY"));
            shot.carRotation[2] = Turn(Field(text, "RotationR"));
            Along(shot.carRotation[0], shot.carRotation[1], std::min(std::max(Field(text, "VelocityStartSpeed"), 0.0), 2300.0), shot.carSpeed);
        }
    }
    return ball && car && !things.failed;
}

void ReadShots(Reader rounds, std::vector<TrainingFiles::Shot>& shots) {
    const std::int32_t count = rounds.number();
    for (std::int32_t i = 0; i < count && i < MaxShots && !rounds.failed; ++i) {
        ReadValues(rounds, [&](const std::string& name, Reader value) {
            TrainingFiles::Shot shot;
            if (name == "SerializedArchetypes" && ReadShot(value, shot)) shots.push_back(shot);
        });
    }
}

// Calls use(path, own) for every file until it returns true.
template<class Use>
void EachFile(const std::vector<const char*>& folders, Use use) {
    namespace fs = std::filesystem;
    PWSTR documents = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents) != S_OK) {
        CoTaskMemFree(documents);
        return;
    }
    const fs::path root = fs::path(documents) / "My Games" / "Rocket League" / "TAGame" / "Training";
    CoTaskMemFree(documents);
    std::size_t files = 0;
    std::error_code ec;
    for (const char* folder : folders) {
        for (fs::directory_iterator player(root, ec), end; !ec && player != end; player.increment(ec)) {
            std::error_code inner;
            for (fs::directory_iterator file(player->path() / folder, inner); !inner && file != end; file.increment(inner)) {
                std::error_code bad;
                if (file->path().extension() != ".Tem" || file->file_size(bad) > MaxFileBytes || bad || ++files > MaxFiles) continue;
                if (use(file->path(), folder[0] == 'M')) return;
            }
        }
        ec.clear();
    }
}

bool ReadFile(const std::filesystem::path& path, TrainingFiles::Pack& pack, bool withShots) {
    std::ifstream in(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    pack.file = path.filename().u8string();
    return TrainingFiles::Read(bytes, pack, withShots);
}
} // namespace

bool TrainingFiles::Read(const std::string& fileBytes, Pack& pack, bool withShots) {
    if (fileBytes.size() < 40 || (fileBytes.size() - 8) % 16 != 0) return false;
    std::string data = fileBytes.substr(8);
    if (!Decrypt(data)) return false;
    Reader in{data, 28};
    ReadValues(in, [](const std::string&, Reader) {});
    in.number();
    ReadValues(in, [&](const std::string& name, Reader value) {
        if (name == "Code") pack.code = Trainer::PackCode(value.text());
        else if (name == "TM_Name") pack.name = value.text();
        else if (name == "CreatorName") pack.creator = value.text();
        else if (name == "Type") pack.goalie = value.text() == "Training_Goalie";
        else if (name == "Rounds") {
            if (withShots) ReadShots(value, pack.list);
            pack.shots = value.number();
        }
    });
    return !in.failed && pack.shots > 0;
}

std::vector<TrainingFiles::Pack> TrainingFiles::List() {
    std::vector<Pack> packs;
    EachFile({"Favorities", "MyTraining"}, [&](const std::filesystem::path& path, bool own) { // The game spells it like that.
        Pack pack;
        pack.own = own;
        if (ReadFile(path, pack, false) && (pack.code.empty() ? own :
                std::none_of(packs.begin(), packs.end(), [&](const Pack& p) { return p.code == pack.code; })))
            packs.push_back(pack);
        return false;
    });
    std::stable_sort(packs.begin(), packs.end(), [](const Pack& a, const Pack& b) {
        return a.own != b.own ? b.own : _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return packs;
}

bool TrainingFiles::Find(const std::string& code, const std::string& file, Pack& pack, bool onlyRecent) {
    bool found = false;
    EachFile(onlyRecent ? std::vector<const char*>{"Downloaded"} : std::vector<const char*>{"Favorities", "MyTraining", "Downloaded"},
        [&](const std::filesystem::path& path, bool own) {
            if (!file.empty() && path.filename().u8string() != file) return false;
            Pack read;
            read.own = own;
            if (!ReadFile(path, read, true) || read.list.empty() || (file.empty() && (code.empty() || read.code != code))) return false;
            pack = read;
            return found = true;
        });
    return found;
}
