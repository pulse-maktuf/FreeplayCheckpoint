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
#include <cstdint>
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
void ReadValues(Reader& in, TrainingFiles::Pack* pack) {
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
        if (in.failed || pack == nullptr) continue;
        Reader value{in.data, start};
        if (name == "Code") pack->code = Trainer::PackCode(value.text());
        else if (name == "TM_Name") pack->name = value.text();
        else if (name == "Rounds") pack->shots = value.number();
    }
}
} // namespace

bool TrainingFiles::Read(const std::string& fileBytes, Pack& pack) {
    if (fileBytes.size() < 40 || (fileBytes.size() - 8) % 16 != 0) return false;
    std::string data = fileBytes.substr(8);
    if (!Decrypt(data)) return false;
    Reader in{data, 28};
    ReadValues(in, nullptr);
    in.number();
    ReadValues(in, &pack);
    return !in.failed && !pack.code.empty();
}

std::vector<TrainingFiles::Pack> TrainingFiles::List() {
    namespace fs = std::filesystem;
    std::vector<Pack> packs;
    PWSTR documents = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents) != S_OK) {
        CoTaskMemFree(documents);
        return packs;
    }
    const fs::path root = fs::path(documents) / "My Games" / "Rocket League" / "TAGame" / "Training";
    CoTaskMemFree(documents);
    std::size_t files = 0;
    std::error_code ec;
    for (const char* folder : {"Favorities", "MyTraining"}) { // The game spells it like that.
        for (fs::directory_iterator player(root, ec), end; !ec && player != end; player.increment(ec)) {
            std::error_code inner;
            for (fs::directory_iterator file(player->path() / folder, inner); !inner && file != end; file.increment(inner)) {
                std::error_code bad;
                if (file->path().extension() != ".Tem" || file->file_size(bad) > MaxFileBytes || bad || ++files > MaxFiles) continue;
                std::ifstream in(file->path(), std::ios::binary);
                const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                Pack pack;
                pack.own = folder[0] == 'M';
                if (Read(bytes, pack) && std::none_of(packs.begin(), packs.end(), [&](const Pack& p) { return p.code == pack.code; }))
                    packs.push_back(pack);
            }
        }
        ec.clear();
    }
    std::stable_sort(packs.begin(), packs.end(), [](const Pack& a, const Pack& b) {
        return a.own != b.own ? b.own : _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return packs;
}
