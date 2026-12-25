// Reading the game's archive with LibUltraShip (src/archive.h says what it holds). A ResourceManager of its own mounts
// the archive (LibUltraShip's archives read their files through the ResourceManager that owns them), so that this works
// in every program that links LibUltraShip, with or without a window; files are found by their path, as LibUltraShip
// finds every file of an .o2r archive.
//
// The ResourceManager is made once and kept for the rest of the run. Its ArchiveManager holds it and it holds the
// ArchiveManager, so once made, the two can never be freed (LibUltraShip's own Context has the same pair); kept in
// gResources, they stay reachable rather than lost. Closing the archive drops it from the ArchiveManager, which closes
// its file, and the next archive_open mounts the next archive on the same ResourceManager.
// Adapted from Turnbuckle Dive's src/archive_read.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "archive.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>
#include <zip.h>

#include "ship/resource/File.h"
#include "ship/resource/ResourceManager.h"
#include "ship/resource/archive/ArchiveManager.h"

extern "C" {
#include "game.h"
}

namespace {

std::shared_ptr<Ship::ResourceManager> gResources;
std::vector<uint8_t> gIndex; // FM_ARCHIVE_INDEX: GAME_RES_COUNT entries of FM_ARCHIVE_INDEX_ENTRY bytes

std::shared_ptr<std::vector<char>> Load(const std::string& path) {
    auto file = gResources->GetArchiveManager()->LoadFile(path);

    if (file == nullptr || !file->IsLoaded || file->Buffer == nullptr) {
        return nullptr;
    }
    return file->Buffer;
}

void Fail(char* why, size_t whySize, const std::string& text) {
    std::snprintf(why, whySize, "%s", text.c_str());
}

uint32_t Be32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
           p[3];
}

uint32_t OwnerOf(uint32_t id) {
    const uint8_t* entry = gIndex.data() + (id - 1) * FM_ARCHIVE_INDEX_ENTRY;

    return static_cast<uint32_t>(entry[0]) << 8 | entry[1];
}

std::string ResourceFileName(uint32_t owner) {
    char name[64];

    std::snprintf(name, sizeof(name), FM_ARCHIVE_RES_FILE, static_cast<unsigned>(owner));
    return name;
}

// port_res_read's source while the archive is open: the bytes of the resource's file, which must have exactly the
// size the resource table gives.
int FromArchive(uint32_t id, void* buf, int32_t size) {
    if (id < 1 || id > GAME_RES_COUNT) {
        port_fatal("archive: resource id 0x%X is outside 1..0x%X", id, GAME_RES_COUNT);
    }
    const std::string name = ResourceFileName(OwnerOf(id));
    auto bytes = Load(name);
    if (bytes == nullptr) {
        port_fatal("archive: resource 0x%X's file %s is not in the game's archive", id, name.c_str());
    }
    if (size < 0 || bytes->size() != static_cast<size_t>(size)) {
        port_fatal("archive: resource 0x%X's file %s has 0x%zX bytes, but the resource table gives 0x%X", id,
                   name.c_str(), bytes->size(), static_cast<unsigned>(size));
    }
    if (size > 0) {
        std::memcpy(buf, bytes->data(), static_cast<size_t>(size));
    }
    return 1;
}

// Reads every file of the archive to its end with libzip, which then checks the file's CRC-32: a byte damaged on the
// disk fails the read. LibUltraShip's LoadFile does not report such a failure (it gives the bytes it got), so a damaged
// archive would otherwise give the game wrong bytes. Returns false with the damaged file in why.
bool EveryFileReads(const char* path, char* why, size_t whySize) {
    int openError = 0;
    zip_t* zip = zip_open(path, ZIP_RDONLY | ZIP_CHECKCONS, &openError);

    if (zip == nullptr) {
        zip_error_t error;
        zip_error_init_with_code(&error, openError);
        Fail(why, whySize, std::string(path) + " is damaged: " + zip_error_strerror(&error));
        zip_error_fini(&error);
        return false;
    }
    const zip_int64_t fileCount = zip_get_num_entries(zip, 0);
    std::vector<char> scratch(64 * 1024);
    for (zip_int64_t index = 0; index < fileCount; index++) {
        zip_file_t* file = zip_fopen_index(zip, static_cast<zip_uint64_t>(index), 0);
        std::string failure;
        if (file == nullptr) {
            failure = zip_error_strerror(zip_get_error(zip));
        }
        while (file != nullptr) {
            const zip_int64_t got = zip_fread(file, scratch.data(), scratch.size());
            if (got == 0) {
                break;
            }
            if (got < 0) {
                failure = zip_error_strerror(zip_file_get_error(file));
                break;
            }
        }
        if (file != nullptr) {
            zip_fclose(file);
        }
        if (!failure.empty()) {
            const char* name = zip_get_name(zip, static_cast<zip_uint64_t>(index), 0);
            Fail(why, whySize, std::string(path) + " is damaged: " + (name != nullptr ? name : "a file") + ": " +
                                   failure);
            zip_discard(zip);
            return false;
        }
    }
    zip_discard(zip);
    return true;
}

int Mount(const char* path, char* why, size_t whySize) {
    try {
        if (gResources == nullptr) {
            gResources = std::make_shared<Ship::ResourceManager>();
            gResources->Init({ { "archivePaths", std::vector<std::string>{ path } } });
        } else if (gResources->GetArchiveManager()->AddArchive(std::string(path)) == nullptr) {
            throw std::runtime_error("the archive did not mount");
        }
    } catch (const std::exception& e) {
        Fail(why, whySize, std::string("LibUltraShip could not open ") + path + ": " + e.what());
        return -1;
    }
    return 0;
}

// The ROM image: the two ranges, each resource's first 4 bytes at its start, and then the whole of every resource
// stored unpacked, whose file holds exactly its ROM bytes. Returns NULL with the reason in why.
uint8_t* BuildImage(const char* path, const std::vector<char>& low, const std::vector<char>& high, size_t size,
                    char* why, size_t whySize) {
    uint8_t* image = static_cast<uint8_t*>(std::calloc(size, 1));

    if (image == nullptr) {
        Fail(why, whySize, "out of memory");
        return nullptr;
    }
    std::memcpy(image, low.data(), low.size());
    std::memcpy(image + FM_ROM_RES_TABLE, high.data(), high.size());
    for (uint32_t id = 1; id <= GAME_RES_COUNT; id++) {
        const uint8_t* tableEntry = image + FM_ROM_RES_TABLE + (id - 1) * 4;
        const uint32_t word = Be32(tableEntry);
        const uint32_t start = FM_ROM_RES_DATA + (word & ~1u);
        const uint32_t end = FM_ROM_RES_DATA + (Be32(tableEntry + 4) & ~1u);
        const uint8_t* firstBytes = gIndex.data() + (id - 1) * FM_ARCHIVE_INDEX_ENTRY + 2;
        const bool packed = (word & 1u) != 0;

        if (start < FM_ROM_RES_DATA || end > FM_ROM_RES_TABLE || start > end || end - start < 4) {
            std::free(image);
            Fail(why, whySize, std::string(path) + " has a resource table that points outside the resources' data");
            return nullptr;
        }
        std::memcpy(image + start, firstBytes, 4);
        if (packed) {
            continue;
        }
        const std::string name = ResourceFileName(OwnerOf(id));
        auto bytes = Load(name);
        if (bytes == nullptr || bytes->size() != end - start) {
            std::free(image);
            Fail(why, whySize, std::string(path) + ": " + name + " is missing or has the wrong size");
            return nullptr;
        }
        std::memcpy(image + start, bytes->data(), bytes->size());
    }
    return image;
}

} // namespace

extern "C" int archive_open(const char* path, Rom* rom, char* why, size_t whySize) {
    std::error_code error;

    archive_close();
    std::memset(rom, 0, sizeof(*rom));
    if (!std::filesystem::is_regular_file(path, error)) {
        Fail(why, whySize, std::string("no archive at ") + path);
        return -1;
    }
    if (!EveryFileReads(path, why, whySize)) {
        return -1;
    }
    if (Mount(path, why, whySize) != 0) {
        archive_close();
        return -1;
    }

    auto stamp = Load(FM_ARCHIVE_STAMP);
    auto low = Load(FM_ARCHIVE_ROM_LOW);
    auto high = Load(FM_ARCHIVE_ROM_HIGH);
    auto index = Load(FM_ARCHIVE_INDEX);
    if (stamp == nullptr || low == nullptr || high == nullptr || index == nullptr) {
        archive_close();
        Fail(why, whySize, std::string(path) + " is not the game's archive");
        return -1;
    }
    int format = 0;
    char sha1[41] = {};
    const std::string stampText(stamp->begin(), stamp->end());
    if (std::sscanf(stampText.c_str(), "format %d rom %40s", &format, sha1) != 2 || format != FM_ARCHIVE_FORMAT) {
        archive_close();
        Fail(why, whySize, std::string(path) + " was written in another format");
        return -1;
    }
    if (std::strcmp(sha1, FM_ROM_SHA1) != 0) {
        archive_close();
        Fail(why, whySize, std::string(path) + " was written from another ROM");
        return -1;
    }
    const size_t indexSize = static_cast<size_t>(GAME_RES_COUNT) * FM_ARCHIVE_INDEX_ENTRY;
    if (low->size() != FM_ROM_RES_DATA || high->size() < FM_ROM_RES_TABLE_SIZE || index->size() != indexSize) {
        archive_close();
        Fail(why, whySize, std::string(path) + " has ROM ranges or an index of the wrong size");
        return -1;
    }
    gIndex.assign(index->begin(), index->end());
    for (uint32_t id = 1; id <= GAME_RES_COUNT; id++) {
        const uint32_t owner = OwnerOf(id);

        if (owner < 1 || owner > id) {
            archive_close();
            Fail(why, whySize, std::string(path) + " has an index entry that names no earlier resource");
            return -1;
        }
    }

    const size_t size = FM_ROM_RES_TABLE + high->size();
    uint8_t* image = BuildImage(path, *low, *high, size, why, whySize);
    if (image == nullptr) {
        archive_close();
        return -1;
    }

    rom->data = image;
    rom->size = size;
    rom->order = ROM_ORDER_Z64;
    std::memcpy(rom->sha1, sha1, sizeof(rom->sha1));
    for (int i = 0; i < 20; i++) {
        rom->name[i] = static_cast<char>(image[0x20 + i]);
    }
    for (int i = 19; i >= 0 && (rom->name[i] == ' ' || rom->name[i] == '\0'); i--) {
        rom->name[i] = '\0';
    }
    rom->sparse = 1;
    port_res_source(FromArchive);
    return 0;
}

// Drops the archive from the ArchiveManager (as LibUltraShip's ArchiveManager does when it is destroyed), which closes
// its file; the ResourceManager stays (above). LibUltraShip logs through spdlog's default logger as the archive goes.
// When a window ran, its context shut spdlog down as it closed and left no default logger, so a logger without
// outputs stands in: closing the archive then logs nothing instead of crashing.
extern "C" void archive_close(void) {
    port_res_source(nullptr);
    gIndex.clear();
    if (gResources == nullptr || gResources->GetArchiveManager() == nullptr) {
        return;
    }
    if (spdlog::default_logger_raw() == nullptr) {
        spdlog::set_default_logger(std::make_shared<spdlog::logger>("archive"));
    }
    gResources->GetArchiveManager()->SetArchives(nullptr);
}
