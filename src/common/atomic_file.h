#pragma once

#include <cstdio>
#include <cstring>
#include <string>

namespace lunar {

// SD card renames cannot replace an existing file, so the old copy is moved
// to `.bak` first. A crash between the two renames leaves only `.bak`, which
// readers should fall back to.
inline bool writeFileAtomically(const std::string& path, const char* data) {
    if (!data) return false;
    const std::string temporary = path + ".tmp";
    const std::string backup = path + ".bak";

    FILE* output = std::fopen(temporary.c_str(), "wb");
    if (!output) return false;
    const size_t length = std::strlen(data);
    const bool wrote = std::fwrite(data, 1, length, output) == length;
    const bool closed = std::fclose(output) == 0;
    if (!wrote || !closed) {
        std::remove(temporary.c_str());
        return false;
    }

    bool had_existing = false;
    if (FILE* current = std::fopen(path.c_str(), "rb")) {
        had_existing = true;
        std::fclose(current);
    }
    std::remove(backup.c_str());
    if (had_existing && std::rename(path.c_str(), backup.c_str()) != 0) {
        std::remove(temporary.c_str());
        return false;
    }
    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        if (had_existing) std::rename(backup.c_str(), path.c_str());
        std::remove(temporary.c_str());
        return false;
    }
    if (had_existing) std::remove(backup.c_str());
    return true;
}

inline void removeFileAndBackup(const std::string& path) {
    std::remove(path.c_str());
    std::remove((path + ".bak").c_str());
    std::remove((path + ".tmp").c_str());
}

} // namespace lunar
