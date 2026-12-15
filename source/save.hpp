#ifndef SAVE_HPP
#define SAVE_HPP
#include "Minecraft.hpp"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <climits>
#include <string>
#include <filesystem.h>
#include <sys/stat.h>
#include <nds.h>

#define MAX_WORLDS 100

// Counters defined in main.cpp and persisted in minecraft_nds_e.sav.
extern int noworlds;
extern int noshot;

struct SaveSettingsData {
    char magic[4];
    uint32_t version;
    uint32_t noworlds;
    uint32_t noshots;
};

static inline const char* settingsDir() {
    return isDSiMode() ? "sd:/saves" : "fat:/saves";
}

static inline const char* settingsPath() {
    return isDSiMode()
        ? "sd:/saves/minecraft_nds_e.sav"
        : "fat:/saves/minecraft_nds_e.sav";
}

inline bool SaveSettings() {
    mkdir(settingsDir(), 0777);

    FILE* file = fopen(settingsPath(), "wb");
    if (file == nullptr) return false;

    const SaveSettingsData data = {
        {'M', 'C', 'N', 'D'},
        1,
        (uint32_t)((noworlds < 0) ? 0 : noworlds),
        (uint32_t)((noshot < 0) ? 0 : noshot)
    };

    const bool ok = fwrite(&data, 1, sizeof(data), file) == sizeof(data);
    fclose(file);
    return ok;
}

inline bool LoadSaveSettings() {
    SaveSettingsData data = {};

    FILE* file = fopen(settingsPath(), "rb");
    if (file == nullptr) {
        noworlds = 0;
        noshot = 0;
        return SaveSettings(); // Create the file with default counters.
    }

    const bool ok = fread(&data, 1, sizeof(data), file) == sizeof(data);
    fclose(file);

    if (!ok ||
        memcmp(data.magic, "MCND", 4) != 0 ||
        data.version != 1 ||
        data.noworlds > INT_MAX ||
        data.noshots > INT_MAX) {
        noworlds = 0;
        noshot = 0;
        return SaveSettings();
    }

    noworlds = (int)data.noworlds;
    noshot = (int)data.noshots;
    return true;
}

static const uint8_t mcdsHeader[5] = {
    'M', 'C', 'D', 'S',
    0x04
};

static inline const char* saveDir() {
    return isDSiMode() ? "sd:/minecraft" : "fat:/minecraft";
}

static inline std::string worldPath(int n) {
    char name[64];
    snprintf(name, sizeof(name), "%s/world-%02d.mcw", saveDir(), n);
    return std::string(name);
}

static inline bool worldExists(int n) {
    struct stat st;
    return stat(worldPath(n).c_str(), &st) == 0;
}

inline bool Export() {
    mkdir(saveDir(), 0777);

    int slot = 0;
    while (slot < MAX_WORLDS && worldExists(slot)) slot++;
    if (slot >= MAX_WORLDS) return false;

    const std::string path = worldPath(slot);
    FILE* world = fopen(path.c_str(), "wb");
    if (world == nullptr) return false;

    const bool ok =
        fwrite(mcdsHeader,   1, sizeof(mcdsHeader),   world) == sizeof(mcdsHeader) &&
        fwrite(loadedChunks, 1, sizeof(loadedChunks), world) == sizeof(loadedChunks);
    fclose(world);

    if (!ok) {
        remove(path.c_str());
        return false;
    }

    noworlds++;
    SaveSettings();
    return true;
}

inline bool Export(const std::string& customName) {
    if (customName.empty() || customName == "." || customName == "..") return false;
    if (customName.find('/') != std::string::npos ||
        customName.find('\\') != std::string::npos ||
        customName.find(':') != std::string::npos) return false;

    std::string filename = customName;
    if (filename.size() < 4 || filename.substr(filename.size() - 4) != ".mcw")
        filename += ".mcw";

    mkdir(saveDir(), 0777);
    const std::string path = std::string(saveDir()) + "/" + filename;
    struct stat st;
    if (stat(path.c_str(), &st) == 0) return false;

    FILE* world = fopen(path.c_str(), "wb");
    if (world == nullptr) return false;
    const bool ok =
        fwrite(mcdsHeader,   1, sizeof(mcdsHeader),   world) == sizeof(mcdsHeader) &&
        fwrite(loadedChunks, 1, sizeof(loadedChunks), world) == sizeof(loadedChunks);
    fclose(world);
    if (!ok) { remove(path.c_str()); return false; }
    noworlds++;
    SaveSettings();
    return true;
}

inline bool Import(const std::string& inputPath) {
    if (inputPath.empty()) return false;

    std::string fullPath = inputPath;
    if (fullPath.find(":/") == std::string::npos) {
        const char* root = isDSiMode() ? "sd:/" : "fat:/";
        if (fullPath[0] == '/') fullPath.erase(0, 1);
        fullPath = std::string(root) + fullPath;
    }

    FILE* world = fopen(fullPath.c_str(), "rb");
    if (world == nullptr) return false;

    fseek(world, 0, SEEK_END);
    const long fileSize = ftell(world);
    fseek(world, 0, SEEK_SET);
    if (fileSize != (long)(sizeof(mcdsHeader) + sizeof(loadedChunks))) {
        fclose(world);
        return false;
    }

    uint8_t header[sizeof(mcdsHeader)];
    if (fread(header, 1, sizeof(header), world) != sizeof(header) ||
        std::memcmp(header, mcdsHeader, sizeof(mcdsHeader)) != 0) {
        fclose(world);
        return false;
    }

    const bool ok = fread(loadedChunks, 1, sizeof(loadedChunks), world) == sizeof(loadedChunks);
    fclose(world);
    if (!ok) return false;

    for (int gx = 0; gx < LOADED_X; gx++) {
        for (int gz = 0; gz < LOADED_Z; gz++) {
            Chunk& c = loadedChunks[gx][gz];
            c.displayListId = -1;
            c.dirty = true;
            c.loaded        = true;
            c.active        = true;
        }
    }

    float spawnY = 18.0f;
    for (int y = CHUNK_HEIGHT - 1; y >= 0; y--) {
        if (isSolidAt(8.0f, y + 0.5f, 8.0f)) { spawnY = y + 1.0f; break; }
    }
    local_player.x = 8.0f;
    local_player.y = spawnY;
    local_player.z = 8.0f;
    local_player.vx = local_player.vy = local_player.vz = 0.0f;
    local_player.is_on_ground = false;
    return true;
}

#endif