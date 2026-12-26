#pragma once
// Several files in one, for sharing presets and for backups.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace PresetPack {
struct File {
    std::string name;
    std::string bytes;
};
inline constexpr char Magic[] = "FPCPACK1";
inline constexpr std::uint32_t MaxFiles = 8000;
inline constexpr std::uint64_t MaxBytes = 256ull * 1024 * 1024;

inline bool ReadFile(const std::filesystem::path& path, std::string& bytes) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > MaxBytes) return false;
    bytes.assign(static_cast<std::size_t>(size), '\0');
    std::ifstream in(path, std::ios::binary);
    return in && (size == 0 || in.read(&bytes[0], static_cast<std::streamsize>(size)));
}

inline void Put(std::ostream& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.put(static_cast<char>((v >> (8 * i)) & 255));
}
inline bool Get(std::istream& in, std::uint64_t& v) {
    v = 0;
    for (int i = 0; i < 8; ++i) {
        const int c = in.get();
        if (c == EOF) return false;
        v |= static_cast<std::uint64_t>(c) << (8 * i);
    }
    return true;
}

inline void Encode(std::ostream& out, const std::vector<File>& files) {
    out.write(Magic, 8);
    Put(out, files.size());
    for (const auto& file : files) {
        Put(out, file.name.size());
        Put(out, file.bytes.size());
        out.write(file.name.data(), static_cast<std::streamsize>(file.name.size()));
        out.write(file.bytes.data(), static_cast<std::streamsize>(file.bytes.size()));
    }
}

inline bool Write(const std::filesystem::path& path, const std::vector<File>& files) {
    auto temp = path;
    temp += ".tmp";
    std::error_code ec;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        Encode(out, files);
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// Rejects damaged files. Names can be anything: check them before use.
inline bool Decode(std::istream& in, std::uint64_t size, std::vector<File>& files) {
    files.clear();
    char magic[8]{};
    std::uint64_t count = 0;
    if (!in.read(magic, 8) || std::memcmp(magic, Magic, 8) != 0 || !Get(in, count) || count > MaxFiles) return false;
    std::vector<File> result;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint64_t name = 0, bytes = 0;
        if (!Get(in, name) || !Get(in, bytes) || name == 0 || name > 1024) return false;
        const std::uint64_t left = size - static_cast<std::uint64_t>(in.tellg());
        if (bytes > left || name > left - bytes) return false;
        File file;
        file.name.resize(static_cast<std::size_t>(name));
        file.bytes.resize(static_cast<std::size_t>(bytes));
        if (!in.read(&file.name[0], static_cast<std::streamsize>(name))) return false;
        if (bytes > 0 && !in.read(&file.bytes[0], static_cast<std::streamsize>(bytes))) return false;
        result.push_back(std::move(file));
    }
    if (in.peek() != EOF) return false;
    files = std::move(result);
    return true;
}

inline bool Read(const std::filesystem::path& path, std::vector<File>& files) {
    files.clear();
    std::error_code ec;
    const std::uint64_t size = std::filesystem::file_size(path, ec);
    if (ec || size > MaxBytes) return false;
    std::ifstream in(path, std::ios::binary);
    return Decode(in, size, files);
}

// Splits what "Copy as path" gives for one or more files.
inline std::vector<std::string> SplitPaths(const std::string& text) {
    std::vector<std::string> paths;
    auto add = [&paths](const std::string& part) {
        const auto first = part.find_first_not_of(" \t\r\n");
        if (first != std::string::npos) paths.push_back(part.substr(first, part.find_last_not_of(" \t\r\n") - first + 1));
    };
    if (text.find('"') == std::string::npos) {
        add(text);
        return paths;
    }
    for (std::size_t start = text.find('"'); start != std::string::npos;) {
        const std::size_t end = text.find('"', start + 1);
        add(text.substr(start + 1, end == std::string::npos ? end : end - start - 1));
        start = end == std::string::npos ? end : text.find('"', end + 1);
    }
    return paths;
}
} // namespace PresetPack
